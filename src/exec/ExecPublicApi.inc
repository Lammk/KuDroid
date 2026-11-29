// Exported form of the region probe for signal-handler diagnostics: the fault
// handler needs to know whether a faulting address is mapped, and with which
// permissions, to tell a missing commit (cur lacks the needed bit, max has it)
// from a wild pointer (no region at all).
#if defined(__APPLE__)
bool QueryRegionProt(const void* addr, char cur[4], char max[4],
                     uint64_t* regionBase, uint64_t* regionSize) {
    if (addr == nullptr) return false;
    mach_vm_address_t a = reinterpret_cast<mach_vm_address_t>(addr);
    mach_vm_size_t sz = 0;
    kudroid_vm_region_basic_info_64_t info{};
    mach_msg_type_number_t count = KUDROID_VM_REGION_BASIC_INFO_64_COUNT;
    mach_port_t obj = MACH_PORT_NULL;
    const kern_return_t kr = mach_vm_region(
        mach_task_self(), &a, &sz, KUDROID_VM_REGION_BASIC_INFO_64_FLAVOR,
        reinterpret_cast<vm_region_info_t>(&info), &count, &obj);
    if (obj != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), obj);
    if (kr != KERN_SUCCESS) return false;
    // Same gap quirk as RegionProt above: a null-page fault would otherwise
    // report as the main binary's r-x (observed: fault 0x160 diagnosed as
    // region 0x100bec000 cur=r-x).
    {
        const uint64_t base = static_cast<uint64_t>(a);
        const uint64_t size = static_cast<uint64_t>(sz);
        const uint64_t fault = reinterpret_cast<uint64_t>(addr);
        if (fault < base || fault - base >= size) return false;
    }
    ProtStr(info.protection, cur);
    ProtStr(info.max_protection, max);
    if (regionBase) *regionBase = static_cast<uint64_t>(a);
    if (regionSize) *regionSize = static_cast<uint64_t>(sz);
    return true;
}
#else
bool QueryRegionProt(const void*, char cur[4], char max[4],
                     uint64_t*, uint64_t*) {
    if (cur != nullptr) cur[0] = '\0';
    if (max != nullptr) max[0] = '\0';
    return false;
}
#endif

ExecMemMode ExecMemory::Mode() {
    return ProbeStateInstance().mode;
}

const char* ExecMemory::ModeName() {
    switch (ProbeStateInstance().mode) {
        case ExecMemMode::kDualMap: return "dual-map";
        case ExecMemMode::kToggle:  return "toggle";
        case ExecMemMode::kPrepared: return "prepared";
        case ExecMemMode::kLegacy:  return "legacy";
    }
    return "legacy";
}

bool ExecMemory::IsFetchable() {
    return ProbeStateInstance().fetchable;
}

bool ExecMemory::Reprobe() {
    ProbeState& st = ProbeStateInstance();
    if (st.fetchable.load(std::memory_order_acquire)) return true;  // never downgrade
    // A debugger attaching mid-run grants JIT permissions the first probe
    // legitimately lacked. Ask the kernel again under the probe lock; a concurrent
    // caller that already succeeded makes this a no-op.
    std::lock_guard<std::recursive_mutex> lock(ProbeMutex());
    if (st.fetchable.load(std::memory_order_relaxed)) return true;
    RunProbeLocked(st);
    return st.fetchable.load(std::memory_order_acquire);
}

bool ExecMemory::TxmPresent() {
    return TxmEstimate();
}

const char* ExecMemory::RuntimeSummary() {
    return RuntimeSummaryInner();
}

