// elf64 header structure
#pragma pack(push, 1)
struct Elf64Ehdr {
    uint8_t  e_ident[16];   // magic + class/endian/v.v.
    uint16_t e_type;        // et_dyn, et_exec, v.v.
    uint16_t e_machine;     // em_aarch64 = 0xb7
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;       // offset of the beginning of the program
    uint64_t e_shoff;       // displacement of the beginning of the segment
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;   // size of each program header item
    uint16_t e_phnum;       // number of program header items
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
};

struct Elf64Phdr {
    uint32_t p_type;    // pt_load=1, pt_dynamic=2, v.v.
    uint32_t p_flags;   // pf_r=4, pf_w=2, pf_x=1
    uint64_t p_offset;  // file displacement
    uint64_t p_vaddr;   // virtual address
    uint64_t p_paddr;   // physical address (not used)
    uint64_t p_filesz;  // size in file
    uint64_t p_memsz;   // size in memory
    uint64_t p_align;   // margin
};
#pragma pack(pop)

static const uint8_t ELF_MAGIC[4] = {0x7f, 'E', 'L', 'F'};
static const uint16_t EM_AARCH64 = 0xB7;
static const uint16_t EM_X86_64   = 0x3E;
static const uint16_t SHN_ABS = 0xfff1;

static const char* machine_name(uint16_t machine) {
    switch (machine) {
        case EM_AARCH64: return "AArch64";
        case EM_X86_64:  return "x86-64";
        default:         return "unknown";
    }
}

ElfLoader::ElfLoader(std::string path)
    : path_(std::move(path)) {}

ElfLoader::~ElfLoader() {
    forget_guest_mappings(base_);
    GuestElfWritableAliases().Remove(reinterpret_cast<uintptr_t>(base_));
    releaseFileMapping();
    if (splitImage_) {
        // One deallocate covers the whole span: RX alias prefix + RW data suffix.
        if (spanBase_) {
            ::munmap(spanBase_, prefixBytes_ + dataMapSize_);
        }
        ExecMemory::Free(allocRegion_);
        spanBase_ = nullptr;
        dataMap_ = nullptr;
        dataMapSize_ = 0;
        prefixBytes_ = 0;
        splitImage_ = false;
    } else if (allocBase_) {
        ::munmap(allocBase_, allocSize_);
    } else if (allocRegion_.writeView) {
        // Arena-backed image (kPrepared): Free skips arena members, so this only
        // clears the Region; the arena itself is process-long.
        ExecMemory::ReleaseWriteView(allocRegion_);
        ExecMemory::Free(allocRegion_);
    }
    allocRegion_ = {};
    allocBase_ = nullptr;
    allocSize_ = 0;
    base_ = nullptr;
    execBase_ = nullptr;
    writeBase_ = nullptr;
}

void ElfLoader::releaseFileMapping() {
    if (fileData_ == nullptr) return;
    // Build the symbol index first if nobody has: releasing the file without it would
    // make every later getSymbolAddress fail, and the failure would look like a
    // missing symbol rather than a missing table.
    if (!symbolIndexBuilt_) buildSymbolIndex();
    ::munmap(const_cast<char*>(fileData_), fileSize_);
    fileData_ = nullptr;
    fileSize_ = 0;
}

ElfLoader::ElfLoader(ElfLoader&& other) noexcept
    : path_(std::move(other.path_)),
      base_(other.base_),
      execBase_(other.execBase_),
      writeBase_(other.writeBase_),
      spanBase_(other.spanBase_),
      prefixBytes_(other.prefixBytes_),
      minVaddr_(other.minVaddr_),
      splitImage_(other.splitImage_),
      preparedImage_(other.preparedImage_),
      allocBase_(other.allocBase_),
      allocSize_(other.allocSize_),
      allocRegion_(other.allocRegion_),
      dataMap_(other.dataMap_),
      dataMapSize_(other.dataMapSize_),
      entry_(other.entry_),
      segments_(std::move(other.segments_)),
      relroRanges_(std::move(other.relroRanges_)),
      parsed_(other.parsed_),
      lastError_(std::move(other.lastError_)),
      fileData_(other.fileData_),
      fileSize_(other.fileSize_),
      symbolIndex_(std::move(other.symbolIndex_)),
      symbolIndexBuilt_(other.symbolIndexBuilt_),
      libraryManager_(other.libraryManager_),
      importScope_(other.importScope_),
      runtimeAttachment_(std::move(other.runtimeAttachment_)),
      tls_vaddr_(other.tls_vaddr_),
      tls_filesz_(other.tls_filesz_),
      tls_memsz_(other.tls_memsz_),
      tls_align_(other.tls_align_),
      init_func_(other.init_func_),
      init_array_(other.init_array_),
      init_arraysz_(other.init_arraysz_),
      fini_func_(other.fini_func_),
      fini_array_(other.fini_array_),
      fini_arraysz_(other.fini_arraysz_),
      eh_frame_vaddr_(other.eh_frame_vaddr_),
      eh_frame_memsz_(other.eh_frame_memsz_) {
    // Transfer ownership of mmap region; The source cannot be munmaped again.
    other.allocBase_ = nullptr;
    other.allocSize_ = 0;
    other.base_ = nullptr;
    other.execBase_ = nullptr;
    other.writeBase_ = nullptr;
    other.spanBase_ = nullptr;
    other.prefixBytes_ = 0;
    other.splitImage_ = false;
    other.preparedImage_ = false;
    other.dataMap_ = nullptr;
    other.dataMapSize_ = 0;
    other.allocRegion_ = {};
    other.fileData_ = nullptr;
    other.fileSize_ = 0;
}

