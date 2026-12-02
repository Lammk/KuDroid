#include "kudroid/KuArtRuntime.h"
#include "kudroid/kudroid_bridge.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <chrono>
#include <thread>

#include "kudroid/platform/TouchEventQueue.h"
#include "kudroid/platform/CameraShim.h"
#include "kudroid/platform/FramePacer.h"
#include "kudroid/platform/NetworkState.h"
#include "kudroid/platform/MediaShim.h"
#include "kudroid/platform/MediaPlayerHost.h"
#include "kudroid/platform/WebViewHost.h"
#include "kudroid/kuart/VmLock.h"
#include "kudroid/platform/ThermalShim.h"

#include "dex/dex_file-inl.h"

#include "kudroid/framework_dex_bytes.h"
#include "kudroid/platform/SharedPackages.h"
#include "kudroid/NativeCallTelemetry.h"
#include "kudroid/platform/NativeTouchGate.h"
#include "kudroid/kuart/DexClassLinker.h"
#include "kudroid/kuart/DexJniEnv.h"
#include "kudroid/kuart/DexReflect.h"
#include "kudroid/kuart/GcCollector.h"
#include "kudroid/kuart/Interpreter.h"
#include "kudroid/kuart/LibCore.h"
#include "kudroid/kuart/OatFile.h"

extern "C" void kudroid_looper_wake_main(void);

namespace {

using kudroid::kuart::DexArray;
using kudroid::kuart::DexClass;
using kudroid::kuart::DexClassLinker;
using kudroid::kuart::DexJniEnv;
using kudroid::kuart::DexMethod;
using kudroid::kuart::DexObject;
using kudroid::kuart::DexReflect;
using kudroid::kuart::DexValue;
using kudroid::kuart::Interpreter;
namespace GcCollector = kudroid::kuart::GcCollector;

struct Runtime {
    DexClassLinker linker;
    std::unique_ptr<Interpreter> interpreter;
    std::unique_ptr<DexJniEnv> jni;
    std::unique_ptr<DexReflect> reflect;

    // The buffer of each DEX must live for the lifetime of the runtime: libdexfile only holds pointers
    // Go there, don't copy.
    std::vector<std::vector<uint8_t>> dex_buffers;

    // Descriptor for all classes in the app's DEX (excluding embedded frameworks) —
    // keep it so kuart_list_app_classes doesn't have to be rescanned.
    std::vector<std::string> app_classes;

    // Which methods the previous run found hot, and which the JIT refused. Loaded at
    // init and written back at shutdown, so a second launch compiles a hot loop on its
    // first call instead of interpreting it to the threshold again.
    kudroid::kuart::OatFile oat;
    std::string oat_path;

    bool ready = false;
    std::string last_error;
};

Runtime* g_rt = nullptr;
std::atomic<bool> g_surfaceChangePending{false};
std::atomic<int> g_pendingDarkMode{-1};
std::atomic<bool> g_memoryWarningPending{false};
std::atomic<bool> g_guestLooperActive{false};
std::mutex g_mtx;
std::string g_current_app_dir;
void (*g_log_cb)(const char*) = nullptr;
void* (*g_symbol_lookup)(const char*) = nullptr;
std::string g_last_error;
std::atomic<bool> g_missingLogConfigured{false};

// Process-lifetime queue: UIKit injects into it at any point in the app
// lifecycle, so it must outlive the per-run runtime.
kudroid::TouchEventQueue& TouchQueue() {
    static auto* queue = new kudroid::TouchEventQueue();
    return *queue;
}

// Looper wake slot (platform/InputShim.cpp): the main slot is cleared at
// shutdown so a dead run's parked looper can never be woken into a freed
// runtime.
extern "C" void kudroid_looper_reset_main(void);

void Log(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_log_cb != nullptr) {
        g_log_cb(buf);
    } else {
        std::fprintf(stderr, "[KuART] %s\n", buf);
    }
}

void SetError(const std::string& e) {
    g_last_error = e;
    if (g_rt != nullptr) g_rt->last_error = e;
    Log("ERROR: %s", e.c_str());
}

// "com.foo.Bar" or "com/foo/Bar" → "Lcom/foo/Bar;"
std::string ToDescriptor(const char* name) {
    if (name == nullptr || name[0] == '\0') return std::string();
    std::string s(name);
    for (char& c : s) {
        if (c == '.') c = '/';
    }
    if (s[0] == '[') return s;
    if (s.size() > 2 && s.front() == 'L' && s.back() == ';') return s;
    return "L" + s + ";";
}

bool ReadFile(const std::filesystem::path& path, std::vector<uint8_t>* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    if (size <= 0) return false;
    f.seekg(0, std::ios::beg);
    out->resize(static_cast<size_t>(size));
    return static_cast<bool>(f.read(reinterpret_cast<char*>(out->data()), size));
}

// Class belongs to the framework/SDK, not the app's code.














bool IsSystemOrSdkClass(const std::string& descriptor) {
    static const char* kPrefixes[] = {
        // The boot classpath. An app cannot declare classes in these.
        "Landroid/", "Landroidx/", "Ljava/", "Ljavax/", "Ldalvik/", "Llibcore/",
        "Lsun/", "Lcom/android/",
        // Language runtimes and test frameworks: never an entry point.
        "Lkotlin/", "Lkotlinx/", "Ljunit/", "Lorg/junit/", "Lorg/jetbrains/",
        // Google's own libraries. Note this does NOT include "Lcom/google/" as a
        // whole, because apps are published under com.google.* too.
        "Lcom/google/android/gms/", "Lcom/google/firebase/", "Lcom/google/common/",
        "Lcom/google/gson/", "Lcom/google/protobuf/",
        // Widely embedded libraries with no launcher of their own.
        "Ldagger/", "Lio/reactivex/", "Lretrofit2/", "Lokhttp3/", "Lokio/",
        "Lorg/apache/", "Lorg/w3c/", "Lorg/xml/", "Lorg/xmlpull/", "Lorg/json/",
    };
    for (const char* p : kPrefixes) {
        if (descriptor.rfind(p, 0) == 0) return true;
    }
    return false;
}

