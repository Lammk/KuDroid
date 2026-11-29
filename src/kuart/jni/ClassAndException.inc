DexJniEnv* Self(JNIEnv* env) { return DexJniEnv::FromEnv(env); }

DexObject* Obj(jobject o) { return reinterpret_cast<DexObject*>(o); }
DexClass* Cls(jclass c) { return reinterpret_cast<DexClass*>(c); }
DexMethod* Mth(jmethodID m) { return reinterpret_cast<DexMethod*>(m); }
DexField* Fld(jfieldID f) { return reinterpret_cast<DexField*>(f); }
DexString* Str(jstring s) { return reinterpret_cast<DexString*>(s); }
DexArray* Arr(jarray a) { return reinterpret_cast<DexArray*>(a); }

// Resolve a class from either handle form (jclass or heap Class).
DexClass* ClassOfHandle(DexJniEnv* self, DexObject* o) {
    if (o == nullptr || self == nullptr || self->linker() == nullptr) return nullptr;
    if (DexClass* represented = self->linker()->ClassFromObject(o)) return represented;
    const DexClass* k = reinterpret_cast<const DexClass*>(o);
    return self->linker()->IsRegisteredClass(k) ? const_cast<DexClass*>(k) : nullptr;
}

// Validate jclass against the linker; reject unknown handles with an exception.
DexClass* CheckedCls(DexJniEnv* self, jclass c) {
    DexClass* k = Cls(c);
    if (k == nullptr || self == nullptr) return nullptr;
    if (self->linker()->IsRegisteredClass(k)) return k;
    // Heap Class instance passed as jclass; resolve it rather than reject.
    if (DexClass* represented = self->linker()->ClassFromObject(Obj(c))) return represented;
    return nullptr;
}

// Convert a JNI handle to a heap DexObject, wrapping raw jclass handles in their
// java.lang.Class object so Java code never observes a raw DexClass* pointer.
DexObject* ToJavaObject(DexJniEnv* self, jobject handle) {
    DexObject* o = Obj(handle);
    if (o == nullptr || self == nullptr || self->linker() == nullptr) return o;
    const DexClass* k = reinterpret_cast<const DexClass*>(o);
    if (self->linker()->IsRegisteredClass(k)) {
        if (DexClassObject* cls_obj = self->linker()->GetClassObject(const_cast<DexClass*>(k))) {
            return cls_obj;
        }
    }
    return o;
}

jclass ToJClass(DexClass* k) { return reinterpret_cast<jclass>(k); }

// Translate JNI class names into DEX descriptors.

std::string ToDescriptor(const char* jni_name) {
    if (jni_name == nullptr) return std::string();
    std::string normalized(jni_name);
    std::replace(normalized.begin(), normalized.end(), '.', '/');
    if (!normalized.empty() && normalized[0] == '[') return normalized;
    const size_t len = normalized.size();
    if (len > 1 && normalized[0] == 'L' && normalized[len - 1] == ';') return normalized;
    std::string d = "L";
    d += normalized;
    d += ';';
    return d;
}

// Version, class, exception.

jint JNICALL GetVersion(JNIEnv*) { return JNI_VERSION_1_6; }

// Throw on failed lookup; silent nulls crash native callers that skip checks.
//
//     jclass c = env->FindClass("...");
//     jmethodID m = env->GetMethodID(c, "...", "...");   // c assumed valid
//     env->CallVoidMethod(obj, m);
void ThrowLookupFailure(DexJniEnv* self, const char* exception_descriptor,
                        const std::string& what) {
    if (self == nullptr) return;
    self->set_last_error(what);
    if (Interpreter* interp = self->interpreter()) {
        interp->ThrowException(exception_descriptor, what);
    }
}

