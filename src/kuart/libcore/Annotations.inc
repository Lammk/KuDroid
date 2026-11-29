// DEX runtime annotation decoder for Class / Method / Constructor / Field.

const char* FindAnnotationMemberReturnDesc(DexClass* ann_klass, const char* member_name) {
    if (ann_klass == nullptr || member_name == nullptr) return nullptr;
    for (const DexMethod& m : ann_klass->virtual_methods) {
        if (m.name != nullptr && std::strcmp(m.name, member_name) == 0 &&
            m.signature != nullptr && std::strncmp(m.signature, "()", 2) == 0) {
            return m.signature + 2;
        }
    }
    return nullptr;
}

// Decoded values are collected in C++ containers while nested Java runs (boxing, enum
// initialisers, the annotation factory), so every object made here is held in `handles`,
// which the outermost caller keeps open until the results are cached.
DexObject* DecodeEncodedAnnotationBody(Interpreter* interp, DexClassLinker* linker,
                                       const art::DexFile& dex_file,
                                       const uint8_t** ptr, GcHandleScope& handles,
                                       bool apply_defaults);

DexObject* DecodeEncodedValueAsObject(Interpreter* interp, DexClassLinker* linker,
                                      const art::DexFile& dex_file,
                                      const uint8_t** ptr, GcHandleScope& handles,
                                      const char* expected_desc,
                                      DexValue* out_scalar = nullptr,
                                      char* out_prim_kind = nullptr) {
    const uint8_t header = *(*ptr)++;
    const uint8_t value_type = header & art::DexFile::kDexAnnotationValueTypeMask;
    const int value_arg = static_cast<int>(header >> art::DexFile::kDexAnnotationValueArgShift);
    const uint8_t* data = *ptr;

    DexValue scalar;
    char prim_kind = '\0';
    DexObject* ref_obj = nullptr;
    bool is_ref = false;

    switch (value_type) {
        case art::DexFile::kDexAnnotationByte:
            *ptr += value_arg + 1;
            scalar = DexValue::Int(art::DexFile::ReadSignedInt(data, value_arg));
            prim_kind = 'B';
            break;
        case art::DexFile::kDexAnnotationShort:
            *ptr += value_arg + 1;
            scalar = DexValue::Int(art::DexFile::ReadSignedInt(data, value_arg));
            prim_kind = 'S';
            break;
        case art::DexFile::kDexAnnotationChar:
            *ptr += value_arg + 1;
            scalar = DexValue::Int(static_cast<int32_t>(
                art::DexFile::ReadUnsignedInt(data, value_arg, false)));
            prim_kind = 'C';
            break;
        case art::DexFile::kDexAnnotationInt:
            *ptr += value_arg + 1;
            scalar = DexValue::Int(art::DexFile::ReadSignedInt(data, value_arg));
            prim_kind = 'I';
            break;
        case art::DexFile::kDexAnnotationLong:
            *ptr += value_arg + 1;
            scalar = DexValue::Long(art::DexFile::ReadSignedLong(data, value_arg));
            prim_kind = 'J';
            break;
        case art::DexFile::kDexAnnotationFloat: {
            *ptr += value_arg + 1;
            const uint32_t bits = art::DexFile::ReadUnsignedInt(data, value_arg, true);
            float f = 0.0f;
            std::memcpy(&f, &bits, sizeof(f));
            scalar = DexValue::Float(f);
            prim_kind = 'F';
            break;
        }
        case art::DexFile::kDexAnnotationDouble: {
            *ptr += value_arg + 1;
            const uint64_t bits = art::DexFile::ReadUnsignedLong(data, value_arg, true);
            double d = 0.0;
            std::memcpy(&d, &bits, sizeof(d));
            scalar = DexValue::Double(d);
            prim_kind = 'D';
            break;
        }
        case art::DexFile::kDexAnnotationBoolean:
            scalar = DexValue::Int(value_arg != 0 ? 1 : 0);
            prim_kind = 'Z';
            break;
        case art::DexFile::kDexAnnotationNull:
            is_ref = true;
            ref_obj = nullptr;
            break;
        case art::DexFile::kDexAnnotationString: {
            *ptr += value_arg + 1;
            const uint32_t str_idx = art::DexFile::ReadUnsignedInt(data, value_arg, false);
            const char* utf8 = str_idx < dex_file.NumStringIds()
                                   ? dex_file.StringDataByIdx(art::dex::StringIndex(str_idx))
                                   : nullptr;
            ref_obj = utf8 ? handles.Hold(reinterpret_cast<DexObject*>(linker->NewString(utf8)))
                           : nullptr;
            is_ref = true;
            break;
        }
        case art::DexFile::kDexAnnotationType: {
            *ptr += value_arg + 1;
            const uint32_t type_idx = art::DexFile::ReadUnsignedInt(data, value_arg, false);
            const char* desc = type_idx < dex_file.NumTypeIds()
                                   ? dex_file.StringByTypeIdx(art::dex::TypeIndex(type_idx))
                                   : nullptr;
            DexClass* cls = desc ? linker->FindClass(desc) : nullptr;
            ref_obj = cls ? linker->GetClassObject(cls) : nullptr;
            is_ref = true;
            break;
        }
        case art::DexFile::kDexAnnotationEnum: {
            *ptr += value_arg + 1;
            const uint32_t field_idx = art::DexFile::ReadUnsignedInt(data, value_arg, false);
            if (field_idx < dex_file.NumFieldIds()) {
                const art::dex::FieldId& fid = dex_file.GetFieldId(field_idx);
                const char* enum_desc = dex_file.StringByTypeIdx(fid.class_idx_);
                const char* enum_name = dex_file.GetFieldName(fid);
                const char* f_desc = dex_file.GetFieldTypeDescriptor(fid);
                DexClass* enum_cls = enum_desc ? linker->FindClassNoStub(enum_desc) : nullptr;
                if (enum_cls != nullptr && !enum_cls->is_stub) {
                    if (interp->EnsureInitialized(enum_cls)) {
                        if (DexField* ef = enum_cls->FindStaticField(enum_name, f_desc)) {
                            if (ef->offset_or_slot < enum_cls->static_values.size()) {
                                ref_obj = enum_cls->static_values[ef->offset_or_slot].l;
                            }
                        }
                    } else if (interp->HasPendingException()) {
                        interp->ClearPendingException();
                    }
                }
            }
            is_ref = true;
            break;
        }
        case art::DexFile::kDexAnnotationAnnotation:
            ref_obj = DecodeEncodedAnnotationBody(interp, linker, dex_file, ptr, handles, true);
            is_ref = true;
            break;
        case art::DexFile::kDexAnnotationArray: {
            const uint32_t count = art::DecodeUnsignedLeb128(ptr);
            const char* arr_desc = (expected_desc != nullptr && expected_desc[0] == '[')
                                       ? expected_desc
                                       : "[Ljava/lang/Object;";
            const char* elem_desc = arr_desc + 1;
            const char elem_kind = elem_desc[0];
            const bool prim_arr =
                elem_kind == 'Z' || elem_kind == 'B' || elem_kind == 'S' || elem_kind == 'C' ||
                elem_kind == 'I' || elem_kind == 'J' || elem_kind == 'F' || elem_kind == 'D';
            if (prim_arr) {
                DexClass* arr_cls = linker->FindClass(arr_desc);
                DexArray* arr =
                    arr_cls ? handles.Hold(linker->AllocArray(arr_cls, static_cast<int32_t>(count)))
                            : nullptr;
                for (uint32_t i = 0; i < count; ++i) {
                    DexValue ev;
                    char ek = '\0';
                    DecodeEncodedValueAsObject(interp, linker, dex_file, ptr, handles, elem_desc,
                                               &ev, &ek);
                    if (arr == nullptr) continue;
                    switch (elem_kind) {
                        case 'Z': reinterpret_cast<uint8_t*>(arr + 1)[i] = ev.i != 0 ? 1 : 0; break;
                        case 'B': reinterpret_cast<int8_t*>(arr + 1)[i] = static_cast<int8_t>(ev.i); break;
                        case 'S': reinterpret_cast<int16_t*>(arr + 1)[i] = static_cast<int16_t>(ev.i); break;
                        case 'C': reinterpret_cast<uint16_t*>(arr + 1)[i] = static_cast<uint16_t>(ev.i); break;
                        case 'I': reinterpret_cast<int32_t*>(arr + 1)[i] = ev.i; break;
                        case 'J': reinterpret_cast<int64_t*>(arr + 1)[i] = ev.j; break;
                        case 'F': reinterpret_cast<float*>(arr + 1)[i] = ev.f; break;
                        case 'D': reinterpret_cast<double*>(arr + 1)[i] = ev.d; break;
                    }
                }
                ref_obj = reinterpret_cast<DexObject*>(arr);
            } else {
                std::vector<DexObject*> elems;
                elems.reserve(count);
                for (uint32_t i = 0; i < count; ++i) {
                    elems.push_back(DecodeEncodedValueAsObject(interp, linker, dex_file, ptr,
                                                               handles, elem_desc));
                }
                ref_obj = handles.Hold(
                    reinterpret_cast<DexObject*>(NewRefArray(linker, arr_desc, elems)));
            }
            is_ref = true;
            break;
        }
        default:
            *ptr += value_arg + 1;
            is_ref = true;
            ref_obj = nullptr;
            break;
    }

    if (is_ref) {
        if (out_scalar) *out_scalar = DexValue::Ref(ref_obj);
        if (out_prim_kind) *out_prim_kind = '\0';
        return ref_obj;
    }

    if (out_scalar) *out_scalar = scalar;
    if (out_prim_kind) *out_prim_kind = prim_kind;

    const char box_kind =
        (expected_desc != nullptr &&
         (expected_desc[0] == 'Z' || expected_desc[0] == 'B' || expected_desc[0] == 'S' ||
          expected_desc[0] == 'C' || expected_desc[0] == 'I' || expected_desc[0] == 'J' ||
          expected_desc[0] == 'F' || expected_desc[0] == 'D'))
            ? expected_desc[0]
            : prim_kind;
    char desc_buf[2] = {box_kind, '\0'};
    return handles.Hold(BoxValue(interp, desc_buf, scalar));
}