// Call a static method of android/app/ActivityThread with the VM lock held.
bool CallActivityThreadStaticLocked(const char* name, const char* signature,
                                    const DexValue* args, size_t num_args) {
    if (g_rt == nullptr || !g_rt->ready) return false;
    DexClass* at = g_rt->linker.FindClass("Landroid/app/ActivityThread;");
    if (at == nullptr) {
        SetError("android/app/ActivityThread not found in framework.dex");
        return false;
    }
    DexMethod* m = at->FindDirectMethod(name, signature);
    if (m == nullptr) {
        SetError(std::string("ActivityThread not found.") + name + signature);
        return false;
    }
    g_rt->interpreter->ClearPendingException();
    g_rt->interpreter->Execute(m, args, num_args);
    if (g_rt->interpreter->HasPendingException()) {
        DexObject* ex = g_rt->interpreter->pending_exception();
        // The trace was already printed on the way out of Execute, which is where
        // "uncaught" becomes a fact. This only records it as the reason this call
        // failed.
        SetError(std::string("exception in ActivityThread.") + name + ": " +
                 (ex != nullptr && ex->clazz != nullptr ? ex->clazz->PrettyName() : "?") + " (" +
                 g_rt->interpreter->last_error() + ")");
        g_rt->interpreter->ClearPendingException();
        return false;
    }
    return true;
}

bool CallActivityThreadStatic(const char* name, const char* signature,
                              const DexValue* args, size_t num_args) {
    kudroid::kuart::VmLockGuard guard;
    return CallActivityThreadStaticLocked(name, signature, args, num_args);
}

// Drain pending touch on the calling thread. Invoked from MessageQueue.next()
// through nativeDrainInput, i.e. always on the Looper/UI thread, which already
// owns the VM lock because it is executing Java. This is the AOSP
// InputEventReceiver shape: no worker thread, no second VM-lock acquisition,
// and therefore nothing for touch to serialize against the renderer.
// Reused hand-off buffers for the per-pointer touch arrays.
//
// postTouchEvent copies the values into the MotionEvent it builds (both the event
// constructor and the coalescing fold copy), so one buffer per type is enough and keeps
// three heap objects per touch event out of a heap that is only released at teardown.
namespace {
DexArray* g_touchIdBuf = nullptr;
DexArray* g_touchXBuf = nullptr;
DexArray* g_touchYBuf = nullptr;

// Allocation floor: one gesture's worth of pointers. The size below is what actually
// governs — it grows to the largest event seen and never shrinks (the buffers live until
// teardown), so a device that reports more fingers than any constant predicts still gets
// every one of them into the event the app reads.
constexpr int kTouchBufferFloor = 8;

bool EnsureTouchBuffers(int count) {
    if (g_rt == nullptr) return false;
    if (count < 1) count = 1;
    if (g_touchIdBuf != nullptr && g_touchXBuf != nullptr && g_touchYBuf != nullptr &&
        g_touchIdBuf->length >= count) {
        return true;
    }
    DexClass* intArray = g_rt->linker.FindClass("[I");
    DexClass* floatArray = g_rt->linker.FindClass("[F");
    if (intArray == nullptr || floatArray == nullptr) return false;
    const int slots = count < kTouchBufferFloor ? kTouchBufferFloor : count;
    DexArray* ids = g_rt->linker.AllocArray(intArray, slots);
    DexArray* xs = g_rt->linker.AllocArray(floatArray, slots);
    DexArray* ys = g_rt->linker.AllocArray(floatArray, slots);
    if (ids == nullptr || xs == nullptr || ys == nullptr) return false;
    // The buffers outlive every Java frame, so each is held by a global reference.
    DexJniEnv* jni = g_rt->jni.get();
    if (jni != nullptr) {
        for (DexArray* buffer : {ids, xs, ys}) jni->AddGlobalRef(buffer);
        for (DexArray* buffer : {g_touchIdBuf, g_touchXBuf, g_touchYBuf}) {
            if (buffer != nullptr) jni->DeleteGlobalRef(reinterpret_cast<jobject>(buffer));
        }
    }
    g_touchIdBuf = ids;
    g_touchXBuf = xs;
    g_touchYBuf = ys;
    return true;
}
}  // namespace

extern "C" void kuart_post_dark_mode(int is_dark) {
    g_pendingDarkMode.store(is_dark != 0 ? 1 : 0, std::memory_order_release);
    kudroid_looper_wake_main();
}

extern "C" void kuart_dark_mode_drain_pending(void) {
    if (g_rt == nullptr || !g_rt->ready) return;
    const int mode = g_pendingDarkMode.exchange(-1, std::memory_order_acq_rel);
    if (mode < 0) return;
    DexValue arg = DexValue::Int(mode);
    CallActivityThreadStatic("postDarkModeChanged", "(Z)V", &arg, 1);
}

extern "C" void kuart_post_surface_changed(void) {
    g_surfaceChangePending.store(true, std::memory_order_release);
    kudroid_looper_wake_main();
}

extern "C" void kuart_surface_drain_pending(void) {
    if (g_surfaceChangePending.exchange(false, std::memory_order_acq_rel)) {
        CallActivityThreadStatic("postSurfaceChanged", "()V", nullptr, 0);
    }
}

extern "C" void kuart_camera_drain_pending(void) {
    if (kudroid_camera_has_pending()) {
        CallActivityThreadStatic("postCameraEvents", "()V", nullptr, 0);
    }
}

extern "C" void kuart_post_memory_warning(void) {
    g_memoryWarningPending.store(true, std::memory_order_release);
    kudroid_looper_wake_main();
}

extern "C" void kuart_memory_warning_drain_pending(void) {
    if (g_rt == nullptr || !g_rt->ready) return;
    if (g_memoryWarningPending.exchange(false, std::memory_order_acq_rel)) {
        CallActivityThreadStatic("postLowMemory", "()V", nullptr, 0);
    }
}

extern "C" void kuart_network_drain_pending(void) {
    if (kudroid_network_has_pending()) {
        CallActivityThreadStatic("postNetworkChanged", "()V", nullptr, 0);
    }
}

