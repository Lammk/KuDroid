// String.

jstring JNICALL NewStringUTF(JNIEnv* env, const char* utf) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || utf == nullptr) return nullptr;
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] NewStringUTF \"%.64s\"\n", utf);
    }
    return reinterpret_cast<jstring>(self->AddLocalRef(self->linker()->NewString(utf)));
}

jsize JNICALL GetStringUTFLength(JNIEnv*, jstring str) {
    DexString* s = Str(str);
    return s != nullptr ? static_cast<jsize>(s->length) : 0;
}

// Returns a copy, as ART does: it stays valid until ReleaseStringUTFChars even when the
// string itself is no longer referenced.
const char* JNICALL GetStringUTFChars(JNIEnv* env, jstring str, jboolean* isCopy) {
    DexString* s = Str(str);
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetStringUTFChars len=%u \"%.64s\"\n",
                     s != nullptr ? s->length : 0,
                     (s != nullptr && s->utf8 != nullptr) ? s->utf8 : "(null)");
    }
    if (s == nullptr) return nullptr;
    const size_t length = s->utf8 != nullptr ? s->length : 0;
    auto* copy = static_cast<char*>(std::malloc(length + 1));
    if (copy == nullptr) {
        ThrowLookupFailure(Self(env), "Ljava/lang/OutOfMemoryError;", "GetStringUTFChars");
        return nullptr;
    }
    if (length > 0) std::memcpy(copy, s->utf8, length);
    copy[length] = '\0';
    if (isCopy != nullptr) *isCopy = JNI_TRUE;
    return copy;
}

void JNICALL ReleaseStringUTFChars(JNIEnv*, jstring, const char* chars) {
    std::free(const_cast<char*>(chars));
}

// Convert stored UTF-8 strings for UTF-16 JNI access.

void DecodeUtf8ToUtf16(const char* utf8, uint32_t byteLen, std::vector<jchar>* out) {
    out->clear();
    if (utf8 == nullptr || byteLen == 0) return;
    out->reserve(byteLen);
    for (uint32_t i = 0; i < byteLen;) {
        const auto b0 = static_cast<uint8_t>(utf8[i]);
        if (b0 < 0x80) {
            out->push_back(b0);
            ++i;
            continue;
        }
        uint32_t cp = 0;
        uint32_t seq = 1;
        if ((b0 & 0xE0) == 0xC0) {
            cp = b0 & 0x1Fu;
            seq = 2;
        } else if ((b0 & 0xF0) == 0xE0) {
            cp = b0 & 0x0Fu;
            seq = 3;
        } else {
            cp = b0 & 0x07u;
            seq = 4;
        }
        if (i + seq > byteLen) {
            out->push_back(0xFFFDu);
            break;
        }
        for (uint32_t k = 1; k < seq; ++k) {
            cp = (cp << 6) | (static_cast<uint8_t>(utf8[i + k]) & 0x3Fu);
        }
        i += seq;
        if (cp >= 0x10000u) {
            cp -= 0x10000u;
            out->push_back(static_cast<jchar>(0xD800u + (cp >> 10)));
            out->push_back(static_cast<jchar>(0xDC00u + (cp & 0x3FFu)));
        } else {
            out->push_back(static_cast<jchar>(cp));
        }
    }
}

