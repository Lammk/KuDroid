#include "kudroid/kuart/GcThreads.h"

#include <mutex>
#include <unordered_set>

#include "kudroid/debug/FrameWalk.h"

extern "C" void* kudroid_gc_spill_registers(uintptr_t* out);

namespace kudroid {
namespace kuart {

namespace {

std::mutex& RegistryMutex() {
    static std::mutex* mutex = new std::mutex();
    return *mutex;
}

std::unordered_set<GcThreadState*>& Registry() {
    static auto* registry = new std::unordered_set<GcThreadState*>();
    return *registry;
}

// Owns the calling thread's state and removes it from the registry at thread exit.
// Thread-local storage that publishes itself here is constructed after this entry, so
// it is destroyed (and withdrawn) before the entry goes away.
struct ThreadEntry {
    GcThreadState state;
    ThreadEntry() {
        const StackBounds bounds = query_thread_stack_bounds();
        if (bounds.valid) {
            state.stack_low = bounds.low;
            state.stack_high = bounds.high;
        }
        std::lock_guard<std::mutex> lock(RegistryMutex());
        Registry().insert(&state);
    }
    ~ThreadEntry() {
        std::lock_guard<std::mutex> lock(RegistryMutex());
        Registry().erase(&state);
    }
};

thread_local ThreadEntry t_entry;

}  // namespace

GcThreadState& GcThreads::Current() { return t_entry.state; }

void GcThreads::PublishInterpreterTls(void* tls) {
    GcThreadState& state = Current();
    std::lock_guard<std::mutex> lock(RegistryMutex());
    state.interpreter_tls = tls;
}

void GcThreads::PublishJniReferences(const std::vector<std::vector<DexObject*>>* local_frames,
                                     DexObject* const* pending_exception) {
    GcThreadState& state = Current();
    std::lock_guard<std::mutex> lock(RegistryMutex());
    state.jni_local_frames = local_frames;
    state.jni_pending_exception = pending_exception;
}

void GcThreads::PublishThreadObject(DexObject* const* thread_object) {
    GcThreadState& state = Current();
    std::lock_guard<std::mutex> lock(RegistryMutex());
    state.thread_object = thread_object;
}

uintptr_t GcThreads::SpillRegisters(uintptr_t (&regs)[kGcSpillWords]) {
    return reinterpret_cast<uintptr_t>(kudroid_gc_spill_registers(regs));
}

void GcThreads::ForEach(const std::function<void(const GcThreadState&)>& visit) {
    std::lock_guard<std::mutex> lock(RegistryMutex());
    for (const GcThreadState* state : Registry()) visit(*state);
}

// Only the owning thread writes its counters, so a relaxed load and store suffice.
void GcThreads::BeginUnsafeRelease() {
    GcThreadState& state = Current();
    state.unsafe_releases.store(state.unsafe_releases.load(std::memory_order_relaxed) + 1,
                                std::memory_order_relaxed);
}

void GcThreads::EndUnsafeRelease() {
    GcThreadState& state = Current();
    state.unsafe_releases.store(state.unsafe_releases.load(std::memory_order_relaxed) - 1,
                                std::memory_order_relaxed);
}

uint32_t GcThreads::UnsafeReleaseDepth() {
    return Current().unsafe_releases.load(std::memory_order_relaxed);
}

void GcThreads::RestoreUnsafeReleaseDepth(uint32_t depth) {
    Current().unsafe_releases.store(depth, std::memory_order_relaxed);
}

size_t GcThreads::Count() {
    std::lock_guard<std::mutex> lock(RegistryMutex());
    return Registry().size();
}

bool GcThreads::AllThreadsAtSafePoints() {
    const GcThreadState* self = &Current();
    std::lock_guard<std::mutex> lock(RegistryMutex());
    for (const GcThreadState* state : Registry()) {
        if (state->libcore_depth.load(std::memory_order_relaxed) != 0 ||
            state->unsafe_releases.load(std::memory_order_relaxed) != 0) {
            return false;
        }
        if (state != self && state->suspended_libcore.load(std::memory_order_relaxed) != 0) {
            return false;
        }
    }
    return true;
}

// Only the owning thread writes its counters, so a relaxed load and store suffice.
LibCoreScope::LibCoreScope() : state_(GcThreads::Current()) {
    state_.libcore_depth.store(state_.libcore_depth.load(std::memory_order_relaxed) + 1,
                               std::memory_order_relaxed);
}

LibCoreScope::~LibCoreScope() {
    state_.libcore_depth.store(state_.libcore_depth.load(std::memory_order_relaxed) - 1,
                               std::memory_order_relaxed);
}

LibCoreReentryScope::LibCoreReentryScope()
    : state_(GcThreads::Current()),
      saved_depth_(state_.libcore_depth.load(std::memory_order_relaxed)),
      saved_suspended_(state_.suspended_libcore.load(std::memory_order_relaxed)) {
    state_.suspended_libcore.store(saved_suspended_ + saved_depth_, std::memory_order_relaxed);
    state_.libcore_depth.store(0, std::memory_order_relaxed);
}

LibCoreReentryScope::~LibCoreReentryScope() {
    state_.libcore_depth.store(saved_depth_, std::memory_order_relaxed);
    state_.suspended_libcore.store(saved_suspended_, std::memory_order_relaxed);
}

GcHandleScope::GcHandleScope() : state_(GcThreads::Current()), mark_(state_.handles.size()) {}

GcHandleScope::~GcHandleScope() {
    if (state_.handles.size() > mark_) state_.handles.resize(mark_);
}

void GcHandleScope::HoldObject(DexObject* object) {
    if (object != nullptr) state_.handles.push_back(object);
}

size_t GcHandleCount() { return GcThreads::Current().handles.size(); }

void RestoreGcHandleCount(size_t count) {
    auto& handles = GcThreads::Current().handles;
    if (handles.size() > count) handles.resize(count);
}

uint32_t LibCoreDepth() {
    return GcThreads::Current().libcore_depth.load(std::memory_order_relaxed);
}

void RestoreLibCoreDepth(uint32_t depth) {
    GcThreads::Current().libcore_depth.store(depth, std::memory_order_relaxed);
}

uint32_t SuspendedLibCoreDepth() {
    return GcThreads::Current().suspended_libcore.load(std::memory_order_relaxed);
}

void RestoreSuspendedLibCoreDepth(uint32_t depth) {
    GcThreads::Current().suspended_libcore.store(depth, std::memory_order_relaxed);
}

}  // namespace kuart
}  // namespace kudroid
