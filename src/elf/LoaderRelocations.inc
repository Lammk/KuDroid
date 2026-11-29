bool ElfLoader::relocate(const std::function<bool()>& finalizer,
                        const std::function<bool()>& initializer) {
    if (!parsed_) {
        lastError_ = "Must call parse() before relocate()";
        return false;
    }
    if (!base_) {
        lastError_ = "Must call map() before relocate()";
        return false;
    }
#if defined(__APPLE__) && TARGET_OS_OSX
    // map() enabled again pthread_jit_write_protect_np(1) (MAP_JIT) — write to zone
    // The mapping will now fault. Relocate writes addend/symbol to .got/.data in
    // JIT area, so write-protect must be temporarily disabled during this process.
    pthread_jit_write_protect_np(0);
    struct RestoreJitProtection {
        ~RestoreJitProtection() { pthread_jit_write_protect_np(1); }
    } restoreJitProtection;
#endif
    // Split mode seals nothing until applyProtections(); the data suffix is plain
    // RW and the prefix is written through the backing view, so writes below need
    // no extra toggling.
    const auto* ehdr = reinterpret_cast<const Elf64Ehdr*>(fileData_);
    const auto* phdrs = reinterpret_cast<const Elf64Phdr*>(
        fileData_ + ehdr->e_phoff);
    const Elf64Dyn* dynamic = nullptr;
    size_t dynamicCount = 0;
    for (uint16_t i = 0; i < ehdr->e_phnum; ++i) {
        if (phdrs[i].p_type == 2 &&
            phdrs[i].p_offset + phdrs[i].p_filesz <= fileSize_) {
            dynamic = reinterpret_cast<const Elf64Dyn*>(
                fileData_ + phdrs[i].p_offset);
            dynamicCount = phdrs[i].p_filesz / sizeof(Elf64Dyn);
            break;
        }
    }
    if (!dynamic) {
        lastError_ = "Missing PT_DYNAMIC";
        return false;
    }

    uint64_t relaVaddr = 0, relaSize = 0, relaEnt = sizeof(Elf64Rela);
    uint64_t jmpRelVaddr = 0, jmpRelSize = 0;
    uint64_t relrVaddr = 0, relrSize = 0, relrEnt = 8;
    uint64_t packedVaddr = 0, packedSize = 0, packedCount = 0;
    uint64_t symtabVaddr = 0, strtabVaddr = 0, strsz = 0;
    bool symbolicBinding = false;
    for (size_t i = 0; i < dynamicCount && dynamic[i].d_tag != DT_NULL; ++i) {
        switch (dynamic[i].d_tag) {
            case 16: symbolicBinding = true; break; // DT_SYMBOLIC
            case 30: symbolicBinding |= (dynamic[i].d_val & 2) != 0; break; // DF_SYMBOLIC
            case DT_RELA: relaVaddr = dynamic[i].d_val; break;
            case DT_RELASZ: relaSize = dynamic[i].d_val; break;
            case DT_RELAENT: relaEnt = dynamic[i].d_val; break;
            case DT_JMPREL: jmpRelVaddr = dynamic[i].d_val; break;
            case DT_PLTRELSZ: jmpRelSize = dynamic[i].d_val; break;
            case DT_RELR:
            case 0x6fffe000: relrVaddr = dynamic[i].d_val; break;
            case DT_RELRSZ:
            case 0x6fffe001: relrSize = dynamic[i].d_val; break;
            case DT_RELRENT:
            case 0x6fffe003: relrEnt = dynamic[i].d_val; break;
            case 0x60000011: packedVaddr = dynamic[i].d_val; break;
            case 0x60000012: packedSize = dynamic[i].d_val; break;
            case 0x6000000f:
            case 0x60000010:
                lastError_ = "Android packed REL is unsupported for ELF64/AArch64";
                return false;
            case DT_SYMTAB: symtabVaddr = dynamic[i].d_val; break;
            case DT_STRTAB: strtabVaddr = dynamic[i].d_val; break;
            case DT_STRSZ: strsz = dynamic[i].d_val; break;
            case DT_INIT: init_func_ = dynamic[i].d_val; break;
            case DT_INIT_ARRAY: init_array_ = dynamic[i].d_val; break;
            case DT_INIT_ARRAYSZ: init_arraysz_ = dynamic[i].d_val; break;
            case DT_FINI: fini_func_ = dynamic[i].d_val; break;
            case DT_FINI_ARRAY: fini_array_ = dynamic[i].d_val; break;
            case DT_FINI_ARRAYSZ: fini_arraysz_ = dynamic[i].d_val; break;
            default: break;
        }
    }

    auto vaddrToFileOffset = [&](uint64_t vaddr, uint64_t size = 1) -> uint64_t {
        for (uint16_t i = 0; i < ehdr->e_phnum; ++i) {
            const auto& phdr = phdrs[i];
            if (phdr.p_type == 1 && phdr.p_offset <= fileSize_ &&
                phdr.p_filesz <= fileSize_ - phdr.p_offset && vaddr >= phdr.p_vaddr &&
                vaddr - phdr.p_vaddr <= phdr.p_filesz &&
                size <= phdr.p_filesz - (vaddr - phdr.p_vaddr)) {
                return phdr.p_offset + (vaddr - phdr.p_vaddr);
            }
        }
        return UINT64_MAX;
    };

    const uint64_t symtabOffset = vaddrToFileOffset(symtabVaddr);
    const uint64_t strtabOffset = vaddrToFileOffset(strtabVaddr);
    if (symtabOffset == UINT64_MAX || strtabOffset == UINT64_MAX ||
        (strsz > 0 && strsz > fileSize_ - strtabOffset)) {
        lastError_ = "Invalid dynamic symbol tables";
        return false;
    }
    const auto* symtab = reinterpret_cast<const Elf64Sym*>(
        fileData_ + symtabOffset);
    const char* strtab = fileData_ + strtabOffset;
    // TRUE number of symbols from hash table — distance symtab→strtab is too large when
    // .gnu.hash/.hash is between → valid symbolIndex is still outside this limit
    // or considered trash (similar to bug getSymbolAddress → SIGILL Discord).
    size_t symbolCount = countDynsymSymbols(fileData_, fileSize_, ehdr, phdrs);
    if (symbolCount == 0 && strtabOffset > symtabOffset) {
        symbolCount = (strtabOffset - symtabOffset) / sizeof(Elf64Sym);
    }
    if (symbolCount > (fileSize_ - symtabOffset) / sizeof(Elf64Sym)) {
        lastError_ = "Invalid dynamic symbol count";
        return false;
    }
    if (relaEnt != sizeof(Elf64Rela)) {
        lastError_ = "Invalid RELA entry size";
        return false;
    }

    auto mappedRange = [&](uint64_t vaddr, uint64_t size) {
        for (const auto& seg : segments_) {
            if (vaddr >= seg.vaddr && vaddr - seg.vaddr <= seg.memsz &&
                size <= seg.memsz - (vaddr - seg.vaddr)) return true;
        }
        return false;
    };
    const bool haveDynsym = symbolCount > 0 && strsz > 0 &&
        mappedRange(symtabVaddr, symbolCount * sizeof(Elf64Sym)) &&
        mappedRange(strtabVaddr, strsz);
    kudroid_register_guest_dynsym(
        base_, static_cast<char*>(base_) + minVaddr_,
        haveDynsym ? static_cast<char*>(base_) + symtabVaddr : nullptr,
        haveDynsym ? symbolCount : 0,
        haveDynsym ? static_cast<char*>(base_) + strtabVaddr : nullptr,
        haveDynsym ? strsz : 0);
    for (const auto& table : {std::pair<uint64_t, uint64_t>{init_array_, init_arraysz_},
                              std::pair<uint64_t, uint64_t>{fini_array_, fini_arraysz_}}) {
        if (table.second && (table.second % 8 || !mappedRange(table.first, table.second))) {
            lastError_ = "Invalid initializer array";
            return false;
        }
    }

#ifndef R_AARCH64_COPY
#define R_AARCH64_COPY 1024
#endif
#ifndef R_AARCH64_TLS_DTPMOD64
#define R_AARCH64_TLS_DTPMOD64 1028
#endif
#ifndef R_AARCH64_TLS_DTPREL64
#define R_AARCH64_TLS_DTPREL64 1029
#endif
#ifndef R_AARCH64_TLS_TPREL64
#define R_AARCH64_TLS_TPREL64 1030
#endif

    // Relocation STORES go through the writable view (split-image aware);
    // relocated VALUES are exec-view addresses (base_), matching what the
    // guest computes and fetches.
    auto writeAt = [&](uint64_t imageOff) -> char* {
        return writePtrAt(imageOff);
    };

    auto applyOne = [&](const PackedRela& reloc) -> bool {
        const uint32_t type = static_cast<uint32_t>(reloc.info & 0xffffffffu);
        const uint32_t symbolIndex = static_cast<uint32_t>(reloc.info >> 32);
        if (type == 0) return true;
        if (!mappedRange(reloc.offset, sizeof(uint64_t))) {
            lastError_ = "Relocation target outside PT_LOAD";
            return false;
        }
        auto* target = reinterpret_cast<uint64_t*>(writeAt(reloc.offset - minVaddr_));
        if (type == R_AARCH64_RELATIVE) {
            *target = reinterpret_cast<uintptr_t>(base_) + reloc.addend;
        } else if (type == R_AARCH64_IRELATIVE) {
            typedef uintptr_t (*ifunc_resolver_t)(void);
            auto resolver = reinterpret_cast<ifunc_resolver_t>(
                static_cast<char*>(base_) + reloc.addend);
            *target = resolver ? resolver() : 0;
        } else if (type == R_AARCH64_GLOB_DAT || type == R_AARCH64_JUMP_SLOT || type == R_AARCH64_ABS64 || type == R_AARCH64_COPY) {
            if (symbolIndex >= symbolCount || symtab[symbolIndex].st_name >= strsz) {
                lastError_ = "Invalid relocation symbol index";
                return false;
            }
            const char* name = strtab + symtab[symbolIndex].st_name;
            if (!std::memchr(name, 0, strsz - symtab[symbolIndex].st_name)) {
                lastError_ = "Unterminated relocation symbol name";
                return false;
            }
            void* address = nullptr;
            // Weak imports bind available definitions and otherwise remain null.
            const bool isWeakUndef = (symtab[symbolIndex].st_shndx == 0) &&
                                     ((symtab[symbolIndex].st_info >> 4) == 2);
            if (symbolIndex == 0) {
                // Symbol index zero contributes a zero address.
            } else if (symtab[symbolIndex].st_shndx == SHN_ABS) {
                address = reinterpret_cast<void*>(symtab[symbolIndex].st_value);
            } else if (symtab[symbolIndex].st_shndx != 0) {
                address = static_cast<char*>(base_) + symtab[symbolIndex].st_value;
            } else {
                if (importScope_) address = importScope_->getSymbolAddress(name);
                if (!address && libraryManager_)
                    address = libraryManager_->resolveGlobalSymbol(name, !isWeakUndef);
                if (!address) address = resolve_bionic_symbol(name, !isWeakUndef);
            }
            if (!address && !isWeakUndef && symbolIndex != 0) {
                // Record unresolved imports before guest execution.
                fprintf(stderr,
                        "[KuDroidELF] WARNING: Unresolved symbol '%s' in %s (type=%u, offset=0x%llx, addend=0x%llx)\n",
                        name, path_.c_str(), type,
                        (unsigned long long)reloc.offset,
                        (unsigned long long)reloc.addend);
            }

            if (type == R_AARCH64_COPY) {
                if (!mappedRange(reloc.offset, symtab[symbolIndex].st_size)) {
                    lastError_ = "COPY relocation outside PT_LOAD";
                    return false;
                }
                if (address) {
                    memcpy(target, address, symtab[symbolIndex].st_size);
                }
            } else {
                // Absolute relocations add A even when the symbol address is zero.
                *target = reinterpret_cast<uintptr_t>(address) + reloc.addend;
            }
        } else if (type == R_AARCH64_TLS_DTPMOD64) {
            *target = 1; // module id (1 for main library)
        } else if (type == R_AARCH64_TLS_DTPREL64 || type == R_AARCH64_TLS_TPREL64) {
            if (symbolIndex >= symbolCount) {
                lastError_ = "Invalid TLS relocation symbol index";
                return false;
            }
            // Bias = position of the module's TLS template relative to the guest thread pointer
            // (this value is set by kudroid_tls_set_template in the TLS block).
            const uint64_t tlsBias = kudroid_tls_module_offset();
            if (symbolIndex != 0) {
                *target = symtab[symbolIndex].st_value + reloc.addend + tlsBias;
            } else {
                *target = reloc.addend + tlsBias;
            }
        } else {
            lastError_ = "Unsupported AArch64 relocation type: " +
                         std::to_string(type);
            return false;
        }
        return true;
    };

    auto applyRelocations = [&](uint64_t vaddr, uint64_t size) -> bool {
        if (size == 0) return true;
        const uint64_t offset = vaddrToFileOffset(vaddr, size);
        if (offset == UINT64_MAX || size % relaEnt != 0 || size > fileSize_ - offset) {
            lastError_ = "Invalid relocation table";
            return false;
        }
        const auto* relocs = reinterpret_cast<const Elf64Rela*>(fileData_ + offset);
        for (uint64_t i = 0; i < size / relaEnt; ++i) {
            if (!applyOne({relocs[i].r_offset, relocs[i].r_info, relocs[i].r_addend})) return false;
        }
        return true;
    };

    auto applyPacked = [&]() -> bool {
        if (packedSize == 0) return true;
        const uint64_t offset = vaddrToFileOffset(packedVaddr, packedSize);
        if (offset == UINT64_MAX || packedSize > fileSize_ - offset) {
            lastError_ = "Invalid Android packed RELA table";
            return false;
        }
        return decodeAndroidPackedRela(reinterpret_cast<const uint8_t*>(fileData_ + offset),
                                       packedSize, [&](const PackedRela& reloc) {
                                           ++packedCount;
                                           return applyOne(reloc);
                                       }, lastError_);
    };

    // DT_RELR — packed relative relocations (NDK r23+ default for arm64).
    //
    // Format: each entry 8 bytes.
    //  - bit 0 = 0: entry is a relative address that needs reloc (r_offset).
    //  - bit 0 = 1: bitmap — BASE address taken from previous entry (single address);
    //    Bits 1..63 mark consecutive addresses (base + bit*8) that need reloc.
    //    Consecutive bitmap: next base = base + 63*8.
    //
    // Unlike RELA, the addend of RELR is AVAILABLE in the file content at the reloc location
    // (not in the entry), so the way to apply is to ADD the load bias to the current value
    // yes — exactly like glibc/musl/Android linker (*(addr) += load_bias).
    auto applyRelr = [&]() -> bool {
        if (relrSize == 0) return true;
        const uint64_t offset = vaddrToFileOffset(relrVaddr, relrSize);
        if (offset == UINT64_MAX || relrEnt != 8 || relrSize > fileSize_ - offset || relrSize % 8 != 0) {
            lastError_ = "Invalid RELR table";
            return false;
        }
        const auto* relrs = reinterpret_cast<const uint64_t*>(fileData_ + offset);
        const uintptr_t bias = reinterpret_cast<uintptr_t>(base_);
        uint64_t lastAddr = 0;
        for (uint64_t i = 0; i < relrSize / 8; ++i) {
            const uint64_t entry = relrs[i];
            // The first entry of the RELR table MUST be a single entry (bit 0 = 0) as a base
            // for bitmaps — the spec does not define bitmaps in the beginning position.
            if (i == 0 && (entry & 1ULL)) {
                lastError_ = "Invalid RELR table: first entry is a bitmap";
                return false;
            }
            if (entry & 1ULL) {
                const uint64_t base = lastAddr; // base = address of previous single entry
                for (uint64_t bit = 1; bit < 64; ++bit) {
                    if (entry & (1ULL << bit)) {
                        if (base > UINT64_MAX - bit * 8 || !mappedRange(base + bit * 8, 8)) {
                            lastError_ = "RELR bitmap target outside PT_LOAD";
                            return false;
                        }
                        const uint64_t vaddr = base + bit * 8;
                        *reinterpret_cast<uint64_t*>(writeAt(vaddr - minVaddr_)) += bias;
                    }
                }
                if (base > UINT64_MAX - 63 * 8) {
                    lastError_ = "RELR bitmap address overflow";
                    return false;
                }
                lastAddr = base + 63 * 8;
            } else {
                const uint64_t vaddr = entry;
                if (!mappedRange(vaddr, 8)) {
                    lastError_ = "RELR target outside PT_LOAD";
                    return false;
                }
                *reinterpret_cast<uint64_t*>(writeAt(vaddr - minVaddr_)) += bias;
                lastAddr = vaddr;
            }
        }
        return true;
    };

    bool ok = applyPacked() && applyRelocations(relaVaddr, relaSize) &&
                    applyRelocations(jmpRelVaddr, jmpRelSize) &&
                    applyRelr();
    fprintf(stderr,
            "[KuDroidELF] relocate(%s): RELA=%llu entries, JMPREL=%llu, APS2=%llu entries, RELR=%llu bytes, symtab=%s\n",
            path_.c_str(),
            static_cast<unsigned long long>(relaSize / relaEnt),
            static_cast<unsigned long long>(relaEnt ? jmpRelSize / relaEnt : 0),
            static_cast<unsigned long long>(packedCount),
            static_cast<unsigned long long>(relrSize),
            symtabVaddr != 0 ? "present" : "absent");

    if (ok) {
        if (finalizer) {
            interpositionSink_ = [&](const char* requested, void* replacement) {
                if (!requested || !*requested || !replacement || symbolicBinding ||
                    !jmpRelSize || jmpRelSize % sizeof(Elf64Rela)) return false;
                const auto offset = vaddrToFileOffset(jmpRelVaddr, jmpRelSize);
                if (offset == UINT64_MAX) return false;
                const auto* entries = reinterpret_cast<const Elf64Rela*>(fileData_ + offset);
                std::vector<std::pair<uint64_t*, uint64_t>> writes;
                for (size_t i = 0; i < jmpRelSize / sizeof(Elf64Rela); ++i) {
                    const auto& entry = entries[i];
                    if ((entry.r_info & 0xffffffffu) != R_AARCH64_JUMP_SLOT) continue;
                    const size_t index = entry.r_info >> 32;
                    if (index >= symbolCount || symtab[index].st_name >= strsz) return false;
                    const auto& symbol = symtab[index];
                    const char* name = strtab + symbol.st_name;
                    if (!std::memchr(name, 0, strsz - symbol.st_name)) return false;
                    if (std::strcmp(name, requested)) continue;
                    const auto binding = symbol.st_info >> 4;
                    if ((binding != 1 && binding != 2) || (symbol.st_info & 15) != 2 ||
                        (symbol.st_other & 3) != 0 || !mappedRange(entry.r_offset, 8)) return false;
                    writes.emplace_back(reinterpret_cast<uint64_t*>(writeAt(entry.r_offset - minVaddr_)),
                        reinterpret_cast<uintptr_t>(replacement) + entry.r_addend);
                }
                if (writes.empty()) return false;
                // Validate every matching relocation before publishing any binding.
                for (const auto& write : writes) *write.first = write.second;
                return true;
            };
            struct ClearInterposition {
                std::function<bool(const char*, void*)>& sink;
                ~ClearInterposition() { sink = {}; }
            } clear{interpositionSink_};
            ok = finalizer();
        }
    }
    if (ok) {
        ok = applyProtections();
        if (!ok) lastError_ = "Failed to apply ELF segment protections";
    }
    if (ok && initializer) {
#if defined(__APPLE__) && TARGET_OS_OSX
        pthread_jit_write_protect_np(1);
#endif
        ok = initializer();
        if (!ok) lastError_ = "ELF runtime configuration failed";
    }

    return ok;
}

