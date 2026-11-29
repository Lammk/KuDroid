#include "kudroid/kuart/GcCollector.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <vector>

#include "kudroid/kuart/DexClassLinker.h"
#include "kudroid/kuart/DexJniEnv.h"
#include "kudroid/kuart/GcMarker.h"
#include "kudroid/kuart/GcThreads.h"
#include "kudroid/kuart/ObjectSpace.h"
#include "kudroid/kuart/VmLock.h"

namespace kudroid {
namespace kuart {
namespace {

// Written by Configure/Detach and read by collections, all under the VM lock.
struct CollectorState {
    DexClassLinker* linker = nullptr;
    DexJniEnv* jni = nullptr;
    GcConfig config;
};

CollectorState& State() {
    static auto* state = new CollectorState();
    return *state;
}

std::atomic<uint8_t> g_mode{static_cast<uint8_t>(GcMode::kOff)};
std::atomic<uint64_t> g_cycles{0};
std::atomic<uint64_t> g_freed_bytes{0};

const char* ModeName(GcMode mode) {
    switch (mode) {
        case GcMode::kOff: return "off";
        case GcMode::kVerify: return "verify";
        case GcMode::kQuarantine: return "quarantine";
        case GcMode::kSweep: return "sweep";
    }
    return "?";
}

size_t MegabytesFromEnvironment(const char* name, size_t fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') return fallback;
    char* end = nullptr;
    const unsigned long long mb = std::strtoull(value, &end, 10);
    if (end == value) return fallback;
    return static_cast<size_t>(mb) << 20;
}

// Copies the calling thread's callee-saved registers and its live stack [sp, stack_high)
// into `words`, then marks with them. Runs in this frame so the copied range belongs to
// callers only; never inlined. Returns false, without marking, when the thread's stack
// bounds are unknown or the stack pointer lies outside them: an unscanned stack could hide
// the only reference to an object.
__attribute__((noinline)) bool MarkWithOwnStack(GcMarker& marker, GcMarkStats* stats) {
    uintptr_t regs[kGcSpillWords] = {};
    const uintptr_t sp = GcThreads::SpillRegisters(regs);
    const GcThreadState& self = GcThreads::Current();
    constexpr uintptr_t kWordMask = ~static_cast<uintptr_t>(sizeof(uintptr_t) - 1);
    if (self.stack_low == 0 || self.stack_high == 0 || sp < self.stack_low || sp >= self.stack_high) {
        return false;
    }
    std::vector<uintptr_t> words(regs, regs + kGcSpillWords);
    const auto* first = reinterpret_cast<const uintptr_t*>(sp & kWordMask);
    const auto* last = reinterpret_cast<const uintptr_t*>(self.stack_high & kWordMask);
    words.insert(words.end(), first, last);
    *stats = marker.MarkAll(words.data(), words.size());
    return true;
}

GcCycleStats RunCycle(CollectorState& state) {
    GcCycleStats cycle;
    if (state.linker == nullptr || state.config.mode == GcMode::kOff) return cycle;
    if (!GcThreads::AllThreadsAtSafePoints()) return cycle;
    const auto start = std::chrono::steady_clock::now();
    ObjectSpace& space = state.linker->objects();
    GcMarker marker(state.linker, state.jni);
    GcMarkStats mark;
    try {
        if (!MarkWithOwnStack(marker, &mark)) return cycle;
        if (mark.complete && state.config.mode == GcMode::kQuarantine) {
            cycle.quarantined = space.PoisonUnmarked();
        } else if (mark.complete && state.config.mode == GcMode::kSweep) {
            const ObjectSpace::SweepStats swept = space.Sweep(state.config.poison);
            cycle.freed_objects = swept.freed_count;
            cycle.freed_bytes = swept.freed_bytes;
        }
    } catch (const std::bad_alloc&) {
        mark.complete = false;
    }
    space.EndCycle();
    if (!mark.complete) space.ClearMarks();
    cycle.ran = true;
    cycle.marked_objects = mark.marked_objects + mark.marked_raw;
    cycle.marked_bytes = mark.marked_bytes;
    cycle.unmarked_objects = mark.unmarked_objects;
    cycle.unmarked_bytes = mark.unmarked_bytes;
    cycle.stack_words = mark.conservative_words;
    cycle.stack_hits = mark.conservative_hits;
    space.ResetCollectionBudget();
    cycle.pause_us = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start).count());
    const uint64_t number = g_cycles.fetch_add(1, std::memory_order_relaxed) + 1;
    g_freed_bytes.fetch_add(cycle.freed_bytes, std::memory_order_relaxed);
    if (state.config.log) {
        char line[512];
        std::snprintf(line, sizeof(line),
                      "gc cycle=%llu mode=%s complete=%d pause_us=%llu marked=%zu (%zu KB) "
                      "unmarked=%zu (%zu KB) freed=%zu (%zu KB) quarantined=%zu stack_words=%zu "
                      "stack_hits=%zu poisoned_reached=%zu null_class=%zu heap=%zu KB",
                      static_cast<unsigned long long>(number), ModeName(state.config.mode),
                      mark.complete ? 1 : 0, static_cast<unsigned long long>(cycle.pause_us),
                      cycle.marked_objects, cycle.marked_bytes / 1024, cycle.unmarked_objects,
                      cycle.unmarked_bytes / 1024, cycle.freed_objects, cycle.freed_bytes / 1024,
                      cycle.quarantined, cycle.stack_words, cycle.stack_hits, mark.poisoned_reached,
                      mark.null_class_objects, space.BytesInUse() / 1024);
        kudroid_persistent_breadcrumb(line);
        std::fprintf(stderr, "[KuART][GC] %s\n", line);
    }
    return cycle;
}

}  // namespace

