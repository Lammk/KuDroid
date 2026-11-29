// Call method instance.
// Three variants (..., V, A) of 10 return types x 3 groups (virtual, nonvirtual,
// static) = 90 functions. Macro spawns them to avoid 90 similar blocks.

#define DEXRT_CALL_BODY(RET_TYPE, FIELD, RECEIVER, METHOD, VIRTUAL, ARGS_CALL)      \
    DexJniEnv* self = Self(env);                                                    \
    if (self == nullptr) return RET_TYPE();                                          \
    const DexValue v = ARGS_CALL;                                                    \
    return static_cast<RET_TYPE>(v.FIELD);

// Virtual group: Call<Type>Method / V / A
#define DEXRT_DEFINE_CALL(NAME, RET_TYPE, FIELD)                                    \
    RET_TYPE JNICALL Call##NAME##MethodA(JNIEnv* env, jobject obj, jmethodID mid,   \
                                        const jvalue* args) {                       \
        DexJniEnv* self = Self(env);                                                \
        if (self == nullptr) return RET_TYPE();                                      \
        return static_cast<RET_TYPE>(self->CallJavaA(Obj(obj), Mth(mid), args, true).FIELD); \
    }                                                                                \
    RET_TYPE JNICALL Call##NAME##MethodV(JNIEnv* env, jobject obj, jmethodID mid,   \
                                        va_list args) {                             \
        DexJniEnv* self = Self(env);                                                \
        if (self == nullptr || mid == nullptr) return RET_TYPE();                   \
        DexMethod* method = Mth(mid);                                               \
        const char* shorty = DexJniEnv::MethodShorty(method);                       \
        jvalue boxed[64];                                                           \
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) { \
            return static_cast<RET_TYPE>(self->CallJavaA(Obj(obj), method, boxed, true).FIELD); \
        }                                                                            \
        return static_cast<RET_TYPE>(self->CallJavaV(Obj(obj), method, args, true).FIELD); \
    }                                                                                \
    RET_TYPE JNICALL Call##NAME##Method(JNIEnv* env, jobject obj, jmethodID mid, ...) { \
        va_list args;                                                                \
        va_start(args, mid);                                                         \
        RET_TYPE r = Call##NAME##MethodV(env, obj, mid, args);                       \
        va_end(args);                                                                \
        return r;                                                                    \
    }

// Nonvirtual group: call the specified method, DO NOT dispatch back to the receiver.
#define DEXRT_DEFINE_CALL_NONVIRTUAL(NAME, RET_TYPE, FIELD)                          \
    RET_TYPE JNICALL CallNonvirtual##NAME##MethodA(JNIEnv* env, jobject obj, jclass, \
                                                  jmethodID mid, const jvalue* args) { \
        DexJniEnv* self = Self(env);                                                  \
        if (self == nullptr) return RET_TYPE();                                        \
        return static_cast<RET_TYPE>(self->CallJavaA(Obj(obj), Mth(mid), args, false).FIELD); \
    }                                                                                  \
    RET_TYPE JNICALL CallNonvirtual##NAME##MethodV(JNIEnv* env, jobject obj, jclass,  \
                                                  jmethodID mid, va_list args) {      \
        DexJniEnv* self = Self(env);                                                  \
        if (self == nullptr || mid == nullptr) return RET_TYPE();                     \
        DexMethod* method = Mth(mid);                                                 \
        const char* shorty = DexJniEnv::MethodShorty(method);                         \
        jvalue boxed[64];                                                             \
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) { \
            return static_cast<RET_TYPE>(self->CallJavaA(Obj(obj), method, boxed, false).FIELD); \
        }                                                                              \
        return static_cast<RET_TYPE>(self->CallJavaV(Obj(obj), method, args, false).FIELD); \
    }                                                                                  \
    RET_TYPE JNICALL CallNonvirtual##NAME##Method(JNIEnv* env, jobject obj, jclass c, \
                                                 jmethodID mid, ...) {                \
        va_list args;                                                                  \
        va_start(args, mid);                                                           \
        RET_TYPE r = CallNonvirtual##NAME##MethodV(env, obj, c, mid, args);            \
        va_end(args);                                                                  \
        return r;                                                                      \
    }