jclass JNICALL FindClass(JNIEnv* env, const char* name) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    if (name == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoClassDefFoundError;", "FindClass(null)");
        return nullptr;
    }
    const std::string descriptor = ToDescriptor(name);
    DexClass* klass = self->linker()->FindClass(descriptor.c_str());
    if (klass == nullptr) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] FindClass %s -> MISS\n", name);
        }
        ThrowLookupFailure(self, "Ljava/lang/NoClassDefFoundError;", name);
        return nullptr;
    }
    // Report missing framework classes.



    if (klass->is_stub) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] FindClass %s -> STUB\n", name);
        }
        ThrowLookupFailure(self, "Ljava/lang/NoClassDefFoundError;",
                           klass->PrettyName() +
                               " (class not implemented in KuDroid framework)");
        return nullptr;
    }
    // Android class lookup links without running the initializer.
    if (!self->linker()->LinkClass(klass)) {
        ThrowLookupFailure(self, "Ljava/lang/NoClassDefFoundError;", klass->PrettyName());
        return nullptr;
    }
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] FindClass %s -> FOUND\n", name);
    }
    return ToJClass(klass);
}

jclass JNICALL DefineClass(JNIEnv* env, const char*, jobject, const jbyte*, jsize) {
    // Load class definitions from DEX instead of class-file bytes.
    if (DexJniEnv* self = Self(env)) self->set_last_error("DefineClass not supported");
    return nullptr;
}

jclass JNICALL GetSuperclass(JNIEnv* env, jclass sub) {
    DexClass* k = CheckedCls(Self(env), sub);
    return k != nullptr ? ToJClass(k->superclass) : nullptr;
}

jboolean JNICALL IsAssignableFrom(JNIEnv* env, jclass sub, jclass sup) {
    DexJniEnv* self = Self(env);
    DexClass* a = CheckedCls(self, sub);
    DexClass* b = CheckedCls(self, sup);
    if (a == nullptr || b == nullptr) return JNI_FALSE;
    const jboolean r = a->IsSubClassOf(b) ? JNI_TRUE : JNI_FALSE;
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] IsAssignableFrom %s -> %s = %d\n",
                     a->PrettyName().c_str(), b->PrettyName().c_str(), r);
    }
    return r;
}

jclass JNICALL GetObjectClass(JNIEnv* env, jobject obj) {
    DexJniEnv* self = Self(env);
    DexObject* o = Obj(obj);
    if (o == nullptr || self == nullptr) return nullptr;

    // A jclass shares offset 0 with DexObject::clazz; answer Class, do not misread.
    if (self->linker()->IsRegisteredClass(reinterpret_cast<const DexClass*>(o))) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] GetObjectClass -> java.lang.Class (jclass input)\n");
        }
        return ToJClass(self->linker()->FindClass("Ljava/lang/Class;"));
    }

    // Validate Class instances; stale handles return null.
    DexClass* result = self->linker()->ClassOfObject(o);
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetObjectClass -> %s\n",
                     result != nullptr ? result->PrettyName().c_str() : "(null)");
    }
    return ToJClass(result);
}

jboolean JNICALL IsInstanceOf(JNIEnv* env, jobject obj, jclass clazz) {
    DexJniEnv* self = Self(env);
    DexObject* o = ToJavaObject(self, obj);
    DexClass* k = CheckedCls(self, clazz);
    if (o == nullptr) return JNI_TRUE;  // null is an instance of every type
    if (k == nullptr || self == nullptr) return JNI_FALSE;
    DexClass* o_class = self->linker()->ClassOfObject(o);
    if (o_class == nullptr) return JNI_FALSE;
    const jboolean r = o_class->IsSubClassOf(k) ? JNI_TRUE : JNI_FALSE;
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] IsInstanceOf %s -> %s = %d\n",
                     o_class->PrettyName().c_str(), k->PrettyName().c_str(), r);
    }
    return r;
}

jint JNICALL Throw(JNIEnv* env, jthrowable obj) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return JNI_ERR;
    if (JnibridgeTraceActive()) {
        DexObject* ex = Obj(obj);
        std::fprintf(stderr, "[KuART][JNIBRIDGE] Throw %s\n",
                     (ex != nullptr && ex->clazz != nullptr)
                         ? ex->clazz->PrettyName().c_str()
                         : "(null)");
    }
    self->SetPendingException(Obj(obj));
    return JNI_OK;
}