GcConfig GcCollector::ConfigFromEnvironment() {
    GcConfig config;
    if (const char* mode = std::getenv("KUDROID_GC"); mode != nullptr) {
        if (std::strcmp(mode, "verify") == 0) config.mode = GcMode::kVerify;
        else if (std::strcmp(mode, "quarantine") == 0) config.mode = GcMode::kQuarantine;
        else if (std::strcmp(mode, "sweep") == 0) config.mode = GcMode::kSweep;
    }
    config.budget_bytes = MegabytesFromEnvironment("KUDROID_GC_BUDGET_MB", config.budget_bytes);
    config.floor_bytes = MegabytesFromEnvironment("KUDROID_GC_FLOOR_MB", config.floor_bytes);
    if (const char* stress = std::getenv("KUDROID_GC_STRESS"); stress != nullptr) {
        config.stress = static_cast<uint32_t>(std::strtoul(stress, nullptr, 10));
    }
    if (const char* poison = std::getenv("KUDROID_GC_POISON"); poison != nullptr) {
        config.poison = poison[0] == '1';
    }
    return config;
}

void GcCollector::Configure(DexClassLinker* linker, DexJniEnv* jni, const GcConfig& config) {
    // Collections read this state under the VM lock.
    VmLockGuard vm_lock;
    CollectorState& state = State();
    state.linker = linker;
    state.jni = jni;
    state.config = config;
    g_cycles.store(0, std::memory_order_relaxed);
    g_freed_bytes.store(0, std::memory_order_relaxed);
    g_mode.store(static_cast<uint8_t>(linker != nullptr ? config.mode : GcMode::kOff),
                 std::memory_order_relaxed);
    if (linker == nullptr) return;
    if (config.mode == GcMode::kOff) {
        linker->objects().SetCollectionPolicy(0, 0, 0);
    } else {
        linker->objects().SetCollectionPolicy(config.budget_bytes, config.floor_bytes, config.stress);
    }
    if (config.mode != GcMode::kOff) {
        char line[256];
        std::snprintf(line, sizeof(line), "gc config mode=%s budget_mb=%zu floor_mb=%zu stress=%u poison=%d",
                      ModeName(config.mode), config.budget_bytes >> 20, config.floor_bytes >> 20,
                      config.stress, config.poison ? 1 : 0);
        kudroid_persistent_breadcrumb(line);
        std::fprintf(stderr, "[KuART][GC] %s\n", line);
    }
}

void GcCollector::Detach(DexClassLinker* linker) {
    VmLockGuard vm_lock;
    CollectorState& state = State();
    if (state.linker != linker) return;
    g_mode.store(static_cast<uint8_t>(GcMode::kOff), std::memory_order_relaxed);
    state.linker = nullptr;
    state.jni = nullptr;
    state.config = GcConfig{};
}

GcMode GcCollector::Mode() { return static_cast<GcMode>(g_mode.load(std::memory_order_relaxed)); }

bool GcCollector::Pending() {
    if (g_mode.load(std::memory_order_relaxed) == static_cast<uint8_t>(GcMode::kOff)) return false;
    DexClassLinker* linker = State().linker;
    return linker != nullptr && linker->objects().CollectionRequested();
}

void GcCollector::CollectAtSafepoint() {
    if (VmLockDepth() != 1 || !Pending()) return;
    CollectorState& state = State();
    const GcCycleStats cycle = RunCycle(state);
    if (!cycle.ran && state.linker != nullptr) {
        // Some thread holds raw pointers right now; ask again after a little more allocation.
        state.linker->objects().DeferCollectionRequest(
            state.config.stress != 0 ? state.config.stress : (1u << 20));
    }
}

GcCycleStats GcCollector::CollectNow() {
    if (VmLockDepth() != 1) return GcCycleStats{};
    return RunCycle(State());
}

uint64_t GcCollector::Cycles() { return g_cycles.load(std::memory_order_relaxed); }

uint64_t GcCollector::TotalFreedBytes() { return g_freed_bytes.load(std::memory_order_relaxed); }

}  // namespace kuart
}  // namespace kudroid