// Static group: receiver null.
#define DEXRT_DEFINE_CALL_STATIC(NAME, RET_TYPE, FIELD)                              \
    RET_TYPE JNICALL CallStatic##NAME##MethodA(JNIEnv* env, jclass, jmethodID mid,  \
                                              const jvalue* args) {                  \
        DexJniEnv* self = Self(env);                                                 \
        if (self == nullptr) return RET_TYPE();                                       \
        return static_cast<RET_TYPE>(self->CallJavaA(nullptr, Mth(mid), args, false).FIELD); \
    }                                                                                 \
    RET_TYPE JNICALL CallStatic##NAME##MethodV(JNIEnv* env, jclass, jmethodID mid,   \
                                              va_list args) {                        \
        DexJniEnv* self = Self(env);                                                 \
        if (self == nullptr || mid == nullptr) return RET_TYPE();                     \
        DexMethod* method = Mth(mid);                                                 \
        const char* shorty = DexJniEnv::MethodShorty(method);                         \
        jvalue boxed[64];                                                             \
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) { \
            return static_cast<RET_TYPE>(self->CallJavaA(nullptr, method, boxed, false).FIELD); \
        }                                                                              \
        return static_cast<RET_TYPE>(self->CallJavaV(nullptr, method, args, false).FIELD); \
    }                                                                                 \
    RET_TYPE JNICALL CallStatic##NAME##Method(JNIEnv* env, jclass c, jmethodID mid, ...) { \
        va_list args;                                                                 \
        va_start(args, mid);                                                          \
        RET_TYPE r = CallStatic##NAME##MethodV(env, c, mid, args);                    \
        va_end(args);                                                                 \
        return r;                                                                     \
    }

#define DEXRT_DEFINE_ALL_CALLS(NAME, RET_TYPE, FIELD) \
    DEXRT_DEFINE_CALL(NAME, RET_TYPE, FIELD)          \
    DEXRT_DEFINE_CALL_NONVIRTUAL(NAME, RET_TYPE, FIELD) \
    DEXRT_DEFINE_CALL_STATIC(NAME, RET_TYPE, FIELD)

DEXRT_DEFINE_ALL_CALLS(Boolean, jboolean, i)
DEXRT_DEFINE_ALL_CALLS(Byte, jbyte, i)
DEXRT_DEFINE_ALL_CALLS(Char, jchar, i)
DEXRT_DEFINE_ALL_CALLS(Short, jshort, i)
DEXRT_DEFINE_ALL_CALLS(Int, jint, i)
DEXRT_DEFINE_ALL_CALLS(Long, jlong, j)
DEXRT_DEFINE_ALL_CALLS(Float, jfloat, f)
DEXRT_DEFINE_ALL_CALLS(Double, jdouble, d)

#undef DEXRT_DEFINE_ALL_CALLS
#undef DEXRT_DEFINE_CALL_STATIC
#undef DEXRT_DEFINE_CALL_NONVIRTUAL
#undef DEXRT_DEFINE_CALL
#undef DEXRT_CALL_BODY

// The returned object must be a local ref, so general macros cannot be used.
jobject JNICALL CallObjectMethodA(JNIEnv* env, jobject obj, jmethodID mid,
                                 const jvalue* args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    return self->AddLocalRef(self->CallJavaA(Obj(obj), Mth(mid), args, true).l);
}
jobject JNICALL CallObjectMethodV(JNIEnv* env, jobject obj, jmethodID mid, va_list args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || mid == nullptr) return nullptr;
    DexMethod* method = Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue boxed[64];
    if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
        return self->AddLocalRef(self->CallJavaA(Obj(obj), method, boxed, true).l);
    }
    return self->AddLocalRef(self->CallJavaV(Obj(obj), method, args, true).l);
}
jobject JNICALL CallObjectMethod(JNIEnv* env, jobject obj, jmethodID mid, ...) {
    va_list args;
    va_start(args, mid);
    jobject r = CallObjectMethodV(env, obj, mid, args);
    va_end(args);
    return r;
}

jobject JNICALL CallNonvirtualObjectMethodA(JNIEnv* env, jobject obj, jclass, jmethodID mid,
                                           const jvalue* args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    return self->AddLocalRef(self->CallJavaA(Obj(obj), Mth(mid), args, false).l);
}
jobject JNICALL CallNonvirtualObjectMethodV(JNIEnv* env, jobject obj, jclass, jmethodID mid,
                                           va_list args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || mid == nullptr) return nullptr;
    DexMethod* method = Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue boxed[64];
    if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
        return self->AddLocalRef(self->CallJavaA(Obj(obj), method, boxed, false).l);
    }
    return self->AddLocalRef(self->CallJavaV(Obj(obj), method, args, false).l);
}
jobject JNICALL CallNonvirtualObjectMethod(JNIEnv* env, jobject obj, jclass c, jmethodID mid,
                                          ...) {
    va_list args;
    va_start(args, mid);
    jobject r = CallNonvirtualObjectMethodV(env, obj, c, mid, args);
    va_end(args);
    return r;
}