ElfLoader& ElfLoader::operator=(ElfLoader&& other) noexcept {
    if (this != &other) {
        forget_guest_mappings(base_);
        GuestElfWritableAliases().Remove(reinterpret_cast<uintptr_t>(base_));
        releaseFileMapping();
        if (allocBase_) {
            ExecMemory::Free(allocRegion_);
        }
        path_ = std::move(other.path_);
        importScope_ = other.importScope_;
        runtimeAttachment_ = std::move(other.runtimeAttachment_);
        base_ = other.base_;
        execBase_ = other.execBase_;
        writeBase_ = other.writeBase_;
        spanBase_ = other.spanBase_;
        prefixBytes_ = other.prefixBytes_;
        minVaddr_ = other.minVaddr_;
        splitImage_ = other.splitImage_;
        preparedImage_ = other.preparedImage_;
        allocBase_ = other.allocBase_;
        allocSize_ = other.allocSize_;
        allocRegion_ = other.allocRegion_;
        dataMap_ = other.dataMap_;
        dataMapSize_ = other.dataMapSize_;
        entry_ = other.entry_;
        segments_ = std::move(other.segments_);
        relroRanges_ = std::move(other.relroRanges_);
        parsed_ = other.parsed_;
        lastError_ = std::move(other.lastError_);
        fileData_ = other.fileData_;
        fileSize_ = other.fileSize_;
        symbolIndex_ = std::move(other.symbolIndex_);
        symbolIndexBuilt_ = other.symbolIndexBuilt_;
        libraryManager_ = other.libraryManager_;
        tls_vaddr_ = other.tls_vaddr_;
        tls_filesz_ = other.tls_filesz_;
        tls_memsz_ = other.tls_memsz_;
        tls_align_ = other.tls_align_;
        init_func_ = other.init_func_;
        init_array_ = other.init_array_;
        init_arraysz_ = other.init_arraysz_;
        fini_func_ = other.fini_func_;
        fini_array_ = other.fini_array_;
        fini_arraysz_ = other.fini_arraysz_;
        eh_frame_vaddr_ = other.eh_frame_vaddr_;
        eh_frame_memsz_ = other.eh_frame_memsz_;
        other.allocBase_ = nullptr;
        other.allocSize_ = 0;
        other.base_ = nullptr;
        other.execBase_ = nullptr;
        other.writeBase_ = nullptr;
        other.spanBase_ = nullptr;
        other.prefixBytes_ = 0;
        other.splitImage_ = false;
        other.preparedImage_ = false;
        other.dataMap_ = nullptr;
        other.dataMapSize_ = 0;
        other.allocRegion_ = {};
        other.fileData_ = nullptr;
        other.fileSize_ = 0;
    }
    return *this;
}

const char* ElfLoader::lastError() const {
    return lastError_.c_str();
}

