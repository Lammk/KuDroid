// JNI function table; all entries delegate via DexJniEnv::FromEnv.
// Handle convention: jobject -> DexObject*, jclass -> DexClass*,
// jmethodID -> DexMethod*, jfieldID -> DexField*.
#include "kudroid/kuart/DexJniEnv.h"
#include "kudroid/kuart/GcThreads.h"
#include "kudroid/kuart/JniLibraryRegistry.h"
#include "kudroid/kuart/VmLock.h"
#include "kudroid/abi/GuestVarargs.h"

#include <cstdlib>
#include <cstring>
#include <algorithm>

#include <atomic>
#include <cstdio>

namespace kudroid {
namespace kuart {

// Namespace nested within anonymous namespace: still internal linkage but with name
// to qualify. Needed because in InitFunctionTable() non-qualified names will match
// member of DexJniEnv (PushLocalFrame, RegisterNatives, NewObjectA...) first.
namespace {
namespace jnifns {

#include "jni/ClassAndException.inc"
#include "jni/CallAndField.inc"
#include "jni/StringAndArray.inc"
#include "jni/ReflectAndVm.inc"
}  // namespace jnifns
}  // namespace

#include "jni/Arm64Trampolines.inc"

// Native code reaches the linker, heap and ref tables through these entries on threads
// that do not hold the VM lock (native calls run with it released), so each non-variadic
// entry takes it for its duration. Variadic entries go through the call trampolines,
// which take it when they enter the interpreter.
template <auto F>
struct LockedEntry;
template <typename R, typename... A, R (JNICALL* F)(A...)>
struct LockedEntry<F> {
    static R JNICALL call(A... args) {
        VmLockGuard guard;
        return F(args...);
    }
};
#define KU_LOCKED(fn) (&LockedEntry<&fn>::call)

void DexJniEnv::InitFunctionTable() {
    // static: table shared by all DexJniEnv, initialized only once.
    static JNINativeInterface_ fns = {};
    static JNIInvokeInterface_ vm_fns = {};
    static bool initialized = false;

    if (!initialized) {
        fns.GetVersion = KU_LOCKED(jnifns::GetVersion);
        fns.DefineClass = KU_LOCKED(jnifns::DefineClass);
        fns.FindClass = KU_LOCKED(jnifns::FindClass);
        fns.FromReflectedMethod = KU_LOCKED(jnifns::FromReflectedMethod);
        fns.FromReflectedField = KU_LOCKED(jnifns::FromReflectedField);
        fns.ToReflectedMethod = KU_LOCKED(jnifns::ToReflectedMethod);
        fns.GetSuperclass = KU_LOCKED(jnifns::GetSuperclass);
        fns.IsAssignableFrom = KU_LOCKED(jnifns::IsAssignableFrom);
        fns.ToReflectedField = KU_LOCKED(jnifns::ToReflectedField);
        fns.Throw = KU_LOCKED(jnifns::Throw);
        fns.ThrowNew = KU_LOCKED(jnifns::ThrowNew);
        fns.ExceptionOccurred = KU_LOCKED(jnifns::ExceptionOccurred);
        fns.ExceptionDescribe = KU_LOCKED(jnifns::ExceptionDescribe);
        fns.ExceptionClear = KU_LOCKED(jnifns::ExceptionClear);
        fns.FatalError = KU_LOCKED(jnifns::FatalError);
        fns.PushLocalFrame = KU_LOCKED(jnifns::PushLocalFrame);
        fns.PopLocalFrame = KU_LOCKED(jnifns::PopLocalFrame);
        fns.NewGlobalRef = KU_LOCKED(jnifns::NewGlobalRef);
        fns.DeleteGlobalRef = KU_LOCKED(jnifns::DeleteGlobalRef);
        fns.DeleteLocalRef = KU_LOCKED(jnifns::DeleteLocalRef);
        fns.IsSameObject = KU_LOCKED(jnifns::IsSameObject);
        fns.NewLocalRef = KU_LOCKED(jnifns::NewLocalRef);
        fns.EnsureLocalCapacity = KU_LOCKED(jnifns::EnsureLocalCapacity);
        fns.AllocObject = KU_LOCKED(jnifns::AllocObject);
        fns.NewObject = jnifns::NewObject;
        fns.NewObjectV = KU_LOCKED(jnifns::NewObjectV);
        fns.NewObjectA = KU_LOCKED(jnifns::NewObjectA);
        fns.GetObjectClass = KU_LOCKED(jnifns::GetObjectClass);
        fns.IsInstanceOf = KU_LOCKED(jnifns::IsInstanceOf);
        fns.GetMethodID = KU_LOCKED(jnifns::GetMethodID);

#define DEXRT_BIND_CALLS(NAME)                                                      \
        fns.Call##NAME##Method = jnifns::Call##NAME##Method;                        \
        fns.Call##NAME##MethodV = KU_LOCKED(jnifns::Call##NAME##MethodV);                      \
        fns.Call##NAME##MethodA = KU_LOCKED(jnifns::Call##NAME##MethodA);                      \
        fns.CallNonvirtual##NAME##Method = jnifns::CallNonvirtual##NAME##Method;     \
        fns.CallNonvirtual##NAME##MethodV = KU_LOCKED(jnifns::CallNonvirtual##NAME##MethodV);   \
        fns.CallNonvirtual##NAME##MethodA = KU_LOCKED(jnifns::CallNonvirtual##NAME##MethodA);   \
        fns.CallStatic##NAME##Method = jnifns::CallStatic##NAME##Method;             \
        fns.CallStatic##NAME##MethodV = KU_LOCKED(jnifns::CallStatic##NAME##MethodV);           \
        fns.CallStatic##NAME##MethodA = KU_LOCKED(jnifns::CallStatic##NAME##MethodA);

        DEXRT_BIND_CALLS(Object)
        DEXRT_BIND_CALLS(Boolean)
        DEXRT_BIND_CALLS(Byte)
        DEXRT_BIND_CALLS(Char)
        DEXRT_BIND_CALLS(Short)
        DEXRT_BIND_CALLS(Int)
        DEXRT_BIND_CALLS(Long)
        DEXRT_BIND_CALLS(Float)
        DEXRT_BIND_CALLS(Double)
        DEXRT_BIND_CALLS(Void)
#undef DEXRT_BIND_CALLS

#if defined(__aarch64__)
        fns.NewObject = reinterpret_cast<jobject (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_new_object_trampoline);

        fns.CallVoidMethod = reinterpret_cast<void (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallObjectMethod = reinterpret_cast<jobject (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_object_trampoline);
        fns.CallBooleanMethod = reinterpret_cast<jboolean (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallByteMethod = reinterpret_cast<jbyte (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallCharMethod = reinterpret_cast<jchar (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallShortMethod = reinterpret_cast<jshort (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallIntMethod = reinterpret_cast<jint (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallLongMethod = reinterpret_cast<jlong (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_trampoline);
        fns.CallFloatMethod = reinterpret_cast<jfloat (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_float_trampoline);
        fns.CallDoubleMethod = reinterpret_cast<jdouble (JNICALL *)(JNIEnv*, jobject, jmethodID, ...)>(kudroid_jni_call_virtual_double_trampoline);

        fns.CallStaticVoidMethod = reinterpret_cast<void (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticObjectMethod = reinterpret_cast<jobject (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_object_trampoline);
        fns.CallStaticBooleanMethod = reinterpret_cast<jboolean (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticByteMethod = reinterpret_cast<jbyte (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticCharMethod = reinterpret_cast<jchar (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticShortMethod = reinterpret_cast<jshort (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticIntMethod = reinterpret_cast<jint (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticLongMethod = reinterpret_cast<jlong (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_trampoline);
        fns.CallStaticFloatMethod = reinterpret_cast<jfloat (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_float_trampoline);
        fns.CallStaticDoubleMethod = reinterpret_cast<jdouble (JNICALL *)(JNIEnv*, jclass, jmethodID, ...)>(kudroid_jni_call_static_double_trampoline);

        fns.CallNonvirtualVoidMethod = reinterpret_cast<void (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualObjectMethod = reinterpret_cast<jobject (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_object_trampoline);
        fns.CallNonvirtualBooleanMethod = reinterpret_cast<jboolean (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualByteMethod = reinterpret_cast<jbyte (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualCharMethod = reinterpret_cast<jchar (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualShortMethod = reinterpret_cast<jshort (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualIntMethod = reinterpret_cast<jint (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualLongMethod = reinterpret_cast<jlong (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_trampoline);
        fns.CallNonvirtualFloatMethod = reinterpret_cast<jfloat (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_float_trampoline);
        fns.CallNonvirtualDoubleMethod = reinterpret_cast<jdouble (JNICALL *)(JNIEnv*, jobject, jclass, jmethodID, ...)>(kudroid_jni_call_nonvirtual_double_trampoline);
#endif

        fns.GetFieldID = KU_LOCKED(jnifns::GetFieldID);
        fns.GetStaticMethodID = KU_LOCKED(jnifns::GetStaticMethodID);
        fns.GetStaticFieldID = KU_LOCKED(jnifns::GetStaticFieldID);

#define DEXRT_BIND_FIELD(NAME)                                          \
        fns.Get##NAME##Field = KU_LOCKED(jnifns::Get##NAME##Field);                \
        fns.Set##NAME##Field = KU_LOCKED(jnifns::Set##NAME##Field);                 \
        fns.GetStatic##NAME##Field = KU_LOCKED(jnifns::GetStatic##NAME##Field);     \
        fns.SetStatic##NAME##Field = KU_LOCKED(jnifns::SetStatic##NAME##Field);

        DEXRT_BIND_FIELD(Object)
        DEXRT_BIND_FIELD(Boolean)
        DEXRT_BIND_FIELD(Byte)
        DEXRT_BIND_FIELD(Char)
        DEXRT_BIND_FIELD(Short)
        DEXRT_BIND_FIELD(Int)
        DEXRT_BIND_FIELD(Long)
        DEXRT_BIND_FIELD(Float)
        DEXRT_BIND_FIELD(Double)
#undef DEXRT_BIND_FIELD

        fns.NewString = KU_LOCKED(jnifns::NewString);
        fns.GetStringLength = KU_LOCKED(jnifns::GetStringLength);
        fns.GetStringChars = KU_LOCKED(jnifns::GetStringChars);
        fns.ReleaseStringChars = KU_LOCKED(jnifns::ReleaseStringChars);
        fns.NewStringUTF = KU_LOCKED(jnifns::NewStringUTF);
        fns.GetStringUTFLength = KU_LOCKED(jnifns::GetStringUTFLength);
        fns.GetStringUTFChars = KU_LOCKED(jnifns::GetStringUTFChars);
        fns.ReleaseStringUTFChars = KU_LOCKED(jnifns::ReleaseStringUTFChars);
        fns.GetStringRegion = KU_LOCKED(jnifns::GetStringRegion);
        fns.GetStringUTFRegion = KU_LOCKED(jnifns::GetStringUTFRegion);
        fns.GetStringCritical = KU_LOCKED(jnifns::GetStringCritical);
        fns.ReleaseStringCritical = KU_LOCKED(jnifns::ReleaseStringCritical);
        fns.GetStringUTFLengthAsLong = KU_LOCKED(jnifns::GetStringUTFLengthAsLong);

        fns.GetArrayLength = KU_LOCKED(jnifns::GetArrayLength);
        fns.NewObjectArray = KU_LOCKED(jnifns::NewObjectArray);
        fns.GetObjectArrayElement = KU_LOCKED(jnifns::GetObjectArrayElement);
        fns.SetObjectArrayElement = KU_LOCKED(jnifns::SetObjectArrayElement);

#define DEXRT_BIND_ARRAY(NAME)                                                          \
        fns.New##NAME##Array = KU_LOCKED(jnifns::New##NAME##Array);                                \
        fns.Get##NAME##ArrayElements = KU_LOCKED(jnifns::Get##NAME##ArrayElements);                 \
        fns.Release##NAME##ArrayElements = KU_LOCKED(jnifns::Release##NAME##ArrayElements);         \
        fns.Get##NAME##ArrayRegion = KU_LOCKED(jnifns::Get##NAME##ArrayRegion);                     \
        fns.Set##NAME##ArrayRegion = KU_LOCKED(jnifns::Set##NAME##ArrayRegion);

        DEXRT_BIND_ARRAY(Boolean)
        DEXRT_BIND_ARRAY(Byte)
        DEXRT_BIND_ARRAY(Char)
        DEXRT_BIND_ARRAY(Short)
        DEXRT_BIND_ARRAY(Int)
        DEXRT_BIND_ARRAY(Long)
        DEXRT_BIND_ARRAY(Float)
        DEXRT_BIND_ARRAY(Double)
#undef DEXRT_BIND_ARRAY

        fns.RegisterNatives = KU_LOCKED(jnifns::RegisterNatives);
        fns.UnregisterNatives = KU_LOCKED(jnifns::UnregisterNatives);
        fns.MonitorEnter = KU_LOCKED(jnifns::MonitorEnter);
        fns.MonitorExit = KU_LOCKED(jnifns::MonitorExit);
        fns.GetJavaVM = KU_LOCKED(jnifns::GetJavaVM);
        fns.GetPrimitiveArrayCritical = KU_LOCKED(jnifns::GetPrimitiveArrayCritical);
        fns.ReleasePrimitiveArrayCritical = KU_LOCKED(jnifns::ReleasePrimitiveArrayCritical);
        fns.NewWeakGlobalRef = KU_LOCKED(jnifns::NewWeakGlobalRef);
        fns.DeleteWeakGlobalRef = KU_LOCKED(jnifns::DeleteWeakGlobalRef);
        fns.ExceptionCheck = KU_LOCKED(jnifns::ExceptionCheck);
        fns.NewDirectByteBuffer = KU_LOCKED(jnifns::NewDirectByteBuffer);
        fns.GetDirectBufferAddress = KU_LOCKED(jnifns::GetDirectBufferAddress);
        fns.GetDirectBufferCapacity = KU_LOCKED(jnifns::GetDirectBufferCapacity);
        fns.GetObjectRefType = KU_LOCKED(jnifns::GetObjectRefType);
        fns.GetModule = KU_LOCKED(jnifns::GetModule);
        fns.IsVirtualThread = KU_LOCKED(jnifns::IsVirtualThread);
        fns.HasIdentity = KU_LOCKED(jnifns::HasIdentity);

        vm_fns.DestroyJavaVM = jnifns::DestroyJavaVM;
        vm_fns.AttachCurrentThread = jnifns::AttachCurrentThread;
        vm_fns.DetachCurrentThread = jnifns::DetachCurrentThread;
        vm_fns.GetEnv = jnifns::GetEnv;
        vm_fns.AttachCurrentThreadAsDaemon = jnifns::AttachCurrentThreadAsDaemon;

        initialized = true;
    }

    env_storage_.functions = &fns;
    env_storage_.self = this;
    vm_storage_.functions = &vm_fns;
    vm_storage_.self = this;
}

}  // namespace
}  // namespace