void ApplyAnnotationDefaults(Interpreter* interp, DexClassLinker* linker, DexClass* ann_klass,
                             std::vector<std::string>* names,
                             std::vector<DexObject*>* values, GcHandleScope& handles) {
    if (ann_klass == nullptr || ann_klass->dex_file == nullptr ||
        ann_klass->class_def == nullptr || ann_klass->class_def->annotations_off_ == 0) {
        return;
    }
    const art::DexFile& dex_file = *ann_klass->dex_file;
    if (ann_klass->class_def->annotations_off_ >= dex_file.DataSize()) return;
    const art::dex::AnnotationsDirectoryItem* dir =
        dex_file.GetAnnotationsDirectory(*ann_klass->class_def);
    if (dir == nullptr || dir->class_annotations_off_ == 0 ||
        dir->class_annotations_off_ >= dex_file.DataSize()) {
        return;
    }
    const art::dex::AnnotationSetItem* cls_set = dex_file.GetClassAnnotationSet(dir);
    if (cls_set == nullptr) return;

    DexClassLinker::LoaderScope ann_scope(linker, ann_klass->loader_id);
    for (uint32_t i = 0; i < cls_set->size_; ++i) {
        const uint32_t off = cls_set->entries_[i];
        if (off == 0 || off >= dex_file.DataSize()) continue;
        const art::dex::AnnotationItem* item = dex_file.GetAnnotationItemAtOffset(off);
        if (item == nullptr || item->visibility_ != art::DexFile::kDexVisibilitySystem) continue;

        const uint8_t* p = item->annotation_;
        const uint32_t type_idx = art::DecodeUnsignedLeb128(&p);
        const uint32_t count = art::DecodeUnsignedLeb128(&p);
        const char* sys_desc = type_idx < dex_file.NumTypeIds()
                                   ? dex_file.StringByTypeIdx(art::dex::TypeIndex(type_idx))
                                   : nullptr;
        if (sys_desc == nullptr ||
            std::strcmp(sys_desc, "Ldalvik/annotation/AnnotationDefault;") != 0) {
            continue;
        }
        for (uint32_t j = 0; j < count; ++j) {
            const uint32_t elem_name_idx = art::DecodeUnsignedLeb128(&p);
            const char* elem_name = elem_name_idx < dex_file.NumStringIds()
                                        ? dex_file.StringDataByIdx(art::dex::StringIndex(elem_name_idx))
                                        : "";
            if (std::strcmp(elem_name, "value") != 0) {
                DecodeEncodedValueAsObject(interp, linker, dex_file, &p, handles, nullptr);
                continue;
            }
            const uint8_t val_header = *p;
            if ((val_header & art::DexFile::kDexAnnotationValueTypeMask) !=
                art::DexFile::kDexAnnotationAnnotation) {
                DecodeEncodedValueAsObject(interp, linker, dex_file, &p, handles, nullptr);
                continue;
            }
            ++p;  // consume encoded_value header
            art::DecodeUnsignedLeb128(&p);  // inner annotation type_idx
            const uint32_t inner_count = art::DecodeUnsignedLeb128(&p);
            for (uint32_t k = 0; k < inner_count; ++k) {
                const uint32_t m_idx = art::DecodeUnsignedLeb128(&p);
                const char* m_name = m_idx < dex_file.NumStringIds()
                                         ? dex_file.StringDataByIdx(art::dex::StringIndex(m_idx))
                                         : "";
                bool exists = false;
                for (const std::string& n : *names) {
                    if (n == m_name) {
                        exists = true;
                        break;
                    }
                }
                if (exists) {
                    DecodeEncodedValueAsObject(interp, linker, dex_file, &p, handles, nullptr);
                    continue;
                }
                const char* expected = FindAnnotationMemberReturnDesc(ann_klass, m_name);
                names->push_back(m_name);
                values->push_back(
                    DecodeEncodedValueAsObject(interp, linker, dex_file, &p, handles, expected));
            }
        }
        break;
    }
}