extern "C" int kuart_touch_drain_pending(void) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return 0;
    auto& queue = TouchQueue();
    int drained = 0;
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<kudroid::TouchEventQueue::Event> events;
    events.reserve(32);
    queue.drainCoalesced(events, kudroid::TouchEventQueue::kMaxQueueSize);
    for (const auto& event : events) {
        int count = event.pointerCount;
        if (count < 1) count = 1;
        // Self-consistency only: the event's own table is the bound, never a constant,
        // so a finger is dropped here only if the event never carried it.
        if (count > static_cast<int>(event.pointerIds.size())) {
            count = static_cast<int>(event.pointerIds.size());
        }
        if (count >= 1 && EnsureTouchBuffers(count)) {
            for (int i = 0; i < count; ++i) {
                g_touchIdBuf->Set<int32_t>(i, event.pointerIds[i]);
                g_touchXBuf->Set<float>(i, event.pointerXs[i]);
                g_touchYBuf->Set<float>(i, event.pointerYs[i]);
            }
            const DexValue args[7] = {DexValue::Int(event.action),
                                      DexValue::Int(count),
                                      DexValue::Ref(reinterpret_cast<DexObject*>(g_touchIdBuf)),
                                      DexValue::Ref(reinterpret_cast<DexObject*>(g_touchXBuf)),
                                      DexValue::Ref(reinterpret_cast<DexObject*>(g_touchYBuf)),
                                      DexValue::Float(event.pointerXs[0]),
                                      DexValue::Float(event.pointerYs[0])};
            CallActivityThreadStatic("postTouchEvent", "(II[I[F[FFF)V", args, 7);
            ++drained;
            continue;
        }
        // Buffer allocation impossible: keep touch alive with the single-position
        // signature rather than dropping the event.
        const DexValue args[4] = {DexValue::Int(event.action),
                                  DexValue::Int(count),
                                  DexValue::Float(event.x), DexValue::Float(event.y)};
        CallActivityThreadStatic("postTouchEvent", "(IIFF)V", args, 4);
        ++drained;
    }
    // Building MotionEvents now happens on the Looper thread, so this is the
    // touch cost that actually competes with frames. One line when it is large.
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - t0)
                             .count();
    if (drained > 0 && ms >= 8) {
        static std::atomic<int> s_slow{0};
        if (s_slow.fetch_add(1, std::memory_order_relaxed) < 40) {
            Log("[KuDroidTouch] drain n=%d took %lldms (UI thread)", drained,
                static_cast<long long>(ms));
        }
    }
    return drained;
}

// Call a static method on any framework class, reporting an exception as an error.
bool CallFrameworkStatic(const char* descriptor, const char* name, const char* signature,
                         const DexValue* args, size_t num_args) {
    kudroid::kuart::VmLockGuard guard;
    if (g_rt == nullptr || !g_rt->ready) return false;
    DexClass* klass = g_rt->linker.FindClass(descriptor);
    if (klass == nullptr || klass->is_stub) {
        SetError(std::string(descriptor) + " not found in framework.dex");
        return false;
    }
    if (!g_rt->interpreter->EnsureInitialized(klass)) {
        SetError(std::string("<clinit> of ") + descriptor + " failed: " +
                 g_rt->interpreter->last_error());
        g_rt->interpreter->ClearPendingException();
        return false;
    }
    DexMethod* m = klass->FindDirectMethod(name, signature);
    if (m == nullptr) {
        SetError(std::string(descriptor) + " has no " + name + signature);
        return false;
    }
    g_rt->interpreter->ClearPendingException();
    g_rt->interpreter->Execute(m, args, num_args);
    if (g_rt->interpreter->HasPendingException()) {
        SetError(std::string("exception in ") + descriptor + "." + name + ": " +
                 g_rt->interpreter->last_error());
        g_rt->interpreter->ClearPendingException();
        return false;
    }
    return true;
}

// Build a Java String[] from a C array; entries that are null become "".
DexArray* NewStringArray(const char* const* items, int count) {
    if (g_rt == nullptr) return nullptr;
    DexClass* string_array = g_rt->linker.FindClass("[Ljava/lang/String;");
    if (string_array == nullptr) return nullptr;
    if (count < 0) count = 0;
    auto* arr = g_rt->linker.AllocArray(string_array, count);
    if (arr == nullptr) return nullptr;
    for (int i = 0; i < count; ++i) {
        const char* v = (items != nullptr && items[i] != nullptr) ? items[i] : "";
        arr->Set<DexObject*>(i, reinterpret_cast<DexObject*>(g_rt->linker.NewString(v)));
    }
    return arr;
}

}  // namespace

// Announce frames the media codecs rendered to their SurfaceTextures. Main Looper thread only.
extern "C" void kuart_media_drain_pending(void) {
    int64_t player = 0;
    int32_t event = 0, extra = 0;
    while (kudroid_media_player_take(&player, &event, &extra)) {
        const DexValue args[3] = {DexValue::Long(player), DexValue::Int(event), DexValue::Int(extra)};
        CallFrameworkStatic("Landroid/media/MediaPlayer;", "notifyEvent", "(JII)V", args, 3);
    }
    int texture_id = 0;
    long long timestamp_ns = 0;
    while (kudroid_media_frame_take(&texture_id, &timestamp_ns)) {
        const DexValue args[2] = {DexValue::Int(texture_id), DexValue::Long(timestamp_ns)};
        CallFrameworkStatic("Landroid/graphics/SurfaceTexture;", "notifyFrameAvailable", "(IJ)V", args, 2);
    }
}

extern "C" void kuart_webview_drain_pending(void) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (!g_rt || !g_rt->ready) return;
    kudroid::WebViewEvent event;
    while (kudroid::webview_take(&event)) {
        if (!kudroid_webview_active(event.handle)) continue;
        const DexValue args[6] = {DexValue::Long(event.handle), DexValue::Int(event.event),
            DexValue::Long(event.request),
            DexValue::Ref(reinterpret_cast<DexObject*>(g_rt->linker.NewString(event.text.c_str()))),
            DexValue::Ref(reinterpret_cast<DexObject*>(g_rt->linker.NewString(event.detail.c_str()))),
            DexValue::Int(event.flags)};
        CallFrameworkStatic("Landroid/webkit/WebView;", "dispatchNativeEvent",
            "(JIJLjava/lang/String;Ljava/lang/String;I)V", args, 6);
    }
}

extern "C" void kuart_set_log_callback(void (*cb)(const char*)) { g_log_cb = cb; }

extern "C" void kuart_set_symbol_lookup(void* (*fn)(const char*)) {
    g_symbol_lookup = fn;
    std::lock_guard<std::mutex> lock(g_mtx);
    if (g_rt != nullptr && g_rt->jni != nullptr) g_rt->jni->set_symbol_lookup(fn);
}

extern "C" void kuart_set_load_library_callback(int (*cb)(const char*)) {
    kudroid::kuart::LibCoreSetLoadLibraryCallback(cb);
}

extern "C" void kuart_set_missing_class_log_path(const char* path) {
    kudroid::kuart::DexClassLinker::SetMissingClassLogPath(path);
    g_missingLogConfigured.store(path && *path, std::memory_order_release);
}

