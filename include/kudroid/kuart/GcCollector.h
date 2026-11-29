// Runs garbage collections at safepoints: decides whether one may start, scans the
// collecting thread's own native stack, marks, and then verifies, quarantines or sweeps.
#ifndef KUDROID_KUART_GCCOLLECTOR_H
#define KUDROID_KUART_GCCOLLECTOR_H

#include <cstddef>
#include <cstdint>

namespace kudroid {
namespace kuart {

class DexClassLinker;
class DexJniEnv;

enum class GcMode : uint8_t {
    kOff = 0,         // no request is ever raised
    kVerify = 1,      // mark and report what a sweep would free; nothing changes
    kQuarantine = 2,  // also poison unreachable objects in place and never reuse them
    kSweep = 3,       // free unreachable objects
};

struct GcConfig {
    GcMode mode = GcMode::kOff;
    size_t budget_bytes = 64u << 20;  // allocation between collections
    size_t floor_bytes = 256u << 20;  // no collection below this heap size
    uint32_t stress = 0;              // when non-zero: collect every N allocations, no floor
    bool poison = false;              // sweep fills freed cells instead of zeroing them
    bool log = true;                  // one breadcrumb line per collection
};

struct GcCycleStats {
    size_t marked_objects = 0;
    size_t marked_bytes = 0;
    size_t unmarked_objects = 0;
    size_t unmarked_bytes = 0;
    size_t freed_objects = 0;
    size_t freed_bytes = 0;
    size_t quarantined = 0;
    size_t stack_words = 0;
    size_t stack_hits = 0;
    uint64_t pause_us = 0;
    bool ran = false;
};

namespace GcCollector {

// Reads KUDROID_GC (off|verify|quarantine|sweep), KUDROID_GC_BUDGET_MB, KUDROID_GC_FLOOR_MB,
// KUDROID_GC_STRESS and KUDROID_GC_POISON. Unset variables keep the defaults above.
GcConfig ConfigFromEnvironment();

// Applies `config` to `linker`'s object space and remembers it for later cycles.
void Configure(DexClassLinker* linker, DexJniEnv* jni, const GcConfig& config);
// Forgets the linker and JNI environment (runtime teardown).
void Detach(DexClassLinker* linker);
GcMode Mode();

// True when a collection has been requested and may be attempted.
bool Pending();

// Runs a requested collection if every thread is at a safepoint; otherwise defers the
// request. Call while holding the VM lock (depth 1) at a bytecode instruction boundary,
// with every live object of the caller in its frame registers.
void CollectAtSafepoint();

// Runs one collection now in the configured mode (tests and explicit requests). Same
// preconditions as CollectAtSafepoint; returns ran=false when a thread is not at a safepoint.
GcCycleStats CollectNow();

// Totals since Configure.
uint64_t Cycles();
uint64_t TotalFreedBytes();

}  // namespace GcCollector
}  // namespace kuart
}  // namespace kudroid

#endif  // KUDROID_KUART_GCCOLLECTOR_H