DexObject* DecodeEncodedAnnotationBody(Interpreter* interp, DexClassLinker* linker,
                                       const art::DexFile& dex_file,
                                       const uint8_t** ptr, GcHandleScope& handles,
                                       bool apply_defaults) {
    const uint32_t type_idx = art::DecodeUnsignedLeb128(ptr);
    const uint32_t count = art::DecodeUnsignedLeb128(ptr);
    const char* ann_desc = type_idx < dex_file.NumTypeIds()
                               ? dex_file.StringByTypeIdx(art::dex::TypeIndex(type_idx))
                               : nullptr;
    DexClass* ann_klass = ann_desc ? linker->FindClassNoStub(ann_desc) : nullptr;
    const bool usable = ann_klass != nullptr && !ann_klass->is_stub &&
                        (ann_klass->access_flags & art::kAccAnnotation) != 0;

    std::vector<std::string> names;
    std::vector<DexObject*> values;
    if (usable) {
        names.reserve(count);
        values.reserve(count);
    }

    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t name_idx = art::DecodeUnsignedLeb128(ptr);
        const char* member_name = name_idx < dex_file.NumStringIds()
                                      ? dex_file.StringDataByIdx(art::dex::StringIndex(name_idx))
                                      : "";
        if (!usable) {
            DecodeEncodedValueAsObject(interp, linker, dex_file, ptr, handles, nullptr);
            continue;
        }
        const char* expected = FindAnnotationMemberReturnDesc(ann_klass, member_name);
        names.push_back(member_name);
        values.push_back(
            DecodeEncodedValueAsObject(interp, linker, dex_file, ptr, handles, expected));
    }

    if (!usable) return nullptr;
    if (apply_defaults) {
        ApplyAnnotationDefaults(interp, linker, ann_klass, &names, &values, handles);
    }

    DexClass* factory = linker->FindClass("Ljava/lang/reflect/AnnotationFactory;");
    if (factory == nullptr || factory->is_stub || !interp->EnsureInitialized(factory)) {
        return nullptr;
    }
    DexMethod* create = factory->FindDirectMethod(
        "create",
        "(Ljava/lang/Class;[Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/annotation/Annotation;");
    if (create == nullptr) return nullptr;

    std::vector<DexObject*> name_objs;
    name_objs.reserve(names.size());
    for (const std::string& n : names) {
        name_objs.push_back(
            handles.Hold(reinterpret_cast<DexObject*>(linker->NewString(n.c_str()))));
    }
    DexArray* names_arr = handles.Hold(NewRefArray(linker, "[Ljava/lang/String;", name_objs));
    DexArray* values_arr = handles.Hold(NewRefArray(linker, "[Ljava/lang/Object;", values));
    DexValue call_args[3] = {
        DexValue::Ref(linker->GetClassObject(ann_klass)),
        DexValue::Ref(reinterpret_cast<DexObject*>(names_arr)),
        DexValue::Ref(reinterpret_cast<DexObject*>(values_arr)),
    };
    const DexValue r = interp->Execute(create, call_args, 3);
    if (interp->HasPendingException()) {
        interp->ClearPendingException();
        return nullptr;
    }
    return handles.Hold(r.l);
}