extern "C" int kuart_init(const char* app_dir) {
    const std::string requested_dir = (app_dir != nullptr) ? app_dir : "";
    std::optional<kudroid::kuart::VmLockGuard> vm_lock;
    std::unique_lock<std::mutex> lock(g_mtx);
    for (;;) {
        if (g_rt != nullptr && g_rt->ready) {
            if (requested_dir.empty() || requested_dir == g_current_app_dir) return 1;
            lock.unlock();
            vm_lock.reset();
            kuart_shutdown();
        } else {
            if (vm_lock) break;
            // Match shutdown's lock order.
            lock.unlock();
            vm_lock.emplace();
        }
        lock.lock();
    }

    auto rt = std::make_unique<Runtime>();

    // Preserve a host-selected sink; direct runtime callers use the app directory.
    if (!g_missingLogConfigured.load(std::memory_order_acquire) && app_dir && *app_dir) {
        const std::string log_path = (std::filesystem::path(app_dir) / "classes.log").string();
        kudroid::kuart::DexClassLinker::SetMissingClassLogPath(log_path.c_str());
    }

    // Mark the platform DEX separately from application libraries.
    std::string error;
    if (!rt->linker.AddDexFile(g_framework_dex_bytes, g_framework_dex_size,
                               "framework.dex", &error, /*boot_class_path=*/true)) {
        SetError("Failed to load embedded framework.dex: " + error);
        return 0;
    }
    Log("embedded framework.dex: %zu bytes", g_framework_dex_size);

    if (app_dir != nullptr && app_dir[0] != '\0') {
        std::error_code ec;
        std::vector<std::filesystem::path> dex_paths;
        std::filesystem::path dex_dir = std::filesystem::path(app_dir) / "oat";
        if (!std::filesystem::exists(dex_dir, ec) || !std::filesystem::is_directory(dex_dir, ec)) {
            dex_dir = app_dir;
        }

        for (const auto& entry : std::filesystem::directory_iterator(dex_dir, ec)) {
            if (ec) break;
            if (!entry.is_regular_file()) continue;
            const std::string name = entry.path().filename().string();
            if (name.size() > 4 && name.rfind("classes", 0) == 0 &&
                name.compare(name.size() - 4, 4, ".dex") == 0) {
                dex_paths.push_back(entry.path());
            }
        }
        // Fallback to app_dir if oat/ had no .dex files
        if (dex_paths.empty() && dex_dir != app_dir) {
            ec.clear();
            for (const auto& entry : std::filesystem::directory_iterator(app_dir, ec)) {
                if (ec) break;
                if (!entry.is_regular_file()) continue;
                const std::string name = entry.path().filename().string();
                if (name.size() > 4 && name.rfind("classes", 0) == 0 &&
                    name.compare(name.size() - 4, 4, ".dex") == 0) {
                    dex_paths.push_back(entry.path());
                }
            }
        }
        // classes.dex before classes2.dex, classes3.dex... like real Android.
        std::sort(dex_paths.begin(), dex_paths.end());

        if (dex_paths.empty()) {
            Log("WARNING: no classes*.dex in %s", app_dir);
        }
        for (const auto& p : dex_paths) {
            std::vector<uint8_t> bytes;
            if (!ReadFile(p, &bytes)) {
                Log("WARNING: reading %s failed, skipped", p.string().c_str());
                continue;
            }
            rt->dex_buffers.push_back(std::move(bytes));
            const std::vector<uint8_t>& buf = rt->dex_buffers.back();
            if (!rt->linker.AddDexFile(buf.data(), buf.size(), p.string(), &error)) {
                Log("WARNING: %s failed to load (%s), skipped", p.filename().string().c_str(),
                    error.c_str());
                rt->dex_buffers.pop_back();
                continue;
            }
            Log("load %s (%zu bytes)", p.filename().string().c_str(), buf.size());
        }
    }

    for (const auto& directory : kudroid::shared_package_directories()) {
        if (directory == requested_dir) continue;
        std::error_code ec;
        auto dexDirectory = std::filesystem::path(directory) / "oat";
        if (!std::filesystem::is_directory(dexDirectory, ec)) dexDirectory = directory;
        std::vector<std::filesystem::path> paths;
        for (const auto& entry : std::filesystem::directory_iterator(dexDirectory, ec)) {
            const auto name = entry.path().filename().string();
            if (entry.is_regular_file(ec) && name.rfind("classes", 0) == 0 && entry.path().extension() == ".dex")
                paths.push_back(entry.path());
        }
        std::sort(paths.begin(), paths.end());
        std::vector<std::vector<uint8_t>> buffers;
        for (const auto& path : paths) {
            std::vector<uint8_t> bytes;
            if (!ReadFile(path, &bytes)) { SetError("Cannot read shared DEX: " + path.string()); return 0; }
            buffers.push_back(std::move(bytes));
        }
        const auto package = std::filesystem::path(directory).filename().string();
        if (!buffers.empty() && !rt->linker.AddOwnedDexFiles(std::move(buffers), &error, package)) {
            SetError("Cannot load shared DEX: " + error); return 0;
        }
        Log("shared package loaded: %s (%zu DEX files)", directory.c_str(), paths.size());
    }

    rt->interpreter = std::make_unique<Interpreter>(&rt->linker);
    rt->jni = std::make_unique<DexJniEnv>(&rt->linker, rt->interpreter.get());
    rt->interpreter->set_jni_env(rt->jni.get());
    rt->reflect = std::make_unique<DexReflect>(&rt->linker, rt->interpreter.get(),
                                               rt->jni.get());
    if (g_symbol_lookup != nullptr) rt->jni->set_symbol_lookup(g_symbol_lookup);

    // Record process clocks before native library initialization.
    DexClass* process = rt->linker.FindClass("Landroid/os/Process;");
    if (process == nullptr || !rt->interpreter->EnsureInitialized(process)) {
        SetError("Failed to initialize process clocks");
        return 0;
    }

    // The JIT profile lives beside the app's DEX, so it is discarded with the app and
    // cannot be applied to a different one. Absent on first run, which is not an error.
    if (app_dir != nullptr && app_dir[0] != '\0') {
        rt->oat_path = (std::filesystem::path(app_dir) / "kuart.oat").string();
        if (rt->oat.Load(rt->oat_path)) {
            Log("JIT profile: %zu methods from the previous run", rt->oat.size());
        }
        rt->interpreter->set_oat_profile(&rt->oat);
    }

    {
        kudroid::kuart::GcConfig gc = GcCollector::ConfigFromEnvironment();
#if defined(__APPLE__)
        // ponytail: device builds verify the root set by default (marks and logs, frees
        // nothing); replace with a persisted setting once sweep is enabled on devices.
        if (std::getenv("KUDROID_GC") == nullptr) {
            gc.mode = kudroid::kuart::GcMode::kVerify;
            gc.floor_bytes = 32u << 20;
        }
#endif
        GcCollector::Configure(&rt->linker, rt->jni.get(), gc);
    }
    rt->ready = true;
    // Fault isolation is per-app: stale tids/counts/names from the previous
    // app misclassify (fail-closed budget exhaustion, false-critical on
    // recycled tids) and hang or kill a healthy launch.
    kudroid_fault_state_reset_for_app();
    g_rt = rt.release();
    g_current_app_dir = requested_dir;
    kudroid_touch_source_gate_init();

    Log("KuART ready: %zu DEX", g_rt->linker.NumDexFiles());
    return 1;
}