void ExecMemory::LogState() {
    const ProbeState& state = ProbeStateInstance();
    std::lock_guard<std::recursive_mutex> lock(ProbeMutex());
    std::fprintf(stderr, "[KuDroidExecMem] run state mode=%s fetchable=%d guest_pool=%d %s\n",
                 ModeName(), state.fetchable.load(std::memory_order_acquire) ? 1 : 0,
                 GuestReservationsAvailable() ? 1 : 0, RuntimeSummaryInner());
#if defined(__APPLE__)
    const PreparedArena& arena = ArenaState();
    task_vm_info_data_t memory{};
    mach_msg_type_number_t memoryCount = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO,
                  reinterpret_cast<task_info_t>(&memory), &memoryCount) == KERN_SUCCESS) {
        std::fprintf(stderr,
                     "[KuDroidExecMem] memory footprint=%llu internal=%llu compressed=%llu device=%llu reusable=%llu prepared_used=%zu prepared_capacity=%zu prepared_reusable=%d prepared_write_mapped=%zu prepared_lazy_writes=%d\n",
                     static_cast<unsigned long long>(memory.phys_footprint),
                     static_cast<unsigned long long>(memory.internal),
                     static_cast<unsigned long long>(memory.compressed),
                     static_cast<unsigned long long>(memory.device),
                     static_cast<unsigned long long>(memory.reusable),
                     arena.used.load(std::memory_order_relaxed), arena.size,
                     arena.reusable ? 1 : 0,
                     arena.writeMappedBytes.load(std::memory_order_relaxed),
                     arena.lazyWrites ? 1 : 0);
    }
    const GuestProbeStatus& status = LastGuestProbe();
    std::fprintf(stderr,
                 "[KuDroidExecMem] guest capability stage=%s prot=0x%x ret=%d errno=%d before_cur=0x%x before_max=0x%x cur=0x%x max=0x%x\n",
                 status.stage, status.prot, status.result, status.error,
                 status.beforeCurrent, status.beforeMaximum,
                 status.current, status.maximum);
    for (size_t i = 0; i < status.transitionCount; ++i) {
        PrintGuestTransition(status.transitions[i]);
    }
#endif
}

void ExecMemory::LogMemoryRegions() {
#if defined(__APPLE__)
    struct RegionSample {
        mach_vm_address_t address = 0;
        mach_vm_size_t size = 0;
        kudroid_vm_region_extended_info_t info{};
        uint64_t pages = 0;
    } largest[12]{};
    struct TagTotal {
        uint64_t resident = 0;
        uint64_t compressed = 0;
        uint64_t reusable = 0;
        unsigned regions = 0;
    } tags[256]{};
    task_vm_info_data_t task{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&task),
                  &count) != KERN_SUCCESS || count < TASK_VM_INFO_REV2_COUNT ||
        task.min_address >= task.max_address) return;
    uintptr_t prepared[2][2]{};
    {
        std::lock_guard<std::recursive_mutex> lock(ProbeMutex());
        const PreparedArena& arena = ArenaState();
        if (arena.active) {
            prepared[0][0] = reinterpret_cast<uintptr_t>(arena.backing);
            prepared[1][0] = reinterpret_cast<uintptr_t>(arena.alias);
            prepared[0][1] = prepared[0][0] + arena.size;
            prepared[1][1] = prepared[1][0] + arena.size;
        }
    }
    const auto start = std::chrono::steady_clock::now();
    const uint64_t page = task.page_size > 0 ? task.page_size : PageSize();
    mach_vm_address_t cursor = task.min_address;
    unsigned scanned = 0;
    bool complete = false;
    while (scanned < 65536 && cursor < task.max_address) {
        if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(250)) break;
        mach_vm_address_t address = cursor;
        mach_vm_size_t size = 0;
        kudroid_vm_region_extended_info_t info{};
        mach_msg_type_number_t regionCount = KUDROID_VM_REGION_EXTENDED_INFO_COUNT;
        mach_port_t object = MACH_PORT_NULL;
        const kern_return_t result = mach_vm_region(mach_task_self(), &address, &size,
            KUDROID_VM_REGION_EXTENDED_INFO_FLAVOR,
            reinterpret_cast<vm_region_info_t>(&info), &regionCount, &object);
        if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
        if (result == KERN_INVALID_ADDRESS ||
            (result == KERN_SUCCESS && address >= task.max_address)) {
            complete = true;
            break;
        }
        if (result != KERN_SUCCESS || size == 0 || address > UINT64_MAX - size ||
            address + size <= cursor) break;
        ++scanned;
        cursor = address + size;
        bool skip = false;
        for (const auto& range : prepared) {
            if (address >= range[0] && address < range[1]) {
                cursor = range[1];
                skip = true;
                break;
            }
        }
        if (skip) continue;
        uintptr_t aliasEnd = 0;
        if (ArenaAlias(reinterpret_cast<void*>(address), 1, nullptr, &aliasEnd)) {
            cursor = aliasEnd;
            continue;
        }
        const unsigned tag = info.user_tag < 256 ? info.user_tag : 255;
        tags[tag].resident += static_cast<uint64_t>(info.pages_resident) * page;
        tags[tag].compressed += static_cast<uint64_t>(info.pages_swapped_out) * page;
        tags[tag].reusable += static_cast<uint64_t>(info.pages_reusable) * page;
        ++tags[tag].regions;
        const uint64_t pages = static_cast<uint64_t>(info.pages_resident) + info.pages_swapped_out;
        unsigned smallest = 0;
        for (unsigned i = 1; i < 12; ++i) {
            if (largest[i].pages < largest[smallest].pages) smallest = i;
        }
        if (pages > largest[smallest].pages) largest[smallest] = {address, size, info, pages};
    }
    complete = complete || cursor >= task.max_address;
    std::fprintf(stderr, "[KuDroidMemoryRegions] scanned=%u complete=%d page=%llu prepared_excluded=1\n",
                 scanned, complete ? 1 : 0, static_cast<unsigned long long>(page));
    for (unsigned tag = 0; tag < 256; ++tag) {
        const TagTotal& total = tags[tag];
        if (total.resident + total.compressed < (1u << 20)) continue;
        std::fprintf(stderr,
                     "[KuDroidMemoryRegions] tag=%u mappings=%u mapped_resident=%llu mapped_compressed=%llu mapped_reusable=%llu\n",
                     tag, total.regions, static_cast<unsigned long long>(total.resident),
                     static_cast<unsigned long long>(total.compressed),
                     static_cast<unsigned long long>(total.reusable));
    }
    for (const RegionSample& sample : largest) {
        if (sample.pages == 0) continue;
        std::fprintf(stderr,
                     "[KuDroidMemoryRegions] addr=0x%llx size=%llu tag=%u resident=%llu compressed=%llu reusable=%llu prot=0x%x shared=%u file_backed=%u\n",
                     static_cast<unsigned long long>(sample.address),
                     static_cast<unsigned long long>(sample.size), sample.info.user_tag,
                     static_cast<unsigned long long>(sample.info.pages_resident) * page,
                     static_cast<unsigned long long>(sample.info.pages_swapped_out) * page,
                     static_cast<unsigned long long>(sample.info.pages_reusable) * page,
                     sample.info.protection, sample.info.share_mode, sample.info.external_pager);
    }