std::vector<DexObject*> DecodeAnnotationSet(Interpreter* interp, DexClassLinker* linker,
                                            const art::DexFile& dex_file,
                                            uint32_t set_offset, GcHandleScope& handles) {
    std::vector<DexObject*> out;
    if (set_offset == 0 || set_offset >= dex_file.DataSize()) return out;
    const art::dex::AnnotationSetItem* set_item =
        reinterpret_cast<const art::dex::AnnotationSetItem*>(dex_file.DataBegin() + set_offset);
    if (set_item == nullptr) return out;
    out.reserve(set_item->size_);
    for (uint32_t i = 0; i < set_item->size_; ++i) {
        const uint32_t entry_off = set_item->entries_[i];
        if (entry_off == 0 || entry_off >= dex_file.DataSize()) continue;
        const art::dex::AnnotationItem* item = dex_file.GetAnnotationItemAtOffset(entry_off);
        if (item == nullptr || item->visibility_ != art::DexFile::kDexVisibilityRuntime) continue;
        const uint8_t* p = item->annotation_;
        if (DexObject* ann =
                DecodeEncodedAnnotationBody(interp, linker, dex_file, &p, handles, true)) {
            out.push_back(ann);
        }
    }
    return out;
}

const art::dex::AnnotationsDirectoryItem* GetValidAnnotationsDir(const DexClass* klass) {
    if (klass == nullptr || klass->dex_file == nullptr || klass->class_def == nullptr) return nullptr;
    const uint32_t off = klass->class_def->annotations_off_;
    if (off == 0 || off >= klass->dex_file->DataSize()) return nullptr;
    return klass->dex_file->GetAnnotationsDirectory(*klass->class_def);
}