extern "C" void kuart_shutdown(void) {
    kudroid_webview_reset();
    kudroid_thermal_reset();
    kudroid::frame_pacer_reset_for_relaunch();
    TouchQueue().reset(false);
    // Touch injection wakes the global main slot; clear it before freeing the
    // runtime so a crashed run's still-parked looper can never wake into it.
    kudroid_looper_reset_main();
    // Threads parked in monitor Enter/Wait re-touch DexObjects on wake, which
    // kuart_shutdown is about to free.
    for (int i = 0;
         i < 200 && kudroid::kuart::g_monitorWaiters.load(std::memory_order_acquire) > 0;
         ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    kudroid::kuart::VmLockGuard guard;
    std::lock_guard<std::mutex> lock(g_mtx);
    if (g_rt != nullptr) {
        GcCollector::Detach(&g_rt->linker);
        kudroid::kuart::LibCoreDiscardFrameCallbacks(g_rt->interpreter.get());
    }
    if (g_rt != nullptr && !g_rt->oat_path.empty() && !g_rt->oat.empty()) {
        // Save what this run learned. A failure is not worth reporting as an error: the
        // consequence is a slower start next time, not a broken one.
        if (g_rt->oat.Save(g_rt->oat_path)) {
            Log("JIT profile saved: %zu methods (%llu compiled, %llu entries this run)",
                g_rt->oat.size(),
                static_cast<unsigned long long>(
                    kudroid::kuart::Interpreter::jit_compiled_methods()),
                static_cast<unsigned long long>(
                    kudroid::kuart::Interpreter::jit_entries()));
        }
    }
    if (g_rt != nullptr) {
        // Clear the calling thread's JNI roots before freeing the heap.
        g_rt->jni->vm()->DetachCurrentThread();
    }
    delete g_rt;
    g_rt = nullptr;
    // The touch buffers belonged to the heap just freed.
    g_touchIdBuf = nullptr;
    g_touchXBuf = nullptr;
    g_touchYBuf = nullptr;
    g_memoryWarningPending.store(false, std::memory_order_release);
    g_current_app_dir.clear();
    // ResolveMethod's stub cache is keyed by DexClass* of the dead heap:
    // serving it to the next app is a use-after-free. Drop it with the heap.
    kudroid::kuart::ClearResolveCaches();
}

extern "C" int kuart_is_ready(void) { return (g_rt != nullptr && g_rt->ready) ? 1 : 0; }

extern "C" JavaVM* kuart_get_javavm(void) {
    if (g_rt == nullptr || g_rt->jni == nullptr) return nullptr;
    return g_rt->jni->vm();
}

extern "C" jint kuart_get_env(JavaVM* vm, void** env, jint version) {
    (void)version;
    if (g_rt == nullptr || g_rt->jni == nullptr || env == nullptr) return JNI_ERR;
    // Use the calling thread for bytecode execution.

    (void)vm;
    *env = g_rt->jni->env();
    return JNI_OK;
}

extern "C" size_t kuart_num_dex_files(void) {
    return g_rt != nullptr ? g_rt->linker.NumDexFiles() : 0;
}

// The live class linker, for tools that need to ask it questions the C API does not cover.








extern "C" kudroid::kuart::DexClassLinker* kuart_debug_linker(void) {
    return g_rt != nullptr && g_rt->ready ? &g_rt->linker : nullptr;
}

extern "C" size_t kuart_num_loaded_classes(void) {
    return g_rt != nullptr ? g_rt->linker.NumLoadedClasses() : 0;
}

extern "C" int kuart_class_extends_activity(const char* class_name) {
    if (g_rt == nullptr || !g_rt->ready || class_name == nullptr) return 0;
    DexClass* activity = g_rt->linker.FindClass("Landroid/app/Activity;");
    if (activity == nullptr) return 0;
    const std::string descriptor = ToDescriptor(class_name);
    DexClass* klass = g_rt->linker.FindClass(descriptor.c_str());
    if (klass == nullptr) return 0;
    return klass->IsSubClassOf(activity) ? 1 : 0;
}

extern "C" size_t kuart_list_app_classes(char** out, size_t max_out) {
    if (g_rt == nullptr || !g_rt->ready || out == nullptr || max_out == 0) return 0;

    // Lazy scanning: only goes through the class_def of every DEX once and then caches.
    if (g_rt->app_classes.empty()) {
        for (size_t i = 0; i < g_rt->linker.NumDexFiles(); ++i) {
            const art::DexFile* dex = g_rt->linker.DexFileAt(i);
            if (dex == nullptr) continue;
            // The first DEX is an embedded, bypass framework.
            if (i == 0) continue;
            for (size_t c = 0; c < dex->NumClassDefs(); ++c) {
                const char* descriptor = dex->GetClassDescriptor(dex->GetClassDef(c));
                if (descriptor == nullptr) continue;
                const std::string d(descriptor);
                if (IsSystemOrSdkClass(d)) continue;
                // Inner class is never an Activity launcher.
                if (d.find('$') != std::string::npos) continue;
                g_rt->app_classes.push_back(d);
            }
        }
        Log("scanned %zu classes of app", g_rt->app_classes.size());
    }

    size_t written = 0;
    for (const std::string& d : g_rt->app_classes) {
        if (written >= max_out) break;
        // Returns the form "com/foo/Bar" (omit the L and ;) to match the old API.
        const std::string name = (d.size() > 2 && d.front() == 'L' && d.back() == ';')
                                     ? d.substr(1, d.size() - 2)
                                     : d;
        char* copy = static_cast<char*>(std::malloc(name.size() + 1));
        if (copy == nullptr) break;
        std::memcpy(copy, name.c_str(), name.size() + 1);
        out[written++] = copy;
    }
    return written;
}

extern "C" void kuart_free_class_list(char** list, size_t count) {
    if (list == nullptr) return;
    for (size_t i = 0; i < count; ++i) std::free(list[i]);
}

extern "C" void kuart_register_component_meta_data(const char* component_name,
                                                  const char* const* keys,
                                                  const char* const* values,
                                                  int count) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;

    DexArray* keyArr = NewStringArray(keys, count);
    DexArray* valArr = NewStringArray(values, count);
    if (keyArr == nullptr || valArr == nullptr) {
        SetError("kuart_register_component_meta_data: array allocation failed");
        return;
    }

    DexObject* name = reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(component_name != nullptr ? component_name : ""));

    const DexValue args[3] = {
        DexValue::Ref(name),
        DexValue::Ref(reinterpret_cast<DexObject*>(keyArr)),
        DexValue::Ref(reinterpret_cast<DexObject*>(valArr)),
    };
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;",
                        "registerComponentMetaData",
                        "(Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;)V",
                        args, 3);
}

