// Native method, monitor, VM.

jint JNICALL RegisterNatives(JNIEnv* env, jclass clazz, const JNINativeMethod* methods,
                            jint nMethods) {
    DexJniEnv* self = Self(env);
    if (self == nullptr) return JNI_ERR;
    // A bad handle here would walk the method lists of whatever the pointer
    // happens to address, and RegisterNatives is called from JNI_OnLoad before
    // anything else has run - the worst place to corrupt state.
    DexClass* k = CheckedCls(self, clazz);
    if (k == nullptr) {
        ThrowLookupFailure(self, "Ljava/lang/NoClassDefFoundError;",
                           "RegisterNatives with an invalid class handle");
        return JNI_ERR;
    }
    return self->RegisterNatives(k, methods, nMethods);
}

jint JNICALL UnregisterNatives(JNIEnv* env, jclass clazz) {
    DexClass* k = CheckedCls(Self(env), clazz);
    if (k == nullptr) return JNI_ERR;
    for (DexMethod& m : k->direct_methods) m.native_fn = nullptr;
    for (DexMethod& m : k->virtual_methods) m.native_fn = nullptr;
    return JNI_OK;
}

jint JNICALL MonitorEnter(JNIEnv* env, jobject obj) {
    DexObject* o = Obj(obj);
    if (o == nullptr) {
        if (DexJniEnv* self = Self(env)) {
            ThrowLookupFailure(self, "Ljava/lang/NullPointerException;", "MonitorEnter null");
        }
        return JNI_ERR;
    }
    Monitor::Enter(o);
    return JNI_OK;
}

jint JNICALL MonitorExit(JNIEnv* env, jobject obj) {
    DexObject* o = Obj(obj);
    if (o == nullptr) {
        if (DexJniEnv* self = Self(env)) {
            ThrowLookupFailure(self, "Ljava/lang/NullPointerException;", "MonitorExit null");
        }
        return JNI_ERR;
    }
    if (!Monitor::Exit(o)) {
        if (DexJniEnv* self = Self(env)) {
            ThrowLookupFailure(self, "Ljava/lang/IllegalMonitorStateException;",
                               "MonitorExit without owning monitor");
        }
        return JNI_ERR;
    }
    return JNI_OK;
}

jint JNICALL GetJavaVM(JNIEnv* env, JavaVM** vm) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || vm == nullptr) return JNI_ERR;
    *vm = self->vm();
    return JNI_OK;
}

jobject JNICALL NewDirectByteBuffer(JNIEnv* env, void* address, jlong capacity) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || self->linker() == nullptr) return nullptr;
    DexClass* dbb_class = self->linker()->FindClass("Ljava/nio/DirectByteBuffer;");
    if (dbb_class == nullptr) dbb_class = self->linker()->FindClass("Ljava/nio/ByteBuffer;");
    if (dbb_class == nullptr) return nullptr;

    // Held across the ByteOrder initialiser below.
    GcHandleScope handles;
    DexObject* obj = handles.Hold(self->linker()->AllocObject(dbb_class));
    if (obj == nullptr) return nullptr;

    const DexField* f_addr = dbb_class->FindInstanceField("address", "J");
    if (f_addr != nullptr) {
        obj->SetField<int64_t>(f_addr->offset_or_slot, reinterpret_cast<int64_t>(address));
    }
    const DexField* f_cap = dbb_class->FindInstanceField("capacity", "I");
    if (f_cap != nullptr) {
        obj->SetField<int32_t>(f_cap->offset_or_slot, static_cast<int32_t>(capacity));
    }
    const DexField* f_lim = dbb_class->FindInstanceField("limit", "I");
    if (f_lim != nullptr) {
        obj->SetField<int32_t>(f_lim->offset_or_slot, static_cast<int32_t>(capacity));
    }
    const DexField* f_mark = dbb_class->FindInstanceField("mark", "I");
    if (f_mark != nullptr) {
        obj->SetField<int32_t>(f_mark->offset_or_slot, -1);
    }
    const DexField* f_order = dbb_class->FindInstanceField("order", "Ljava/nio/ByteOrder;");
    if (f_order != nullptr) {
        DexClass* bo_class = self->linker()->FindClass("Ljava/nio/ByteOrder;");
        if (bo_class != nullptr &&
            (self->interpreter() == nullptr || self->interpreter()->EnsureInitialized(bo_class))) {
            const DexField* f_be = bo_class->FindStaticField("BIG_ENDIAN", "Ljava/nio/ByteOrder;");
            if (f_be != nullptr && f_be->offset_or_slot < bo_class->static_values.size()) {
                obj->SetField<DexObject*>(f_order->offset_or_slot,
                                          bo_class->static_values[f_be->offset_or_slot].l);
            }
        }
    }

    return self->AddLocalRef(obj);
}

