// Interpret DEX bytecode.



#ifndef KUDROID_KUART_INTERPRETER_H
#define KUDROID_KUART_INTERPRETER_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "dex/code_item_accessors.h"
#include "dex/dex_instruction.h"

#include "kudroid/kuart/DexClass.h"
#include "kudroid/kuart/DexFrame.h"
#include "kudroid/kuart/DexObject.h"
#include "kudroid/kuart/DexValue.h"
#include "kudroid/kuart/JitCompiler.h"
#include "kudroid/kuart/OatFile.h"

namespace kudroid {
namespace kuart {

class DexClassLinker;
class DexJniEnv;

class Interpreter {
public:
    explicit Interpreter(DexClassLinker* linker) : linker_(linker) {}

    // JNIEnv used to invoke native methods.
    void set_jni_env(DexJniEnv* env) { jni_env_ = env; }
    DexJniEnv* jni_env() const { return jni_env_; }

    // Execute `method` with given `args` (long/double occupy ONE DexValue).
    DexValue Execute(const DexMethod* method, const DexValue* args, size_t num_args);

    DexClassLinker* linker() const { return linker_; }

    // Pending exception management.
    bool HasPendingException() const;
    DexObject* pending_exception() const;
    void ClearPendingException();
    void SetPendingException(DexObject* ex);

    // Java stack traces for Throwable.
    //
    // A backtrace is a long[] of (DexMethod*, dex_pc) pairs, innermost frame first,
    // deduplicated per linker: exceptions that repeat from one place cost no extra heap
    // (the heap has no GC). `skip_throwable` drops the leading frames that belong to the
    // exception's own constructor chain, as ART does. Null when over the heap budget.
    DexArray* CaptureBacktrace(bool skip_throwable);
    // StackTraceElement[] for a backtrace from CaptureBacktrace; cached per backtrace.
    DexArray* MaterializeBacktrace(DexArray* backtrace);
    // Give an exception created by native code (no Throwable.<init> ran) its message
    // and the backtrace of the native throw site. No-op if Throwable lacks the fields.
    void InitNativeThrowable(DexObject* exception, const char* message);
    // Drop the backtrace caches; their keys are pointers into a heap that is going away.
    static void ClearBacktraceCaches();

    // References held by a thread's interpreter state (published as
    // GcThreadState::interpreter_tls): pending exception and, for every published frame,
    // its registers, result and caught exception. Registers are untyped, so every slot is
    // offered and the caller decides which values are objects.
    static void VisitThreadRoots(const void* interpreter_tls, const std::function<void(DexObject*)>& visit);
    // Backtrace arrays and their materialised element arrays.
    static void VisitBacktraceRoots(const std::function<void(DexObject*)>& visit);

    // Stack trace captured when the in-flight exception was thrown. Empty when the
    // exception came from native code (JNI Throw) rather than from bytecode.
    const std::string& pending_exception_trace() const;

    const std::string& last_error() const;
    uint64_t instructions_executed() const;
    void set_instruction_limit(uint64_t limit) { instruction_limit_ = limit; }

    // Run <clinit> if class is not yet initialized.
    bool EnsureInitialized(DexClass* klass);

    // Compile hot methods when executable memory is available.






    // Reuse the previous run's profile, and record this run's into it.
    //
    // The gain is on the cold path: without a profile a hot loop must be interpreted
    // through kJitThreshold calls before it is compiled, and that cost is paid again on
    // every launch. Passing null detaches the profile.
    void set_oat_profile(OatFile* profile) { oat_profile_ = profile; }
    OatFile* oat_profile() const { return oat_profile_; }

    // Methods compiled, and calls that entered compiled code, this process.
    static uint64_t jit_compiled_methods();
    static uint64_t jit_entries();

    // Calls before a method is considered worth compiling.
    //
    // Low enough that a loop reaches it during startup, high enough that the thousands
    // of methods called once or twice — class initialisers, getters, framework glue —
    // are never compiled. Compiling those costs more than interpreting them.
    // Compile on first execution. Methods the compiler cannot handle are still
    // interpreted, but no supported method pays an interpretation warm-up first.
    static constexpr uint32_t kJitThreshold = 0;

    // Throw exception by class descriptor.
    void ThrowException(const char* descriptor, const std::string& message);