extern "C" void kuart_register_component_meta_data_typed(const char* component_name,
                                                        const char* const* keys,
                                                        const char* const* values,
                                                        const int* types, int count) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    if (count < 0 || (count > 0 && types == nullptr)) {
        SetError("kuart_register_component_meta_data_typed: invalid type array");
        return;
    }
    DexArray* keyArr = NewStringArray(keys, count);
    DexArray* valArr = NewStringArray(values, count);
    DexClass* intArray = g_rt->linker.FindClass("[I");
    DexArray* typeArr = intArray ? g_rt->linker.AllocArray(intArray, count) : nullptr;
    if (keyArr == nullptr || valArr == nullptr || typeArr == nullptr) {
        SetError("kuart_register_component_meta_data_typed: array allocation failed");
        return;
    }
    for (int i = 0; i < count; ++i) typeArr->Set<int32_t>(i, types[i]);
    DexObject* name = reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(component_name != nullptr ? component_name : ""));
    const DexValue args[4] = {
        DexValue::Ref(name), DexValue::Ref(reinterpret_cast<DexObject*>(keyArr)),
        DexValue::Ref(reinterpret_cast<DexObject*>(valArr)),
        DexValue::Ref(reinterpret_cast<DexObject*>(typeArr))
    };
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;",
                        "registerComponentMetaDataTyped",
                        "(Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;[I)V", args, 4);
}

extern "C" void kuart_register_package_with_state(const char* package_name,
                                       const char* const* activities,
                                       int activity_count, int application_enabled) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;

    DexArray* actArr = NewStringArray(activities, activity_count);
    if (actArr == nullptr) {
        SetError("kuart_register_package: array allocation failed");
        return;
    }
    DexObject* pkg = reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(package_name != nullptr ? package_name : ""));

    const DexValue args[3] = {
        DexValue::Ref(pkg),
        DexValue::Ref(reinterpret_cast<DexObject*>(actArr)),
        DexValue::Int(application_enabled != 0),
    };
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerPackage",
                        "(Ljava/lang/String;[Ljava/lang/String;Z)V", args, 3);
}

extern "C" void kuart_register_package(const char* package_name, const char* const* activities,
                                       int activity_count) {
    kuart_register_package_with_state(package_name, activities, activity_count, 1);
}

extern "C" void kuart_register_service(const char* name, int enabled, int exported,
                                      const char* permission) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    DexObject* service = reinterpret_cast<DexObject*>(g_rt->linker.NewString(name ? name : ""));
    DexObject* required = reinterpret_cast<DexObject*>(g_rt->linker.NewString(permission ? permission : ""));
    const DexValue args[4] = {DexValue::Ref(service), DexValue::Int(enabled != 0),
                             DexValue::Int(exported != 0), DexValue::Ref(required)};
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerService",
                        "(Ljava/lang/String;ZZLjava/lang/String;)V", args, 4);
}

extern "C" void kuart_register_package_process(const char* process_name) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    const DexValue argument = DexValue::Ref(reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(process_name ? process_name : "")));
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerPackageProcess",
                        "(Ljava/lang/String;)V", &argument, 1);
}

extern "C" void kuart_register_provider(const char* name, const char* authorities, const char* process_name,
                                       int init_order, int enabled, int exported, int grant_uri_permissions,
                                       int direct_boot_aware, const char* read_permission, const char* write_permission) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    const auto string = [](const char* value) {
        return DexValue::Ref(reinterpret_cast<DexObject*>(g_rt->linker.NewString(value ? value : "")));
    };
    const DexValue arguments[10] = {
        string(name), string(authorities), string(process_name), DexValue::Int(init_order),
        DexValue::Int(enabled != 0), DexValue::Int(exported != 0), DexValue::Int(grant_uri_permissions != 0),
        DexValue::Int(direct_boot_aware != 0), string(read_permission), string(write_permission)
    };
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerProvider",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IZZZZLjava/lang/String;Ljava/lang/String;)V", arguments, 10);
}

extern "C" void kuart_register_service_intent_filter(const char* name, const char* const* actions,
                                                    int action_count, const char* const* categories,
                                                    int category_count, int priority, int has_data) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    DexArray* actionArray = NewStringArray(actions, action_count);
    DexArray* categoryArray = NewStringArray(categories, category_count);
    if (actionArray == nullptr || categoryArray == nullptr) {
        SetError("kuart_register_service_intent_filter: array allocation failed");
        return;
    }
    DexObject* service = reinterpret_cast<DexObject*>(g_rt->linker.NewString(name ? name : ""));
    const DexValue args[5] = {DexValue::Ref(service),
        DexValue::Ref(reinterpret_cast<DexObject*>(actionArray)),
        DexValue::Ref(reinterpret_cast<DexObject*>(categoryArray)),
        DexValue::Int(priority), DexValue::Int(has_data != 0)};
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerServiceIntentFilter",
                        "(Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;IZ)V", args, 5);
}

extern "C" void kuart_register_theme(const char* component_name, unsigned int resource_id) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    DexObject* component = reinterpret_cast<DexObject*>(g_rt->linker.NewString(
            component_name != nullptr ? component_name : ""));
    if (component == nullptr) {
        SetError("kuart_register_theme: string allocation failed");
        return;
    }
    const DexValue args[2] = {DexValue::Ref(component), DexValue::Int(static_cast<int32_t>(resource_id))};
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerTheme",
                        "(Ljava/lang/String;I)V", args, 2);
}

