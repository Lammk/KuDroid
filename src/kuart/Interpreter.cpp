#include "kudroid/kuart/Interpreter.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <set>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "dex/code_item_accessors-inl.h"
#include "dex/dex_file_exception_helpers.h"
#include "dex/dex_instruction.h"
#include "dex/dex_instruction-inl.h"

#include "kudroid/kuart/DexClassLinker.h"
#include "kudroid/kuart/DexJniEnv.h"
#include "kudroid/kuart/GcCollector.h"
#include "kudroid/kuart/GcThreads.h"
#include "kudroid/kuart/LibCore.h"
#include "kudroid/kuart/VmLock.h"
#include "kudroid/kuart/MethodResolutionTrace.h"
#include "kudroid/NativeCallTelemetry.h"

namespace kudroid {
namespace kuart {

namespace {

using art::Instruction;

// Integer division in Java: INT_MIN / -1 overflows (result not representable)
// but Java defines return INT_MIN itself, while C++ defines UB. Must block separately.
// The result is written through unsigned arithmetic: -a is itself UB when a is the
// minimum, and for b == -1 only a == INT_MIN reaches here with that value.
int32_t JavaIntDiv(int32_t a, int32_t b) {
    if (b == -1) return static_cast<int32_t>(0u - static_cast<uint32_t>(a));
    return a / b;
}
int32_t JavaIntRem(int32_t a, int32_t b) {
    if (b == -1) return 0;
    return a % b;
}
int64_t JavaLongDiv(int64_t a, int64_t b) {
    if (b == -1) return static_cast<int64_t>(0ull - static_cast<uint64_t>(a));
    return a / b;
}
int64_t JavaLongRem(int64_t a, int64_t b) {
    if (b == -1) return 0;
    return a % b;
}

// Bit shifting in Java only uses the 5 low bits (int) or the low 6 bits (long) of
// operand; C++ lets the translation amount >= width be UB.
int32_t JavaShl(int32_t v, int32_t s) { return static_cast<int32_t>(static_cast<uint32_t>(v) << (s & 31)); }
int32_t JavaShr(int32_t v, int32_t s) { return v >> (s & 31); }
int32_t JavaUshr(int32_t v, int32_t s) { return static_cast<int32_t>(static_cast<uint32_t>(v) >> (s & 31)); }
int64_t JavaShlLong(int64_t v, int32_t s) { return static_cast<int64_t>(static_cast<uint64_t>(v) << (s & 63)); }
int64_t JavaShrLong(int64_t v, int32_t s) { return v >> (s & 63); }
int64_t JavaUshrLong(int64_t v, int32_t s) { return static_cast<int64_t>(static_cast<uint64_t>(v) >> (s & 63)); }

// float/double -> int/long: Java forces saturate to MIN/MAX and NaN -> 0, but cast
// of C++ is UB when the value is out of range.
template <typename Int, typename Float>
Int JavaFloatToInt(Float f) {
    if (std::isnan(f)) return 0;
    constexpr Int kMin = std::numeric_limits<Int>::min();
    constexpr Int kMax = std::numeric_limits<Int>::max();
    if (f <= static_cast<Float>(kMin)) return kMin;
    if (f >= static_cast<Float>(kMax)) return kMax;
    return static_cast<Int>(f);
}

// cmpl/cmpg: different results when NaN is present (-1 for cmpl, 1 for cmpg).
template <typename T>
int32_t CompareFloat(T a, T b, int32_t nan_result) {
    if (std::isnan(a) || std::isnan(b)) return nan_result;
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

template <typename T>
int32_t CompareLong(T a, T b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

}  // namespace

// Consolidate per-thread interpreter state and caches into one TLS object so
// Darwin/Linux emit a single thread-local lookup instead of thrashing tlv_get_addr.
constexpr size_t kFastVirtualSets = 256;
constexpr size_t kFastVirtualWays = 4;
struct FastVirtualSlot {
    const void* site = nullptr;
    DexClass* receiver = nullptr;
    DexMethod* target = nullptr;
};
struct FastVirtualSet {
    FastVirtualSlot ways[kFastVirtualWays];
    unsigned next = 0;
};

constexpr size_t kFastFieldSets = 256;
constexpr size_t kFastFieldWays = 4;
struct FastFieldSlot {
    const DexClassLinker* linker = nullptr;
    const art::DexFile* dex = nullptr;
    const DexClass* owner = nullptr;
    uint32_t index = 0;
    bool is_static = false;
    DexField* field = nullptr;
};
struct FastFieldSet {
    FastFieldSlot ways[kFastFieldWays];
    unsigned next = 0;
};

constexpr size_t kFastTypeSlots = 512;
struct FastTypeSlot {
    const DexClassLinker* linker = nullptr;
    const art::DexFile* dex = nullptr;
    uint32_t index = 0;
    DexClass* klass = nullptr;
};

constexpr size_t kFastMethodSlots = 2048;
struct FastMethodSlot {
    const DexClassLinker* linker = nullptr;
    const art::DexFile* dex = nullptr;
    const DexClass* owner = nullptr;
    uint32_t index = 0;
    bool is_static = false;
    bool exact_owner = false;
    DexMethod* method = nullptr;
};

// Instance-field access sites that already passed every check for one receiver class.
// Keyed by the instruction address, so the entry is only valid for the code it was
// built from; the field offset and width are re-derived from the instruction.
constexpr size_t kFastInstanceFieldSlots = 1024;
struct FastInstanceFieldSlot {
    const void* site = nullptr;
    const DexClassLinker* linker = nullptr;
    const DexMethod* caller = nullptr;
    const DexClass* receiver = nullptr;
    uint32_t offset = 0;
};

// Invoke sites whose final target is known for one receiver class (null for static and
// direct calls). Holds only bytecode targets that passed every InvokeMethod check, so a
// hit can enter the callee directly.
constexpr size_t kFastInvokeSlots = 1024;
struct FastInvokeSlot {
    const void* site = nullptr;
    const DexClassLinker* linker = nullptr;
    const DexMethod* caller = nullptr;
    const DexClass* receiver = nullptr;
    const DexMethod* target = nullptr;
};

constexpr size_t kFastStringSlots = 1024;
struct FastStringSlot {
    const DexClassLinker* linker = nullptr;
    const art::DexFile* dex = nullptr;
    uint32_t index = UINT32_MAX;
    DexString* str = nullptr;
};

std::atomic<uint64_t> g_fastVirtualGeneration{1};

struct InterpreterThreadTls {
    DexObject* pending_exception = nullptr;
    size_t depth = 0;
    uint64_t instructions_executed = 0;
    std::vector<Interpreter::StackSlot> call_stack;
    std::string pending_exception_trace;
    std::string last_error;
    uint64_t generation = 0;
    FastVirtualSet fast_virtual[kFastVirtualSets];
    FastFieldSet fast_field[kFastFieldSets];
    FastTypeSlot fast_type[kFastTypeSlots];
    FastMethodSlot fast_method[kFastMethodSlots];
    FastStringSlot fast_string[kFastStringSlots];
    FastInstanceFieldSlot fast_instance_field[kFastInstanceFieldSlots];
    FastInvokeSlot fast_invoke[kFastInvokeSlots];

    void SyncGeneration() {
        const uint64_t gen = g_fastVirtualGeneration.load(std::memory_order_relaxed);
        if (generation != gen) {
            std::fill_n(fast_virtual, kFastVirtualSets, FastVirtualSet{});
            std::fill_n(fast_field, kFastFieldSets, FastFieldSet{});
            std::fill_n(fast_type, kFastTypeSlots, FastTypeSlot{});
            std::fill_n(fast_method, kFastMethodSlots, FastMethodSlot{});
            std::fill_n(fast_string, kFastStringSlots, FastStringSlot{});
            std::fill_n(fast_instance_field, kFastInstanceFieldSlots, FastInstanceFieldSlot{});
            std::fill_n(fast_invoke, kFastInvokeSlots, FastInvokeSlot{});
            generation = gen;
        }
    }
};

// The thread's interpreter state lives on the heap behind a trivially initialised pointer,
// so the hot accessor is a single thread-local load with no initialisation check.
thread_local InterpreterThreadTls* t_interp_tls = nullptr;

// Frees the state at thread exit and withdraws it from the collector first.
struct InterpreterTlsOwner {
    InterpreterThreadTls* tls = nullptr;
    ~InterpreterTlsOwner() {
        if (tls == nullptr) return;
        GcThreads::PublishInterpreterTls(nullptr);
        t_interp_tls = nullptr;
        delete tls;
        tls = nullptr;
    }
};
thread_local InterpreterTlsOwner t_interp_tls_owner;

// Publishing before the owner is first touched makes the collector's thread entry outlive
// the owner, so the owner's destructor can still withdraw the state.
__attribute__((noinline)) InterpreterThreadTls& CreateTls() {
    auto* tls = new InterpreterThreadTls();
    GcThreads::PublishInterpreterTls(tls);
    t_interp_tls_owner.tls = tls;
    t_interp_tls = tls;
    return *tls;
}

inline InterpreterThreadTls& Tls() {
    InterpreterThreadTls* tls = t_interp_tls;
    return tls != nullptr ? *tls : CreateTls();
}

void ClearFastResolutionCaches() { g_fastVirtualGeneration.fetch_add(1); }

void Interpreter::VisitThreadRoots(const void* interpreter_tls,
                                   const std::function<void(DexObject*)>& visit) {
    if (interpreter_tls == nullptr) return;
    const auto* tls = static_cast<const InterpreterThreadTls*>(interpreter_tls);
    visit(tls->pending_exception);
    for (const StackSlot& slot : tls->call_stack) {
        const DexFrame* frame = slot.frame;
        if (frame == nullptr) continue;
        const DexValue* regs = frame->registers();
        for (size_t i = 0; i < frame->NumRegisters(); ++i) visit(regs[i].l);
        visit(frame->result().l);
        visit(frame->caught_exception());
    }
    // The per-thread string cache holds interned strings, which the linker roots.
}

static FastVirtualSet& FastVirtualBucket(InterpreterThreadTls& tls, const void* site,
                                         const DexClass* receiver) {
    uintptr_t key = (reinterpret_cast<uintptr_t>(site) >> 1)
            ^ (reinterpret_cast<uintptr_t>(receiver) >> 4);
    key ^= key >> 17;
    return tls.fast_virtual[key % kFastVirtualSets];
}

DexMethod* FastVirtualLookup(InterpreterThreadTls& tls, const void* site, DexClass* receiver) {
    tls.SyncGeneration();
    const FastVirtualSet& bucket = FastVirtualBucket(tls, site, receiver);
    for (const FastVirtualSlot& entry : bucket.ways) {
        if (entry.site == site && entry.receiver == receiver) return entry.target;
    }
    return nullptr;
}

static FastInstanceFieldSlot& FastInstanceFieldEntry(InterpreterThreadTls& tls, const void* site) {
    uintptr_t key = reinterpret_cast<uintptr_t>(site) >> 1;
    key ^= key >> 13;
    return tls.fast_instance_field[key % kFastInstanceFieldSlots];
}

// Offset for an instance-field site already validated against this exact receiver class,
// or UINT32_MAX. The class pointer is compared exactly, so a subclass or another loader's
// class misses and takes the full ResolveField + CheckInstanceField path again.
static uint32_t FastInstanceFieldLookup(InterpreterThreadTls& tls, const void* site,
                                        const DexClassLinker* linker, const DexMethod* caller,
                                        const DexClass* receiver) {
    tls.SyncGeneration();
    const FastInstanceFieldSlot& entry = FastInstanceFieldEntry(tls, site);
    if (entry.site == site && entry.receiver == receiver && entry.caller == caller &&
        entry.linker == linker) {
        return entry.offset;
    }
    return UINT32_MAX;
}

static void FastInstanceFieldStore(InterpreterThreadTls& tls, const void* site,
                                   const DexClassLinker* linker, const DexMethod* caller,
                                   const DexClass* receiver, uint32_t offset) {
    if (receiver == nullptr) return;
    FastInstanceFieldEntry(tls, site) = FastInstanceFieldSlot{site, linker, caller, receiver, offset};
}

static FastInvokeSlot& FastInvokeEntry(InterpreterThreadTls& tls, const void* site) {
    uintptr_t key = reinterpret_cast<uintptr_t>(site) >> 1;
    key ^= key >> 11;
    return tls.fast_invoke[key % kFastInvokeSlots];
}

void FastVirtualStore(InterpreterThreadTls& tls, const void* site, DexClass* receiver,
                      DexMethod* target) {
    if (target == nullptr) return;
    FastVirtualSet& bucket = FastVirtualBucket(tls, site, receiver);
    bucket.ways[bucket.next] = FastVirtualSlot{site, receiver, target};
    bucket.next = (bucket.next + 1) % kFastVirtualWays;
}

// ResolveMethod's stub + missing-log caches. Namespace scope (not
// function-static) so ClearResolveCaches can drop them on shutdown: they are
// keyed by DexClass* of the CURRENT heap, and serving them to the next app is
// a use-after-free of its method table.
std::map<std::tuple<const DexClass*, std::string, std::string>, std::unique_ptr<DexMethod>>
    g_stubMethods;
std::mutex g_stubMethodMtx;
std::set<std::string> g_loggedMissingMethods;
std::mutex g_clinitMtx;
std::condition_variable g_clinitCv;

void ClearResolveCaches() {
    std::lock_guard<std::mutex> lock(g_stubMethodMtx);
    g_stubMethods.clear();
    g_loggedMissingMethods.clear();
    Interpreter::ClearBacktraceCaches();
    ClearFastResolutionCaches();
}

bool Interpreter::HasPendingException() const { return Tls().pending_exception != nullptr; }
DexObject* Interpreter::pending_exception() const { return Tls().pending_exception; }
void Interpreter::ClearPendingException() {
    auto& tls = Tls();
    tls.pending_exception = nullptr;
    tls.pending_exception_trace.clear();
}
void Interpreter::SetPendingException(DexObject* ex) { Tls().pending_exception = ex; }
const std::string& Interpreter::pending_exception_trace() const {
    return Tls().pending_exception_trace;
}
const std::string& Interpreter::last_error() const { return Tls().last_error; }
uint64_t Interpreter::instructions_executed() const { return Tls().instructions_executed; }

namespace {

// The heap has no GC, so every captured backtrace is permanent. Identical stacks share
// one array, depth is capped, and capture degrades then stops as the budget fills.
constexpr size_t kBacktraceMaxFrames = 64;
constexpr size_t kBacktraceReducedFrames = 8;
constexpr size_t kBacktraceSoftBytes = 8u << 20;
constexpr size_t kBacktraceHardBytes = 16u << 20;

struct BacktraceCache {
    std::mutex mtx;
    // FNV-1a of the frame words -> interned backtraces with that hash.
    std::unordered_map<uint64_t, std::vector<DexArray*>> interned;
    // Backtrace -> its StackTraceElement[].
    std::unordered_map<const DexArray*, DexArray*> elements;
    size_t bytes = 0;
    bool budget_logged = false;
};

BacktraceCache& Backtraces() {
    static BacktraceCache cache;
    return cache;
}

}  // namespace

void Interpreter::VisitBacktraceRoots(const std::function<void(DexObject*)>& visit) {
    BacktraceCache& cache = Backtraces();
    std::lock_guard<std::mutex> lock(cache.mtx);
    for (const auto& bucket : cache.interned) {
        for (DexArray* array : bucket.second) visit(array);
    }
    for (const auto& entry : cache.elements) {
        visit(const_cast<DexArray*>(entry.first));
        visit(entry.second);
    }
}

void Interpreter::ClearBacktraceCaches() {
    BacktraceCache& cache = Backtraces();
    std::lock_guard<std::mutex> lock(cache.mtx);
    cache.interned.clear();
    cache.elements.clear();
    cache.bytes = 0;
    cache.budget_logged = false;
}

DexArray* Interpreter::CaptureBacktrace(bool skip_throwable) {
    if (linker_ == nullptr) return nullptr;
    auto& call_stack = Tls().call_stack;
    size_t top = call_stack.size();
    if (skip_throwable) {
        const DexClass* throwable = linker_->FindClass("Ljava/lang/Throwable;");
        while (throwable != nullptr && top > 0) {
            const DexMethod* m = call_stack[top - 1].method;
            if (m == nullptr || m->declaring_class == nullptr ||
                !m->declaring_class->IsSubClassOf(throwable)) break;
            --top;
        }
    }

    BacktraceCache& cache = Backtraces();
    std::lock_guard<std::mutex> lock(cache.mtx);
    if (cache.bytes >= kBacktraceHardBytes) {
        if (!cache.budget_logged) {
            cache.budget_logged = true;
            std::fprintf(stderr, "[KuART][STACKTRACE] backtrace budget exhausted\n");
        }
        return nullptr;
    }
    const size_t cap = cache.bytes >= kBacktraceSoftBytes ? kBacktraceReducedFrames
                                                          : kBacktraceMaxFrames;
    int64_t words[2 * kBacktraceMaxFrames];
    size_t n = 0;
    for (; top > 0 && n < cap; --top, ++n) {
        const StackSlot& slot = call_stack[top - 1];
        words[2 * n] = static_cast<int64_t>(reinterpret_cast<intptr_t>(slot.method));
        words[2 * n + 1] = slot.frame != nullptr ? slot.frame->dex_pc() : 0;
    }
    if (n == 0) return nullptr;

    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < 2 * n; ++i) {
        hash = (hash ^ static_cast<uint64_t>(words[i])) * 1099511628211ull;
    }
    std::vector<DexArray*>& bucket = cache.interned[hash];
    for (DexArray* existing : bucket) {
        if (existing->length == static_cast<int32_t>(2 * n) &&
            std::memcmp(existing->Data(), words, 2 * n * sizeof(int64_t)) == 0) {
            return existing;
        }
    }
    DexClass* klass = linker_->FindClass("[J");
    DexArray* array = klass != nullptr ? linker_->AllocArray(klass, static_cast<int32_t>(2 * n))
                                       : nullptr;
    if (array == nullptr) return nullptr;
    std::memcpy(array->Data(), words, 2 * n * sizeof(int64_t));
    cache.bytes += sizeof(DexArray) + 2 * n * sizeof(int64_t);
    bucket.push_back(array);
    return array;
}

DexArray* Interpreter::MaterializeBacktrace(DexArray* backtrace) {
    if (backtrace == nullptr || linker_ == nullptr) return nullptr;
    BacktraceCache& cache = Backtraces();
    {
        std::lock_guard<std::mutex> lock(cache.mtx);
        const auto it = cache.elements.find(backtrace);
        if (it != cache.elements.end()) return it->second;
    }
    DexClass* element_class = linker_->FindClass("Ljava/lang/StackTraceElement;");
    if (element_class == nullptr) return nullptr;
    const DexField* f_class = element_class->FindInstanceField("declaringClass", "Ljava/lang/String;");
    const DexField* f_method = element_class->FindInstanceField("methodName", "Ljava/lang/String;");
    const DexField* f_file = element_class->FindInstanceField("fileName", "Ljava/lang/String;");
    const DexField* f_line = element_class->FindInstanceField("lineNumber", "I");
    if (f_class == nullptr || f_method == nullptr || f_file == nullptr || f_line == nullptr) {
        return nullptr;
    }

    std::vector<DexObject*> items;
    items.reserve(static_cast<size_t>(backtrace->length) / 2);
    for (int32_t i = 0; i + 1 < backtrace->length; i += 2) {
        const auto* method = reinterpret_cast<const DexMethod*>(
            static_cast<intptr_t>(backtrace->Get<int64_t>(i)));
        const uint32_t dex_pc = static_cast<uint32_t>(backtrace->Get<int64_t>(i + 1));
        DexObject* element = linker_->AllocObject(element_class);
        if (element == nullptr) return nullptr;
        const char* source = nullptr;
        int32_t line = -1;
        std::string class_name = "?";
        const char* method_name = "?";
        if (method != nullptr) {
            if (method->declaring_class != nullptr) class_name = method->declaring_class->PrettyName();
            if (method->name != nullptr) method_name = method->name;
            if (method->dex_file != nullptr && method->declaring_class != nullptr &&
                method->declaring_class->class_def != nullptr) {
                source = method->dex_file->GetSourceFile(*method->declaring_class->class_def);
            }
            uint32_t found = 0;
            if (method->dex_file != nullptr && method->code_item != nullptr) {
                art::CodeItemDebugInfoAccessor accessor(*method->dex_file, method->code_item,
                                                        method->dex_method_index);
                if (accessor.GetLineNumForPc(dex_pc, &found)) line = static_cast<int32_t>(found);
            }
        }
        element->SetField<DexObject*>(f_class->offset_or_slot, linker_->InternString(class_name.c_str()));
        element->SetField<DexObject*>(f_method->offset_or_slot, linker_->InternString(method_name));
        element->SetField<DexObject*>(f_file->offset_or_slot,
                                      source != nullptr ? linker_->InternString(source) : nullptr);
        element->SetField<int32_t>(f_line->offset_or_slot, line);
        items.push_back(element);
    }
    DexArray* array = LibCoreNewRefArray(linker_, "[Ljava/lang/StackTraceElement;", items);
    if (array == nullptr) return nullptr;
    std::lock_guard<std::mutex> lock(cache.mtx);
    cache.elements.emplace(backtrace, array);
    return array;
}

void Interpreter::InitNativeThrowable(DexObject* exception, const char* message) {
    if (exception == nullptr || exception->clazz == nullptr || linker_ == nullptr) return;
    if (message != nullptr && message[0] != '\0') {
        const DexField* f_msg = exception->clazz->FindInstanceField("message", "Ljava/lang/String;");
        if (f_msg != nullptr) {
            exception->SetField<DexObject*>(f_msg->offset_or_slot, linker_->NewString(message));
        }
    }
    const DexField* f_backtrace = exception->clazz->FindInstanceField("backtrace", "Ljava/lang/Object;");
    if (f_backtrace == nullptr) return;
    if (DexArray* backtrace = CaptureBacktrace(false)) {
        exception->SetField<DexObject*>(f_backtrace->offset_or_slot, backtrace);
    }
}

namespace {
// Acquire and release the implicit monitor for synchronized native methods.
struct NativeMethodMonitorGuard {
    DexObject* obj = nullptr;
    NativeMethodMonitorGuard(DexClassLinker* linker, const DexMethod* method,
                             const DexValue* args, size_t num_args) {
        constexpr uint32_t kSyncMask = 0x0020u | 0x20000u;
        if (method == nullptr || (method->access_flags & kSyncMask) == 0) return;
        if (method->IsStatic()) {
            if (linker != nullptr && method->declaring_class != nullptr) {
                obj = linker->GetClassObject(method->declaring_class);
            }
        } else if (num_args > 0) {
            obj = args[0].l;
        }
        if (obj != nullptr) Monitor::Enter(obj);
    }
    ~NativeMethodMonitorGuard() {
        if (obj != nullptr) Monitor::Exit(obj);
    }
};

// TEMP diagnostic: names each Java throw and catch, bounded.
void TraceJavaException(const char* what, const DexObject* ex, const DexMethod* method, uint32_t pc) {
    static std::atomic<int> s_lines{0};
    if (s_lines.fetch_add(1, std::memory_order_relaxed) >= 3000) return;
    std::string message;
    if (ex != nullptr && ex->clazz != nullptr) {
        if (const DexField* f = ex->clazz->FindInstanceField("message", "Ljava/lang/String;")) {
            const auto* s = reinterpret_cast<const DexString*>(ex->GetField<DexObject*>(f->offset_or_slot));
            if (s != nullptr && s->utf8 != nullptr) message.assign(s->utf8, std::min<size_t>(s->length, 160));
        }
    }
    std::fprintf(stderr, "[KuART][%s] %s in %s.%s pc=%u%s%s\n", what,
                 ex != nullptr && ex->clazz != nullptr ? ex->clazz->PrettyName().c_str() : "?",
                 method != nullptr && method->declaring_class != nullptr
                     ? method->declaring_class->PrettyName().c_str() : "?",
                 method != nullptr && method->name != nullptr ? method->name : "?", pc,
                 message.empty() ? "" : " msg=", message.c_str());
}
}  // namespace

#include "interpreter/Resolution.inc"

// Bytecode-to-bytecode call from a running interpreter frame.
//
// The caller already holds the VM lock and is attached, and a frame-less uncaught report is
// impossible below depth 1, so only what changes per call is done here: loader scope, depth
// limit, frame publication and argument loading. Anything else takes Execute().
bool Interpreter::CanInvokeDirect(const DexMethod* method) const {
    return method != nullptr && method->code_item != nullptr && method->dex_file != nullptr &&
           !method->IsNative() && method->declaring_class != nullptr &&
           method->declaring_class->dex_file != nullptr && !method->declaring_class->is_stub &&
           !method->declaring_class->is_proxy && method->telemetry_kind == 1;
}

namespace {
enum TrivialKind : uint8_t {
    kTrivialUnknown = 0,
    kTrivialNone = 1,
    kTrivialEmpty = 2,
    kTrivialGetter = 3,
    kTrivialSetter = 4,
};

// Bytes an iget/iput opcode reads or writes, as the interpreter's field handlers use.
uint32_t InstanceFieldWidth(Instruction::Code op) {
    switch (op) {
        case Instruction::IGET_OBJECT:
        case Instruction::IPUT_OBJECT:
            return sizeof(DexObject*);
        case Instruction::IGET_WIDE:
        case Instruction::IPUT_WIDE:
            return 8;
        case Instruction::IGET_BOOLEAN:
        case Instruction::IGET_BYTE:
        case Instruction::IPUT_BOOLEAN:
        case Instruction::IPUT_BYTE:
            return 1;
        case Instruction::IGET_CHAR:
        case Instruction::IGET_SHORT:
        case Instruction::IPUT_CHAR:
        case Instruction::IPUT_SHORT:
            return 2;
        default:
            return 4;
    }
}
}  // namespace

// Recognises bodies that cannot throw, call or allocate when entered with a valid receiver:
// `return-void`, `iget vX, this, f; return vX` and `iput p1, this, f; return-void`.
void Interpreter::ClassifyTrivial(const DexMethod* method) {
    method->trivial_kind = kTrivialNone;
    constexpr uint32_t kSyncMask = 0x0020u | 0x20000u;
    if (method->code_item == nullptr || method->dex_file == nullptr || method->IsNative() ||
        (method->access_flags & kSyncMask) != 0 || method->declaring_class == nullptr) {
        return;
    }
    art::CodeItemDataAccessor accessor(*method->dex_file, method->code_item);
    if (accessor.TriesSize() != 0) return;
    const uint16_t* insns = accessor.Insns();
    const uint32_t size = accessor.InsnsSizeInCodeUnits();
    if (size == 0) return;
    const Instruction* first = Instruction::At(insns);
    const Instruction::Code op = first->Opcode();
    if (size == 1 && (op == Instruction::RETURN_VOID || op == Instruction::RETURN_VOID_NO_BARRIER)) {
        method->trivial_kind = kTrivialEmpty;
        return;
    }
    if (method->IsStatic() || size != 3 || method->ins_size == 0 ||
        method->registers_size < method->ins_size) {
        return;
    }
    const bool get = op >= Instruction::IGET && op <= Instruction::IGET_SHORT;
    const bool put = op >= Instruction::IPUT && op <= Instruction::IPUT_SHORT;
    if (!get && !put) return;
    const uint32_t this_reg = method->registers_size - method->ins_size;
    if (first->VRegB_22c() != this_reg) return;
    const Instruction* second = Instruction::At(insns + 2);
    const Instruction::Code ret = second->Opcode();
    if (get) {
        const Instruction::Code want = op == Instruction::IGET_WIDE ? Instruction::RETURN_WIDE
                : op == Instruction::IGET_OBJECT ? Instruction::RETURN_OBJECT : Instruction::RETURN;
        if (ret != want || second->VRegA_11x() != first->VRegA_22c()) return;
    } else {
        const uint32_t value_words = op == Instruction::IPUT_WIDE ? 2 : 1;
        if ((ret != Instruction::RETURN_VOID && ret != Instruction::RETURN_VOID_NO_BARRIER) ||
            first->VRegA_22c() != this_reg + 1 || method->ins_size < 1 + value_words) {
            return;
        }
    }
    DexField* field = ResolveField(method, first->VRegC_22c(), /*is_static=*/false);
    if (field == nullptr || field->IsStatic() || field->declaring_class == nullptr) return;
    DexClass* owner = method->declaring_class;
    if (owner != field->declaring_class && !owner->IsSubClassOf(field->declaring_class)) return;
    const uint64_t end = static_cast<uint64_t>(field->offset_or_slot) + InstanceFieldWidth(op);
    if (owner->object_size != 0 && end > owner->object_size) return;
    method->trivial_field = field;
    method->trivial_opcode = static_cast<uint8_t>(op);
    method->trivial_kind = get ? kTrivialGetter : kTrivialSetter;
}

// Runs a classified trivial body. False when the receiver does not qualify, leaving the
// call to the normal path, which performs the full checks and raises any error.
bool Interpreter::RunTrivial(const DexMethod* method, const DexValue* args, size_t argc,
                             DexValue* out) {
    if (method->trivial_kind == kTrivialEmpty) {
        *out = DexValue();
        return true;
    }
    if (argc == 0) return false;
    DexObject* obj = args[0].l;
    if (obj == nullptr || obj->clazz == nullptr || linker_ == nullptr) return false;
    DexClass* clazz = obj->clazz;
    if (clazz != method->declaring_class &&
        (!linker_->IsRegisteredClass(clazz) || !clazz->IsSubClassOf(method->declaring_class))) {
        return false;
    }
    const auto op = static_cast<Instruction::Code>(method->trivial_opcode);
    const uint32_t off = method->trivial_field->offset_or_slot;
    if (clazz->object_size != 0 &&
        static_cast<uint64_t>(off) + InstanceFieldWidth(op) > clazz->object_size) {
        return false;
    }
    if (method->trivial_kind == kTrivialGetter) {
        switch (op) {
            case Instruction::IGET_BOOLEAN: *out = DexValue::Int(obj->GetField<uint8_t>(off) != 0 ? 1 : 0); break;
            case Instruction::IGET_BYTE: *out = DexValue::Int(obj->GetField<int8_t>(off)); break;
            case Instruction::IGET_CHAR: *out = DexValue::Int(obj->GetField<uint16_t>(off)); break;
            case Instruction::IGET_SHORT: *out = DexValue::Int(obj->GetField<int16_t>(off)); break;
            case Instruction::IGET_WIDE: *out = DexValue::Long(obj->GetField<int64_t>(off)); break;
            case Instruction::IGET_OBJECT: *out = DexValue::Ref(obj->GetField<DexObject*>(off)); break;
            default: *out = DexValue::Int(obj->GetField<int32_t>(off)); break;
        }
        return true;
    }
    if (argc < 2) return false;
    const DexValue value = args[1];
    switch (op) {
        case Instruction::IPUT_BOOLEAN: obj->SetField<uint8_t>(off, (value.i & 1) != 0 ? 1 : 0); break;
        case Instruction::IPUT_BYTE: obj->SetField<int8_t>(off, static_cast<int8_t>(value.i)); break;
        case Instruction::IPUT_CHAR: obj->SetField<uint16_t>(off, static_cast<uint16_t>(value.i)); break;
        case Instruction::IPUT_SHORT: obj->SetField<int16_t>(off, static_cast<int16_t>(value.i)); break;
        case Instruction::IPUT_WIDE: obj->SetField<int64_t>(off, value.j); break;
        case Instruction::IPUT_OBJECT: obj->SetField<DexObject*>(off, value.l); break;
        default: obj->SetField<int32_t>(off, value.i); break;
    }
    *out = DexValue();
    return true;
}

// Instance-field resolution for the JIT, with the interpreter's caching and loader scope.
DexField* Interpreter::ResolveFieldForJit(void* context, const DexMethod* method, uint32_t field_idx) {
    return static_cast<Interpreter*>(context)->ResolveField(method, field_idx, /*is_static=*/false);
}

// Static fields resolve exactly as sget/sput do; initialisation is checked by the code.
DexField* Interpreter::ResolveStaticFieldForJit(void* context, const DexMethod* method, uint32_t field_idx) {
    return static_cast<Interpreter*>(context)->ResolveField(method, field_idx, /*is_static=*/true);
}

// Classes resolve as const-class/instance-of/check-cast do. A stub stands for a class the
// framework lacks; the interpreter keeps handling those.
DexClass* Interpreter::ResolveTypeForJit(void* context, const DexMethod* method, uint32_t type_idx) {
    DexClass* klass = static_cast<Interpreter*>(context)->ResolveClass(method, type_idx);
    return klass != nullptr && !klass->is_stub ? klass : nullptr;
}

DexObject* Interpreter::ClassObjectForJit(void* context, DexClass* klass) {
    auto* self = static_cast<Interpreter*>(context);
    return self->linker_ != nullptr ? self->linker_->GetClassObject(klass) : nullptr;
}

namespace {
// Subtype test called from compiled code; reads class metadata only.
uint64_t JitIsInstance(const DexClass* klass, const DexClass* target) {
    return klass != nullptr && target != nullptr && klass->IsSubClassOf(target) ? 1 : 0;
}

// fill-array-data from compiled code, with the interpreter's checks; 0 means "raise it".
uint64_t JitFillArray(DexObject* object, const uint16_t* payload) {
    auto* arr = static_cast<DexArray*>(object);
    if (arr == nullptr || payload == nullptr) return 0;
    const uint16_t width = payload[1];
    uint32_t count = 0;
    std::memcpy(&count, payload + 2, sizeof(count));
    const uint32_t elem_size = arr->clazz != nullptr && arr->clazz->component_type != nullptr
                                   ? DexClassLinker::ElementSize(arr->clazz->component_type)
                                   : 0;
    if (elem_size == 0 || width != elem_size || count > static_cast<uint32_t>(arr->length)) return 0;
    std::memcpy(arr->Data(), payload + 4, static_cast<size_t>(count) * width);
    return 1;
}
}  // namespace

// The interned string for a const-string, as the interpreter's handler produces it.
DexObject* Interpreter::ResolveStringForJit(void* context, const DexMethod* method, uint32_t string_idx) {
    auto* self = static_cast<Interpreter*>(context);
    if (method == nullptr || method->dex_file == nullptr || self->linker_ == nullptr) return nullptr;
    const char* s = method->dex_file->StringDataByIdx(art::dex::StringIndex(string_idx));
    return s != nullptr ? self->linker_->InternString(s) : nullptr;
}

DexValue Interpreter::InvokeDirect(const DexMethod* method, const DexValue* args, size_t num_args) {
    auto& tls = Tls();
    DexValue result;
    if (method->trivial_kind == kTrivialUnknown) ClassifyTrivial(method);
    if (method->trivial_kind > kTrivialNone && tls.depth < kMaxCallDepth &&
        RunTrivial(method, args, num_args, &result)) {
        return result;
    }
    const uint32_t loader = method->declaring_class->loader_id != 0
        ? method->declaring_class->loader_id : linker_->CurrentLoader();
    DexClassLinker::LoaderScope loader_scope(linker_, loader);
    if (tls.depth >= kMaxCallDepth) {
        ThrowException("Ljava/lang/StackOverflowError;", "maximum call depth exceeded");
        return result;
    }
    DexFrame frame(method);
    const char* shorty = method->shorty;
    if (shorty == nullptr) {
        shorty = method->dex_file->GetMethodShorty(method->dex_file->GetMethodId(method->dex_method_index));
    }
    frame.LoadArguments(args, num_args, shorty, method->IsStatic());
    const size_t saved_frames = tls.call_stack.size();
    const size_t saved_depth = tls.depth;
    tls.call_stack.push_back(StackSlot{method, &frame});
    ++tls.depth;
    struct Unpublish {
        InterpreterThreadTls* tls;
        size_t frames;
        size_t depth;
        ~Unpublish() {
            if (tls->call_stack.size() > frames) tls->call_stack.resize(frames);
            tls->depth = depth;
        }
    } unpublish{&tls, saved_frames, saved_depth};
    result = ExecuteFrame(&frame);
    return result;
}

DexValue Interpreter::Execute(const DexMethod* method, const DexValue* args, size_t num_args) {
    DexJniEnv::AttachThread();
    // Builtins and bodyless methods also access shared VM state.
    std::optional<VmLockGuard> vm_lock;
    if (VmLockDepth() == 0) vm_lock.emplace();
    // Bytecode entered from a LibCore native reaches its own safepoints.
    std::optional<LibCoreReentryScope> reentry;
    if (LibCoreDepth() != 0) reentry.emplace();
    auto& tls = Tls();
    // Report uncaught exceptions on exit when no Java frame caught them.
    struct UncaughtReporter {
        Interpreter* self;
        InterpreterThreadTls* tls;
        ~UncaughtReporter() {
            if (tls->depth == 0 && tls->pending_exception != nullptr) {
                self->ReportUncaughtException();
            }
        }
    } uncaught_reporter{this, &tls};

    DexValue result;
    if (method == nullptr) {
        ThrowException("Ljava/lang/NullPointerException;", "method null");
        return result;
    }
    const uint32_t loader = method->declaring_class && method->declaring_class->loader_id != 0
        ? method->declaring_class->loader_id : linker_->CurrentLoader();
    DexClassLinker::LoaderScope loader_scope(linker_, loader);
    if (tls.depth >= kMaxCallDepth) {
        ThrowException("Ljava/lang/StackOverflowError;", "maximum call depth exceeded");
        return result;
    }

    // Native methods have no bytecode; handle before the code check.
    if (method->IsNative()) {
        NativeMethodMonitorGuard sync_guard(linker_, method, args, num_args);
        auto* target = const_cast<DexMethod*>(method);
        if (LibCoreInvoke(this, target, args, num_args, &result)) {
            if (tls.pending_exception != nullptr) return DexValue();
            return result;
        }
        if (jni_env_ != nullptr && jni_env_->LinkNativeMethod(target)) {
            const DexValue native_result = jni_env_->CallNative(target, args, num_args);
            if (tls.pending_exception != nullptr) return DexValue();
            return native_result;
        }
        ThrowException("Ljava/lang/UnsatisfiedLinkError;",
                       std::string("unbound native method: ") +
                           (method->name != nullptr ? method->name : "?"));
        return result;
    }

    if (method->code_item == nullptr) {
        // Proxy calls go to the handler; check before stub handling.
        if (!method->IsStatic() && num_args > 0 && linker_ != nullptr) {
            DexObject* receiver = args[0].l;
            DexClass* receiver_class = linker_->ClassOfObject(receiver);
            if (receiver_class != nullptr && receiver_class->is_proxy) {
                DexValue proxy_result;
                if (InvokeProxyMethod(receiver, const_cast<DexMethod*>(method), args,
                                      num_args, &proxy_result)) {
                    return proxy_result;
                }
            }
        }

        // Stub methods have no body; report the missing class.
        if (method->declaring_class != nullptr && method->declaring_class->is_stub) {
            ThrowException("Ljava/lang/NoClassDefFoundError;",
                           method->declaring_class->PrettyName() + "." +
                               (method->name != nullptr ? method->name : "?") +
                               " (class not implemented in KuDroid framework)");
            return result;
        }
        if (method->dex_file == nullptr || (method->declaring_class != nullptr && method->declaring_class->dex_file == nullptr)) {
            if (method->signature != nullptr) {
                const char* ret = std::strrchr(method->signature, ')');
                if (ret != nullptr && *(ret + 1) == '[') {
                    DexClass* arrKlass = linker_->FindClass(ret + 1);
                    if (arrKlass != nullptr) {
                        result.l = linker_->AllocArray(arrKlass, 0);
                    }
                }
            }
            return result;
        }
        ThrowException("Ljava/lang/AbstractMethodError;",
                       std::string("method without body: ") + (method->name ? method->name : "?"));
        return result;
    }

    DexFrame frame(method);
    const char* shorty = method->shorty;
    if (shorty == nullptr && method->dex_file != nullptr) {
        shorty = method->dex_file->GetMethodShorty(
            method->dex_file->GetMethodId(method->dex_method_index));
    }
    frame.LoadArguments(args, num_args, shorty, method->IsStatic());

    // Instruction limit is per top-level call, not cumulative.
    if (tls.depth == 0) tls.instructions_executed = 0;

    // Publish frame and depth; unwind by resizing to survive longjmps.
    struct StackEntry {
        InterpreterThreadTls* tls;
        size_t saved_frames;
        size_t saved_depth;
        StackEntry(InterpreterThreadTls* t, const DexMethod* m, const DexFrame* f)
            : tls(t), saved_frames(t->call_stack.size()), saved_depth(t->depth) {
            t->call_stack.push_back(StackSlot{m, f});
            ++t->depth;
        }
        ~StackEntry() {
            if (tls->call_stack.size() > saved_frames) tls->call_stack.resize(saved_frames);
            tls->depth = saved_depth;
        }
    } stack_entry(&tls, method, &frame);

    if (method->telemetry_kind == 0)
        method->telemetry_kind = kudroid::java_call_should_trace(method->name, 3) ? 2 : 1;
    const bool trace_java = tls.depth <= 2 || method->telemetry_kind == 2;
    if (trace_java) {
        kudroid::java_call_enter(
            method->declaring_class != nullptr ? method->declaring_class->descriptor : "?",
            method->name, method->signature, tls.depth - 1);
    }
    struct JavaTelemetryExit {
        bool active;
        explicit JavaTelemetryExit(bool value) : active(value) {}
        ~JavaTelemetryExit() { if (active) kudroid::java_call_exit(); }
    } java_telemetry_exit(trace_java);
    result = ExecuteFrame(&frame);
    return result;
}

bool Interpreter::FindCatchHandler(const art::CodeItemDataAccessor& accessor,
                                   const DexMethod* method, uint32_t dex_pc,
                                   uint32_t* handler_pc) {
    DexObject* pending = Tls().pending_exception;
    if (accessor.TriesSize() == 0 || pending == nullptr) return false;

    DexClass* ex_class = pending->clazz;
    for (art::CatchHandlerIterator it(accessor, dex_pc); it.HasNext(); it.Next()) {
        const art::dex::TypeIndex type_idx = it.GetHandlerTypeIndex();
        // kDexNoIndex16 = catch-all (finally), catches everything.
        if (type_idx.index_ == art::DexFile::kDexNoIndex16) {
            *handler_pc = it.GetHandlerAddress();
            return true;
        }
        DexClass* catch_class = ResolveClass(method, type_idx.index_);
        // If the class handler cannot be loaded, then that handler is ignored and is not considered captured
        // Yes - otherwise the exception will be thrown in the wrong place.
        if (catch_class == nullptr) continue;
        if (ex_class != nullptr && ex_class->IsSubClassOf(catch_class)) {
            *handler_pc = it.GetHandlerAddress();
            return true;
        }
    }
    return false;
}

bool Interpreter::EnsureInitialized(DexClass* klass) {
    if (klass == nullptr) return false;
    if (klass->status == DexClass::Status::kInitialized) return true;
    if (linker_ != nullptr && !linker_->LinkClass(klass)) {
        if (!HasPendingException()) {
            ThrowException("Ljava/lang/NoClassDefFoundError;", klass->PrettyName());
        }
        return false;
    }

    const uint32_t self_tid = Monitor::SelfThreadId();
    {
        std::unique_lock<std::mutex> lock(g_clinitMtx);
        while (klass->status == DexClass::Status::kInitializing) {
            // Recursive access by the thread running <clinit> proceeds immediately (JVMS 5.5).
            if (klass->init_tid == self_tid) return true;
            lock.unlock();
            {
                VmLockRelease unlocked;
                std::unique_lock<std::mutex> wait_lock(g_clinitMtx);
                if (klass->status == DexClass::Status::kInitializing) {
                    g_clinitCv.wait_for(wait_lock, std::chrono::milliseconds(5));
                }
            }
            lock.lock();
        }
        if (klass->status == DexClass::Status::kInitialized) return true;
        if (klass->status == DexClass::Status::kError) {
            lock.unlock();
            if (!HasPendingException()) {
                ThrowException("Ljava/lang/NoClassDefFoundError;", klass->PrettyName());
            }
            return false;
        }
        klass->init_tid = self_tid;
        klass->status = DexClass::Status::kInitializing;
    }

    auto finish_init = [&](DexClass::Status final_status) {
        std::lock_guard<std::mutex> lock(g_clinitMtx);
        klass->status = final_status;
        klass->init_tid = 0;
        g_clinitCv.notify_all();
    };

    // The parent must be initialized before the child (JVM rule).
    if (klass->superclass != nullptr && !EnsureInitialized(klass->superclass)) {
        finish_init(DexClass::Status::kError);
        return false;
    }

    // Class initializers are declared by each class and are never inherited.
    DexMethod* clinit = nullptr;
    for (DexMethod& method : klass->direct_methods) {
        if (method.name != nullptr && std::strcmp(method.name, "<clinit>") == 0 &&
                method.signature != nullptr && std::strcmp(method.signature, "()V") == 0) {
            clinit = &method;
            break;
        }
    }
    if (clinit == nullptr || clinit->code_item == nullptr) {
        finish_init(DexClass::Status::kInitialized);
        return true;
    }

    Execute(clinit, nullptr, 0);
    if (HasPendingException()) {
        DexObject* cause = pending_exception();
        finish_init(DexClass::Status::kError);
        // JVMS 5.5: wrap non-Error <clinit> throwables in ExceptionInInitializerError.
        DexClass* err_cls = linker_ != nullptr ? linker_->FindClass("Ljava/lang/Error;") : nullptr;
        if (cause != nullptr && cause->clazz != nullptr &&
            (err_cls == nullptr || !cause->clazz->IsSubClassOf(err_cls))) {
            GcHandleScope handles;
            handles.Hold(cause);
            ClearPendingException();
            DexClass* eiie_cls = linker_->FindClass("Ljava/lang/ExceptionInInitializerError;");
            if (eiie_cls != nullptr && !eiie_cls->is_stub && EnsureInitialized(eiie_cls)) {
                DexObject* eiie = handles.Hold(linker_->AllocObject(eiie_cls));
                DexMethod* init = eiie_cls->FindDirectMethod("<init>", "(Ljava/lang/Throwable;)V");
                if (eiie != nullptr && init != nullptr) {
                    DexValue init_args[2] = {DexValue::Ref(eiie), DexValue::Ref(cause)};
                    Execute(init, init_args, 2);
                    if (!HasPendingException()) {
                        SetPendingException(eiie);
                        return false;
                    }
                }
            }
            SetPendingException(cause);
        }
        return false;
    }
    finish_init(DexClass::Status::kInitialized);
    return true;
}

// JIT dispatch

namespace {
std::atomic<uint64_t> g_jit_compiled_methods{0};
std::atomic<uint64_t> g_jit_entries{0};
}  // namespace

uint64_t Interpreter::jit_compiled_methods() { return g_jit_compiled_methods.load(); }
uint64_t Interpreter::jit_entries() { return g_jit_entries.load(); }

bool Interpreter::TryJit(DexFrame* frame, DexValue* out, uint32_t* resume_pc) {
    *resume_pc = 0;
    auto* method = const_cast<DexMethod*>(frame->method());
    if (method == nullptr) return false;

    // Nothing to do when the platform will not let us execute what we write. Checked
    // first and cached inside JitCache, so this costs one load on the common path.
    if (!JitCompiler::IsAvailable()) return false;

    if (method->jit_state == DexMethod::JitState::kRefused) return false;

    if (method->jit_state == DexMethod::JitState::kNotCompiled) {
        // A profile from the previous run turns a hot method into a first-call compile.
        // Without one the threshold decides; it is zero, so a supported method is
        // compiled the first time it runs instead of paying an interpreted warm-up.
        bool compileNow = false;
        const uint32_t checksum =
            method->dex_file != nullptr ? method->dex_file->GetLocationChecksum() : 0;
        if (oat_profile_ != nullptr && checksum != 0) {
            switch (oat_profile_->Lookup(checksum, method->dex_method_index)) {
                case OatFile::MethodState::kHot:
                    compileNow = true;
                    break;
                case OatFile::MethodState::kRefused:
                    // The compiler declined this bytecode last run and the bytecode has
                    // not changed (the checksum matched), so it will decline again.
                    method->jit_state = DexMethod::JitState::kRefused;
                    return false;
                case OatFile::MethodState::kUnknown:
                    break;
            }
        }

        if (!compileNow) {
            // Saturate rather than wrap: a method called four billion times must not
            // fall back below the threshold and be recompiled.
            if (method->call_count < kJitThreshold) {
                ++method->call_count;
                return false;
            }
            compileNow = true;
        }

        std::string reason;
        JitFieldResolver fields;
        fields.resolve = &Interpreter::ResolveFieldForJit;
        fields.string = &Interpreter::ResolveStringForJit;
        fields.static_field = &Interpreter::ResolveStaticFieldForJit;
        fields.type = &Interpreter::ResolveTypeForJit;
        fields.class_object = &Interpreter::ClassObjectForJit;
        fields.is_instance = &JitIsInstance;
        fields.fill_array = &JitFillArray;
        fields.yield_flag = VmLockWaitersWord();
        fields.yield = &VmLockYield;
        fields.context = this;
        JitEntry entry = JitCompiler::Compile(method, &reason, fields);
        if (entry == nullptr) {
            method->jit_state = DexMethod::JitState::kRefused;
            if (oat_profile_ != nullptr && checksum != 0) {
                oat_profile_->Note(checksum, method->dex_method_index,
                                   OatFile::MethodState::kRefused);
            }
            // Once per method, and only for methods hot enough to be worth compiling:
            // this names the opcode to implement next, which is the only actionable
            // output the JIT produces.
#ifdef KUDROID_DEBUG_JIT
            std::fprintf(stderr, "[KuART][JIT] not compiled: %s.%s (%s)\n",
                         method->declaring_class != nullptr
                             ? method->declaring_class->PrettyName().c_str()
                             : "?",
                         method->name != nullptr ? method->name : "?", reason.c_str());
#endif
            return false;
        }
        method->jit_code = reinterpret_cast<void*>(entry);
        method->jit_state = DexMethod::JitState::kCompiled;
        g_jit_compiled_methods.fetch_add(1);
        if (oat_profile_ != nullptr && checksum != 0) {
            oat_profile_->Note(checksum, method->dex_method_index,
                               OatFile::MethodState::kHot);
        }
        std::fprintf(stderr, "[KuART][JIT] compiled %s.%s\n",
                     method->declaring_class != nullptr
                         ? method->declaring_class->PrettyName().c_str()
                         : "?",
                     method->name != nullptr ? method->name : "?");
    }

    if (method->jit_code == nullptr) return false;

    // Compiled code reads and writes the frame's register array directly, so the frame
    // remains authoritative at every instruction boundary. That is what makes the bail
    // below correct: the interpreter can pick up at any dex_pc and see exactly the state
    // the compiled code left.
    auto entry = reinterpret_cast<JitEntry>(method->jit_code);
    DexValue result;
    uint32_t bail_pc = 0;
    g_jit_entries.fetch_add(1);
    const int32_t rc = entry(frame->registers(), &result, &bail_pc);
    if (rc >= 0) {
        *out = result;
        return true;
    }
    *resume_pc = bail_pc;
    return false;
}

DexValue Interpreter::ExecuteFrame(DexFrame* frame) {
    const DexMethod* method = frame->method();
    art::CodeItemDataAccessor accessor(*method->dex_file, method->code_item);

    // Compiled code first, if this method has any. A bail sets the dex_pc the
    // interpreter should continue from - compiled code and the interpreter share the
    // frame's register array, so resuming mid-method needs no state transfer.
    {
        DexValue jitResult;
        uint32_t resume_pc = 0;
        if (TryJit(frame, &jitResult, &resume_pc)) return jitResult;
        if (resume_pc != 0) frame->set_dex_pc(resume_pc);
    }

    auto& tls = Tls();
    for (;;) {
        const DexValue result = RunBytecode(frame, accessor);
        if (tls.pending_exception == nullptr) return result;

        // Exception thrown at frame->dex_pc(); if this method has an overlay handler
        // That place is captured here, otherwise transmitted to the caller.
        uint32_t handler_pc = 0;
        if (!FindCatchHandler(accessor, method, frame->dex_pc(), &handler_pc)) return result;

        TraceJavaException("CATCH", tls.pending_exception, method, frame->dex_pc());
        frame->set_caught_exception(tls.pending_exception);
        tls.pending_exception = nullptr;
        tls.pending_exception_trace.clear();
        frame->set_dex_pc(handler_pc);
    }
}

// Report uncaught exceptions exiting to native code with their trace and cause chain.
void Interpreter::ReportUncaughtException() {
    auto& tls = Tls();
    DexObject* ex = tls.pending_exception;
    if (ex == nullptr) return;
    std::fprintf(stderr, "[KuART][EXCEPTION] 💥 uncaught: %s\n", tls.last_error.c_str());

    auto read_message = [](DexObject* obj) -> const char* {
        if (obj == nullptr || obj->clazz == nullptr) return nullptr;
        DexField* f_msg = obj->clazz->FindInstanceField("message", "Ljava/lang/String;");
        if (f_msg == nullptr) return nullptr;
        DexObject* msg_obj = obj->GetField<DexObject*>(f_msg->offset_or_slot);
        if (msg_obj == nullptr || msg_obj->clazz == nullptr ||
            msg_obj->clazz->descriptor == nullptr ||
            std::strcmp(msg_obj->clazz->descriptor, "Ljava/lang/String;") != 0) {
            return nullptr;
        }
        const char* utf8 = reinterpret_cast<DexString*>(msg_obj)->utf8;
        return (utf8 != nullptr && utf8[0] != '\0') ? utf8 : nullptr;
    };

    auto read_trace = [](DexObject* obj) -> std::string {
        if (obj == nullptr || obj->clazz == nullptr) return {};
        DexField* f_bt = obj->clazz->FindInstanceField("backtrace", "Ljava/lang/Object;");
        if (f_bt == nullptr) return {};
        auto* bt = reinterpret_cast<DexArray*>(obj->GetField<DexObject*>(f_bt->offset_or_slot));
        return FormatBacktraceArray(bt);
    };

    if (const char* msg = read_message(ex)) {
        std::fprintf(stderr, "[KuART][EXCEPTION] message: %s\n", msg);
    }
    std::string trace = tls.pending_exception_trace;
    if (trace.empty()) trace = read_trace(ex);
    if (!trace.empty()) std::fputs(trace.c_str(), stderr);

    // Walk Throwable.cause chain so wrapped failures surface their root cause.
    DexObject* cur = ex;
    for (int depth = 0; depth < 8 && cur != nullptr && cur->clazz != nullptr; ++depth) {
        DexField* f_cause = cur->clazz->FindInstanceField("cause", "Ljava/lang/Throwable;");
        if (f_cause == nullptr) break;
        DexObject* cause = cur->GetField<DexObject*>(f_cause->offset_or_slot);
        if (cause == nullptr || cause == cur || cause == ex) break;
        const std::string name = cause->clazz != nullptr ? cause->clazz->PrettyName() : "?";
        if (const char* msg = read_message(cause)) {
            std::fprintf(stderr, "Caused by: %s: %s\n", name.c_str(), msg);
        } else {
            std::fprintf(stderr, "Caused by: %s\n", name.c_str());
        }
        std::string cause_trace = read_trace(cause);
        if (!cause_trace.empty()) std::fputs(cause_trace.c_str(), stderr);
        cur = cause;
    }
}

#include "interpreter/Bytecode.inc"

}  // namespace
}  // namespace