void* JNICALL GetDirectBufferAddress(JNIEnv*, jobject buf) {
    DexObject* obj = Obj(buf);
    if (obj == nullptr || obj->clazz == nullptr) return nullptr;

    const DexField* f_addr = obj->clazz->FindInstanceField("address", "J");
    if (f_addr != nullptr) {
        int64_t addr = obj->GetField<int64_t>(f_addr->offset_or_slot);
        // Diagnostic: native writers mix through this pointer; 0 means crash.
        static std::atomic<int> s_logged{0};
        const int n = s_logged.load();
        if (n < 8 || (addr == 0 && n < 20)) {
            ++s_logged;
            int32_t cap = -1;
            if (const DexField* f_cap = obj->clazz->FindInstanceField("capacity", "I")) {
                cap = obj->GetField<int32_t>(f_cap->offset_or_slot);
            }
            std::fprintf(stderr, "[KuDroidBuf] GetDirectBufferAddress addr=%p cap=%d%s\n",
                         reinterpret_cast<void*>(static_cast<uintptr_t>(addr)), cap,
                         addr == 0 ? " NULL-DEST" : "");
        }
        return reinterpret_cast<void*>(addr);
    }
    return nullptr;
}

jlong JNICALL GetDirectBufferCapacity(JNIEnv*, jobject buf) {
    DexObject* obj = Obj(buf);
    if (obj == nullptr || obj->clazz == nullptr) return -1;

    const DexField* f_cap = obj->clazz->FindInstanceField("capacity", "I");
    if (f_cap != nullptr) {
        return obj->GetField<int32_t>(f_cap->offset_or_slot);
    }
    return -1;
}

jmethodID JNICALL FromReflectedMethod(JNIEnv*, jobject method) {
    DexObject* obj = Obj(method);
    if (obj == nullptr || obj->clazz == nullptr) {
        std::fprintf(stderr, "[KuART][JNI] FromReflectedMethod with null/invalid object\n");
        return nullptr;
    }
    const DexField* f_handle = obj->clazz->FindInstanceField("artMethod", "J");
    if (f_handle != nullptr) {
        int64_t m = obj->GetField<int64_t>(f_handle->offset_or_slot);
        if (m == 0) {
            std::fprintf(stderr, "[KuART][JNI] FromReflectedMethod with zero artMethod\n");
        } else if (JnibridgeTraceActive()) {
            const DexMethod* dm = reinterpret_cast<const DexMethod*>(
                static_cast<uintptr_t>(m));
            std::fprintf(stderr, "[KuART][JNIBRIDGE] FromReflectedMethod -> %s.%s%s\n",
                         dm->declaring_class != nullptr
                             ? dm->declaring_class->PrettyName().c_str()
                             : "?",
                         dm->name != nullptr ? dm->name : "?",
                         dm->signature != nullptr ? dm->signature : "?");
        }
        return reinterpret_cast<jmethodID>(m);
    }
    std::fprintf(stderr, "[KuART][JNI] FromReflectedMethod with no artMethod field\n");
    return nullptr;
}

jfieldID JNICALL FromReflectedField(JNIEnv*, jobject field) {
    DexObject* obj = Obj(field);
    if (obj == nullptr || obj->clazz == nullptr) return nullptr;
    const DexField* f_handle = obj->clazz->FindInstanceField("artField", "J");
    if (f_handle != nullptr) {
        int64_t f = obj->GetField<int64_t>(f_handle->offset_or_slot);
        if (JnibridgeTraceActive()) {
            const DexField* df =
                reinterpret_cast<const DexField*>(static_cast<uintptr_t>(f));
            std::fprintf(stderr, "[KuART][JNIBRIDGE] FromReflectedField -> %s.%s\n",
                         (df != nullptr && df->declaring_class != nullptr)
                             ? df->declaring_class->PrettyName().c_str()
                             : "?",
                         (df != nullptr && df->name != nullptr) ? df->name : "?");
        }
        return reinterpret_cast<jfieldID>(f);
    }
    return nullptr;
}