extern "C" void kuart_register_package_info(const char* package_name, int version_code,
                                            const char* version_name,
                                            long long first_install_ms,
                                            long long last_update_ms) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    DexObject* pkg = reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(package_name != nullptr ? package_name : ""));
    DexObject* ver = reinterpret_cast<DexObject*>(
        g_rt->linker.NewString(version_name != nullptr ? version_name : ""));
    const DexValue args[5] = {
        DexValue::Ref(pkg),
        DexValue::Int(version_code),
        DexValue::Ref(ver),
        DexValue::Long(first_install_ms),
        DexValue::Long(last_update_ms),
    };
    CallFrameworkStatic("Landroid/content/pm/SystemPackageManager;", "registerPackageInfo",
                        "(Ljava/lang/String;ILjava/lang/String;JJ)V", args, 5);
}

extern "C" int kuart_launch_app(const char* package_name, const char* component_factory,
                                const char* app_class, const char* activity_name,
                                const char* const* extra_candidates, int extra_count) {
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) {
        SetError("kuart_launch_app: runtime not init yet");
        return 0;
    }
    if (activity_name == nullptr || activity_name[0] == '\0') {
        SetError("kuart_launch_app: empty activity name");
        return 0;
    }

    DexClass* string_array = g_rt->linker.FindClass("[Ljava/lang/String;");
    if (string_array == nullptr) {
        SetError("failed to create [Ljava/lang/String;");
        return 0;
    }

    // Layout must match ActivityThread.main: package, factory, app class, then the
    // activity candidates. Absent entries are the empty string rather than null so
    // the Java side never has to null-check before calling isEmpty().
    const int kHeader = 3;
    const int total = kHeader + 1 + (extra_candidates != nullptr ? extra_count : 0);
    DexArray* args_array = g_rt->linker.AllocArray(string_array, total);
    if (args_array == nullptr) {
        SetError("args array could not be allocated");
        return 0;
    }
    const auto put = [&](int index, const char* value) {
        args_array->Set<DexObject*>(index,
                                    g_rt->linker.NewString(value != nullptr ? value : ""));
    };
    put(0, package_name);
    put(1, component_factory);
    put(2, app_class);
    put(kHeader, activity_name);
    for (int i = 0; i < extra_count && extra_candidates != nullptr; ++i) {
        if (extra_candidates[i] == nullptr || extra_candidates[i][0] == '\0') continue;
        put(kHeader + 1 + i, extra_candidates[i]);
    }

    kudroid::native_phase("activity-thread-main-enter");
    Log("call ActivityThread.main(pkg=\"%s\" factory=\"%s\" app=\"%s\" activity=\"%s\") + %d backup candidate",
        package_name != nullptr ? package_name : "",
        component_factory != nullptr ? component_factory : "",
        app_class != nullptr ? app_class : "", activity_name,
        total - kHeader - 1);
    // This thread is the guest UI thread for fault isolation: input dispatch,
    // activity lifecycle and player callbacks all run here, so a fault on it
    // is app-fatal while a worker fault is not.
    kudroid_note_guest_ui_thread();
    kudroid::kuart::SetVmLockUiThread();
    // Touch is delivered by the Looper thread itself now (MessageQueue drains
    // the native queue via nativeDrainInput), so there is no worker to start.
    TouchQueue().reset(true);
    g_guestLooperActive.store(true, std::memory_order_release);
    const DexValue arg = DexValue::Ref(args_array);
    const int ok = CallActivityThreadStaticLocked("main", "([Ljava/lang/String;)V", &arg, 1) ? 1 : 0;
    g_guestLooperActive.store(false, std::memory_order_release);
    TouchQueue().reset(false);
    kudroid::native_phase("activity-thread-main-exit");
    return ok;
}

extern "C" int kuart_launch_activity(const char* activity_name,
                                     const char* const* extra_candidates, int extra_count) {
    return kuart_launch_app(nullptr, nullptr, nullptr, activity_name, extra_candidates,
                            extra_count);
}

extern "C" void kuart_post_touch_event(int action, float x, float y, int pointerCount) {
    TouchQueue().push(action, x, y, pointerCount);
}

// Same hand-off with the producer's pointer table: index i is pointer i of the event
// (the order the action's pointer index refers to), with its own id and position.
extern "C" void kuart_post_touch_event_ex(int action, int pointerCount, const int* pointerIds,
                                          const float* xs, const float* ys) {
    float x = 0.0f;
    float y = 0.0f;
    if (pointerCount >= 1 && xs != nullptr && ys != nullptr) {
        x = xs[0];
        y = ys[0];
    } else {
        pointerCount = 1;
    }
    TouchQueue().push(action, x, y, pointerCount, pointerIds, xs, ys);
}

// Input and results from the host UI thread.
//
// The host thread only queues: entering the interpreter there would wait on the VM lock
// behind whatever bytecode is running (a stalled keyboard), and would allocate on the
// guest heap with no lock held. The main Looper drains the queue on its own thread
// (kuart_host_events_drain, called from MessageQueue.nativeDrainInput) and hands each
// event to ActivityThread, which applies it on the Looper thread — the only thread an
// app expects its text and permission callbacks on.
namespace {

struct HostEvent {
    enum Kind { kText, kBackspace, kBack, kPermission, kKey, kLifecycle } kind;
    int code = 0;
    std::string first;
    std::string second;
    int action = 0;
    int64_t downTime = 0;
    int64_t eventTime = 0;
};

std::mutex g_hostEventMutex;
std::vector<HostEvent> g_hostEvents;

void PushHostEvent(HostEvent event) {
    {
        std::lock_guard<std::mutex> lock(g_hostEventMutex);
        g_hostEvents.push_back(std::move(event));
    }
    kudroid_looper_wake_main();
}

}  // namespace

extern "C" void kuart_send_lifecycle_event(int event_type) {
    if (g_guestLooperActive.load(std::memory_order_acquire) &&
        !kudroid::kuart::IsVmLockUiThread()) {
        PushHostEvent({HostEvent::kLifecycle, event_type, {}, {}});
        return;
    }
    const DexValue args[2] = {DexValue::Int(event_type), DexValue::Ref(nullptr)};
    CallActivityThreadStatic("postLifecycleEvent", "(ILjava/lang/String;)V", args, 2);
}

extern "C" void kuart_dispatch_text_input(const char* utf8) {
    if (utf8 == nullptr || utf8[0] == '\0') return;
    PushHostEvent({HostEvent::kText, 0, utf8, std::string()});
}

extern "C" void kuart_dispatch_delete_backward(void) {
    PushHostEvent({HostEvent::kBackspace, 0, std::string(), std::string()});
}

extern "C" void kuart_dispatch_back(void) {
    PushHostEvent({HostEvent::kBack, 0, std::string(), std::string()});
}

