namespace {
std::vector<kudroid::GuestMappedSegment> BuildGuestMappings(
        std::uintptr_t base, const void* headers, unsigned short count) {
    std::vector<kudroid::GuestMappedSegment> result;
    const auto* phdrs = static_cast<const kudroid::Elf64Phdr*>(headers);
    const long pageSize = ::sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) return result;
    const auto page = static_cast<std::uint64_t>(pageSize);
    const auto maximum = std::numeric_limits<std::uintptr_t>::max();
    for (unsigned short i = 0; i < count; ++i) {
        const auto& header = phdrs[i];
        if (header.p_type != 1 || header.p_memsz == 0 || header.p_vaddr > maximum - base) continue;
        const auto start = base + header.p_vaddr;
        if (header.p_memsz > maximum - start) continue;
        const auto end = start + header.p_memsz;
        if (end > maximum - (page - 1)) continue;
        result.push_back({start - start % page, (end + page - 1) / page * page,
                          header.p_offset - header.p_offset % page, {}});
    }
    return result;
}
}

std::vector<GuestMappedSegment> snapshot_guest_mappings() {
    std::lock_guard<std::mutex> lock(g_guestMtx);
    std::vector<GuestMappedSegment> result;
    for (const auto& module : g_guestModules) {
        for (auto segment : module.mappings) {
            segment.path = module.path;
            result.push_back(std::move(segment));
        }
    }
    return result;
}

void forget_guest_mappings(void* base) {
    if (!base) return;
    const auto addr = reinterpret_cast<std::uintptr_t>(base);
    std::lock_guard<std::mutex> lock(g_guestMtx);
    for (auto& module : g_guestModules) {
        if (module.base == addr) {
            module.size = 0;
            module.fbase = 0;
            module.dynsym = nullptr;
            module.dynsym_count = 0;
            module.dynstr = nullptr;
            module.dynstr_size = 0;
            module.phdrs = nullptr;
            module.phnum = 0;
            module.mappings.clear();
        }
    }
    guest_range_publish(addr, 0);
}

extern "C" void kudroid_register_guest_module(void* base, std::size_t size,
                                              const char* path) {
    if (!base || size == 0 || !path) return;
    std::lock_guard<std::mutex> lock(g_guestMtx);
    const auto addr = reinterpret_cast<std::uintptr_t>(base);
    auto stable = std::make_shared<const std::string>(path);
    for (auto& m : g_guestModules) {
        if (m.base == addr) {
            m.size = size;
            m.path = path;
            m.stable_path = std::move(stable);
            m.fbase = addr;
            m.dynsym = nullptr;
            m.dynsym_count = 0;
            m.dynstr = nullptr;
            m.dynstr_size = 0;
            guest_range_publish(addr, size);
            return;
        }
    }
    GuestModule module{};
    module.base = addr;
    module.size = size;
    module.path = path;
    module.stable_path = std::move(stable);
    module.fbase = addr;
    g_guestModules.push_back(std::move(module));
    guest_range_publish(addr, size);
}

extern "C" void kudroid_register_guest_phdrs(void* base, const void* phdrs,
                                             unsigned short phnum) {
    if (!base || !phdrs || phnum == 0) return;
    std::lock_guard<std::mutex> lock(g_guestMtx);
    const auto addr = reinterpret_cast<std::uintptr_t>(base);
    for (auto& m : g_guestModules) {
        if (m.base == addr) {
            m.phdrs = phdrs;
            m.phnum = phnum;
            m.mappings = BuildGuestMappings(addr, phdrs, phnum);
            return;
        }
    }
    GuestModule module{};
    module.base = addr;
    module.fbase = addr;
    module.phdrs = phdrs;
    module.phnum = phnum;
    module.mappings = BuildGuestMappings(addr, phdrs, phnum);
    g_guestModules.push_back(std::move(module));
    guest_range_publish(addr, 0);
}

extern "C" void kudroid_register_guest_dynsym(void* base, void* imageBase,
                                              const void* symtab, std::size_t symcount,
                                              const char* strtab, std::size_t strsz) {
    if (!base) return;
    std::lock_guard<std::mutex> lock(g_guestMtx);
    const auto addr = reinterpret_cast<std::uintptr_t>(base);
    const auto fbase = imageBase ? reinterpret_cast<std::uintptr_t>(imageBase) : addr;
    for (auto& m : g_guestModules) {
        if (m.base == addr) {
            m.fbase = fbase;
            m.dynsym = static_cast<const Elf64Sym*>(symtab);
            m.dynsym_count = symtab ? symcount : 0;
            m.dynstr = strtab;
            m.dynstr_size = strtab ? strsz : 0;
            return;
        }
    }
}

namespace {
struct GuestDlInfo {
    const char* dli_fname;
    void*       dli_fbase;
    const char* dli_sname;
    void*       dli_saddr;
};
}  // namespace

extern "C" int kudroid_dladdr_guest_module(const void* addr, void* dlInfoOut, int nonBlocking) {
    if (!addr || !dlInfoOut) return 0;
    auto* info = static_cast<GuestDlInfo*>(dlInfoOut);
    *info = {};
    if (!kudroid_guest_module_contains(const_cast<void*>(addr))) return 0;

    std::unique_lock<std::mutex> lock(g_guestMtx, std::defer_lock);
    if (nonBlocking) {
        if (!lock.try_lock()) return 0;
    } else {
        lock.lock();
    }

    const auto target = reinterpret_cast<std::uintptr_t>(addr);
    for (const auto& m : g_guestModules) {
        if (m.size == 0) continue;
        const std::uintptr_t low = m.fbase != 0 ? m.fbase : m.base;
        const std::uintptr_t high = m.base + m.size;
        if (target < low || target >= high) continue;

        info->dli_fname = m.stable_path ? m.stable_path->c_str() : m.path.c_str();
        info->dli_fbase = reinterpret_cast<void*>(low);

        if (m.dynsym != nullptr && m.dynsym_count > 1 &&
            m.dynstr != nullptr && m.dynstr_size > 1 &&
            m.dynstr[m.dynstr_size - 1] == '\0') {
            const Elf64Sym* best = nullptr;
            std::uintptr_t bestAddr = 0;
            for (std::size_t i = 1; i < m.dynsym_count; ++i) {
                const Elf64Sym& sym = m.dynsym[i];
                if (sym.st_shndx == 0 || sym.st_shndx == SHN_ABS) continue;
                if (sym.st_name == 0 || sym.st_name >= m.dynstr_size) continue;
                const std::uint8_t bind = sym.st_info >> 4;
                const std::uint8_t type = sym.st_info & 0xfu;
                if ((bind != 1 && bind != 2) || type == 3 || type == 4) continue;
                if (sym.st_value == 0 ||
                    sym.st_value > std::numeric_limits<std::uintptr_t>::max() - m.base) {
                    continue;
                }
                const std::uintptr_t symAddr = m.base + sym.st_value;
                if (symAddr > target) continue;
                if (sym.st_size != 0) {
                    if (target - symAddr >= sym.st_size) continue;
                } else if (symAddr != target) {
                    continue;
                }
                if (best == nullptr || symAddr > bestAddr ||
                    (symAddr == bestAddr && sym.st_size > best->st_size)) {
                    best = &sym;
                    bestAddr = symAddr;
                }
            }
            if (best != nullptr) {
                info->dli_sname = m.dynstr + best->st_name;
                info->dli_saddr = reinterpret_cast<void*>(bestAddr);
            }
        }
        return 1;
    }
    return 0;
}
