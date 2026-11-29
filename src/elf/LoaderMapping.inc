// Copy .dynsym into a hash map so symbol lookup outlives the file mapping.
//
// Also a large speed win independent of memory: getSymbolAddress used to re-parse
// PT_DYNAMIC and then linear-scan the whole symbol table on EVERY call, and symbol
// resolution runs once per relocation — hundreds of thousands of times for a game this
// size.
void ElfLoader::buildSymbolIndex() {
    symbolIndexBuilt_ = true;
    if (fileData_ == nullptr || fileSize_ < sizeof(Elf64Ehdr)) return;

    const auto* ehdr = reinterpret_cast<const Elf64Ehdr*>(fileData_);
    if (ehdr->e_phnum == 0) return;
    if (ehdr->e_phoff + static_cast<uint64_t>(ehdr->e_phnum) * sizeof(Elf64Phdr) >
        fileSize_) {
        return;
    }
    const auto* phdrs = reinterpret_cast<const Elf64Phdr*>(fileData_ + ehdr->e_phoff);

    const Elf64Dyn* dynamic = nullptr;
    size_t dynCount = 0;
    for (uint16_t i = 0; i < ehdr->e_phnum; ++i) {
        if (phdrs[i].p_type == 2 && phdrs[i].p_offset + phdrs[i].p_filesz <= fileSize_) {
            dynamic = reinterpret_cast<const Elf64Dyn*>(fileData_ + phdrs[i].p_offset);
            dynCount = phdrs[i].p_filesz / sizeof(Elf64Dyn);
            break;
        }
    }
    if (dynamic == nullptr) return;

    auto vaddrToOffset = [&](uint64_t vaddr) -> uint64_t {
        for (uint16_t j = 0; j < ehdr->e_phnum; ++j) {
            if (phdrs[j].p_type == 1 && vaddr >= phdrs[j].p_vaddr &&
                vaddr < phdrs[j].p_vaddr + phdrs[j].p_filesz) {
                return phdrs[j].p_offset + (vaddr - phdrs[j].p_vaddr);
            }
        }
        return UINT64_MAX;
    };

    const Elf64Sym* symtab = nullptr;
    const char* strtab = nullptr;
    size_t strsz = 0;
    uint64_t symtabOff = UINT64_MAX;
    uint64_t strtabOff = UINT64_MAX;
    for (size_t i = 0; i < dynCount && dynamic[i].d_tag != DT_NULL; ++i) {
        switch (dynamic[i].d_tag) {
            case DT_SYMTAB: {
                const uint64_t off = vaddrToOffset(dynamic[i].d_val);
                if (off != UINT64_MAX && off < fileSize_) {
                    symtab = reinterpret_cast<const Elf64Sym*>(fileData_ + off);
                    symtabOff = off;
                }
                break;
            }
            case DT_STRTAB: {
                const uint64_t off = vaddrToOffset(dynamic[i].d_val);
                if (off != UINT64_MAX && off < fileSize_) {
                    strtab = fileData_ + off;
                    strtabOff = off;
                }
                break;
            }
            case DT_STRSZ:
                strsz = dynamic[i].d_val;
                break;
            default:
                break;
        }
    }
    if (symtab == nullptr || strtab == nullptr) return;

    // The real count comes from the hash table, never from the symtab->strtab
    // distance: .dynstr does not follow .dynsym directly (.gnu.hash sits between), so
    // the distance overcounts and the scan matches junk entries whose st_name happens
    // to land on a valid string. That produced base+st_value of garbage — the Discord
    // SIGILL at base+0x1080.
    size_t maxSym = countDynsymSymbols(fileData_, fileSize_, ehdr, phdrs);
    if (maxSym == 0) {
        if (strtabOff != UINT64_MAX && strtabOff > symtabOff) {
            maxSym = (strtabOff - symtabOff) / sizeof(Elf64Sym);
        } else {
            maxSym = (fileSize_ - symtabOff) / sizeof(Elf64Sym);
        }
    }
    if (symtabOff + maxSym * sizeof(Elf64Sym) > fileSize_) {
        maxSym = (fileSize_ - symtabOff) / sizeof(Elf64Sym);
    }

    symbolIndex_.reserve(maxSym);
    for (size_t i = 0; i < maxSym; ++i) {
        if (symtab[i].st_name == 0) continue;
        if (strsz > 0 && symtab[i].st_name >= strsz) continue;
        // st_shndx == 0 is an UNDEFINED symbol — this library imports it rather than
        // exporting it, so resolving it here would hand out base+st_value of nothing.
        if (symtab[i].st_shndx == 0) continue;
        const char* name = strtab + symtab[i].st_name;
        if (name[0] == '\0') continue;
        // First definition wins, matching the previous linear scan's behaviour.
        symbolIndex_.emplace(name, symtab[i].st_value);
    }
    std::fprintf(stderr, "[KuDroidELF] symbol index for %s: %zu exports\n",
                 path_.c_str(), symbolIndex_.size());
}