#endif
}

bool ExecMemory::TxmScriptReady() {
#if defined(__APPLE__)
    return TxmEstimate() && CsDebugged();
#else
    return false;
#endif
}

bool ExecMemory::PrepareRegion(void* alias, size_t size) {
#if defined(__APPLE__)
    return PrepareExecRegion(alias, size);
#else
    (void)alias;
    (void)size;
    return false;
#endif
}

void ExecMemory::DetachScript() {
#if defined(__APPLE__)
    DetachJitScript();
#endif
}

ExecMemory::Region ExecMemory::Allocate(size_t size, bool exec) {
    Region r;
    if (size == 0) return r;
    const ProbeState& st = ProbeStateInstance();
    if (exec && !st.fetchable) return r;

    const size_t rounded = RoundUp(size, PageSize());

#if defined(__APPLE__)
    if (exec && st.mode == ExecMemMode::kPrepared) {
        void* w = nullptr;
        void* e = nullptr;
        size_t s = 0;
        if (ArenaCarve(rounded, &w, &e, &s)) {
            r.writeView = w;
            r.execView = e;
            r.size = s;
        }
        return r;  // Prepared executable slices retain their addresses.
    }
    if (exec && (st.mode == ExecMemMode::kDualMap || st.mode == ExecMemMode::kToggle)) {
        void* backing = nullptr;
        if (!TryMapJit(&backing, rounded)) return r;
        if (st.mode == ExecMemMode::kToggle) EnableJitWrites(true);
        if (st.mode == ExecMemMode::kDualMap) {
            void* alias = nullptr;
            if (!TryDualMap(backing, rounded, &alias)) {
                munmap(backing, rounded);
                if (st.mode == ExecMemMode::kToggle) EnableJitWrites(false);
                return r;
            }
            r.writeView = backing;
            r.execView = alias;
        } else {
            r.writeView = backing;
            r.execView = backing;
        }
        r.size = rounded;
        return r;
    }
#endif

    // Legacy (and non-exec scratch on every platform).
    void* p = ::mmap(nullptr, rounded, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return r;
    r.writeView = p;
    r.execView = p;
    r.size = rounded;
    return r;
}

void ExecMemory::Free(const Region& region) {
    if (region.writeView == nullptr || region.size == 0) return;
    // Prepared slices retain their published addresses for the arena lifetime.
    if (ArenaContains(region.writeView)) return;
    if (region.execView != nullptr && region.execView != region.writeView) {
        munmap(region.execView, region.size);
    }
    munmap(region.writeView, region.size);
}

void ExecMemory::ReleaseWriteView(Region& region) {
#if defined(__APPLE__)
    if (region.writeView == nullptr || region.size == 0 ||
        region.writeView == region.execView) return;
    PreparedArena& a = ArenaState();
    if (!a.active || !a.lazyWrites) return;
    const uintptr_t addr = reinterpret_cast<uintptr_t>(region.writeView);
    bool owned = false;
    {
        std::lock_guard<std::mutex> lock(a.aliasesMutex);
        auto it = a.writeAliases.find(addr);
        if (it != a.writeAliases.end() && it->second.size == region.size) {
            a.writeAliases.erase(it);
            owned = true;
        }
    }
    if (owned) {
        if (::munmap(region.writeView, region.size) == 0) {
            a.writeMappedBytes.fetch_sub(region.size, std::memory_order_relaxed);
            region.writeView = nullptr;
        } else {
            std::lock_guard<std::mutex> lock(a.aliasesMutex);
            a.writeAliases.emplace(addr, region);
        }
    }
#else
    (void)region;
#endif
}

bool ExecMemory::GuestReservationsAvailable() {
#if defined(__APPLE__)
    return GuestArenaState().active.load(std::memory_order_acquire);
#else
    return false;
#endif
}

void* ExecMemory::GuestWritePointer(void* addr, size_t size) {
#if defined(__APPLE__)
    const GuestArena& a = GuestArenaState();
    if (!a.active.load(std::memory_order_acquire) || size == 0) return nullptr;
    const uintptr_t base = reinterpret_cast<uintptr_t>(a.address);
    const uintptr_t p = reinterpret_cast<uintptr_t>(addr);
    const size_t used = a.used.load(std::memory_order_relaxed);
    if (p < base || p - base >= used || size > used - (p - base)) return nullptr;
    return static_cast<char*>(a.write) + (p - base);
#else
    (void)addr;
    (void)size;
    return nullptr;
#endif
}

bool ExecMemory::GuestMemoryOverlaps(const void* addr, size_t size) {
#if defined(__APPLE__)
    const GuestArena& a = GuestArenaState();
    if (!a.active.load(std::memory_order_acquire) || size == 0) return false;
    const uintptr_t base = reinterpret_cast<uintptr_t>(a.address);
    const uintptr_t p = reinterpret_cast<uintptr_t>(addr);
    return p >= base ? p - base < a.size : size > base - p;
#else
    (void)addr;
    (void)size;
    return false;
#endif
}

void* ExecMemory::AllocateGuest(size_t size, int prot) {
#if defined(__APPLE__)
    GuestArena& a = GuestArenaState();
    if (!a.active.load(std::memory_order_acquire)) { errno = ENOTSUP; return MAP_FAILED; }
    if (size == 0 || size > SIZE_MAX - (PageSize() - 1)) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    const size_t rounded = RoundUp(size, PageSize());
    size_t offset = 0;
    if (!ClaimArenaBytes(a.used, a.size, rounded, &offset)) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    void* address = static_cast<char*>(a.address) + offset;
    std::memset(static_cast<char*>(a.write) + offset, 0, rounded);
    if (::mprotect(address, rounded, prot) != 0) return MAP_FAILED;
    return address;
#else
    (void)size;
    (void)prot;
    errno = ENOTSUP;
    return MAP_FAILED;
#endif
}

size_t ExecMemory::PageSize() {
    const long v = ::sysconf(_SC_PAGESIZE);
    return v > 0 ? static_cast<size_t>(v) : 4096u;
}

void ExecMemory::BeginWrite() {
#if defined(__APPLE__)
    if (ProbeStateInstance().mode == ExecMemMode::kToggle) {
        EnableJitWrites(true);
    }
#endif
}

void ExecMemory::EndWrite() {
#if defined(__APPLE__)
    if (ProbeStateInstance().mode == ExecMemMode::kToggle) {
        EnableJitWrites(false);
    }
#endif
}

ExecMemory::Region ExecMemory::Slice(const Region& parent, void* ptr, size_t size) {
    Region r;
    if (parent.writeView == nullptr || ptr == nullptr || size == 0) return r;
    const uintptr_t w = reinterpret_cast<uintptr_t>(parent.writeView);
    const uintptr_t p = reinterpret_cast<uintptr_t>(ptr);
    if (p < w || p + size > w + parent.size) return r;
    r.writeView = ptr;
    r.execView = parent.execView != nullptr
        ? reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(parent.execView) +
                                  (p - w))
        : nullptr;
    r.size = size;
    return r;
}

