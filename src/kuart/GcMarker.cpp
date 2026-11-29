#include "kudroid/kuart/GcMarker.h"

#include <cstring>
#include <new>

#include "kudroid/kuart/DexClassLinker.h"
#include "kudroid/kuart/DexJniEnv.h"
#include "kudroid/kuart/DexString.h"
#include "kudroid/kuart/GcThreads.h"
#include "kudroid/kuart/Interpreter.h"
#include "kudroid/kuart/ObjectSpace.h"
#include "kudroid/kuart/VmLock.h"

namespace kudroid {
namespace kuart {

void GcMarker::Offer(DexObject* value) {
    if (value == nullptr) return;
    ++stats_.roots;
    size_t size = 0;
    ObjectSpace::Kind kind = ObjectSpace::Kind::kRaw;
    const ObjectSpace::MarkResult result = linker_->objects().MarkStart(value, &size, &kind);
    if (result == ObjectSpace::MarkResult::kNotAllocation) {
        // A registered class handle stands for its Class object.
        if (linker_->IsRegisteredClass(reinterpret_cast<const DexClass*>(value))) {
            DexObject* class_object = reinterpret_cast<const DexClass*>(value)->class_object;
            if (class_object != nullptr) Offer(class_object);
            return;
        }
        ++stats_.non_object_roots;
        return;
    }
    if (result == ObjectSpace::MarkResult::kAlreadyMarked) return;
    stats_.marked_bytes += size;
    if (kind == ObjectSpace::Kind::kRaw) {
        ++stats_.marked_raw;
        return;
    }
    ++stats_.marked_objects;
    try {
        stack_.emplace_back(value, size);
    } catch (const std::bad_alloc&) {
        stats_.complete = false;
    }
}

void GcMarker::MarkFrom(DexObject* value) {
    Offer(value);
    Drain();
}

bool GcMarker::IsMarked(const void* allocation) const {
    return linker_ != nullptr && linker_->objects().IsMarked(allocation);
}

void GcMarker::Drain() {
    while (!stack_.empty()) {
        const std::pair<DexObject*, size_t> top = stack_.back();
        stack_.pop_back();
        ScanObject(top.first, top.second);
    }
}

// Reads every reference slot of `obj`, bounded by the allocation's usable size.
void GcMarker::ScanObject(DexObject* obj, size_t cell_size) {
    const auto read = [&](size_t offset) -> DexObject* {
        if (offset + sizeof(DexObject*) > cell_size) return nullptr;
        DexObject* value = nullptr;
        std::memcpy(&value, reinterpret_cast<const uint8_t*>(obj) + offset, sizeof(value));
        return value;
    };
    const DexClass* klass = obj->clazz;
    if (reinterpret_cast<uintptr_t>(klass) == ObjectSpace::kPoisonWord) {
        // A quarantined object is referenced again: some root was missed when it was collected.
        ++stats_.poisoned_reached;
        return;
    }
    if (klass == nullptr || !linker_->IsRegisteredClass(klass)) {
        // Unknown layout (allocated before its class linked): scan every word.
        ++stats_.null_class_objects;
        for (size_t offset = sizeof(DexObject); offset + sizeof(DexObject*) <= cell_size; offset += 8) {
            Offer(read(offset));
        }
        return;
    }
    if (klass->class_object != nullptr) Offer(klass->class_object);
    if (klass->is_array) {
        const auto* array = static_cast<const DexArray*>(obj);
        const DexClass* component = klass->component_type;
        if (component != nullptr && component->is_primitive) return;
        const size_t length = array->length > 0 ? static_cast<size_t>(array->length) : 0;
        for (size_t i = 0; i < length; ++i) Offer(read(sizeof(DexArray) + i * sizeof(DexObject*)));
        return;
    }
    if (klass->descriptor != nullptr && std::strcmp(klass->descriptor, "Ljava/lang/String;") == 0) {
        // The text is an owned raw allocation, not a Java field.
        const auto* str = static_cast<const DexString*>(obj);
        Offer(reinterpret_cast<DexObject*>(const_cast<char*>(str->utf8)));
    }
    // Class objects point at metadata (`represented`), which is never followed.
    for (const DexClass* c = klass; c != nullptr; c = c->superclass) {
        for (const DexField& field : c->instance_fields) {
            if (field.primitive != art::Primitive::kPrimNot) continue;
            Offer(read(sizeof(DexObject) + field.offset_or_slot));
        }
    }
}

namespace {
void OfferMonitor(DexObject* value, void* context) {
    static_cast<std::vector<DexObject*>*>(context)->push_back(value);
}
}  // namespace

GcMarkStats GcMarker::MarkAll(const uintptr_t* native_words, size_t native_count) {
    stack_.clear();
    stats_ = GcMarkStats{};
    if (linker_ == nullptr) return stats_;
    // Objects allocated from here until EndCycle are born marked.
    linker_->objects().BeginCycle();

    // Native memory is scanned conservatively: any word inside an allocation keeps it.
    if (native_words != nullptr && native_count != 0) {
        std::vector<void*> hits;
        linker_->objects().FindAllContaining(native_words, native_count, &hits);
        stats_.conservative_words = native_count;
        stats_.conservative_hits = hits.size();
        for (void* hit : hits) {
            // A stale word may still point at a quarantined object; that proves nothing.
            uintptr_t first = 0;
            std::memcpy(&first, hit, sizeof(first));
            if (first == ObjectSpace::kPoisonWord) continue;
            Offer(static_cast<DexObject*>(hit));
        }
    }

    linker_->VisitRoots([&](DexObject* value) { Offer(value); });
    Interpreter::VisitBacktraceRoots([&](DexObject* value) { Offer(value); });
    if (jni_ != nullptr) {
        jni_->ForEachGlobalRef([&](DexObject* value) { Offer(value); });
        jni_->ForEachWeakGlobalRef([&](DexObject* value) { Offer(value); });
        jni_->ForEachPinnedArray([&](DexObject* value) { Offer(value); });
    }
    std::vector<DexObject*> monitor_roots;
    Monitor::VisitRoots(&OfferMonitor, &monitor_roots);
    for (DexObject* value : monitor_roots) Offer(value);

    std::vector<DexObject*> thread_roots;
    GcThreads::ForEach([&](const GcThreadState& state) {
        Interpreter::VisitThreadRoots(state.interpreter_tls,
                                      [&](DexObject* value) { thread_roots.push_back(value); });
        if (state.jni_local_frames != nullptr) {
            for (const auto& frame : *state.jni_local_frames) {
                thread_roots.insert(thread_roots.end(), frame.begin(), frame.end());
            }
        }
        if (state.jni_pending_exception != nullptr) thread_roots.push_back(*state.jni_pending_exception);
        if (state.thread_object != nullptr) thread_roots.push_back(*state.thread_object);
        thread_roots.insert(thread_roots.end(), state.handles.begin(), state.handles.end());
    });
    for (DexObject* value : thread_roots) Offer(value);
    Drain();

    linker_->objects().ForEachWithMark([&](void*, size_t size, ObjectSpace::Kind, bool marked) {
        ++stats_.live_objects;
        stats_.live_bytes += size;
        if (!marked) {
            ++stats_.unmarked_objects;
            stats_.unmarked_bytes += size;
        }
    });
    return stats_;
}

}  // namespace kuart
}  // namespace kudroid
