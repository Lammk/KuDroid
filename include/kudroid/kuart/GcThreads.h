// Registry of threads that run DEX code, for a collector that must find every root.
#ifndef KUDROID_KUART_GCTHREADS_H
#define KUDROID_KUART_GCTHREADS_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace kudroid {
namespace kuart {

class DexObject;

// Callee-saved register slots captured by SpillRegisters.
constexpr size_t kGcSpillWords = 12;

// Per-thread state the collector reads while it holds the VM lock and the registry.
// Each pointer names storage owned by the thread itself; it is published once when
// that storage is created and withdrawn before it is destroyed.
struct GcThreadState {
    // Interpreter state owned by the thread (call stack, pending exception).
    void* interpreter_tls = nullptr;
    // JNI local reference frames and pending exception of the thread.
    const std::vector<std::vector<DexObject*>>* jni_local_frames = nullptr;
    DexObject* const* jni_pending_exception = nullptr;
    // java.lang.Thread object of the thread.
    DexObject* const* thread_object = nullptr;
    // LibCore natives currently running on this thread. They may hold raw object
    // pointers in C++ locals, so no collection may run while any is active.
    // Written only by the owning thread.
    std::atomic<uint32_t> libcore_depth{0};
    // VM lock released in a region that keeps raw object pointers (the default for
    // VmLockRelease). A collection waits until no thread is in such a region.
    std::atomic<uint32_t> unsafe_releases{0};
    // LibCore natives suspended below re-entered bytecode. The thread itself may collect
    // (it scans its own native stack), but a collection on another thread may not, since
    // those frames' C++ locals are invisible to it.
    std::atomic<uint32_t> suspended_libcore{0};
    // Native stack of the thread as [stack_low, stack_high), for conservative scanning;
    // both zero when the platform gave no bounds.
    uintptr_t stack_low = 0;
    uintptr_t stack_high = 0;
    // Objects runtime C++ code keeps across nested Java or allocation (GcHandleScope).
    // Changed only by the owning thread while it holds the VM lock.
    std::vector<DexObject*> handles;
};

namespace GcThreads {

// State for the calling thread, registered on first use and removed at thread exit.
GcThreadState& Current();

// Publish or withdraw (nullptr) root locations of the calling thread.
void PublishInterpreterTls(void* tls);
void PublishJniReferences(const std::vector<std::vector<DexObject*>>* local_frames,
                          DexObject* const* pending_exception);
void PublishThreadObject(DexObject* const* thread_object);

// Stores the calling thread's callee-saved registers in `regs` and returns the stack
// pointer of the caller. A collector scanning its own stack calls this first, then
// scans `regs` and [returned pointer, stack_high) while its frame is still live.
uintptr_t SpillRegisters(uintptr_t (&regs)[kGcSpillWords]);

// Visits every registered thread with the registry locked. Call while holding the VM
// lock, which every thread holds when it changes its interpreter state. `visit` must not
// call into GcThreads or touch runtime thread-local state for the first time.
void ForEach(const std::function<void(const GcThreadState&)>& visit);

// Number of registered threads.
size_t Count();

// The calling thread enters or leaves a VM-lock release that may keep raw object pointers.
void BeginUnsafeRelease();
void EndUnsafeRelease();
uint32_t UnsafeReleaseDepth();
void RestoreUnsafeReleaseDepth(uint32_t depth);

// True when no thread is inside LibCore native code or an unsafe lock release, so a
// collection may start on the calling thread. Other threads with LibCore natives suspended
// below re-entered bytecode also block it. Call while holding the VM lock.
bool AllThreadsAtSafePoints();

}  // namespace GcThreads

// Keeps objects that runtime C++ code holds only in locals alive across nested Java
// execution, allocation or a lock release, as roots of the calling thread. Handles are
// released when the scope closes; scopes nest. Use while holding the VM lock.
class GcHandleScope {
public:
    GcHandleScope();
    ~GcHandleScope();
    GcHandleScope(const GcHandleScope&) = delete;
    GcHandleScope& operator=(const GcHandleScope&) = delete;

    // Registers `object` (null is ignored) and returns it, so a call can be wrapped.
    template <typename T>
    T* Hold(T* object) {
        HoldObject(reinterpret_cast<DexObject*>(object));
        return object;
    }

private:
    void HoldObject(DexObject* object);
    GcThreadState& state_;
    size_t mark_;
};

// Handle-scope depth of the calling thread, saved and restored across a non-local exit.
size_t GcHandleCount();
void RestoreGcHandleCount(size_t count);

// Marks a LibCore native call for the collector's safepoint rules.
class LibCoreScope {
public:
    LibCoreScope();
    ~LibCoreScope();
    LibCoreScope(const LibCoreScope&) = delete;
    LibCoreScope& operator=(const LibCoreScope&) = delete;

private:
    GcThreadState& state_;
};

// Bytecode run from inside a LibCore native (reflection, callbacks) reaches its own
// safepoints: the outer native's depth is set aside for the nested execution, and the
// native keeps what it needs afterwards in handle scopes.
class LibCoreReentryScope {
public:
    LibCoreReentryScope();
    ~LibCoreReentryScope();
    LibCoreReentryScope(const LibCoreReentryScope&) = delete;
    LibCoreReentryScope& operator=(const LibCoreReentryScope&) = delete;

private:
    GcThreadState& state_;
    uint32_t saved_depth_;
    uint32_t saved_suspended_;
};

// LibCore depth of the calling thread, saved before and restored after a non-local
// exit (siglongjmp) that skips the scopes' destructors.
uint32_t LibCoreDepth();
void RestoreLibCoreDepth(uint32_t depth);
uint32_t SuspendedLibCoreDepth();
void RestoreSuspendedLibCoreDepth(uint32_t depth);

}  // namespace kuart
}  // namespace kudroid

#endif  // KUDROID_KUART_GCTHREADS_H