jint JNICALL ThrowNew(JNIEnv* env, jclass clazz, const char* msg) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return JNI_ERR;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr) return JNI_ERR;
    DexObject* ex = self->linker()->AllocObject(k);
    if (ex == nullptr) return JNI_ERR;
    if (self->interpreter() != nullptr) self->interpreter()->InitNativeThrowable(ex, msg);
    self->SetPendingException(ex);
    self->set_last_error(k->PrettyName() + ": " + (msg != nullptr ? msg : ""));
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] ThrowNew %s: %s\n",
                     k->PrettyName().c_str(), msg != nullptr ? msg : "");
    }
    return JNI_OK;
}

jthrowable JNICALL ExceptionOccurred(JNIEnv* env) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexObject* pending = self->pending_exception();
    return pending != nullptr ? reinterpret_cast<jthrowable>(self->AddLocalRef(pending)) : nullptr;
}

void JNICALL ExceptionDescribe(JNIEnv* env) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return;
    if (DexObject* ex = self->pending_exception()) {
        std::fprintf(stderr, "[KuART] exception: %s (%s)\n",
                     ex->clazz != nullptr ? ex->clazz->PrettyName().c_str() : "?",
                     self->last_error().c_str());
    }
}

void JNICALL ExceptionClear(JNIEnv* env) {
    if (DexJniEnv* self = Self(env)) {
        // Log the cleared exception; it names the real missing API.
        if (DexObject* ex = self->pending_exception()) {
            // Print both error slots to identify the thrower.
            const char* interp_err = "";
            if (Interpreter* interp = self->interpreter()) {
                interp_err = interp->last_error().c_str();
            }
            std::fprintf(stderr, "[KuART][JNI] ExceptionClear dropping %s (env: %s | interp: %s)\n",
                         ex->clazz != nullptr ? ex->clazz->PrettyName().c_str() : "?",
                         self->last_error().c_str(), interp_err);
        }
        self->ClearException();
    }
}

jboolean JNICALL ExceptionCheck(JNIEnv* env) {
    DexJniEnv* self = Self(env);
    const jboolean r =
        (self != nullptr && self->pending_exception() != nullptr) ? JNI_TRUE : JNI_FALSE;
    if (r != JNI_FALSE && JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] ExceptionCheck -> %d\n", r);
    }
    return r;
}

void JNICALL FatalError(JNIEnv*, const char* msg) {
    std::fprintf(stderr, "[KuART] FatalError: %s\n", msg != nullptr ? msg : "");
    std::abort();
}

// Reference.

jint JNICALL PushLocalFrame(JNIEnv* env, jint) {
    if (DexJniEnv* self = Self(env)) self->PushLocalFrame();
    return JNI_OK;
}

jobject JNICALL PopLocalFrame(JNIEnv* env, jobject result) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    self->PopLocalFrame();
    // The result must live in the CHA frame so add it again after pop.
    return result != nullptr ? self->AddLocalRef(Obj(result)) : nullptr;
}

jobject JNICALL NewGlobalRef(JNIEnv* env, jobject obj) {
    DexJniEnv* self = Self(env);
    return self != nullptr ? self->AddGlobalRef(Obj(obj)) : nullptr;
}

void JNICALL DeleteGlobalRef(JNIEnv* env, jobject ref) {
    if (DexJniEnv* self = Self(env)) self->DeleteGlobalRef(ref);
}

void JNICALL DeleteLocalRef(JNIEnv* env, jobject ref) {
    if (DexJniEnv* self = Self(env)) self->DeleteLocalRef(ref);
}

jobject JNICALL NewLocalRef(JNIEnv* env, jobject ref) {
    DexJniEnv* self = Self(env);
    return self != nullptr ? self->AddLocalRef(Obj(ref)) : nullptr;
}

