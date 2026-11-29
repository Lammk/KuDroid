#include "kudroid/kuart/DexClass.h"

#include <algorithm>
#include <atomic>
#include <cstring>

namespace kudroid {
namespace kuart {

extern std::atomic<uint64_t> g_fastVirtualGeneration;

namespace {

constexpr size_t kSubClassCacheSlots = 512;
struct SubClassCacheSlot {
    const DexClass* sub = nullptr;
    const DexClass* super = nullptr;
    bool result = false;
};
struct SubClassTlsCache {
    uint64_t generation = 0;
    SubClassCacheSlot slots[kSubClassCacheSlots];
};
thread_local SubClassTlsCache t_subclass_cache;

bool NameAndSigMatch(const DexMethod& m, const char* name, const char* signature) {
    if (std::strcmp(m.name, name) != 0) return false;
    return signature == nullptr || std::strcmp(m.signature, signature) == 0;
}

bool FieldMatch(const DexField& f, const char* name, const char* type_descriptor) {
    if (std::strcmp(f.name, name) != 0) return false;
    return type_descriptor == nullptr || std::strcmp(f.type_descriptor, type_descriptor) == 0;
}

// Find the most specific concrete default and an abstract fallback.
// Both are needed: resolution may legitimately return an abstract declaration.
void FindInterfaceMethod(DexClass* klass, const char* name, const char* signature,
                         DexMethod** best_default, DexMethod** best_abstract) {
    if (klass == nullptr) return;

    // Walk the whole interface graph, not just the direct list: a default may be declared
    // on a grandparent interface.
    for (DexClass* k = klass; k != nullptr; k = k->superclass) {
        for (DexClass* iface : k->interfaces) {
            if (iface == nullptr) continue;

            // The interface's own declaration first, so a sub-interface that overrides a
            // default is considered before the one it overrides.
            DexMethod* declared = nullptr;
            for (DexMethod& m : iface->virtual_methods) {
                if (NameAndSigMatch(m, name, signature)) { declared = &m; break; }
            }

            if (declared != nullptr && !declared->IsAbstract()) {
                if (*best_default == nullptr) {
                    *best_default = declared;
                } else {
                    // Prefer the more specific declaring interface. IsSubClassOf covers
                    // interface extension, so I extends J makes I's version win.
                    DexClass* best_owner = (*best_default)->declaring_class;
                    DexClass* cand_owner = declared->declaring_class;
                    if (cand_owner != nullptr && best_owner != nullptr &&
                        cand_owner != best_owner && cand_owner->IsSubClassOf(best_owner)) {
                        *best_default = declared;
                    }
                }
            } else if (declared != nullptr && *best_abstract == nullptr) {
                // Remembered, not returned yet: a default further up the graph still wins.
                *best_abstract = declared;
            }

// Recurse even after a declaration; a default may sit above an abstract one.
            FindInterfaceMethod(iface, name, signature, best_default, best_abstract);
        }
    }
}

}  // namespace

// Resolution per JVMS 5.4.3.3 and 5.4.6.
// Precedence: class concrete, interface default, class abstract, interface abstract.
DexMethod* DexClass::FindVirtualMethod(const char* name, const char* signature) {
    DexMethod* abstract_in_chain = nullptr;

    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexMethod& m : k->virtual_methods) {
            if (!NameAndSigMatch(m, name, signature)) continue;
            if (!m.IsAbstract()) return &m;  // rank 1
            // Keep the FIRST abstract match: it is the most derived declaration, and the
            // one whose name belongs in an AbstractMethodError.
            if (abstract_in_chain == nullptr) abstract_in_chain = &m;
        }
    }

    DexMethod* interface_default = nullptr;
    DexMethod* abstract_in_interface = nullptr;
    FindInterfaceMethod(this, name, signature, &interface_default, &abstract_in_interface);

    if (interface_default != nullptr) return interface_default;  // rank 2
    if (abstract_in_chain != nullptr) return abstract_in_chain;  // rank 3
    return abstract_in_interface;                                // rank 4
}

DexMethod* DexClass::FindDirectMethod(const char* name, const char* signature) {
    // Constructors and class initializers are never inherited from superclasses.
    const bool non_inherited =
        name != nullptr &&
        (std::strcmp(name, "<init>") == 0 || std::strcmp(name, "<clinit>") == 0);
    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexMethod& m : k->direct_methods) {
            if (NameAndSigMatch(m, name, signature)) return &m;
        }
        if (non_inherited) break;
    }
    return nullptr;
}