bool ElfLoader::parse() {
    segments_.clear();
    relroRanges_.clear();
    entry_ = 0;
    lastError_.clear();

    // open file
    std::ifstream file(path_, std::ios::binary);
    if (!file) {
        lastError_ = "Cannot open file: " + path_;
        return false;
    }

    // Read the first part elf
    Elf64Ehdr ehdr;
    file.read(reinterpret_cast<char*>(&ehdr), sizeof(ehdr));
    if (!file) {
        lastError_ = "Failed to read ELF header";
        return false;
    }

    // authentic magic elf
    if (memcmp(ehdr.e_ident, ELF_MAGIC, 4) != 0) {
        lastError_ = "Not an ELF file (bad magic)";
        return false;
    }

    // must be 64-bit
    if (ehdr.e_ident[4] != 2) {  // elfclass64
        lastError_ = "Not a 64-bit ELF";
        return false;
    }

    // must be little-endian
    if (ehdr.e_ident[5] != 1) {  // elfdata2lsb
        lastError_ = "Not little-endian ELF";
        return false;
    }

    // must be aarch64 or x86-64
    if (ehdr.e_machine != EM_AARCH64 && ehdr.e_machine != EM_X86_64) {
        char mbuf[64];
        snprintf(mbuf, sizeof(mbuf), "Unsupported machine: %s (0x%x)",
                 machine_name(ehdr.e_machine), ehdr.e_machine);
        lastError_ = mbuf;
        return false;
    }

    // must be a shared object (et_dyn=3) or executable (et_exec=2)
    if (ehdr.e_type != 2 && ehdr.e_type != 3) {
        lastError_ = "ELF type not ET_EXEC or ET_DYN (type=" + std::to_string(ehdr.e_type) + ")";
        return false;
    }

    entry_ = ehdr.e_entry;

    // Verify the number of program headers
    if (ehdr.e_phnum == 0) {
        lastError_ = "No program headers";
        return false;
    }

    // The program header table's own location, for dl_iterate_phdr.
    //
    // e_phoff is a FILE offset, and what the guest unwinder needs is a mapped address. For
    // every NDK .so the table sits in the first PT_LOAD segment, which starts at file
    // offset 0 with p_vaddr == 0, so the file offset and the vaddr coincide. PT_PHDR states
    // the vaddr outright when present and is preferred below.
    phdr_vaddr_ = ehdr.e_phoff;
    phdr_count_ = ehdr.e_phnum;

    // Read the first parts of the program
    file.seekg(ehdr.e_phoff);
    for (uint16_t i = 0; i < ehdr.e_phnum; ++i) {
        Elf64Phdr phdr;
        file.read(reinterpret_cast<char*>(&phdr), sizeof(phdr));
        if (!file) {
            lastError_ = "Failed to read program header " + std::to_string(i);
            return false;
        }

        // pt_load and pt_tls segments only
        if (phdr.p_type == 1) {  // pt_load
            Segment seg;
            seg.vaddr  = phdr.p_vaddr;
            seg.offset = phdr.p_offset;
            seg.filesz = phdr.p_filesz;
            seg.memsz  = phdr.p_memsz;
            seg.flags  = phdr.p_flags;
            segments_.push_back(seg);
        } else if (phdr.p_type == 0x6474e552) { // PT_GNU_RELRO
            Segment range;
            range.vaddr = phdr.p_vaddr;
            range.memsz = phdr.p_memsz;
            relroRanges_.push_back(range);
        } else if (phdr.p_type == 7) { // pt_tls
            // tls initialization template
            tls_vaddr_ = phdr.p_vaddr;
            tls_filesz_ = phdr.p_filesz;
            tls_memsz_  = phdr.p_memsz;
            tls_align_  = phdr.p_align;
        } else if (phdr.p_type == 0x6474e550) { // pt_gnu_eh_frame
            eh_frame_vaddr_ = phdr.p_vaddr;
            eh_frame_memsz_ = phdr.p_memsz;
        } else if (phdr.p_type == 6) { // pt_phdr — the table's own mapped address
            phdr_vaddr_ = phdr.p_vaddr;
        }
    }

    parsed_ = true;
    return true;
}

// dynamic segmentation item
struct Elf64Dyn {
    int64_t  d_tag;       // dt_null, dt_symtab, v.v.
    uint64_t d_val;       // value (address/size)
};

// symbol table item
struct Elf64Sym {
    uint32_t st_name;     // displacement in .dynstr
    uint8_t  st_info;     // style + link
    uint8_t  st_other;    // visibility
    uint16_t st_shndx;    // segment index
    uint64_t st_value;    // symbolic value (displacement from origin)
    uint64_t st_size;     // symbol size
};

struct Elf64Rela {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t  r_addend;
};

// the dynamic tags we care about
static const int64_t DT_NULL   = 0;
static const int64_t DT_SYMTAB = 6;
static const int64_t DT_STRTAB = 5;
static const int64_t DT_STRSZ  = 10;

static const int64_t DT_RELA   = 7;
static const int64_t DT_RELASZ = 8;
static const int64_t DT_RELAENT = 9;
static const int64_t DT_JMPREL = 23;
static const int64_t DT_PLTRELSZ = 2;

static const uint32_t R_AARCH64_RELATIVE = 1027;
static const uint32_t R_AARCH64_GLOB_DAT = 1025;
static const uint32_t R_AARCH64_JUMP_SLOT = 1026;
static const uint32_t R_AARCH64_ABS64 = 257;
static const uint32_t R_AARCH64_IRELATIVE = 1032;

