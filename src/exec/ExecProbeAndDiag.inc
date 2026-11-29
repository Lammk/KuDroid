// ── Diagnostics (no behavior change) ────────────────────────────────────────
// The TXM/SPTM regime on iOS 26+ (A13+/M1+) rejects fetches from exec memory a
// debug script has not prepared, so the capability probe legitimately fails there
// no matter what attached. Report the environment so a run can tell "probe failed
// on a TXM device" from "probe never ran / permission never arrived".

#if defined(__APPLE__)
std::string SysctlString(const char* name) {
    size_t size = 0;
    if (::sysctlbyname(name, nullptr, &size, nullptr, 0) != 0 || size == 0) return {};
    std::string value(size, '\0');
    if (::sysctlbyname(name, value.data(), &size, nullptr, 0) != 0) return {};
    if (!value.empty() && value.back() == '\0') value.pop_back();
    return value;
}

int OsMajorVersion() {
    const std::string v = SysctlString("kern.osproductversion");
    int major = 0;
    std::sscanf(v.c_str(), "%d", &major);
    return major;
}

// A13+ / Apple-silicon SoCs carry the TXM monitor; older ones do not, and there a
// debugger attach alone still enables JIT. Device identifiers: iPhone12,x is A13,
// iPad12,x is A13. The Simulator enforces no such regime.
bool TxmEstimate() {
#if TARGET_OS_IPHONE && !TARGET_OS_SIMULATOR
    if (OsMajorVersion() < 26) return false;
    const std::string mach = SysctlString("hw.machine");
    int n = 0;
    if (mach.rfind("iPhone", 0) == 0) {
        std::sscanf(mach.c_str() + 6, "%d", &n);
        return n >= 12;
    }
    if (mach.rfind("iPad", 0) == 0) {
        std::sscanf(mach.c_str() + 4, "%d", &n);
        return n >= 12;
    }
    // Macs running the same regime are all Apple silicon (M1+).
    return mach.rfind("Mac", 0) == 0;
#else
    return false;
#endif
}

bool CsDebugged() {
    constexpr unsigned int kStatus = 0;             // CS_OPS_STATUS
    constexpr unsigned int kDebugged = 0x10000000;  // CS_DEBUGGED
    unsigned int flags = 0;
    return ::csops(::getpid(), kStatus, &flags, sizeof(flags)) == 0 &&
           (flags & kDebugged) != 0;
}

const char* RuntimeSummaryInner() {
    static const std::string s = [] {
        std::string v = SysctlString("kern.osproductversion");
        std::string m = SysctlString("hw.machine");
        return "ios=" + (v.empty() ? std::string("?") : v) +
               " machine=" + (m.empty() ? std::string("?") : m) +
               " txm~=" + (TxmEstimate() ? "1" : "0");
    }();
    return s.c_str();
}
#else
bool TxmEstimate() { return false; }
bool CsDebugged() { return false; }
const char* RuntimeSummaryInner() { return "ios=n/a machine=n/a txm~=0"; }
#endif  // __APPLE__

#if defined(__APPLE__)
// Current/max protection of the VM region holding `addr`. Executes nothing, so
// unlike FetchProbe it cannot kill the process on a TXM device (where a refused
// execute fetch is a codesigning SIGKILL, not a catchable fault).
bool RegionProt(const void* addr, vm_prot_t* cur, vm_prot_t* max) {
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
    // mach_vm_region answers a gap address with the NEXT region: require
    // containment, or an unmapped address reads as its successor's mapping.
    // Subtraction form, so a wrapping base+size cannot pass.
    {
        const uint64_t base = static_cast<uint64_t>(a);
        const uint64_t size = static_cast<uint64_t>(sz);
        const uint64_t fault = reinterpret_cast<uint64_t>(addr);
        if (fault < base || fault - base >= size) return false;
    }
    if (cur) *cur = info.protection;
    if (max) *max = info.max_protection;
    return true;
}

void ProtStr(vm_prot_t p, char out[4]) {
    out[0] = (p & VM_PROT_READ) ? 'r' : '-';
    out[1] = (p & VM_PROT_WRITE) ? 'w' : '-';
    out[2] = (p & VM_PROT_EXECUTE) ? 'x' : '-';
    out[3] = '\0';
}