    // The class whose bytecode is executing, for a native method that has to answer a
    // question about its caller.
    //
    // MethodHandles.lookup() is defined to report the calling class, and libraries act on
    // it: they compare lookupClass() against their own to decide whether the Lookup they
    // hold has the access they need. Returning a placeholder sends them down a fallback
    // path built for a different runtime.
    //
    // A libcore native method is dispatched from InvokeMethod without a frame of its own
    // (LibCoreInvoke is called in place of pushing one), so the top of the Java call stack
    // is already the caller. Null when there is no Java frame — a native downcall from JNI,
    // where there is no calling class to report.
    DexClass* CallerClass() const;

    // Print the pending exception as uncaught, with its stack trace.











    void ReportUncaughtException();

    // One entry of the per-thread Java call stack.
    //
    // The method pointer is recorded alongside the frame rather than read back out
    // of it later. A DexMethod is owned by its DexClass on the linker heap and lives
    // as long as the runtime, whereas a DexFrame lives on the C++ stack only for the
    // duration of one Execute() — so caching the method means a trace can be
    // rendered without dereferencing frame memory that may already be reclaimed.
    // The frame is still needed for dex_pc, which changes as the method runs.
    struct StackSlot {
        const DexMethod* method = nullptr;
        const DexFrame* frame = nullptr;
    };

    // Format the current Java stack from its innermost frame.






    std::string BuildStackTrace() const;

    // Description of the in-flight exception including its stack trace, for callers
    // that have to report an exception they are about to discard (JNI_OnLoad).
    std::string DescribePendingException() const;

    // Per-thread interpreter bookkeeping, for a caller that is about to leave the interpreter by a route that does not unwind the C++ stack.















    struct ThreadState {
        size_t depth = 0;
        size_t frames = 0;
        // Recursion count of this thread inside the global VM lock. Execute() takes
        // it at depth 0 through a RAII guard, which siglongjmp skips just like the
        // others; leaving it held would deadlock every other Java thread.
        int vm_lock_depth = 0;
        DexClassLinker* loader_linker = nullptr;
        uint32_t loader_id = 1;
        // LibCore depth for the collector's safepoint rule; scopes skipped by the jump
        // would otherwise leave it raised for the life of the thread.
        uint32_t libcore_depth = 0;
        uint32_t unsafe_releases = 0;
        size_t handles = 0;
        uint32_t suspended_libcore = 0;
    };
    static ThreadState CaptureThreadState();

    // Drop anything the interpreter accumulated past `state`. Safe to call when
    // nothing leaked: it only ever shrinks.
    static void RestoreThreadState(const ThreadState& state);

private:
    DexValue ExecuteFrame(DexFrame* frame);
    // Fast bytecode-to-bytecode call for invokes from a running frame; see CanInvokeDirect.
    bool CanInvokeDirect(const DexMethod* method) const;
    DexValue InvokeDirect(const DexMethod* method, const DexValue* args, size_t num_args);
    // Frame-less execution of empty methods and plain field getters/setters.
    void ClassifyTrivial(const DexMethod* method);
    static DexField* ResolveFieldForJit(void* context, const DexMethod* method, uint32_t field_idx);
    static DexObject* ResolveStringForJit(void* context, const DexMethod* method, uint32_t string_idx);
    static DexField* ResolveStaticFieldForJit(void* context, const DexMethod* method, uint32_t field_idx);
    static DexClass* ResolveTypeForJit(void* context, const DexMethod* method, uint32_t type_idx);
    static DexObject* ClassObjectForJit(void* context, DexClass* klass);
    bool RunTrivial(const DexMethod* method, const DexValue* args, size_t argc, DexValue* out);
    // Call-site cache hit: enter the remembered target. Returns false on a miss; *ok tells
    // whether the call completed without a pending exception.
    bool TryCachedInvoke(DexFrame* frame, const art::Instruction* inst, bool is_range,
                         bool is_static, bool* ok);
    DexValue RunBytecode(DexFrame* frame, const art::CodeItemDataAccessor& accessor);

    DexClass* ResolveClass(const DexMethod* context, uint32_t type_idx);
    DexField* ResolveField(const DexMethod* context, uint32_t field_idx, bool is_static);
    DexMethod* ResolveMethod(const DexMethod* context, uint32_t method_idx, bool is_static,
                             bool exact_owner = false);