extern "C" void kuart_dispatch_key_event(int action, int keyCode, int64_t downTimeNanos, int64_t eventTimeNanos) {
    HostEvent event{HostEvent::kKey, keyCode, {}, {}};
    event.action = action;
    event.downTime = downTimeNanos / 1000000ll;
    event.eventTime = eventTimeNanos / 1000000ll;
    PushHostEvent(std::move(event));
}

extern "C" void kuart_dispatch_permission_result(int requestCode, const char* permissionsCsv,
                                                 const char* resultsCsv) {
    if (permissionsCsv == nullptr || resultsCsv == nullptr) return;
    PushHostEvent({HostEvent::kPermission, requestCode, permissionsCsv, resultsCsv});
}

extern "C" void kuart_host_events_drain(void) {
    // Objects built here are created and handed to Java under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    if (g_rt == nullptr || !g_rt->ready) return;
    std::vector<HostEvent> events;
    {
        std::lock_guard<std::mutex> lock(g_hostEventMutex);
        events.swap(g_hostEvents);
    }
    for (const HostEvent& event : events) {
        switch (event.kind) {
            case HostEvent::kKey: {
                const DexValue args[4] = { DexValue::Int(event.action), DexValue::Int(event.code),
                    DexValue::Long(event.downTime), DexValue::Long(event.eventTime) };
                CallActivityThreadStatic("postKeyEvent", "(IIJJ)V", args, 4);
                break;
            }
            case HostEvent::kText: {
                const DexValue arg = DexValue::Ref(
                    reinterpret_cast<DexObject*>(g_rt->linker.NewString(event.first.c_str())));
                CallActivityThreadStatic("postTextInput", "(Ljava/lang/String;)V", &arg, 1);
                break;
            }
            case HostEvent::kBackspace:
                CallActivityThreadStatic("postDeleteBackward", "()V", nullptr, 0);
                break;
            case HostEvent::kBack:
                CallActivityThreadStatic("postBack", "()V", nullptr, 0);
                break;
            case HostEvent::kPermission: {
                const DexValue args[3] = {
                    DexValue::Int(event.code),
                    DexValue::Ref(reinterpret_cast<DexObject*>(
                        g_rt->linker.NewString(event.first.c_str()))),
                    DexValue::Ref(reinterpret_cast<DexObject*>(
                        g_rt->linker.NewString(event.second.c_str()))),
                };
                CallActivityThreadStatic("postPermissionResult",
                                         "(ILjava/lang/String;Ljava/lang/String;)V", args, 3);
                break;
            }
            case HostEvent::kLifecycle: {
                const DexValue args[2] = {DexValue::Int(event.code), DexValue::Ref(nullptr)};
                CallActivityThreadStatic("postLifecycleEvent", "(ILjava/lang/String;)V", args, 2);
                break;
            }
        }
    }
}

extern "C" int kuart_take_pending_exception(const char** out) {
    // Per-thread: the exception itself is per-thread, so the buffer backing the
    // returned string has to be too, otherwise two threads reporting at once would
    // read each other's text.
    static thread_local std::string s_description;
    if (out != nullptr) *out = "";
    if (g_rt == nullptr || !g_rt->ready || g_rt->interpreter == nullptr) return 0;
    if (!g_rt->interpreter->HasPendingException()) return 0;

    s_description = g_rt->interpreter->DescribePendingException();
    g_rt->interpreter->ClearPendingException();
    // The JNI env caches its own copy of the pointer, so clearing only the
    // interpreter would leave ExceptionCheck() returning true forever.
    if (g_rt->jni != nullptr) g_rt->jni->ClearException();
    if (out != nullptr) *out = s_description.c_str();
    return 1;
}

extern "C" const char* kuart_last_error(void) {
    if (g_rt != nullptr && !g_rt->last_error.empty()) return g_rt->last_error.c_str();
    return g_last_error.c_str();
}

// The state is passed as plain words rather than a struct so the header stays free
// of C++ types: kudroid_bridge.cpp is the only caller and it just needs a scratch
// area it can hold across a sigsetjmp.
extern "C" void kuart_save_thread_state(size_t out_state[KUART_THREAD_STATE_WORDS]) {
    if (out_state == nullptr) return;
    for (int i = 0; i < KUART_THREAD_STATE_WORDS; ++i) out_state[i] = 0;
    const Interpreter::ThreadState state = Interpreter::CaptureThreadState();
    out_state[0] = state.depth;
    out_state[1] = state.frames;
    out_state[2] = static_cast<size_t>(state.vm_lock_depth);
    out_state[3] = state.libcore_depth;
    out_state[4] = state.unsafe_releases;
    out_state[5] = state.handles;
    out_state[6] = state.suspended_libcore;
}

extern "C" void kuart_restore_thread_state(const size_t state[KUART_THREAD_STATE_WORDS]) {
    if (state == nullptr) return;
    Interpreter::ThreadState restored;
    restored.depth = state[0];
    restored.frames = state[1];
    restored.vm_lock_depth = static_cast<int>(state[2]);
    restored.libcore_depth = static_cast<uint32_t>(state[3]);
    restored.unsafe_releases = static_cast<uint32_t>(state[4]);
    restored.handles = state[5];
    restored.suspended_libcore = static_cast<uint32_t>(state[6]);
    Interpreter::RestoreThreadState(restored);
}

// Expose the created Java VM to native callers.



extern "C" jint JNI_GetCreatedJavaVMs(JavaVM** vm_buf, jsize buf_len, jsize* num_vms) {
    JavaVM* vm = kuart_get_javavm();
    if (num_vms != nullptr) *num_vms = vm != nullptr ? 1 : 0;
    if (vm_buf != nullptr && buf_len > 0 && vm != nullptr) vm_buf[0] = vm;
    return JNI_OK;
}

extern "C" jint JNI_CreateJavaVM(JavaVM** p_vm, void** p_env, void* vm_args) {
    (void)vm_args;
    // Return the single initialized Java VM.

    if (!kuart_is_ready() && !kuart_init("")) return JNI_ERR;
    if (p_vm != nullptr) *p_vm = kuart_get_javavm();
    if (p_env != nullptr) kuart_get_env(kuart_get_javavm(), p_env, JNI_VERSION_1_6);
    return JNI_OK;
}

// The old name that BionicShim's shim table references.
extern "C" void* kudroid_jni_get_javavm(void) { return kuart_get_javavm(); }

// The old name that the Swift shell (kudroid_bridge.h) references.
extern "C" void kudroid_send_lifecycle_event(int event_type) {
    kuart_send_lifecycle_event(event_type);
}