void EncodeUtf16ToUtf8(const jchar* unicode, jsize len, std::string* out) {
    out->clear();
    if (unicode == nullptr || len <= 0) return;
    out->reserve(static_cast<size_t>(len));
    for (jsize i = 0; i < len; ++i) {
        uint32_t cp = unicode[i];
        if (cp >= 0xD800u && cp <= 0xDBFFu && i + 1 < len &&
            unicode[i + 1] >= 0xDC00u && unicode[i + 1] <= 0xDFFFu) {
            cp = 0x10000u + ((cp - 0xD800u) << 10) + (unicode[++i] - 0xDC00u);
        }
        if (cp > 0 && cp <= 0x7Fu) {
            out->push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out->push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out->push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out->push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
}

jsize JNICALL GetStringLength(JNIEnv*, jstring str) {
    DexString* s = Str(str);
    if (s == nullptr) return 0;
    if (s->ascii) return static_cast<jsize>(s->length);
    if (s->utf16_length_computed) return static_cast<jsize>(s->utf16_length);
    std::vector<jchar> units;
    DecodeUtf8ToUtf16(s->utf8, s->length, &units);
    s->utf16_length = static_cast<uint32_t>(units.size());
    s->utf16_length_computed = true;
    return static_cast<jsize>(s->utf16_length);
}

const jchar* JNICALL GetStringChars(JNIEnv*, jstring str, jboolean* isCopy) {
    DexString* s = Str(str);
    if (s == nullptr) return nullptr;
    if (s->ascii) {
        auto* buf = static_cast<jchar*>(std::malloc((s->length + 1) * sizeof(jchar)));
        if (buf == nullptr) return nullptr;
        for (uint32_t i = 0; i < s->length; ++i) {
            buf[i] = static_cast<jchar>(static_cast<uint8_t>(s->utf8[i]));
        }
        buf[s->length] = 0;
        if (isCopy != nullptr) *isCopy = JNI_TRUE;
        return buf;
    }
    std::vector<jchar> units;
    DecodeUtf8ToUtf16(s->utf8, s->length, &units);
    auto* buf = static_cast<jchar*>(std::malloc((units.size() + 1) * sizeof(jchar)));
    if (buf == nullptr) return nullptr;
    if (!units.empty()) std::memcpy(buf, units.data(), units.size() * sizeof(jchar));
    buf[units.size()] = 0;
    if (isCopy != nullptr) *isCopy = JNI_TRUE;
    return buf;
}

void JNICALL ReleaseStringChars(JNIEnv*, jstring, const jchar* chars) {
    std::free(const_cast<jchar*>(chars));
}

jstring JNICALL NewString(JNIEnv* env, const jchar* unicode, jsize len) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || unicode == nullptr || len < 0) return nullptr;
    std::string utf8;
    EncodeUtf16ToUtf8(unicode, len, &utf8);
    return reinterpret_cast<jstring>(self->AddLocalRef(self->linker()->NewString(utf8)));
}

void JNICALL GetStringRegion(JNIEnv* env, jstring str, jsize start, jsize len, jchar* buf) {
    DexJniEnv* self = Self(env);
    DexString* s = Str(str);
    if (s == nullptr || buf == nullptr) return;
    if (s->ascii) {
        if (start < 0 || len < 0 || static_cast<int64_t>(start) + len > s->length) {
            if (self != nullptr) {
                ThrowLookupFailure(self, "Ljava/lang/StringIndexOutOfBoundsException;",
                                   "GetStringRegion range");
            }
            return;
        }
        for (jsize i = 0; i < len; ++i) {
            buf[i] = static_cast<jchar>(static_cast<uint8_t>(s->utf8[start + i]));
        }
        return;
    }
    std::vector<jchar> units;
    DecodeUtf8ToUtf16(s->utf8, s->length, &units);
    if (start < 0 || len < 0 || static_cast<size_t>(start) + static_cast<size_t>(len) > units.size()) {
        if (self != nullptr) {
            ThrowLookupFailure(self, "Ljava/lang/StringIndexOutOfBoundsException;",
                               "GetStringRegion range");
        }
        return;
    }
    if (len > 0) std::memcpy(buf, units.data() + start, static_cast<size_t>(len) * sizeof(jchar));
}

void JNICALL GetStringUTFRegion(JNIEnv* env, jstring str, jsize start, jsize len, char* buf) {
    DexJniEnv* self = Self(env);
    DexString* s = Str(str);
    if (s == nullptr || buf == nullptr) return;
    if (s->ascii) {
        if (start < 0 || len < 0 || static_cast<int64_t>(start) + len > s->length) {
            if (self != nullptr) {
                ThrowLookupFailure(self, "Ljava/lang/StringIndexOutOfBoundsException;",
                                   "GetStringUTFRegion range");
            }
            return;
        }
        std::memcpy(buf, s->utf8 + start, static_cast<size_t>(len));
        buf[len] = '\0';
        return;
    }
    std::vector<jchar> units;
    DecodeUtf8ToUtf16(s->utf8, s->length, &units);
    if (start < 0 || len < 0 || static_cast<size_t>(start) + static_cast<size_t>(len) > units.size()) {
        if (self != nullptr) {
            ThrowLookupFailure(self, "Ljava/lang/StringIndexOutOfBoundsException;",
                               "GetStringUTFRegion range");
        }
        return;
    }
    std::string utf8;
    EncodeUtf16ToUtf8(units.data() + start, len, &utf8);
    std::memcpy(buf, utf8.data(), utf8.size());
    buf[utf8.size()] = '\0';
}

const jchar* JNICALL GetStringCritical(JNIEnv* env, jstring str, jboolean* isCopy) {
    return GetStringChars(env, str, isCopy);
}