// Print a mapping's current/max protection. Two buffers: ProtStr into one
// thread-local slot twice would let both %s read the second value.
void PrintProt(const char* what, const void* addr) {
    vm_prot_t cur = 0, max = 0;
    if (RegionProt(addr, &cur, &max)) {
        char cs[4], ms[4];
        ProtStr(cur, cs);
        ProtStr(max, ms);
        std::fprintf(stderr, "[KuDroidExecMem] %s: cur=%s max=%s\n", what, cs, ms);
    } else {
        std::fprintf(stderr, "[KuDroidExecMem] %s: region query failed\n", what);
    }
    std::fflush(stderr);
}

// True when the region's MAX protection includes execute — the honest "this page
// can ever be fetched" answer. A succeeded mprotect does not imply it (it can be
// silently clamped), but max_protection cannot lie.
[[maybe_unused]] bool RegionMaxExec(const void* addr) {
    vm_prot_t max = 0;
    return RegionProt(addr, nullptr, &max) && (max & VM_PROT_EXECUTE) != 0;
}

void PrintGuestTransition(const GuestTransitionRecord& record) {
    std::fprintf(stderr,
                 "[KuDroidExecMem] guest transition phase=%s prot=0x%x ret=%d errno=%d before_cur=0x%x before_max=0x%x cur=0x%x max=0x%x valid=%d\n",
                 record.phase, record.prot, record.result, record.error,
                 record.beforeCurrent, record.beforeMaximum,
                 record.current, record.maximum, record.valid ? 1 : 0);
}

bool GuestTransition(void* address, int prot, const char* phase = "before-detach") {
    GuestTransitionRecord record;
    record.phase = phase;
    record.prot = prot;
    const bool queriedBefore = RegionProt(address, &record.beforeCurrent,
                                         &record.beforeMaximum);
    vm_prot_t current = 0, maximum = 0;
    const int result = ::mprotect(address, PageSize(), prot);
    const int failure = result == 0 ? 0 : errno;
    const bool queried = RegionProt(address, &current, &maximum);
    record.result = result;
    record.error = failure;
    record.current = current;
    record.maximum = maximum;
    // Every step must retain the capability for the next RW/RX transition.
    record.valid = result == 0 && queriedBefore && queried &&
                   (current & VM_PROT_ALL) == prot &&
                   (record.beforeMaximum & VM_PROT_ALL) == VM_PROT_ALL &&
                   (maximum & VM_PROT_ALL) == VM_PROT_ALL;
    GuestProbeStatus& status = LastGuestProbe();
    static_cast<GuestTransitionRecord&>(status) = record;
    if (status.transitionCount < sizeof(status.transitions) / sizeof(status.transitions[0])) {
        status.transitions[status.transitionCount++] = record;
    }
    PrintGuestTransition(record);
    return record.valid;
}