jboolean JNICALL IsSameObject(JNIEnv* env, jobject a, jobject b) {
    DexObject* oa = Obj(a);
    DexObject* ob = Obj(b);
    jboolean r = JNI_FALSE;
    if (oa == ob) {
        r = JNI_TRUE;
    } else if (DexJniEnv* self = Self(env)) {
        // Compare class identity across supported handle forms.

        DexClass* ka = ClassOfHandle(self, oa);
        DexClass* kb = ClassOfHandle(self, ob);
        if (ka != nullptr && ka == kb) r = JNI_TRUE;
    }
    if (JnibridgeTraceActive()) {
        DexClass* ka = ClassOfHandle(Self(env), oa);
        DexClass* kb = ClassOfHandle(Self(env), ob);
        std::fprintf(stderr, "[KuART][JNIBRIDGE] IsSameObject a=%p[%s] b=%p[%s] -> %d\n",
                     reinterpret_cast<const void*>(oa),
                     ka != nullptr ? ka->PrettyName().c_str() : "?",
                     reinterpret_cast<const void*>(ob),
                     kb != nullptr ? kb->PrettyName().c_str() : "?",
                     r);
    }
    return r;
}

jint JNICALL EnsureLocalCapacity(JNIEnv*, jint) { return JNI_OK; }

jweak JNICALL NewWeakGlobalRef(JNIEnv* env, jobject obj) {
    DexJniEnv* self = Self(env);
    return self != nullptr ? self->AddWeakGlobalRef(Obj(obj)) : nullptr;
}

void JNICALL DeleteWeakGlobalRef(JNIEnv* env, jweak ref) {
    if (DexJniEnv* self = Self(env)) self->DeleteWeakGlobalRef(ref);
}

// Handles are object pointers, so a strong global wins over a weak one for the same object.
jobjectRefType JNICALL GetObjectRefType(JNIEnv* env, jobject obj) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || obj == nullptr) return JNIInvalidRefType;
    if (self->IsGlobalRef(Obj(obj))) return JNIGlobalRefType;
    if (self->IsWeakGlobalRef(Obj(obj))) return JNIWeakGlobalRefType;
    return JNILocalRefType;
}

// Create object.

jobject JNICALL AllocObject(JNIEnv* env, jclass clazz) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/InstantiationException;",
                           "AllocObject with an invalid class handle");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    return self->AddLocalRef(self->linker()->AllocObject(k));
}

jobject JNICALL NewObjectA(JNIEnv* env, jclass clazz, jmethodID methodID, const jvalue* args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/InstantiationException;",
                           "NewObject with an invalid class handle");
        return nullptr;
    }
    return self->AddLocalRef(self->NewObjectA(k, Mth(methodID), args));
}

jobject JNICALL NewObjectV(JNIEnv* env, jclass clazz, jmethodID methodID, va_list args) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || methodID == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/InstantiationException;",
                           "NewObject with an invalid class handle");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    DexObject* obj = self->linker()->AllocObject(k);
    if (obj == nullptr) return nullptr;
    // Held while the constructor runs; a constructor may overwrite its `this` register.
    GcHandleScope handles;
    handles.Hold(obj);
    DexMethod* method = Mth(methodID);
    const char* shorty = DexJniEnv::MethodShorty(method);
    jvalue boxed[64];
    if (kudroid::UnpackGuestVaListToJvalues(shorty, kudroid::GuestVaListAddress(args), boxed, 64)) {
        self->CallJavaA(obj, method, boxed, /*virtual_dispatch=*/false);
    } else {
        self->CallJavaV(obj, method, args, /*virtual_dispatch=*/false);
    }
    if (self->pending_exception() != nullptr) return nullptr;
    return self->AddLocalRef(obj);
}

jobject JNICALL NewObject(JNIEnv* env, jclass clazz, jmethodID methodID, ...) {
    va_list args;
    va_start(args, methodID);
    jobject r = NewObjectV(env, clazz, methodID, args);
    va_end(args);
    return r;
}

// Method/field ID: failed lookups throw per JNI spec, never return silent null.

