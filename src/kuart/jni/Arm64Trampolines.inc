#if defined(__aarch64__)
extern "C" {
void* kudroid_jni_call_virtual_trampoline(void);
void* kudroid_jni_call_virtual_float_trampoline(void);
void* kudroid_jni_call_virtual_double_trampoline(void);
void* kudroid_jni_call_virtual_object_trampoline(void);

void* kudroid_jni_call_static_trampoline(void);
void* kudroid_jni_call_static_float_trampoline(void);
void* kudroid_jni_call_static_double_trampoline(void);
void* kudroid_jni_call_static_object_trampoline(void);

void* kudroid_jni_call_nonvirtual_trampoline(void);
void* kudroid_jni_call_nonvirtual_float_trampoline(void);
void* kudroid_jni_call_nonvirtual_double_trampoline(void);
void* kudroid_jni_call_nonvirtual_object_trampoline(void);

void* kudroid_jni_new_object_trampoline(void);

uint64_t kudroid_jni_call_virtual_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, true).j;
}

float kudroid_jni_call_virtual_float_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0f;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, true).f;
}

double kudroid_jni_call_virtual_double_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, true).d;
}

jobject kudroid_jni_call_virtual_object_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return nullptr;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->AddLocalRef(self->CallJavaA(jnifns::Obj(obj), method, args, true).l);
}

uint64_t kudroid_jni_call_static_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(nullptr, method, args, false).j;
}

float kudroid_jni_call_static_float_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0f;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(nullptr, method, args, false).f;
}

double kudroid_jni_call_static_double_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->CallJavaA(nullptr, method, args, false).d;
}

jobject kudroid_jni_call_static_object_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return nullptr;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->AddLocalRef(self->CallJavaA(nullptr, method, args, false).l);
}

uint64_t kudroid_jni_call_nonvirtual_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[3]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 4, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, false).j;
}

float kudroid_jni_call_nonvirtual_float_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[3]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0f;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 4, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, false).f;
}

double kudroid_jni_call_nonvirtual_double_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[3]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return 0.0;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 4, 0, args, 64);
    return self->CallJavaA(jnifns::Obj(obj), method, args, false).d;
}

jobject kudroid_jni_call_nonvirtual_object_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jobject obj = reinterpret_cast<jobject>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[3]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !mid) return nullptr;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 4, 0, args, 64);
    return self->AddLocalRef(self->CallJavaA(jnifns::Obj(obj), method, args, false).l);
}

jobject kudroid_jni_new_object_from_registers(const uint64_t* frame) {
    kudroid::kuart::VmLockGuard lock;
    const auto* regs = reinterpret_cast<const kudroid::GuestVarargs*>(frame);
    JNIEnv* env = reinterpret_cast<JNIEnv*>(regs->gp[0]);
    jclass clazz = reinterpret_cast<jclass>(regs->gp[1]);
    jmethodID mid = reinterpret_cast<jmethodID>(regs->gp[2]);
    DexJniEnv* self = jnifns::Self(env);
    if (!self || !clazz || !mid) return nullptr;
    DexClass* k = jnifns::CheckedCls(self, clazz);
    if (k == nullptr) return nullptr;
    DexMethod* method = jnifns::Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue args[64];
    kudroid::UnpackGuestVarargsToJvalues(shorty, regs, 3, 0, args, 64);
    return self->AddLocalRef(self->NewObjectA(k, method, args));
}
}
#endif