// Count .dynsym symbols via the hash table; strtab distance overcounts when .gnu.hash sits between.
static size_t countDynsymSymbols(const char* fileData, size_t fileSize,
                                 const Elf64Ehdr* ehdr,
                                 const Elf64Phdr* phdrs) {
    const Elf64Dyn* dynamic = nullptr;
    size_t dynCount = 0;
    for (uint16_t i = 0; i < ehdr->e_phnum; ++i) {
        if (phdrs[i].p_type == 2 &&
            phdrs[i].p_offset + phdrs[i].p_filesz <= fileSize) {
            dynamic = reinterpret_cast<const Elf64Dyn*>(
                fileData + phdrs[i].p_offset);
            dynCount = phdrs[i].p_filesz / sizeof(Elf64Dyn);
            break;
        }
    }
    if (!dynamic) return 0;

    auto vaddrToOffset = [&](uint64_t vaddr) -> uint64_t {
        for (uint16_t i = 0; i < ehdr->e_phnum; ++i) {
            if (phdrs[i].p_type == 1 && vaddr >= phdrs[i].p_vaddr &&
                vaddr < phdrs[i].p_vaddr + phdrs[i].p_filesz) {
                return phdrs[i].p_offset + (vaddr - phdrs[i].p_vaddr);
            }
        }
        return UINT64_MAX;
    };

    uint64_t hashOff = UINT64_MAX;      // DT_HASH (sysv)
    uint64_t gnuHashOff = UINT64_MAX;   // DT_GNU_HASH
    for (size_t i = 0; i < dynCount && dynamic[i].d_tag != 0; ++i) {
        if (dynamic[i].d_tag == DT_HASH) {
            hashOff = vaddrToOffset(dynamic[i].d_val);
        } else if (dynamic[i].d_tag == DT_GNU_HASH) {
            gnuHashOff = vaddrToOffset(dynamic[i].d_val);
        }
    }

    // DT_HASH: { nbucket, nchain, buckets[], chains[] } — nchain = number of symbols.
    if (hashOff != UINT64_MAX && hashOff + 8 <= fileSize) {
        const uint32_t* h =
            reinterpret_cast<const uint32_t*>(fileData + hashOff);
        const uint32_t nchain = h[1];
        if (nchain > 0 && nchain < 10000000) return nchain;
    }

    // DT_GNU_HASH: { nbuckets, symoffset, bloom_size, bloom_shift, bloom[],
    // buckets[], chains[] }. Number of symbols = symoffset + max(chain index). Walk
    // each chain (bit 0 = last entry) to find the largest index.
    if (gnuHashOff != UINT64_MAX && gnuHashOff + 16 <= fileSize) {
        const uint32_t* g =
            reinterpret_cast<const uint32_t*>(fileData + gnuHashOff);
        const uint32_t nbuckets = g[0];
        const uint32_t symoffset = g[1];
        const uint32_t bloomSize = g[2];
        if (nbuckets < 1000000 && symoffset < 10000000) {
            uint64_t pos = gnuHashOff + 16;
            pos += (uint64_t)bloomSize * 8; // bloom words (64-bit)
            if (pos + (uint64_t)nbuckets * 4 <= fileSize) {
                const uint32_t* buckets =
                    reinterpret_cast<const uint32_t*>(fileData + pos);
                pos += (uint64_t)nbuckets * 4;
                uint32_t maxIdx = 0;
                for (uint32_t b = 0; b < nbuckets; ++b) {
                    uint32_t idx = buckets[b];
                    if (idx < symoffset) continue;
                    for (;;) {
                        const uint64_t off =
                            pos + (uint64_t)(idx - symoffset) * 4;
                        if (off + 4 > fileSize) break;
                        const uint32_t chain = *reinterpret_cast<const uint32_t*>(
                            fileData + off);
                        if (idx > maxIdx) maxIdx = idx;
                        if (chain & 1) break;
                        ++idx;
                    }
                }
                if (maxIdx > 0) return (size_t)maxIdx + 1;
            }
        }
    }

    return 0; // no hash table → caller fallback on distance
}

bool ElfLoader::mapFile() {
    if (fileData_ != nullptr) return true;

    const int fd = ::open(path_.c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st = {};
    if (::fstat(fd, &st) != 0 || st.st_size <= 0) {
        ::close(fd);
        return false;
    }
    const size_t size = static_cast<size_t>(st.st_size);
    // Map the file read-only so the host can reclaim clean pages.





    void* mapped = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);
    if (mapped == MAP_FAILED) return false;

    fileData_ = static_cast<const char*>(mapped);
    fileSize_ = size;
    return true;
}