void JNICALL ReleaseStringCritical(JNIEnv* env, jstring str, const jchar* chars) {
    ReleaseStringChars(env, str, chars);
}

jlong JNICALL GetStringUTFLengthAsLong(JNIEnv*, jstring str) {
    DexString* s = Str(str);
    return s != nullptr ? static_cast<jlong>(s->length) : 0;
}

// Array.

jsize JNICALL GetArrayLength(JNIEnv*, jarray array) {
    DexArray* a = Arr(array);
    const jsize len = a != nullptr ? a->length : 0;
    if (JnibridgeTraceActive()) {
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetArrayLength -> %d\n", len);
    }
    return len;
}

// Primitive array: array class name is descriptor with '[' in front.
jarray NewPrimitiveArray(JNIEnv* env, const char* array_descriptor, jsize len) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || len < 0) return nullptr;
    DexClass* klass = self->linker()->FindClass(array_descriptor);
    if (klass == nullptr) return nullptr;
    return reinterpret_cast<jarray>(self->AddLocalRef(self->linker()->AllocArray(klass, len)));
}

jbooleanArray JNICALL NewBooleanArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jbooleanArray>(NewPrimitiveArray(env, "[Z", len));
}
jbyteArray JNICALL NewByteArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jbyteArray>(NewPrimitiveArray(env, "[B", len));
}
jcharArray JNICALL NewCharArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jcharArray>(NewPrimitiveArray(env, "[C", len));
}
jshortArray JNICALL NewShortArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jshortArray>(NewPrimitiveArray(env, "[S", len));
}
jintArray JNICALL NewIntArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jintArray>(NewPrimitiveArray(env, "[I", len));
}
jlongArray JNICALL NewLongArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jlongArray>(NewPrimitiveArray(env, "[J", len));
}
jfloatArray JNICALL NewFloatArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jfloatArray>(NewPrimitiveArray(env, "[F", len));
}
jdoubleArray JNICALL NewDoubleArray(JNIEnv* env, jsize len) {
    return reinterpret_cast<jdoubleArray>(NewPrimitiveArray(env, "[D", len));
}

jobjectArray JNICALL NewObjectArray(JNIEnv* env, jsize len, jclass clazz, jobject init) {
    DexJniEnv* self = Self(env);
    if (self == nullptr || len < 0) return nullptr;
    DexClass* component = CheckedCls(self, clazz);
    if (component == nullptr) return nullptr;

    std::string array_descriptor = "[";
    array_descriptor += component->descriptor;
    DexClass* array_class = self->linker()->FindClass(array_descriptor.c_str());
    if (array_class == nullptr) return nullptr;

    DexArray* arr = self->linker()->AllocArray(array_class, len);
    if (arr == nullptr) return nullptr;
    if (init != nullptr) {
        DexObject* init_obj = ToJavaObject(self, init);
        for (jsize i = 0; i < len; ++i) arr->Set<DexObject*>(i, init_obj);
    }
    return reinterpret_cast<jobjectArray>(self->AddLocalRef(arr));
}

jobject JNICALL GetObjectArrayElement(JNIEnv* env, jobjectArray array, jsize index) {
    DexJniEnv* self = Self(env);
    DexArray* a = Arr(array);
    if (self == nullptr || a == nullptr) return nullptr;
    if (index < 0 || index >= a->length) {
        ThrowLookupFailure(self, "Ljava/lang/ArrayIndexOutOfBoundsException;",
                           "GetObjectArrayElement index out of bounds");
        return nullptr;
    }
    DexObject* elem = a->Get<DexObject*>(index);
    if (JnibridgeTraceActive()) {
        DexClass* ec =
            (elem != nullptr && self->linker() != nullptr)
                ? self->linker()->ClassOfObject(elem)
                : nullptr;
        std::fprintf(stderr, "[KuART][JNIBRIDGE] GetObjectArrayElement [%d] -> %s\n",
                     index, ec != nullptr ? ec->PrettyName().c_str() : "(null)");
    }
    return self->AddLocalRef(elem);
}

void JNICALL SetObjectArrayElement(JNIEnv* env, jobjectArray array, jsize index, jobject val) {
    DexJniEnv* self = Self(env);
    DexArray* a = Arr(array);
    if (a == nullptr) return;
    if (index < 0 || index >= a->length) {
        ThrowLookupFailure(self, "Ljava/lang/ArrayIndexOutOfBoundsException;",
                           "SetObjectArrayElement index out of bounds");
        return;
    }
    a->Set<DexObject*>(index, ToJavaObject(self, val));
}