jobject JNICALL CallStaticObjectMethodA(JNIEnv* env, jclass, jmethodID mid,
                                       const jvalue* args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    return self->AddLocalRef(self->CallJavaA(nullptr, Mth(mid), args, false).l);
}
jobject JNICALL CallStaticObjectMethodV(JNIEnv* env, jclass, jmethodID mid, va_list args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || mid == nullptr) return nullptr;
    DexMethod* method = Mth(mid);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue boxed[64];
    if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
        return self->AddLocalRef(self->CallJavaA(nullptr, method, boxed, false).l);
    }
    return self->AddLocalRef(self->CallJavaV(nullptr, method, args, false).l);
}
jobject JNICALL CallStaticObjectMethod(JNIEnv* env, jclass c, jmethodID mid, ...) {
    va_list args;
    va_start(args, mid);
    jobject r = CallStaticObjectMethodV(env, c, mid, args);
    va_end(args);
    return r;
}

// void has no return value so it must be written by hand.
void JNICALL CallVoidMethodA(JNIEnv* env, jobject obj, jmethodID mid, const jvalue* args) {
    if (DexJniEnv* self = Self(env)) self->CallJavaA(Obj(obj), Mth(mid), args, true);
}
void JNICALL CallVoidMethodV(JNIEnv* env, jobject obj, jmethodID mid, va_list args) {
    if (DexJniEnv* self = Self(env)) {
        if (mid == nullptr) return;
        DexMethod* method = Mth(mid);
        const char* shorty = DexJniEnv::MethodShorty(method);
        jvalue boxed[64];
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
            self->CallJavaA(Obj(obj), method, boxed, true);
        } else {
            self->CallJavaV(Obj(obj), method, args, true);
        }
    }
}
void JNICALL CallVoidMethod(JNIEnv* env, jobject obj, jmethodID mid, ...) {
    va_list args;
    va_start(args, mid);
    CallVoidMethodV(env, obj, mid, args);
    va_end(args);
}

void JNICALL CallNonvirtualVoidMethodA(JNIEnv* env, jobject obj, jclass, jmethodID mid,
                                       const jvalue* args) {
    if (DexJniEnv* self = Self(env)) self->CallJavaA(Obj(obj), Mth(mid), args, false);
}
void JNICALL CallNonvirtualVoidMethodV(JNIEnv* env, jobject obj, jclass, jmethodID mid,
                                       va_list args) {
    if (DexJniEnv* self = Self(env)) {
        if (mid == nullptr) return;
        DexMethod* method = Mth(mid);
        const char* shorty = DexJniEnv::MethodShorty(method);
        jvalue boxed[64];
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
            self->CallJavaA(Obj(obj), method, boxed, false);
        } else {
            self->CallJavaV(Obj(obj), method, args, false);
        }
    }
}
void JNICALL CallNonvirtualVoidMethod(JNIEnv* env, jobject obj, jclass c, jmethodID mid, ...) {
    va_list args;
    va_start(args, mid);
    CallNonvirtualVoidMethodV(env, obj, c, mid, args);
    va_end(args);
}

void JNICALL CallStaticVoidMethodA(JNIEnv* env, jclass, jmethodID mid, const jvalue* args) {
    if (DexJniEnv* self = Self(env)) self->CallJavaA(nullptr, Mth(mid), args, false);
}
void JNICALL CallStaticVoidMethodV(JNIEnv* env, jclass, jmethodID mid, va_list args) {
    if (DexJniEnv* self = Self(env)) {
        if (mid == nullptr) return;
        DexMethod* method = Mth(mid);
        const char* shorty = DexJniEnv::MethodShorty(method);
        jvalue boxed[64];
        if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
            self->CallJavaA(nullptr, method, boxed, false);
        } else {
            self->CallJavaV(nullptr, method, args, false);
        }
    }
}
void JNICALL CallStaticVoidMethod(JNIEnv* env, jclass c, jmethodID mid, ...) {
    va_list args;
    va_start(args, mid);
    CallStaticVoidMethodV(env, c, mid, args);
    va_end(args);
}

// Field instance.

#define DEXRT_DEFINE_FIELD(NAME, RET_TYPE, CTYPE)                                   \
    RET_TYPE JNICALL Get##NAME##Field(JNIEnv*, jobject obj, jfieldID fid) {         \
        DexObject* o = Obj(obj);                                                    \
        DexField* f = Fld(fid);                                                     \
        if (o == nullptr || f == nullptr) return RET_TYPE();                         \
        if (JnibridgeTraceActive()) {                                               \
            std::fprintf(stderr, "[KuART][JNIBRIDGE] Get%sField %s.%s\n", #NAME,     \
                         f->declaring_class != nullptr                              \
                             ? f->declaring_class->PrettyName().c_str()              \
                             : "?",                                                 \
                         f->name != nullptr ? f->name : "?");                       \
        }                                                                            \
        return static_cast<RET_TYPE>(o->GetField<CTYPE>(f->offset_or_slot));         \
    }                                                                                \
    void JNICALL Set##NAME##Field(JNIEnv*, jobject obj, jfieldID fid, RET_TYPE v) { \
        DexObject* o = Obj(obj);                                                    \
        DexField* f = Fld(fid);                                                     \
        if (o == nullptr || f == nullptr) return;                                     \
        o->SetField<CTYPE>(f->offset_or_slot, static_cast<CTYPE>(v));                 \
    }