jmethodID JNICALL GetMethodID(JNIEnv* env, jclass clazz, const char* name, const char* sig) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr || name == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoSuchMethodError;",
                           std::string("GetMethodID with an invalid class handle (name=") +
                               (name != nullptr ? name : "null") + ")");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    DexMethod* m = k->FindVirtualMethod(name, sig);
    if (m == nullptr) m = k->FindDirectMethod(name, sig);
    if (m != nullptr && m->IsStatic()) m = nullptr;
    if (m == nullptr) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] GetMethodID %s.%s%s -> MISS\n",
                         k->PrettyName().c_str(), name, sig != nullptr ? sig : "?");
        }
        ThrowLookupFailure(self, "Ljava/lang/NoSuchMethodError;",
                           k->PrettyName() + "." + name + (sig != nullptr ? sig : ""));
    } else if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetMethodID %s.%s%s -> FOUND in %s\n",
                     k->PrettyName().c_str(), name, sig != nullptr ? sig : "?",
                     m->declaring_class != nullptr
                         ? m->declaring_class->PrettyName().c_str()
                         : "?");
    }
    return reinterpret_cast<jmethodID>(m);
}

jmethodID JNICALL GetStaticMethodID(JNIEnv* env, jclass clazz, const char* name,
                                   const char* sig) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr || name == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoSuchMethodError;",
                           std::string("GetStaticMethodID with an invalid class handle (name=") +
                               (name != nullptr ? name : "null") + ")");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    DexMethod* m = k->FindDirectMethod(name, sig);
    if (m != nullptr && !m->IsStatic()) m = nullptr;
    if (m == nullptr) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] GetStaticMethodID %s.%s%s -> MISS\n",
                         k->PrettyName().c_str(), name, sig != nullptr ? sig : "?");
        }
        ThrowLookupFailure(self, "Ljava/lang/NoSuchMethodError;",
                           k->PrettyName() + "." + name + (sig != nullptr ? sig : ""));
    } else if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetStaticMethodID %s.%s%s -> FOUND\n",
                     k->PrettyName().c_str(), name, sig != nullptr ? sig : "?");
    }
    return reinterpret_cast<jmethodID>(m);
}

jfieldID JNICALL GetFieldID(JNIEnv* env, jclass clazz, const char* name, const char* sig) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr || name == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoSuchFieldError;",
                           std::string("GetFieldID with an invalid class handle (name=") +
                               (name != nullptr ? name : "null") + ")");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    DexField* f = k->FindInstanceField(name, sig);
    if (f == nullptr) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] GetFieldID %s.%s -> MISS\n",
                         k->PrettyName().c_str(), name);
        }
        ThrowLookupFailure(self, "Ljava/lang/NoSuchFieldError;",
                           k->PrettyName() + "." + name + " " +
                               (sig != nullptr ? sig : ""));
    } else if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetFieldID %s.%s -> FOUND\n",
                     k->PrettyName().c_str(), name);
    }
    return reinterpret_cast<jfieldID>(f);
}

jfieldID JNICALL GetStaticFieldID(JNIEnv* env, jclass clazz, const char* name, const char* sig) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return nullptr;
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr || name == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoSuchFieldError;",
                           std::string("GetStaticFieldID with an invalid class handle (name=") +
                               (name != nullptr ? name : "null") + ")");
        return nullptr;
    }
    if (self->interpreter() != nullptr && !self->interpreter()->EnsureInitialized(k)) return nullptr;
    DexField* f = k->FindStaticField(name, sig);
    if (f == nullptr) {
        if (JnibridgeTraceActive()) {
            std::fprintf(stderr, "[KuART][JNIBRIDGE] GetStaticFieldID %s.%s -> MISS\n",
                         k->PrettyName().c_str(), name);
        }
        ThrowLookupFailure(self, "Ljava/lang/NoSuchFieldError;",
                           k->PrettyName() + "." + name + " " +
                               (sig != nullptr ? sig : ""));
    } else if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetStaticFieldID %s.%s -> FOUND\n",
                     k->PrettyName().c_str(), name);
    }
    return reinterpret_cast<jfieldID>(f);
}