    // Instance-field safety: the object's class must be the field's class or a
    // subclass, and [off, off+width) must lie inside the object. A stale or
    // confused field id otherwise reads/writes arbitrary heap. Throws
    // NoSuchFieldError on violation, returns false.
    bool CheckInstanceField(DexObject* obj, DexField* field, uint32_t width);

    // Name an unimplemented field, once per distinct field, in classes.log and on
    // stderr. Unlike a missing method a field cannot be stubbed — object layout is
    // fixed by LinkClass — so naming it is the only remedy.
    void ReportMissingField(const DexClass* klass, const char* name, const char* type,
                            bool is_static);

    // "iput android.view.inputmethod.EditorInfo.inputType : I" for an exception
    // message. The message used to be the bare opcode name, which identified
    // neither the class nor the field.
    std::string DescribeFieldRef(const DexMethod* context, uint32_t field_idx,
                                 const char* opcode) const;

    // "com.google.androidgamesdk.GameActivity.initializeNativeCode(...)" for a method
    // reference that would not resolve.
    //
    // The message used to be "failed to resolve method index 45364", which is a number
    // only meaningful inside one DEX file — it named neither the class nor the method,
    // so a NoSuchMethodError could not be acted on without disassembling the APK. The
    // reference itself carries all three, so there is no reason to print the index.
    std::string DescribeMethodRef(const DexMethod* context, uint32_t method_idx) const;

    // Record an unresolvable method in classes.log, once per distinct reference.
    //
    // Separate from the auto-stub path: a boot-classpath method gets stubbed and
    // logged as MISSING_FRAMEWORK_METHOD, whereas this covers references that cannot
    // be stubbed at all — an app class whose method is absent, or a method on a class
    // that failed to load. Those are the ones that reach the caller as an exception,
    // and they were reported nowhere.
    void ReportUnresolvableMethod(const DexMethod* context, uint32_t method_idx);

    bool InvokeMethod(DexFrame* frame, const art::Instruction* inst, bool is_range,
                      art::Instruction::Code opcode);

    // Forward a call on a Proxy instance to its InvocationHandler.
    //
    // A synthesised proxy class declares no method bodies (see
    // DexClassLinker::GetOrCreateProxyClass), so any interface method invoked on it
    // resolves to something with no code. Rather than the AbstractMethodError that
    // would be correct for a normal class, the call becomes
    // handler.invoke(proxy, method, args) with the arguments boxed into an Object[],
    // and the boxed result unboxed back to the declared return type.
    //
    // Returns true when the call was handled — including when the handler threw, in
    // which case the pending exception is left set for the caller to propagate.
    bool InvokeProxyMethod(DexObject* proxy, DexMethod* method, const DexValue* args,
                           size_t num_args, DexValue* out);

    // filled-new-array{,/range}: allocate an array and fill it from the argument
    // registers. Result goes to frame->result() (read back by move-result-object)
    // exactly like an invoke, NOT into a destination register. Returns false when
    // an exception was thrown.
    bool FilledNewArray(DexFrame* frame, const art::Instruction* inst, bool is_range);

    bool FindCatchHandler(const art::CodeItemDataAccessor& accessor,
                           const DexMethod* method, uint32_t dex_pc,
                           uint32_t* handler_pc);

    // Run `method` as compiled code if it has any, compiling it when it becomes hot.
    //
    // Returns true when compiled code ran to a return, in which case *out holds the
    // result. Returns false when the method is not compiled, or when compiled code bailed
    // out at an unsupported instruction — in both cases the caller interprets, starting
    // from *resume_pc (0 when nothing ran).
    bool TryJit(DexFrame* frame, DexValue* out, uint32_t* resume_pc);

    static constexpr size_t kMaxCallDepth = 512;

    DexClassLinker* linker_ = nullptr;
    DexJniEnv* jni_env_ = nullptr;
    uint64_t instruction_limit_ = UINT64_MAX;
    OatFile* oat_profile_ = nullptr;
};

// Drop ResolveMethod's stub/missing caches. Called on shutdown: the entries
// are keyed by the dying heap's DexClass* and would use-after-free the next
// app's method table.
void ClearResolveCaches();
// Invalidate thread-local resolutions before a class loader releases its classes.
void ClearFastResolutionCaches();

}  // namespace
}  // namespace

#endif  // KUDROID_KUART_INTERPRETER_H
