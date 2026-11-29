// C++ structures replacing java.lang.Class / Field / Method of libcore.





#ifndef KUDROID_KUART_DEXCLASS_H
#define KUDROID_KUART_DEXCLASS_H

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "dex/dex_file.h"
#include "dex/primitive.h"

#include "kudroid/kuart/DexValue.h"

namespace kudroid {
namespace kuart {

class DexClass;

struct DexField {
    const char* name = nullptr;
    const char* type_descriptor = nullptr;
    uint32_t access_flags = 0;
    uint32_t dex_field_index = 0;
    DexClass* declaring_class = nullptr;

    art::Primitive::Type primitive = art::Primitive::kPrimNot;

    // Instance field: byte offset within DexObject payload.
    // Static field: index within static_values array of class.
    uint32_t offset_or_slot = 0;

    bool IsStatic() const { return (access_flags & art::kAccStatic) != 0; }
};

struct DexMethod {
    const char* name = nullptr;
    const char* signature = nullptr;
    uint32_t access_flags = 0;
    uint32_t dex_method_index = 0;
    DexClass* declaring_class = nullptr;

    const art::DexFile* dex_file = nullptr;
    const art::dex::CodeItem* code_item = nullptr;
    const char* shorty = nullptr;

    uint16_t registers_size = 0;
    uint16_t ins_size = 0;   // number of parameter registers (including `this`)
    uint16_t outs_size = 0;

    // Number of DexValue slots occupied by parameters; long/double count as 2.
    uint16_t arg_words = 0;

    // Slot in vtable of declaring class; kInvalidVTableIndex if direct/static/ctor.
    static constexpr uint16_t kInvalidVTableIndex = 0xFFFF;
    uint16_t vtable_index = kInvalidVTableIndex;

    // Linked native function pointer (RegisterNatives or dlsym).
    void* native_fn = nullptr;
    // Cached LibCore dispatch handler (0 = unprobed, -1 = JNI fallback, 1 = cached fn).
    mutable void* libcore_fn = nullptr;
    mutable int8_t libcore_state = 0;

    // ── JIT state ──
    //
    // Kept on the method rather than in a side table because it is read on every call:
    // a hash lookup per invoke would cost more than the counter saves. Plain integers,
    // not atomics — a race loses or double-counts a call, which delays or duplicates one
    // compile attempt and cannot corrupt anything. Making them atomic would put a memory
    // barrier on the hottest path in the interpreter to protect a heuristic.
    uint32_t call_count = 0;
    // Cache the name-based telemetry decision; shallow calls always trace.
    mutable uint8_t telemetry_kind = 0;

    // Bodies that run without a frame (empty, field getter, field setter), classified on
    // first use by the interpreter. 0 = not classified yet.
    mutable uint8_t trivial_kind = 0;
    mutable uint8_t trivial_opcode = 0;
    mutable DexField* trivial_field = nullptr;

    // Compiled entry point, or null. `jit_state` distinguishes "not tried yet" from
    // "tried and refused", so a method the compiler declined is not re-attempted on
    // every call — the refusal is a property of the bytecode and will not change.
    void* jit_code = nullptr;
    enum class JitState : uint8_t {
        kNotCompiled = 0,
        kCompiled = 1,
        kRefused = 2,
    };
    JitState jit_state = JitState::kNotCompiled;

    bool IsStatic() const { return (access_flags & art::kAccStatic) != 0; }
    bool IsNative() const { return (access_flags & art::kAccNative) != 0; }
    bool IsAbstract() const { return (access_flags & art::kAccAbstract) != 0; }
    bool IsConstructor() const { return (access_flags & art::kAccConstructor) != 0; }
    bool IsDirect() const {
        return (access_flags & (art::kAccStatic | art::kAccPrivate)) != 0 || IsConstructor();
    }
};

class DexClass {
public:
    enum class Status {
        kNotLoaded,
        kLoaded,       // field/methods parsed from DEX
        kLinked,       // field layout and vtable computed
        kInitializing, // <clinit> currently running on init_tid
        kInitialized,  // <clinit> has executed
        kError,
    };

    const char* descriptor = nullptr;  // "Lcom/foo/Bar;"
    uint32_t access_flags = 0;
    Status status = Status::kNotLoaded;
    uint32_t init_tid = 0;
    // Set by the first EnsureInitialized caller; prevents a second <clinit>.
    std::atomic<bool> initialization_started{false};

    DexClass* superclass = nullptr;
    std::vector<DexClass*> interfaces;

    const art::DexFile* dex_file = nullptr;
    const art::dex::ClassDef* class_def = nullptr;
    uint32_t loader_id = 0;

    std::vector<DexField> static_fields;
    std::vector<DexField> instance_fields;
    std::vector<DexMethod> direct_methods;
    std::vector<DexMethod> virtual_methods;

    // Combined virtual methods of entire inheritance chain; override overwrites parent slot.
    std::vector<DexMethod*> vtable;

    // Static field values indexed by DexField::offset_or_slot.
    std::vector<DexValue> static_values;

    // Total byte size for instance fields, including inherited fields.
    uint32_t object_size = 0;

    // Primitive type (I, J, F...) or array class — no class_def.
    bool is_primitive = false;
    bool is_array = false;
    art::Primitive::Type primitive_type = art::Primitive::kPrimNot;
    DexClass* component_type = nullptr;  // used when is_array == true

    // Synthesised placeholder for a boot-classpath class the runtime does not ship yet.






    bool is_stub = false;

    // Synthesised by Proxy.newProxyInstance: subclasses java.lang.reflect.Proxy and
    // declares the requested interfaces, but has no method bodies of its own.
    //
    // The flag is what tells the interpreter that a call landing on a bodyless
    // method is not a defect but the whole point — it must be forwarded to the
    // instance's InvocationHandler rather than raising AbstractMethodError. Without
    // it, every proxied interface method died with "method without body: run".
    bool is_proxy = false;

    // java.lang.Class instance object, lazily created on first access.
    DexObject* class_object = nullptr;

    bool IsInterface() const { return (access_flags & art::kAccInterface) != 0; }
    bool IsAbstract() const { return (access_flags & art::kAccAbstract) != 0; }

    // Lookup within this class and traverse superclasses.
    DexMethod* FindVirtualMethod(const char* name, const char* signature);
    DexMethod* FindDirectMethod(const char* name, const char* signature);
    DexMethod* FindMethod(const char* name, const char* signature);
    DexField* FindInstanceField(const char* name, const char* type_descriptor);
    DexField* FindStaticField(const char* name, const char* type_descriptor);

    bool IsSubClassOf(const DexClass* other) const;

    // Java-style name ("com.foo.Bar") for logging/exceptions.
    std::string PrettyName() const;
};

}  // namespace
}  // namespace

#endif  // KUDROID_KUART_DEXCLASS_H