DexArray* GetClassDeclaredAnnotations(Interpreter* interp, DexClass* klass) {
    DexClassLinker* linker = interp ? interp->linker() : nullptr;
    if (linker == nullptr || klass == nullptr || klass->is_stub ||
        klass->is_primitive || klass->is_array || klass->is_proxy) {
        return linker ? NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", {}) : nullptr;
    }
    std::vector<DexObject*> cached;
    if (linker->TryGetDeclaredAnnotations(klass, &cached)) {
        return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", cached);
    }
    GcHandleScope handles;
    std::vector<DexObject*> decoded;
    if (const auto* dir = GetValidAnnotationsDir(klass)) {
        DexClassLinker::LoaderScope scope(linker, klass->loader_id);
        decoded = DecodeAnnotationSet(interp, linker, *klass->dex_file, dir->class_annotations_off_,
                                      handles);
    }
    return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;",
                       linker->CacheDeclaredAnnotations(klass, std::move(decoded)));
}

DexArray* GetFieldDeclaredAnnotations(Interpreter* interp, DexField* field) {
    DexClassLinker* linker = interp ? interp->linker() : nullptr;
    DexClass* owner = field ? field->declaring_class : nullptr;
    if (linker == nullptr || owner == nullptr || owner->is_stub) {
        return linker ? NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", {}) : nullptr;
    }
    std::vector<DexObject*> cached;
    if (linker->TryGetDeclaredAnnotations(field, &cached)) {
        return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", cached);
    }
    GcHandleScope handles;
    std::vector<DexObject*> decoded;
    if (const auto* dir = GetValidAnnotationsDir(owner)) {
        const auto* items = owner->dex_file->GetFieldAnnotations(dir);
        if (items != nullptr) {
            for (uint32_t i = 0; i < dir->fields_size_; ++i) {
                if (items[i].field_idx_ == field->dex_field_index) {
                    DexClassLinker::LoaderScope scope(linker, owner->loader_id);
                    decoded = DecodeAnnotationSet(interp, linker, *owner->dex_file,
                                                  items[i].annotations_off_, handles);
                    break;
                }
                if (items[i].field_idx_ > field->dex_field_index) break;
            }
        }
    }
    return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;",
                       linker->CacheDeclaredAnnotations(field, std::move(decoded)));
}

DexArray* GetMethodDeclaredAnnotations(Interpreter* interp, DexMethod* method) {
    DexClassLinker* linker = interp ? interp->linker() : nullptr;
    DexClass* owner = method ? method->declaring_class : nullptr;
    if (linker == nullptr || owner == nullptr || owner->is_stub ||
        method->dex_file != owner->dex_file) {
        return linker ? NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", {}) : nullptr;
    }
    std::vector<DexObject*> cached;
    if (linker->TryGetDeclaredAnnotations(method, &cached)) {
        return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;", cached);
    }
    GcHandleScope handles;
    std::vector<DexObject*> decoded;
    if (const auto* dir = GetValidAnnotationsDir(owner)) {
        const auto* items = owner->dex_file->GetMethodAnnotations(dir);
        if (items != nullptr) {
            for (uint32_t i = 0; i < dir->methods_size_; ++i) {
                if (items[i].method_idx_ == method->dex_method_index) {
                    DexClassLinker::LoaderScope scope(linker, owner->loader_id);
                    decoded = DecodeAnnotationSet(interp, linker, *owner->dex_file,
                                                  items[i].annotations_off_, handles);
                    break;
                }
                if (items[i].method_idx_ > method->dex_method_index) break;
            }
        }
    }
    return NewRefArray(linker, "[Ljava/lang/annotation/Annotation;",
                       linker->CacheDeclaredAnnotations(method, std::move(decoded)));
}