// One-shot survey of what this device lets us allocate, executing nothing. The
// result decides how the loader maps guest code under TXM. Self-checks the region
// layout against our own executable text first, so bogus numbers are never read
// as real.
void RunCapabilitySurvey() {
    static bool done = false;
    if (done) return;
    done = true;
    {
        vm_prot_t cur = 0, max = 0;
        const bool ok = RegionProt(
            reinterpret_cast<const void*>(&RunCapabilitySurvey), &cur, &max);
        char cs[4] = "?", ms[4] = "?";
        if (ok) { ProtStr(cur, cs); ProtStr(max, ms); }
        std::fprintf(stderr,
                     "[KuDroidExecMem] survey self-check %s own-text cur=%s max=%s\n",
                     (ok && (max & VM_PROT_EXECUTE)) ? "ok" : "FAILED", cs, ms);
    }
        const size_t ps = PageSize();
        struct Cand { const char* name; int prot; };
        const Cand cands[] = {
            {"anon-rw", PROT_READ | PROT_WRITE},
            {"anon-rwx", PROT_READ | PROT_WRITE | PROT_EXEC},
            {"anon-rx", PROT_READ | PROT_EXEC},
        };
        for (const Cand& c : cands) {
            void* p = ::mmap(nullptr, ps, c.prot, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (p == MAP_FAILED) {
                std::fprintf(stderr, "[KuDroidExecMem] survey %s: mmap failed (%s)\n",
                             c.name, std::strerror(errno));
                continue;
            }
            PrintProt(c.name, p);
            ::munmap(p, ps);
        }
        {
            void* p = ::mmap(nullptr, ps, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (p != MAP_FAILED) {
                const int mr = ::mprotect(p, ps, PROT_READ | PROT_EXEC);
                std::fprintf(stderr, "[KuDroidExecMem] survey rw->mprotect(rx): ret=%d\n", mr);
                PrintProt("rw->mprotect(rx)", p);
                ::munmap(p, ps);
            }
        }
        {
            void* p = ::mmap(nullptr, ps, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
            if (p == MAP_FAILED) {
                std::fprintf(stderr, "[KuDroidExecMem] survey map-jit: mmap failed (%s)\n",
                             std::strerror(errno));
            } else {
                PrintProt("map-jit", p);
                ::munmap(p, ps);
            }
        }
    std::fflush(stderr);
}
#endif  // __APPLE__

#if defined(__APPLE__)
struct DeferredAliasProbe {
    bool releasedPage = false;
    bool verified = false;
};

// Validate new writable aliases using an already prepared executable page.
DeferredAliasProbe ProbeDeferredAliases(void* rx, void* rw, size_t offset, bool reusable) {
    DeferredAliasProbe result;
    const size_t page = PageSize();
    auto* target = static_cast<char*>(rx) + offset;
    vm_prot_t before = 0, maximum = 0;
    if (!RegionProt(target, &before, &maximum) ||
        (before & (VM_PROT_READ | VM_PROT_EXECUTE)) != (VM_PROT_READ | VM_PROT_EXECUTE)) return result;
    std::fprintf(stderr, "[KuDroidExecMem] deferred write alias check start offset=%zu page=%zu\n",
                 offset, page);
    if (::munmap(static_cast<char*>(rw) + offset, page) != 0) return result;
    result.releasedPage = true;
    void* first = nullptr;
    void* second = nullptr;
    bool valid = RemapWritable(target, page, &first);
    if (valid && reusable) valid = ::madvise(first, page, MADV_FREE_REUSE) == 0;
    if (valid) {
        *static_cast<volatile uint32_t*>(first) = 0x13579bdfu;
        valid = *reinterpret_cast<volatile const uint32_t*>(target) == 0x13579bdfu &&
                RemapWritable(target, page, &second) && second != first;
    }
    if (valid) {
        vm_prot_t current = 0, limit = 0;
        *static_cast<volatile uint32_t*>(second) = 0x2468ace0u;
        valid = *static_cast<volatile const uint32_t*>(first) == 0x2468ace0u &&
                *reinterpret_cast<volatile const uint32_t*>(target) == 0x2468ace0u &&
                RegionProt(target, &current, &limit) && current == before && limit == maximum;
    }
    if (first) {
        if (::munmap(first, page) != 0) valid = false;
        first = nullptr;
    }
    // The prepared RX mapping stays intact; no executable alias is created.
    if (valid) valid = *static_cast<volatile const uint32_t*>(second) == 0x2468ace0u &&
                       *reinterpret_cast<volatile const uint32_t*>(target) == 0x2468ace0u;
    if (second && ::munmap(second, page) != 0) valid = false;
    vm_prot_t after = 0, finalMaximum = 0;
    result.verified = valid && RegionProt(target, &after, &finalMaximum) &&
                      after == before && finalMaximum == maximum;
    return result;
}

// Build and prepare the exec arena. Readiness is the prepare handshake plus the
// region's MAX protection including execute — never a probe fetch, which on TXM
// is a codesigning kill rather than a catchable fault.
bool CreatePreparedArena(size_t size) {
    PreparedArena& a = ArenaState();
    if (a.active) return true;
    if (!(TxmEstimate() && CsDebugged())) return false;
    GuestProbeStatus& status = LastGuestProbe();
    status = GuestProbeStatus{};
    status.stage = "server-allocation";

    // Let the debug script allocate the executable region. An engine-created
    // mapping — even one prepared over the connection — is still refused at fetch
    // on iOS 26/27 (device: SIGBUS on the first instruction of an arena image), so
    // the exec side must be server-allocated. The engine owns the writable alias.
    void* rx = PrepareRegionAlloc(size);
    if (!rx) {
        std::fprintf(stderr, "[KuDroidExecMem] arena: server rx alloc failed "
                             "(no script?)\n");
        DetachJitScript();  // never leave the script attached
        return false;
    }
    PrintProt("arena exec (server rx)", rx);

    status.stage = "write-alias";
    void* rw = nullptr;
    if (!RemapWritable(rx, size, &rw)) {
        std::fprintf(stderr, "[KuDroidExecMem] arena: rw alias of exec region failed\n");
        DetachJitScript();
        ::munmap(rx, size);
        return false;
    }
    PrintProt("arena write alias", rw);
    status.stage = "mapping-permissions";
    vm_prot_t writeCurrent = 0, writeMaximum = 0;
    vm_prot_t execCurrent = 0, execMaximum = 0;
    const vm_prot_t rwProt = VM_PROT_READ | VM_PROT_WRITE;
    const vm_prot_t rxProt = VM_PROT_READ | VM_PROT_EXECUTE;
    if (!RegionProt(rw, &writeCurrent, &writeMaximum) ||
        !RegionProt(rx, &execCurrent, &execMaximum) ||
        (writeCurrent & rwProt) != rwProt || (writeMaximum & rwProt) != rwProt ||
        (execCurrent & rxProt) != rxProt || (execMaximum & rxProt) != rxProt) {
        std::fprintf(stderr, "[KuDroidExecMem] arena: required permissions unavailable\n");
        DetachJitScript();
        ::munmap(rw, size);
        ::munmap(rx, size);
        return false;
    }

    // Validate transitions on an unused page before exposing guest addresses.
    const size_t guestSize = size > kGuestArenaSize ? kGuestArenaSize : 0;
    void* guestAddress = static_cast<char*>(rx) + size - guestSize;
    void* probeAddress = static_cast<char*>(rx) + size - PageSize();
    auto* probeWrite = reinterpret_cast<volatile uint32_t*>(
        static_cast<char*>(rw) + size - PageSize());
    bool stable = guestSize != 0;
    status.stage = "protection-transition";
    const int transitions[] = {PROT_NONE, PROT_READ | PROT_WRITE,
                               PROT_READ | PROT_EXEC, PROT_READ | PROT_WRITE,
                               PROT_READ | PROT_EXEC};
    for (int prot : transitions) {
        if (!stable || !GuestTransition(probeAddress, prot)) {
            stable = false;
            break;
        }
        if (prot & PROT_WRITE) {
            auto* guestWrite = reinterpret_cast<volatile uint32_t*>(probeAddress);
            *guestWrite = 0x13579bdfu;
            if (*probeWrite != 0x13579bdfu) {
                status.stage = "write-sharing";
                stable = false;
                break;
            }
            *probeWrite = 0x2468ace0u;
            if (*guestWrite != 0x2468ace0u) {
                status.stage = "write-sharing";
                stable = false;
                break;
            }
        } else if ((prot & PROT_EXEC) &&
                   *reinterpret_cast<volatile uint32_t*>(probeAddress) != 0x2468ace0u) {
            stable = false;
            status.stage = "write-sharing";
            break;
        }
    }

    // The region set is final: nothing executable is created after this point.
    DetachJitScript();

    if (stable) {
        status.stage = "post-detach-transition";
        stable = GuestTransition(probeAddress, PROT_READ | PROT_WRITE, "after-detach") &&
                 GuestTransition(probeAddress, PROT_READ | PROT_EXEC, "after-detach");
    }
    const bool protectGuestPool = stable;
    if (stable && ::mprotect(guestAddress, guestSize, PROT_NONE) != 0) {
        status.stage = "pool-protection";
        stable = false;
    }

    a.backing = rw;   // writes go here
    a.alias = rx;     // fetches go here
    a.size = size - (protectGuestPool ? guestSize : PageSize());
    a.used = 0;
    const int savedErrno = errno;
    a.reusable = ::madvise(a.backing, a.size, MADV_FREE_REUSABLE) == 0;
    const int reclaimError = a.reusable ? 0 : errno;
    errno = savedErrno;
    std::fprintf(stderr, "[KuDroidExecMem] unused prepared pages reusable=%d size=%zu error=%d\n",
                 a.reusable ? 1 : 0, a.size, reclaimError);
    if (!protectGuestPool && a.size > PageSize()) {
        const size_t probeOffset = a.size - PageSize();
        const DeferredAliasProbe aliases = ProbeDeferredAliases(rx, rw, probeOffset, a.reusable);
        if (aliases.releasedPage) a.size = probeOffset;
        if (aliases.verified && ::munmap(rw, size) == 0) {
            a.backing = nullptr;
            a.lazyWrites = true;
        }
        std::fprintf(stderr, "[KuDroidExecMem] deferred write alias probe=%d mode=%s capacity=%zu\n",
                     aliases.verified ? 1 : 0, a.lazyWrites ? "lazy" : "eager", a.size);
    }
    if (!a.lazyWrites) a.writeMappedBytes.store(size, std::memory_order_relaxed);
    a.active = true;
    if (stable) {
        status.stage = "ready";
        GuestArena& guest = GuestArenaState();
        guest.write = static_cast<char*>(rw) + a.size;
        guest.address = guestAddress;
        guest.size = guestSize;
        guest.active.store(true, std::memory_order_release);
    }
    std::fprintf(stderr, "[KuDroidExecMem] guest same-address arena=%s size=%zu MiB\n",
                 stable ? "ready" : "unsupported", stable ? guestSize >> 20 : 0);
    std::fprintf(stderr,
                 "[KuDroidExecMem] prepared arena %zu MiB ready (server rx + rw alias)\n",
                 size >> 20);
    return true;
}
#endif  // __APPLE__

// Select the strategy by asking the kernel, once. Order: dual-map (no toggles,
// survives hardware-W^X regimes), toggle (official MAP_JIT pattern), legacy
// (anonymous RW -> RX; iOS 18-and-earlier behavior).
ExecMemMode ProbeMode(bool* fetchableOut) {
    *fetchableOut = false;
    ExecMemMode selected = ExecMemMode::kLegacy;

#if defined(__APPLE__)
    // TXM/SPTM (iOS 26+): a debugger attach is not enough; the region must be
    // prepared over the debug connection. The arena does that and is the only
    // path that can fetch there, so try it before the attach-only strategies.
    if (ExecMemory::TxmScriptReady() && CreatePreparedArena(kArenaSize)) {
        *fetchableOut = true;
        return ExecMemMode::kPrepared;
    }
    if (TxmEstimate()) {
        // Every strategy below proves itself by executing written code. On TXM a
        // refused fetch is a codesigning SIGKILL, so none of them may run — the
        // survey reports what the kernel allows without executing anything, and
        // the arena (above) is the only path that can succeed here.
        RunCapabilitySurvey();
        std::fprintf(stderr,
                     "[KuDroidExecMem] txm: no prepared arena; probe strategies "
                     "skipped (executing to test would kill the process)\n");
        return ExecMemMode::kLegacy;
    }
#endif
#if defined(__APPLE__)
#if KUDROID_EXECMEM_PROBE_EXEC
    {
        void* backing = nullptr;
        const bool mapJit = TryMapJit(&backing, kProbeSize);
        void* alias = nullptr;
        bool remap = false, fetch = false;
        if (mapJit) {
            remap = TryDualMap(backing, kProbeSize, &alias);
            if (remap) {
                std::memcpy(backing, kProbeCode, sizeof(kProbeCode));
                FlushIcache(alias, sizeof(kProbeCode));
                fetch = FetchProbe(alias);
                if (fetch) {
                    selected = ExecMemMode::kDualMap;
                    *fetchableOut = true;
                }
                munmap(alias, kProbeSize);
            }
            munmap(backing, kProbeSize);
        }
        if (!*fetchableOut) {
            std::fprintf(stderr, "[KuDroidExecMem] probe dual-map: map_jit=%d remap=%d fetch=%d\n",
                         mapJit ? 1 : 0, remap ? 1 : 0, fetch ? 1 : 0);
        }
    }
    if (!*fetchableOut) {
        void* backing = nullptr;
        const bool haveFn = ToggleWritesAvailable();
        const bool mapJit = haveFn && TryMapJit(&backing, kProbeSize);
        bool fetch = false;
        if (mapJit) {
            EnableJitWrites(true);   // writes allowed on this thread
            std::memcpy(backing, kProbeCode, sizeof(kProbeCode));
            FlushIcache(backing, sizeof(kProbeCode));
            EnableJitWrites(false);  // fetch state
            fetch = FetchProbe(backing);
            if (fetch) {
                selected = ExecMemMode::kToggle;
                *fetchableOut = true;
                EnableJitWrites(true);  // leave writable for callers
            }
            munmap(backing, kProbeSize);
        }
        if (!*fetchableOut) {
            std::fprintf(stderr, "[KuDroidExecMem] probe toggle: func=%d map_jit=%d fetch=%d\n",
                         haveFn ? 1 : 0, mapJit ? 1 : 0, fetch ? 1 : 0);
        }
    }
#endif  // KUDROID_EXECMEM_PROBE_EXEC
#endif  // __APPLE__

    if (!*fetchableOut) {
        void* p = ::mmap(nullptr, kProbeSize, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        bool mprot = false, fetch = false;
        if (p != MAP_FAILED) {
            std::memcpy(p, kProbeCode, sizeof(kProbeCode));
            if (mprotect(p, kProbeSize, PROT_READ | PROT_EXEC) == 0) {
                mprot = true;
#if KUDROID_EXECMEM_PROBE_EXEC
                FlushIcache(p, sizeof(kProbeCode));
                if (FetchProbe(p)) {
                    selected = ExecMemMode::kLegacy;
                    *fetchableOut = true;
                    fetch = true;
                }
#else
                // Non-arm64 host: mprotect success is the best answer we can get.
                selected = ExecMemMode::kLegacy;
                *fetchableOut = true;
                fetch = true;
#endif
            }
            munmap(p, kProbeSize);
        }
        if (!*fetchableOut) {
            std::fprintf(stderr, "[KuDroidExecMem] probe legacy: mprotect=%d fetch=%d\n",
                         mprot ? 1 : 0, fetch ? 1 : 0);
        }
    }

    return selected;
}

struct ProbeState {
    std::atomic<ExecMemMode> mode{ExecMemMode::kLegacy};
    std::atomic<bool> fetchable{false};
    std::atomic<bool> initialized{false};
};

// The probe swaps process-wide fault handlers and uses one jump buffer, so only
// one thread may run it at a time.
std::recursive_mutex& ProbeMutex() {
    static std::recursive_mutex mtx;
    return mtx;
}

// Caller holds ProbeMutex().
void RunProbeLocked(ProbeState& state) {
    std::fprintf(stderr, "[KuDroidExecMem] probe %s cs_debugged=%d\n",
                 RuntimeSummaryInner(), CsDebugged() ? 1 : 0);
    bool fetchable = false;
    const ExecMemMode mode = ProbeMode(&fetchable);
    state.mode.store(mode, std::memory_order_release);
    state.fetchable.store(fetchable, std::memory_order_release);
    state.initialized.store(true, std::memory_order_release);
    std::fprintf(stderr, "[KuDroidExecMem] mode=%s fetchable=%d %s\n",
                 mode == ExecMemMode::kDualMap ? "dual-map"
                 : mode == ExecMemMode::kToggle ? "toggle"
                 : mode == ExecMemMode::kPrepared ? "prepared" : "legacy",
                 fetchable ? 1 : 0, RuntimeSummaryInner());
}

ProbeState& ProbeStateInstance() {
    static ProbeState state;
    if (!state.initialized.load(std::memory_order_acquire)) {
        std::lock_guard<std::recursive_mutex> lock(ProbeMutex());
        if (!state.initialized.load(std::memory_order_relaxed)) RunProbeLocked(state);
    }
    return state;
}

size_t PageSize() {
    const long v = ::sysconf(_SC_PAGESIZE);
    return v > 0 ? static_cast<size_t>(v) : 4096u;
}

size_t RoundUp(size_t n, size_t align) {
    return (n + align - 1) & ~(align - 1);
}