/// Writable host address for an offset from the first PT_LOAD.
/// Under split-image mapping the exec prefix is written through the backing
/// view; the data suffix through the guest-visible mapping itself. Relocation
/// targets in the prefix are read back through the RX alias so values are the
/// same bytes the guest will fetch.
char* ElfLoader::writePtrAt(std::uint64_t vaddr) {
    if (splitImage_) {
        if (vaddr < prefixBytes_) {
            return static_cast<char*>(writeBase_) + vaddr;
        }
        return static_cast<char*>(spanBase_) + vaddr;
    }
    if (preparedImage_) {
        return static_cast<char*>(writeBase_) + vaddr;
    }
    return static_cast<char*>(base_) + minVaddr_ + vaddr;
}

bool ElfLoader::applyProtections() {
    GuestElfWritableAliases().Remove(reinterpret_cast<uintptr_t>(base_));
    if (splitImage_) {
        return applyProtectionsSplit();
    }
    // Prepared (TXM): the guest has ONE address space — it fetches code and stores
    // data through the same server-allocated exec view, so that view needs per-page
    // RX (text) / RW (data). Text pages stay RX and keep the server's prepare; only
    // the writable pages are opened. The engine's own writes went through the RW
    // alias and are untouched here.
    void* mapBase = allocBase_ ? allocBase_
                               : (preparedImage_ ? allocRegion_.execView
                                                 : allocRegion_.writeView);
    size_t mapSize = allocBase_ ? allocSize_ : allocRegion_.size;
    if (!mapBase || mapSize == 0) return true;

    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    if (pageSizeValue <= 0) return false;
    const uint64_t pageSize = static_cast<uint64_t>(pageSizeValue);

    uint64_t minVaddr = UINT64_MAX;
    for (const auto& seg : segments_) {
        if (seg.vaddr < minVaddr) minVaddr = seg.vaddr;
    }
    if (minVaddr == UINT64_MAX) minVaddr = 0;

    const size_t numPages = mapSize / pageSize;
    std::vector<int> pageProts(numPages, 0);

    for (const auto& seg : segments_) {
        const uint64_t segmentStart = seg.vaddr - minVaddr;
        const uint64_t segmentEnd = segmentStart + seg.memsz;

        int segmentProt = 0;
        if (seg.flags & 4) segmentProt |= PROT_READ;
        if (seg.flags & 2) segmentProt |= PROT_WRITE;
        if (seg.flags & 1) segmentProt |= PROT_EXEC;

        size_t startPage = segmentStart / pageSize;
        size_t endPage = (segmentEnd + pageSize - 1) / pageSize;
        for (size_t i = startPage; i < endPage && i < numPages; ++i) {
            pageProts[i] |= segmentProt;
        }
    }

    // Keep executable pages RX. Shared writable data uses a prepared RW alias.
    bool retainsWriteAlias = false;
    for (size_t i = 0; i < numPages; ++i) {
        if (pageProts[i] & PROT_EXEC) {
            if (pageProts[i] & PROT_WRITE) {
                bool runtimeWritable = false;
                const uint64_t pageStart = minVaddr + i * pageSize;
                const uint64_t pageEnd = pageStart + pageSize;
                for (const auto& seg : segments_) {
                    if (!(seg.flags & 2)) continue;  // not writable: RELRO/RO fine as RX
                    const uint64_t s = seg.vaddr;
                    const uint64_t e = s + seg.memsz;
                    if (s < pageEnd && e > pageStart) {
                        runtimeWritable = true;
                        break;
                    }
                }
                if (runtimeWritable) {
                    if (preparedImage_ && allocRegion_.writeView != mapBase) {
                        // Keep code RX; publish only writable bytes outside RELRO and text.
                        for (const auto& seg : segments_) {
                            if (!(seg.flags & 2) || (seg.flags & 1)) continue;
                            const uint64_t begin = std::max(seg.vaddr, pageStart);
                            const uint64_t end = std::min(seg.vaddr + seg.memsz, pageEnd);
                            if (begin >= end) continue;
                            std::vector<std::pair<uint64_t, uint64_t>> ranges{{seg.vaddr, seg.vaddr + seg.memsz}};
                            auto exclude = [&](uint64_t start, uint64_t finish) {
                                std::vector<std::pair<uint64_t, uint64_t>> kept;
                                for (const auto& range : ranges) {
                                    if (start >= range.second || finish <= range.first) {
                                        kept.push_back(range);
                                    } else {
                                        if (range.first < start) kept.emplace_back(range.first, start);
                                        if (finish < range.second) kept.emplace_back(finish, range.second);
                                    }
                                }
                                ranges = std::move(kept);
                            };
                            for (const auto& ro : relroRanges_) exclude(ro.vaddr, ro.vaddr + ro.memsz);
                            for (const auto& text : segments_) {
                                if (text.flags & 1) exclude(text.vaddr, text.vaddr + text.memsz);
                            }
                            for (const auto& range : ranges) {
                                const uint64_t faultStart = std::max(range.first, begin);
                                const uint64_t faultEnd = std::min(range.second, end);
                                if (faultStart >= faultEnd) continue;
                                if (!GuestElfWritableAliases().Add(
                                        reinterpret_cast<uintptr_t>(base_),
                                        reinterpret_cast<uintptr_t>(base_) + range.first,
                                        reinterpret_cast<uintptr_t>(allocRegion_.writeView) + range.first - minVaddr,
                                        range.second - range.first,
                                        reinterpret_cast<uintptr_t>(base_) + faultStart,
                                        faultEnd - faultStart)) {
                                    GuestElfWritableAliases().Remove(reinterpret_cast<uintptr_t>(base_));
                                    lastError_ = "ELF writable alias registration failed";
                                    return false;
                                }
                                retainsWriteAlias = true;
                            }
                        }
                        std::fprintf(stderr, "[KuDroidELF] Shared exec/data page %zu: writable data uses alias stores\n", i);
                    } else {
                        std::fprintf(stderr,
                                     "[KuDroidELF] W^X conflict page %zu: RX wins, runtime-writable "
                                     "bytes on it will fault on store (relocate the library with "
                                     "page-aligned segments if this fires)\n", i);
                    }
                }
            }
            pageProts[i] &= ~PROT_WRITE;
            pageProts[i] |= (PROT_READ | PROT_EXEC);
        }
    }

    char* mapStart = static_cast<char*>(mapBase);
    size_t groupStart = 0;
    while (groupStart < numPages) {
        int currentProt = pageProts[groupStart];
        size_t groupEnd = groupStart + 1;
        while (groupEnd < numPages && pageProts[groupEnd] == currentProt) {
            groupEnd++;
        }

        if (currentProt != 0) {
            if (mprotect(mapStart + (groupStart * pageSize),
                         (groupEnd - groupStart) * pageSize, currentProt) != 0) {
                lastError_ = "mprotect failed (no JIT?): " +
                             std::string(strerror(errno));
                return false;
            }
        }
        groupStart = groupEnd;
    }

#if defined(__APPLE__)
    sys_icache_invalidate(mapStart, mapSize);
#else
    __builtin___clear_cache(mapStart, mapStart + allocSize_);
#endif

    if (preparedImage_ && !retainsWriteAlias) {
        ExecMemory::ReleaseWriteView(allocRegion_);
        if (allocRegion_.writeView == nullptr) writeBase_ = nullptr;
    }

    return true;
}