jobject JNICALL ToReflectedMethod(JNIEnv* env, jclass clazz, jmethodID methodID, jboolean /*isStatic*/) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || methodID == nullptr) return nullptr;
    DexMethod* m = reinterpret_cast<DexMethod*>(methodID);
    DexClass* method_cls = self->linker()->FindClass("Ljava/lang/reflect/Method;");
    if (method_cls == nullptr) return nullptr;
    DexObject* obj = self->linker()->AllocObject(method_cls);
    if (obj == nullptr) return nullptr;
    const DexField* f_handle = method_cls->FindInstanceField("artMethod", "J");
    if (f_handle != nullptr) {
        obj->SetField<int64_t>(f_handle->offset_or_slot, reinterpret_cast<int64_t>(methodID));
    }
    // Fill declaringClass/name; null traps later reflective uses.
    DexClass* declaring = (m->declaring_class != nullptr) ? m->declaring_class
                         : CheckedCls(self, clazz);
    const DexField* f_decl = method_cls->FindInstanceField("declaringClass", "Ljava/lang/Class;");
    if (f_decl != nullptr && declaring != nullptr) {
        obj->SetField<DexObject*>(f_decl->offset_or_slot,
                                  self->linker()->GetClassObject(declaring));
    }
    const DexField* f_name = method_cls->FindInstanceField("name", "Ljava/lang/String;");
    if (f_name != nullptr && m->name != nullptr) {
        obj->SetField<DexObject*>(f_name->offset_or_slot, self->linker()->NewString(m->name));
    }
    return self->AddLocalRef(obj);
}

jobject JNICALL ToReflectedField(JNIEnv* env, jclass clazz, jfieldID fieldID, jboolean /*isStatic*/) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || fieldID == nullptr) return nullptr;
    DexField* f = reinterpret_cast<DexField*>(fieldID);
    DexClass* field_cls = self->linker()->FindClass("Ljava/lang/reflect/Field;");
    if (field_cls == nullptr) return nullptr;
    DexObject* obj = self->linker()->AllocObject(field_cls);
    if (obj == nullptr) return nullptr;
    const DexField* f_handle = field_cls->FindInstanceField("artField", "J");
    if (f_handle != nullptr) {
        obj->SetField<int64_t>(f_handle->offset_or_slot, reinterpret_cast<int64_t>(fieldID));
    }
    // Same completeness rule as ToReflectedMethod above: a Field with null
    // declaringClass/name poisons every later reflective use of it.
    DexClass* declaring = (f->declaring_class != nullptr) ? f->declaring_class
                         : CheckedCls(self, clazz);
    const DexField* f_decl = field_cls->FindInstanceField("declaringClass", "Ljava/lang/Class;");
    if (f_decl != nullptr && declaring != nullptr) {
        obj->SetField<DexObject*>(f_decl->offset_or_slot,
                                  self->linker()->GetClassObject(declaring));
    }
    const DexField* f_name = field_cls->FindInstanceField("name", "Ljava/lang/String;");
    if (f_name != nullptr && f->name != nullptr) {
        obj->SetField<DexObject*>(f_name->offset_or_slot, self->linker()->NewString(f->name));
    }
    return self->AddLocalRef(obj);
}

jobject JNICALL GetModule(JNIEnv*, jclass) { return nullptr; }
jboolean JNICALL IsVirtualThread(JNIEnv*, jobject) { return JNI_FALSE; }
jboolean JNICALL HasIdentity(JNIEnv*, jobject) { return JNI_TRUE; }

// JavaVM.

jint JNICALL DestroyJavaVM(JavaVM*) { return JNI_OK; }

jint JNICALL AttachCurrentThread(JavaVM* vm, void** penv, void*) {
    DexJniEnv* self = DexJniEnv::FromVm(vm);
    if (self == nullptr || penv == nullptr) return JNI_ERR;
    DexJniEnv::AttachThread();
    *penv = self->env();
    return JNI_OK;
}

jint JNICALL DetachCurrentThread(JavaVM* vm) {
    // The thread's JNI references are read by the collector under the VM lock.
    kudroid::kuart::VmLockGuard vm_lock;
    DexJniEnv* self = DexJniEnv::FromVm(vm);
    if (self != nullptr && self->interpreter() != nullptr) {
        self->interpreter()->ClearPendingException();
    }
    DexJniEnv::DetachThread();
    return JNI_OK;
}

jint JNICALL GetEnv(JavaVM* vm, void** penv, jint version) {
    DexJniEnv* self = DexJniEnv::FromVm(vm);
    if (self == nullptr || penv == nullptr) return JNI_ERR;
    if (!JniLibraryRegistry::IsSupportedVersion(version)) {
        *penv = nullptr;
        return JNI_EVERSION;
    }
    if (!DexJniEnv::IsThreadAttached()) {
        *penv = nullptr;
        return JNI_EDETACHED;
    }
    *penv = self->env();
    return JNI_OK;
}

jint JNICALL AttachCurrentThreadAsDaemon(JavaVM* vm, void** penv, void* args) {
    return AttachCurrentThread(vm, penv, args);
}