// Get<Type>ArrayElements returns the array's own storage (objects never move) and pins the
// array until a release other than JNI_COMMIT, which keeps the elements valid.
#define DEXRT_DEFINE_ARRAY(NAME, ELEM_TYPE, ARRAY_TYPE)                              \
    ELEM_TYPE* JNICALL Get##NAME##ArrayElements(JNIEnv* env, ARRAY_TYPE array,       \
                                               jboolean* isCopy) {                   \
        DexArray* a = Arr(array);                                                     \
        if (a == nullptr) return nullptr;                                             \
        if (DexJniEnv* self = Self(env)) self->PinArray(a);                           \
        if (isCopy != nullptr) *isCopy = JNI_FALSE;                                   \
        return reinterpret_cast<ELEM_TYPE*>(a->Data());                               \
    }                                                                                 \
    void JNICALL Release##NAME##ArrayElements(JNIEnv* env, ARRAY_TYPE array,         \
                                             ELEM_TYPE*, jint mode) {                 \
        if (mode == JNI_COMMIT) return;                                               \
        if (DexJniEnv* self = Self(env)) self->UnpinArray(Arr(array));                \
    }                                                                                 \
    void JNICALL Get##NAME##ArrayRegion(JNIEnv* env, ARRAY_TYPE array, jsize start,   \
                                       jsize len, ELEM_TYPE* buf) {                   \
        DexArray* a = Arr(array);                                                     \
        if (a == nullptr || buf == nullptr) return;                                   \
        if (start < 0 || len < 0 ||                                                   \
            static_cast<int64_t>(start) + static_cast<int64_t>(len) > a->length) {    \
            ThrowLookupFailure(Self(env), "Ljava/lang/ArrayIndexOutOfBoundsException;", \
                               "Get" #NAME "ArrayRegion out of bounds");              \
            return;                                                                   \
        }                                                                             \
        if (len == 0) return;                                                         \
        std::memcpy(buf, a->Data() + static_cast<size_t>(start) * sizeof(ELEM_TYPE),  \
                    static_cast<size_t>(len) * sizeof(ELEM_TYPE));                    \
    }                                                                                 \
    void JNICALL Set##NAME##ArrayRegion(JNIEnv* env, ARRAY_TYPE array, jsize start,   \
                                       jsize len, const ELEM_TYPE* buf) {             \
        DexArray* a = Arr(array);                                                     \
        if (a == nullptr || buf == nullptr) return;                                   \
        if (start < 0 || len < 0 ||                                                   \
            static_cast<int64_t>(start) + static_cast<int64_t>(len) > a->length) {    \
            ThrowLookupFailure(Self(env), "Ljava/lang/ArrayIndexOutOfBoundsException;", \
                               "Set" #NAME "ArrayRegion out of bounds");              \
            return;                                                                   \
        }                                                                             \
        if (len == 0) return;                                                         \
        std::memcpy(a->Data() + static_cast<size_t>(start) * sizeof(ELEM_TYPE), buf,  \
                    static_cast<size_t>(len) * sizeof(ELEM_TYPE));                    \
    }

DEXRT_DEFINE_ARRAY(Boolean, jboolean, jbooleanArray)
DEXRT_DEFINE_ARRAY(Byte, jbyte, jbyteArray)
DEXRT_DEFINE_ARRAY(Char, jchar, jcharArray)
DEXRT_DEFINE_ARRAY(Short, jshort, jshortArray)
DEXRT_DEFINE_ARRAY(Int, jint, jintArray)
DEXRT_DEFINE_ARRAY(Long, jlong, jlongArray)
DEXRT_DEFINE_ARRAY(Float, jfloat, jfloatArray)
DEXRT_DEFINE_ARRAY(Double, jdouble, jdoubleArray)

#undef DEXRT_DEFINE_ARRAY

void* JNICALL GetPrimitiveArrayCritical(JNIEnv* env, jarray array, jboolean* isCopy) {
    DexArray* a = Arr(array);
    if (a == nullptr) return nullptr;
    if (DexJniEnv* self = Self(env)) self->PinArray(a);
    if (isCopy != nullptr) *isCopy = JNI_FALSE;
    return a->Data();
}

void JNICALL ReleasePrimitiveArrayCritical(JNIEnv* env, jarray array, void*, jint mode) {
    if (mode == JNI_COMMIT) return;
    if (DexJniEnv* self = Self(env)) self->UnpinArray(Arr(array));
}