// Split-image sealing. The prefix pages are already fetched through the RX alias
// and writable bytes keep the plain RW suffix mapping, so there is nothing to
// flip per page; only the icache flush stands between written bytes and fetch.
bool ElfLoader::applyProtectionsSplit() {
    if (!spanBase_ || dataMapSize_ == 0) return false;

    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    if (pageSizeValue <= 0) return false;
    const size_t pageSize = static_cast<size_t>(pageSizeValue);

    uint64_t minVaddr = UINT64_MAX;
    for (const auto& seg : segments_) {
        if (seg.vaddr < minVaddr) minVaddr = seg.vaddr;
    }
    if (minVaddr == UINT64_MAX) minVaddr = 0;

    // W^X-conflict report for the boundary page: exec material and writable data
    // share it, so runtime stores into that page's data bytes will fault (same
    // contract as the single-mapping path, unchanged by the split).
    const uint64_t boundaryPage = prefixBytes_ / pageSize;
    for (const auto& seg : segments_) {
        if (!(seg.flags & 2)) continue;
        const uint64_t s = seg.vaddr - minVaddr;
        const uint64_t e = s + seg.memsz;
        if (s < prefixBytes_ && e > prefixBytes_) {
            std::fprintf(stderr,
                         "[KuDroidELF] W^X conflict page %llu: exec/data share the "
                         "split boundary page; runtime-writable bytes on it will "
                         "fault on store\n",
                         (unsigned long long)boundaryPage);
        }
    }

#if defined(__APPLE__)
    // Flush the fetch view: everything the loader wrote through the backing.
    sys_icache_invalidate(spanBase_, prefixBytes_);
    // The data suffix was never written as code; a plain write barrier is enough
    // to order the stores the loader made there.
    asm volatile("dmb ish" ::: "memory");
#else
    __builtin___clear_cache(static_cast<char*>(spanBase_),
                            static_cast<char*>(spanBase_) + prefixBytes_);
#endif

    return true;
}