void* ExecMemory::ExecPointer(const Region& region, const void* code) {
    if (region.writeView == nullptr || code == nullptr) return nullptr;
    const uintptr_t w = reinterpret_cast<uintptr_t>(region.writeView);
    const uintptr_t c = reinterpret_cast<uintptr_t>(code);
    if (c < w || c >= w + region.size) return nullptr;
    return region.execView != nullptr
        ? reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(region.execView) +
                                  (c - w))
        : nullptr;
}

ExecMemory::Region ExecMemory::AllocateBacking(size_t size) {
    Region r;
    if (size == 0) return r;
    const size_t rounded = RoundUp(size, PageSize());
    const ProbeState& st = ProbeStateInstance();
#if defined(__APPLE__)
    if (st.mode == ExecMemMode::kPrepared) {
        void* w = nullptr;
        void* e = nullptr;
        size_t s = 0;
        if (ArenaCarve(rounded, &w, &e, &s)) {
            r.writeView = w;
            r.execView = e;
            r.size = s;
        }
        return r;
    }
    void* backing = nullptr;
    if (TryMapJit(&backing, rounded)) {
        r.writeView = backing;
        r.execView = backing;
        r.size = rounded;
        return r;
    }
#else
    (void)st;
#endif
    void* p = ::mmap(nullptr, rounded, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return r;
    r.writeView = p;
    r.execView = p;
    r.size = rounded;
    return r;
}

bool ExecMemory::RemapExecAlias(void* backing, size_t size, void** outAlias) {
#if defined(__APPLE__)
    // Arena sub-regions are already aliased and prepared: the alias is the same
    // offset into the arena's RX view.
    if (ProbeStateInstance().mode == ExecMemMode::kPrepared && ArenaContains(backing)) {
        return outAlias != nullptr && ArenaAlias(backing, size, outAlias);
    }
#endif
#if defined(__APPLE__) || defined(__linux__)
    return TryDualMap(backing, size, outAlias);
#else
    (void)backing;
    (void)size;
    (void)outAlias;
    return false;
#endif
}

bool ExecMemory::Commit(const Region& region, void* code, size_t size) {
    if (region.writeView == nullptr || code == nullptr || size == 0) return false;
    const uintptr_t w = reinterpret_cast<uintptr_t>(region.writeView);
    const uintptr_t c = reinterpret_cast<uintptr_t>(code);
    if (c < w || c + size > w + region.size) return false;

    const ProbeState& st = ProbeStateInstance();

#if defined(__APPLE__)
    if (st.mode == ExecMemMode::kToggle) {
        // Seal: switch the thread to fetch state.
        EndWrite();
    }
#endif

    // kDualMap: both views were established at allocation; nothing to transition.
    // kLegacy: seal the code's pages RX (the image-loader path flips page ranges
    // itself and does not call this).
    if (st.mode == ExecMemMode::kLegacy) {
        if (mprotect(reinterpret_cast<void*>(c & ~(PageSize() - 1)),
                     RoundUp(size, PageSize()), PROT_READ | PROT_EXEC) != 0) {
            std::fprintf(stderr, "[KuDroidExecMem] mprotect(RX) failed: %s\n",
                         strerror(errno));
            return false;
        }
    }

    void* execCode = region.execView != nullptr
        ? reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(region.execView) +
                                  (c - w))
        : code;
    FlushIcache(execCode, size);
    return true;
}