DexMethod* DexClass::FindMethod(const char* name, const char* signature) {
    // Search each declaring class before considering its ancestors.
    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexMethod& method : k->direct_methods) {
            if (NameAndSigMatch(method, name, signature)) return &method;
        }
        for (DexMethod& method : k->virtual_methods) {
            if (NameAndSigMatch(method, name, signature)) return &method;
        }
    }
    return FindVirtualMethod(name, signature);
}

DexField* DexClass::FindInstanceField(const char* name, const char* type_descriptor) {
    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexField& f : k->instance_fields) {
            if (FieldMatch(f, name, type_descriptor)) return &f;
        }
    }
    return nullptr;
}

DexField* DexClass::FindStaticField(const char* name, const char* type_descriptor) {
    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexField& f : k->static_fields) {
            if (FieldMatch(f, name, type_descriptor)) return &f;
        }
    }
    // The static field declared in the interface is also visible from the child class.
    for (DexClass* k = this; k != nullptr; k = k->superclass) {
        for (DexClass* iface : k->interfaces) {
            if (iface == nullptr) continue;
            if (DexField* f = iface->FindStaticField(name, type_descriptor)) return f;
        }
    }
    return nullptr;
}

bool DexClass::IsSubClassOf(const DexClass* other) const {
    if (other == nullptr) return false;
    if (this == other || superclass == other) return true;

    const uint64_t gen = g_fastVirtualGeneration.load(std::memory_order_relaxed);
    if (t_subclass_cache.generation != gen) {
        std::fill_n(t_subclass_cache.slots, kSubClassCacheSlots, SubClassCacheSlot{});
        t_subclass_cache.generation = gen;
    }
    const size_t slot_idx = ((reinterpret_cast<uintptr_t>(this) >> 4) ^
                             (reinterpret_cast<uintptr_t>(other) * 31u)) %
                            kSubClassCacheSlots;
    SubClassCacheSlot& cached = t_subclass_cache.slots[slot_idx];
    if (cached.sub == this && cached.super == other) return cached.result;

    auto remember = [&](bool res) {
        cached = SubClassCacheSlot{this, other, res};
        return res;
    };

    // java.lang.Object is the universal superclass of all reference types and arrays.
    if (!is_primitive && other->descriptor != nullptr &&
        other->descriptor[0] == 'L' &&
        std::strcmp(other->descriptor, "Ljava/lang/Object;") == 0) {
        return remember(true);
    }

    // Arrays implement Cloneable & Serializable, and are covariant for reference components.
    if (is_array) {
        if (other->descriptor != nullptr &&
            (std::strcmp(other->descriptor, "Ljava/lang/Cloneable;") == 0 ||
             std::strcmp(other->descriptor, "Ljava/io/Serializable;") == 0)) {
            return remember(true);
        }
        if (other->is_array) {
            // Any reference array (object array or multi-dim array) is a subtype of Object[]
            if (other->descriptor != nullptr && std::strcmp(other->descriptor, "[Ljava/lang/Object;") == 0) {
                if (descriptor != nullptr && (descriptor[1] == 'L' || descriptor[1] == '[')) {
                    return remember(true);
                }
            }
            if (component_type != nullptr && other->component_type != nullptr) {
                if (component_type->is_primitive || other->component_type->is_primitive) {
                    return remember(component_type == other->component_type);
                }
                return remember(component_type->IsSubClassOf(other->component_type));
            }
            if (descriptor != nullptr && other->descriptor != nullptr) {
                return remember(std::strcmp(descriptor, other->descriptor) == 0);
            }
            return remember(false);
        }
        return remember(false);
    }

    for (const DexClass* k = this; k != nullptr; k = k->superclass) {
        if (k == other) return remember(true);
        // Concrete class ancestry cannot pass through an interface.
        if (!other->IsInterface() && !other->is_stub) continue;
        for (const DexClass* iface : k->interfaces) {
            if (iface != nullptr && iface->IsSubClassOf(other)) return remember(true);
        }
    }
    return remember(false);
}

std::string DexClass::PrettyName() const {
    if (descriptor == nullptr) return "<null>";
    const size_t len = std::strlen(descriptor);
    // "Lcom/foo/Bar;" -> "com.foo.Bar"
    if (len >= 2 && descriptor[0] == 'L' && descriptor[len - 1] == ';') {
        std::string out(descriptor + 1, len - 2);
        for (char& c : out) {
            if (c == '/') c = '.';
        }
        return out;
    }
    return descriptor;
}

}  // namespace
}  // namespace