DEXRT_DEFINE_FIELD(Boolean, jboolean, int8_t)
DEXRT_DEFINE_FIELD(Byte, jbyte, int8_t)
DEXRT_DEFINE_FIELD(Char, jchar, uint16_t)
DEXRT_DEFINE_FIELD(Short, jshort, int16_t)
DEXRT_DEFINE_FIELD(Int, jint, int32_t)
DEXRT_DEFINE_FIELD(Long, jlong, int64_t)
DEXRT_DEFINE_FIELD(Float, jfloat, float)
DEXRT_DEFINE_FIELD(Double, jdouble, double)

#undef DEXRT_DEFINE_FIELD

jobject JNICALL GetObjectField(JNIEnv* env, jobject obj, jfieldID fid) {
    DexJniEnv* self = Self(env);
    DexObject* o = Obj(obj);
    DexField* f = Fld(fid);
    if (self == nullptr || o == nullptr || f == nullptr) return nullptr;
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetObjectField %s.%s\n",
                     f->declaring_class != nullptr
                         ? f->declaring_class->PrettyName().c_str()
                         : "?",
                     f->name != nullptr ? f->name : "?");
    }
    return self->AddLocalRef(o->GetField<DexObject*>(f->offset_or_slot));
}

void JNICALL SetObjectField(JNIEnv* env, jobject obj, jfieldID fid, jobject v) {
    DexObject* o = Obj(obj);
    DexField* f = Fld(fid);
    if (o == nullptr || f == nullptr) return;
    o->SetField<DexObject*>(f->offset_or_slot, ToJavaObject(Self(env), v));
}

// Field static.
// Static value lives in the declaring class, not the passed class.

DexValue* StaticSlot(jfieldID fid) {
    DexField* f = Fld(fid);
    if (f == nullptr || f->declaring_class == nullptr) return nullptr;
    auto& values = f->declaring_class->static_values;
    if (f->offset_or_slot >= values.size()) return nullptr;
    return &values[f->offset_or_slot];
}

#define DEXRT_DEFINE_STATIC_FIELD(NAME, RET_TYPE, FIELD, MAKE)                       \
    RET_TYPE JNICALL GetStatic##NAME##Field(JNIEnv*, jclass, jfieldID fid) {         \
        DexValue* slot = StaticSlot(fid);                                             \
        return slot != nullptr ? static_cast<RET_TYPE>(slot->FIELD) : RET_TYPE();      \
    }                                                                                 \
    void JNICALL SetStatic##NAME##Field(JNIEnv*, jclass, jfieldID fid, RET_TYPE v) { \
        if (DexValue* slot = StaticSlot(fid)) *slot = MAKE;                           \
    }

DEXRT_DEFINE_STATIC_FIELD(Boolean, jboolean, i, DexValue::Int(v != 0 ? 1 : 0))
DEXRT_DEFINE_STATIC_FIELD(Byte, jbyte, i, DexValue::Int(v))
DEXRT_DEFINE_STATIC_FIELD(Char, jchar, i, DexValue::Int(v))
DEXRT_DEFINE_STATIC_FIELD(Short, jshort, i, DexValue::Int(v))
DEXRT_DEFINE_STATIC_FIELD(Int, jint, i, DexValue::Int(v))
DEXRT_DEFINE_STATIC_FIELD(Long, jlong, j, DexValue::Long(v))
DEXRT_DEFINE_STATIC_FIELD(Float, jfloat, f, DexValue::Float(v))
DEXRT_DEFINE_STATIC_FIELD(Double, jdouble, d, DexValue::Double(v))

#undef DEXRT_DEFINE_STATIC_FIELD

jobject JNICALL GetStaticObjectField(JNIEnv* env, jclass, jfieldID fid) {
    DexJniEnv* self = Self(env);
    DexValue* slot = StaticSlot(fid);
    if (self == nullptr || slot == nullptr) return nullptr;
    return self->AddLocalRef(slot->l);
}

void JNICALL SetStaticObjectField(JNIEnv* env, jclass, jfieldID fid, jobject v) {
    if (DexValue* slot = StaticSlot(fid)) *slot = DexValue::Ref(ToJavaObject(Self(env), v));
}

