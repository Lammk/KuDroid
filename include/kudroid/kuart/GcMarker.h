// Mark phase of the collector: finds every allocation reachable from the roots, using the
// object space's mark bits. Used on its own as a verification pass (mark-only mode), or
// followed by ObjectSpace::Sweep.
#ifndef KUDROID_KUART_GCMARKER_H
#define KUDROID_KUART_GCMARKER_H

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace kudroid {
namespace kuart {

class DexClassLinker;
class DexJniEnv;
class DexObject;

struct GcMarkStats {
    size_t roots = 0;             // root values offered
    size_t non_object_roots = 0;  // roots that were not object starts (class handles, scalars)
    size_t conservative_words = 0;  // native stack words scanned
    size_t conservative_hits = 0;   // of those, words inside an allocation
    size_t marked_objects = 0;
    size_t marked_raw = 0;        // owned payloads (string bytes)
    size_t marked_bytes = 0;
    size_t live_objects = 0;      // every allocation in the object space
    size_t live_bytes = 0;
    size_t unmarked_objects = 0;  // what a sweep would free
    size_t unmarked_bytes = 0;
    size_t null_class_objects = 0;
    size_t poisoned_reached = 0;  // quarantined objects found reachable again (missed roots)
    bool complete = true;         // false when the mark stack could not grow
};

class GcMarker {
public:
    GcMarker(DexClassLinker* linker, DexJniEnv* jni) : linker_(linker), jni_(jni) {}

    // Starts a cycle in the object space (marks cleared, new objects born marked until the
    // caller's ObjectSpace::EndCycle), then marks from every root: linker roots (statics, class
    // objects, interned strings, annotation cache), interpreter backtrace cache, each
    // registered thread's interpreter state, JNI local frames, pending exceptions, Thread
    // object and handle scope, JNI global, weak-global and pinned tables, the monitor
    // tables, and `native_words` (a conservative scan of native memory, interior pointers
    // included). Call with the VM lock held while every other thread is at a safepoint.
    GcMarkStats MarkAll(const uintptr_t* native_words = nullptr, size_t native_count = 0);

    // Marks from one extra root value; for tests and host roots.
    void MarkFrom(DexObject* value);

    bool IsMarked(const void* allocation) const;

private:
    void Offer(DexObject* value);
    void Drain();
    void ScanObject(DexObject* obj, size_t cell_size);

    DexClassLinker* linker_;
    DexJniEnv* jni_;
    std::vector<std::pair<DexObject*, size_t>> stack_;
    GcMarkStats stats_;
};

}  // namespace kuart
}  // namespace kudroid

#endif  // KUDROID_KUART_GCMARKER_H