bool ElfLoader::map() {
    if (!parsed_) {
        lastError_ = "Must call parse() before map()";
        return false;
    }

    if (segments_.empty()) {
        lastError_ = "No PT_LOAD segments to map";
        return false;
    }

    // Map the file read-only. Clean pages, so nothing here counts as dirty footprint.
    if (!mapFile()) {
        lastError_ = "Failed to map file: " + std::string(strerror(errno));
        return false;
    }

    // find total memory size needed (from lowest to highest virtual address+memsz)
    uint64_t minVaddr = UINT64_MAX;
    uint64_t maxVaddr = 0;
    for (const auto& seg : segments_) {
        if (seg.vaddr < minVaddr) minVaddr = seg.vaddr;
        uint64_t end = seg.vaddr + seg.memsz;
        if (end > maxVaddr) maxVaddr = end;
    }
    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    if (pageSizeValue <= 0) {
        lastError_ = "Failed to determine page size";
        return false;
    }
    const uint64_t pageSize = static_cast<uint64_t>(pageSizeValue);
    uint64_t totalSize = maxVaddr - minVaddr;
    totalSize = (totalSize + pageSize - 1) & ~(pageSize - 1);    // ---- Address-space layout ----
    //
    // Under dual-map (hardware-monitored W^X regimes), one mapping cannot be both
    // writable and fetchable, yet the ELF image is a single vaddr space: guest
    // pointers must reach executable AND data bytes through arithmetic on base_.
    // So the image lives in one CONTIGUOUS span built from two mappings:
    //
    //   [span .. span+prefix)  RX alias of a MAP_JIT backing (loader writes there)
    //   [span+prefix .. end)   plain RW mapping (writable data)
    //
    // prefix = page-align-down of the first non-writable executable PT_LOAD, so
    // every byte that must be fetched is behind the alias and every byte that must
    // be written at runtime keeps a writable host mapping. base_ (slid) points at
    // the span, so relocated pointers land in fetchable memory for code and at the
    // right bytes for data — one base for both, exactly like a single mapping.
    //
    // Everywhere else (kernel allows the RW->RX transition — iOS 18 and earlier,
    // macOS without the hardware monitor, Linux), a single anonymous RW mapping
    // with the historical layout is used and all permission decisions stay in
    // applyProtections(). The choice comes from the kernel probe, not OS versions.
    fprintf(stderr, "[KuDroidELF] Mapping ELF segments for %s (size: %zu)\n", path_.c_str(), (size_t)totalSize);

    // Split point: the first writable PT_LOAD. Everything below it (headers,
    // rodata, the executable segments) must be fetchable and lives behind the RX
    // alias; everything at/above it is runtime-writable and gets the plain RW
    // suffix. Page-align DOWN so no writable byte ever lands on the RX alias — a
    // writable byte mapped RX faults the first time the engine stores it.
    uint64_t firstWritableOff = UINT64_MAX;
    for (const auto& seg : segments_) {
        if (seg.flags & 2) {
            const uint64_t off = seg.vaddr - minVaddr;
            if (off < firstWritableOff) firstWritableOff = off;
        }
    }
    const uint64_t pageMask = static_cast<uint64_t>(pageSize) - 1;

    ExecMemory::Region preTlsPool{};
    const bool wantSplit = ExecMemory::Mode() == ExecMemMode::kDualMap &&
                           firstWritableOff != UINT64_MAX;
    if (wantSplit) {
        const uint64_t splitOff = firstWritableOff & ~pageMask;
        if (splitOff == 0) {
            lastError_ = "image has no non-writable prefix for split mapping";
            base_ = nullptr;
            return false;
        }
        if (splitOff >= totalSize) {
            lastError_ = "image has no writable suffix for split mapping";
            base_ = nullptr;
            return false;
        }

        // Every executable byte must sit below the boundary to be fetchable
        // through the RX alias. The host page is 16 KiB on iOS while the linker
        // aligns segments to 4 KiB, so the first writable page also holds the tail
        // of the executable segment and no page boundary separates them. Refuse
        // here rather than build a mapping whose code is not fetchable.
        for (const auto& seg : segments_) {
            if (!(seg.flags & 1)) continue;
            const uint64_t execEnd = (seg.vaddr - minVaddr) + seg.filesz;
            if (execEnd > splitOff) {
                lastError_ = "executable segment shares a page with writable data "
                             "(host page size); split mapping unavailable";
                base_ = nullptr;
                return false;
            }
        }

        // Reserve one contiguous VM range for the whole image.
        char* span = static_cast<char*>(
            ::mmap(nullptr, totalSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (span == MAP_FAILED) {
            lastError_ = "mmap failed: span reservation unavailable";
            base_ = nullptr;
            return false;
        }
        ExecMemory::Region backing = ExecMemory::AllocateBacking(splitOff);
        if (backing.writeView == nullptr) {
            ::munmap(span, totalSize);
            lastError_ = "mmap failed (no JIT?): backing unavailable";
            base_ = nullptr;
            return false;
        }

#if defined(__APPLE__)
        // Free the reserved prefix range and remap the backing's pages into it as
        // RX. mach_vm_remap shares the physical pages: writes through the backing
        // view are fetchable through the alias without any permission transition.
        mach_vm_address_t aliasAddr = reinterpret_cast<mach_vm_address_t>(span);
        kern_return_t kr = mach_vm_deallocate(
            mach_task_self(), aliasAddr, splitOff);
        if (kr == KERN_SUCCESS) {
            vm_prot_t curProt = VM_PROT_NONE, maxProt = VM_PROT_NONE;
            kr = mach_vm_remap(mach_task_self(), &aliasAddr,
                               splitOff, 0, VM_FLAGS_FIXED,
                               mach_task_self(),
                               reinterpret_cast<mach_vm_address_t>(backing.writeView),
                               FALSE, &curProt, &maxProt,
                               VM_INHERIT_DEFAULT);
            if (kr == KERN_SUCCESS) {
                // The alias inherits the source's RW protection; tighten it to RX.
                kr = mach_vm_protect(mach_task_self(), aliasAddr, splitOff, FALSE,
                                     VM_PROT_READ | VM_PROT_EXECUTE);
            }
        }
        if (kr != KERN_SUCCESS) {
            ExecMemory::Free(backing);
            ::munmap(span, totalSize);
            lastError_ = "mach_vm_remap exec alias failed (fixed placement)";
            base_ = nullptr;
            return false;
        }
#else
        // Dual-map mode is only selected on Apple platforms.
        ExecMemory::Free(backing);
        ::munmap(span, totalSize);
        lastError_ = "dual-map mode unavailable on this platform";
        base_ = nullptr;
        return false;
#endif

        // Place the writable data suffix right after the alias, inside the span.
        void* dataMap = ::mmap(span + splitOff, totalSize - splitOff,
                               PROT_READ | PROT_WRITE,
                               MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        if (dataMap == MAP_FAILED) {
#if defined(__APPLE__)
            mach_vm_deallocate(mach_task_self(),
                               reinterpret_cast<mach_vm_address_t>(span), splitOff);
#endif
            ExecMemory::Free(backing);
            ::munmap(span, totalSize);
            lastError_ = "mmap failed: data mapping unavailable";
            base_ = nullptr;
            return false;
        }

        minVaddr_ = minVaddr;
        prefixBytes_ = splitOff;
        splitImage_ = true;
        spanBase_ = span;                 // image-offset space (unslid)
        base_ = span;                     // slid below, same shape as single mapping
        execBase_ = span;
        writeBase_ = backing.writeView;   // loader writes for the prefix (unslid)
        allocRegion_ = backing;           // RW backing, freed in the dtor
        dataMap_ = dataMap;               // data suffix, munmap'd in the dtor
        dataMapSize_ = totalSize - splitOff;
        allocBase_ = nullptr;
        allocSize_ = 0;
    } else
#if defined(__APPLE__)
    // TXM (iOS 26+): the image must live in the prepared arena. It is the only
    // memory whose max protection includes execute (a fresh RW mmap clamps
    // mprotect(RX) to rw- and the first fetch faults, SIGBUS), and its pages were
    // prepared over the debug connection. The arena is already RWX and prepared,
    // so the image is referenced directly with no per-segment protection step.
    if (ExecMemory::Mode() == ExecMemMode::kPrepared) {
        const std::size_t prePoolBytes = kudroid::elf_tls_estimate_pre_pool_bytes(
            reinterpret_cast<const std::uint8_t*>(fileData_), fileSize_, minVaddr, segments_);
        if (prePoolBytes > 0) preTlsPool = ExecMemory::Allocate(prePoolBytes, true);
        ExecMemory::Region region = ExecMemory::AllocateBacking(totalSize);
        if (region.writeView == nullptr) {
            lastError_ = "prepared arena has no room for image";
            base_ = nullptr;
            return false;
        }
        // Writes go through the arena's RW alias (writeBase_); the guest executes
        // through the server-allocated RX view, so base_ is the exec view. The two
        // share pages, so a byte written through writeBase_ is the byte fetched at
        // the matching base_ offset — one image, two permissions.
        base_ = region.execView;
        execBase_ = region.execView;
        writeBase_ = region.writeView;
        allocRegion_ = region;
        allocBase_ = nullptr;
        allocSize_ = 0;
        splitImage_ = false;
        preparedImage_ = true;
        spanBase_ = nullptr;
        prefixBytes_ = 0;
        minVaddr_ = minVaddr;
    } else
#endif
    {
        base_ = ::mmap(nullptr, totalSize, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (base_ == MAP_FAILED) {
            lastError_ = "mmap failed (no JIT?): " + std::string(strerror(errno));
            base_ = nullptr;
            return false;
        }
        execBase_ = base_;
        allocBase_ = base_;
        allocSize_ = totalSize;
        splitImage_ = false;
        writeBase_ = nullptr;
        spanBase_ = nullptr;
        prefixBytes_ = 0;
        minVaddr_ = minVaddr;
    }

    // Writes below go through writeBase_ (split prefix) or base_ (single mapping).
    ExecMemory::BeginWrite();

    // Loader-side write addresses. Under split-image the prefix is written through
    // the backing view (same pages the exec alias exposes); the suffix is written
    // directly in the guest-visible span.
    auto segWriteDst = [&](uint64_t off) -> char* {
        if (splitImage_ && off < prefixBytes_) {
            return static_cast<char*>(writeBase_) + off;
        }
        if (preparedImage_) {
            return static_cast<char*>(writeBase_) + off;
        }
        return static_cast<char*>(base_) + off;
    };

    // copies the data of each pt_load segment from the file buffer into mapped memory
    for (const auto& seg : segments_) {
        fprintf(stderr, "[KuDroidELF] Segment: vaddr=0x%llx, offset=0x%llx, filesz=0x%llx, memsz=0x%llx, flags=%d\n",
                (unsigned long long)seg.vaddr, (unsigned long long)seg.offset,
                (unsigned long long)seg.filesz, (unsigned long long)seg.memsz, seg.flags);
        char* dst = segWriteDst(seg.vaddr - minVaddr);
        if (seg.offset + seg.filesz <= fileSize_) {
            memcpy(dst, fileData_ + seg.offset, seg.filesz);
        }
        // fill .bss with zeros (memsz > filesz)
        if (seg.memsz > seg.filesz) {
            memset(dst + seg.filesz, 0, seg.memsz - seg.filesz);
        }
    }

    // --- x18 rename (Darwin platform register) BEFORE the tpidr patcher: ---
    // mrs x18 becomes mrs F, which the BRK patcher below matches by any target
    // register. See ElfX18.h for the soundness rules.
    //
    // Rewrites only touch exec segments, which live in the split prefix, so the
    // pass runs on the writable backing view in split mode (the span's prefix is
    // an RX alias — writes there would fault).
    {
        void* rewriteView = (splitImage_ || preparedImage_) ? writeBase_ : base_;
        X18Stats xst = kudroid::elf_x18_rewrite(rewriteView, minVaddr, segments_,
                                                reinterpret_cast<const std::uint8_t*>(fileData_),
                                                fileSize_, base_);
        fprintf(stderr,
                "[KuDroidELF] x18 rewrite %s: funcs=%llu rewritten=%llu sites=%llu "
                "stubbed=%llu skip(noreg=%llu eh=%llu unknown=%llu range=%llu)\n",
                path_.c_str(), (unsigned long long)xst.functions,
                (unsigned long long)xst.rewritten, (unsigned long long)xst.sites,
                (unsigned long long)xst.stubbedSites,
                (unsigned long long)xst.skippedNoReg, (unsigned long long)xst.skippedEh,
                (unsigned long long)xst.skippedUnknown,
                (unsigned long long)xst.skippedRange);
    }

#if defined(__APPLE__)
    {
        void* rewriteView = (splitImage_ || preparedImage_) ? writeBase_ : base_;
        const auto sites = elf_raw_syscall_rewrite(rewriteView, minVaddr, segments_,
            reinterpret_cast<const std::uint8_t*>(fileData_), fileSize_);
        std::fprintf(stderr, "[KuDroidELF] raw syscall rewrite %s: sites=%zu\n", path_.c_str(), sites);
    }
#endif

    // Rewrite guest thread-pointer reads for the host ABI.







    for (const auto& seg : segments_) {
        if (seg.flags & 1) { // PROT_EXEC
            uint32_t* insts = reinterpret_cast<uint32_t*>(segWriteDst(seg.vaddr - minVaddr));
            size_t num_insts = seg.filesz / 4;
            for (size_t i = 0; i < num_insts; i++) {
                uint32_t inst = insts[i];
                if ((inst & 0xFFFFFFE0) == 0xD53BD040) {
                    uint32_t reg = inst & 0x1F;
                    uint32_t brk_inst = 0xD4200000 | ((0x1000 + reg) << 5);
                    insts[i] = brk_inst;
                } else if (inst == 0xb85fc389 && i + 8 < num_insts && insts[i + 1] == 0x6b19013f) {
                    uint32_t b_eq = insts[i + 2];
                    if ((b_eq & 0xff00001f) == 0x54000000 && insts[i + 7] == 0xf9400348) {
                        int32_t imm19 = static_cast<int32_t>((b_eq >> 5) & 0x7ffff);
                        if (imm19 & 0x40000) imm19 |= ~0x7ffff;
                        uintptr_t patAddr = reinterpret_cast<uintptr_t>(static_cast<char*>(base_) - minVaddr + seg.vaddr + (i * 4));
                        uintptr_t targetFound = patAddr + 8 + static_cast<intptr_t>(imm19) * 4;
                        const uint32_t brk = 0xd4200000 | (0x464d << 5);
                        // Only patch the miss site (insts[i + 7]): native lookup runs unmodified
                        // at full speed and finds builtin codebooks without clobbering.
                        const bool site1 = kudroid_arm_fmod_vorbis_trap(
                            patAddr + 0x1c, targetFound, patAddr + 0x20, insts[i + 7], false);
                        if (site1) {
                            insts[i + 7] = brk;
                        } else {
                            std::fprintf(stderr,
                                         "[KuDroidFmod] Vorbis fallback site table full; "
                                         "leaving decoder instructions unpatched\n");
                            continue;
                        }
                        std::fprintf(stderr,
                                     "[KuDroidFmod] Armed Vorbis fallback BRK trap at %p (targetFound=%p, targetAfter=%p)\n",
                                     reinterpret_cast<void*>(patAddr + 0x1c),
                                     reinterpret_cast<void*>(targetFound),
                                     reinterpret_cast<void*>(patAddr + 0x20));
                    }
                }
            }
        }
    }

    // Most guest TLS reads sit in stack-protector prologues, so one trap per call into
    // a protected function is a large share of the CPU time. Route them through stubs
    // that read the thread's TLS block straight from thread-specific data; the BRKs
    // stay as the slow path and as the fallback for any site a stub cannot reach.
    {
        std::int64_t tsdSlotOffset = -1;
        std::int64_t tlsPointerOffset = 0;
        if (kudroid_tls_stub_params(&tsdSlotOffset, &tlsPointerOffset) == 0) {
            void* const rewriteView = (splitImage_ || preparedImage_) ? writeBase_ : base_;
            const TlsStubStats ts = kudroid::elf_tls_stub_rewrite(
                rewriteView, base_, minVaddr, segments_, tsdSlotOffset, tlsPointerOffset,
                preTlsPool, reinterpret_cast<const std::uint8_t*>(fileData_), fileSize_);
            std::fprintf(stderr,
                         "[KuDroidELF] tls stubs %s: sites=%llu folded=%llu stubbed=%llu out_of_range=%llu\n",
                         path_.c_str(), static_cast<unsigned long long>(ts.sites),
                         static_cast<unsigned long long>(ts.folded),
                         static_cast<unsigned long long>(ts.stubbed),
                         static_cast<unsigned long long>(ts.outOfRange));
        }
    }

    ExecMemory::EndWrite();
    ExecMemory::ReleaseWriteView(preTlsPool);

    // Adjust base_ to point to logical address 0
    // (let base_ + st_value = real address). Under split-image base_ points at the
    // span, whose layout mirrors the image: the same -minVaddr slide applies.
    base_ = static_cast<char*>(base_) - minVaddr;
    execBase_ = base_;

    // Register the module's TLS template to the runtime's per-thread TLS blocks
    // can copy it to the corresponding tprel location (see kudroid_tls_module_offset).
    if (tls_vaddr_ != 0 && tls_filesz_ > 0 && tls_filesz_ <= tls_memsz_) {
        kudroid_tls_set_template(static_cast<char*>(base_) + tls_vaddr_, tls_filesz_);
    }

    // Register the guest module (base_..base_+minVaddr+totalSize) to crash handler
    // symbolicate is pc located in this .so — dladdr does not know region due
    // ELF loader mmap should have previously printed "no symbol".
    kudroid_register_guest_module(base_, minVaddr + totalSize, path_.c_str());

    // Register the program headers so the guest's own unwinder can find its exception
    // tables. A statically linked libc++abi — which is what every NDK app ships — locates
    // PT_GNU_EH_FRAME through dl_iterate_phdr and nothing else. Without this, throwing
    // inside a guest library finds no FDE and calls std::terminate instead of unwinding.
    if (phdr_count_ != 0) {
        kudroid_register_guest_phdrs(base_, static_cast<char*>(base_) + phdr_vaddr_,
                                     phdr_count_);
    }

    return true;
}

