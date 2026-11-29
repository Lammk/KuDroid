// One probe page is enough: the test function is two instructions.
constexpr size_t kProbeSize = 4096;

// Prepared executable pool for native images and compiled methods.
constexpr size_t kArenaSize = 512ull << 20;
constexpr size_t kGuestArenaSize = 64ull << 20;

// Defined below, used by the arena helpers above them.
size_t PageSize();
size_t RoundUp(size_t n, size_t align);

// adrp x8, #0 ; ret — the ADRP matters: page-relative addressing inside freshly
// written memory is exactly the instruction class hardware monitors on strict-W^X
// regimes, so a probe without it can pass where real guest code faults.
constexpr uint32_t kProbeCode[] = {0x90000008u, 0xD65F03C0u};

void FlushIcache(void* start, size_t len) {
#if defined(__APPLE__)
    sys_icache_invalidate(start, len);
#else
    __builtin___clear_cache(reinterpret_cast<char*>(start),
                            reinterpret_cast<char*>(start) + len);
#endif
}

#if defined(__APPLE__)
using JitProtectFn = void (*)(int);

// macOS declares pthread_jit_write_protect_np directly. iOS marks it
// unavailable in the SDK headers even though the symbol ships in libpthread,
// so resolve it at runtime and treat absence as "toggle mode cannot run".
JitProtectFn JitProtectFnInstance() {
#if TARGET_OS_OSX
    return &pthread_jit_write_protect_np;
#else
    static JitProtectFn fn =
        reinterpret_cast<JitProtectFn>(::dlsym(RTLD_DEFAULT,
                                               "pthread_jit_write_protect_np"));
    return fn;
#endif
}

bool ToggleWritesAvailable() { return JitProtectFnInstance() != nullptr; }

// Thread-local JIT write-enable; ISB per the platform's toggle contract.
void EnableJitWrites(bool enable) {
    if (JitProtectFn fn = JitProtectFnInstance()) {
        fn(enable ? 0 : 1);
        asm volatile("isb sy" ::: "memory");
    }
}

// Alias the same backing pages at a second virtual address with RX protection.
// Writes through the RW view are visible to fetches through the RX view; no
// runtime permission transition is ever performed.
bool TryDualMap(void* backing, size_t size, void** outAlias) {
    mach_vm_address_t alias = 0;
    vm_prot_t curProt = VM_PROT_NONE, maxProt = VM_PROT_NONE;
    kern_return_t kr = mach_vm_remap(mach_task_self(), &alias,
                                     size, 0, VM_FLAGS_ANYWHERE,
                                     mach_task_self(),
                                     reinterpret_cast<mach_vm_address_t>(backing),
                                     FALSE, &curProt, &maxProt,
                                     VM_INHERIT_DEFAULT);
    if (kr != KERN_SUCCESS) return false;
    kr = mach_vm_protect(mach_task_self(), alias, size, FALSE,
                         VM_PROT_READ | VM_PROT_EXECUTE);
    if (kr != KERN_SUCCESS) {
        mach_vm_deallocate(mach_task_self(), alias, size);
        return false;
    }
    *outAlias = reinterpret_cast<void*>(static_cast<uintptr_t>(alias));
    return true;
}

bool TryMapJit(void** out, size_t size) {
    void* p = ::mmap(nullptr, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
    if (p == MAP_FAILED) return false;
    *out = p;
    return true;
}

// Prepare executable regions through the debugger before fetching instructions.




















extern "C" __attribute__((naked, noinline)) void* kudroid_jit26_prepare(void*, size_t) {
    __asm__ volatile(
        "mov x16, #1\n"
        "brk #0xf00d\n"
        "ret\n");
}

struct AllocatedExecRegion {
    void* address;
    uintptr_t receipt;
};

constexpr uintptr_t kIncrementalPreparation = 0x4b444a495443484bull;

bool DebuggerConnected() {
    int query[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, ::getpid()};
    struct kinfo_proc process{};
    size_t size = sizeof(process);
    return ::sysctl(query, 4, &process, &size, nullptr, 0) == 0 &&
           size == sizeof(process) && (process.kp_proc.p_flag & P_TRACED) != 0;
}

extern "C" __attribute__((naked, noinline)) AllocatedExecRegion kudroid_jit26_allocate(size_t) {
    __asm__ volatile(
        "mov x1, x0\n"
        "mov x0, #0\n"
        "mov x2, #0x484b\n"
        "movk x2, #0x5443, lsl #16\n"
        "movk x2, #0x4a49, lsl #32\n"
        "movk x2, #0x4b44, lsl #48\n"
        "mov x16, #1\n"
        "brk #0xf00d\n"
        "ret\n");
}

extern "C" __attribute__((naked, noinline)) void kudroid_jit26_detach(void) {
    __asm__ volatile(
        "mov x16, #0\n"
        "brk #0xf00d\n"
        "ret\n");
}

// Hand `alias` (an existing RX mapping aliasing writable backing pages) to the
// debug script for preparation. Returns false only when the call clearly did not
// prepare (wrong address back, or no script) — the caller still has to fetch-probe.
bool PrepareExecRegion(void* alias, size_t size) {
    if (alias == nullptr || size == 0 || !DebuggerConnected()) return false;
    void* got = kudroid_jit26_prepare(alias, size);
    return got == alias;
}

void DetachJitScript() {
    if (DebuggerConnected()) kudroid_jit26_detach();
}

// Ask the debug script to allocate the executable region (x0=0 -> server
// `_M<size>,rx`). On iOS 26/27 only memory the debug server allocates is actually
// fetchable — an engine-created mapping is refused at fetch even when prepared, so
// the engine must not allocate the exec side itself. Returns the RX address, or
// nullptr when no script is attached.
void* PrepareRegionAlloc(size_t size) {
    if (!DebuggerConnected()) return nullptr;
    const AllocatedExecRegion region = kudroid_jit26_allocate(size);
    if (region.address && region.receipt == kIncrementalPreparation) {
        constexpr size_t batchSize = 8ull << 20;
        for (size_t offset = 0; offset < size;) {
            const size_t remaining = size - offset;
            const size_t length = remaining < batchSize ? remaining : batchSize;
            // Let other threads run between debugger stops.
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            if (!PrepareExecRegion(static_cast<char*>(region.address) + offset, length)) {
                ::munmap(region.address, size);
                return nullptr;
            }
            offset += length;
        }
    }
    return region.address;
}

// Writable alias of `src` sharing its physical pages at a new virtual address.
// The engine owns this half of W^X: writes land here, the server RX mapping
// fetches them. mach_vm_protect only lowers, and the alias' max is rw-, so RW is
// always within reach.
bool RemapWritable(void* src, size_t size, void** outRW) {
    mach_vm_address_t addr = 0;
    vm_prot_t cur = VM_PROT_NONE, max = VM_PROT_NONE;
    kern_return_t kr = mach_vm_remap(mach_task_self(), &addr, size, 0,
                                     VM_FLAGS_ANYWHERE, mach_task_self(),
                                     reinterpret_cast<mach_vm_address_t>(src),
                                     FALSE, &cur, &max, VM_INHERIT_DEFAULT);
    if (kr != KERN_SUCCESS) return false;
    kr = mach_vm_protect(mach_task_self(), addr, size, FALSE,
                         VM_PROT_READ | VM_PROT_WRITE);
    if (kr != KERN_SUCCESS) {
        mach_vm_deallocate(mach_task_self(), addr, size);
        return false;
    }
    *outRW = reinterpret_cast<void*>(static_cast<uintptr_t>(addr));
    return true;
}
#elif defined(__linux__)
// Dual-map on Linux: one memfd backing both views. Writes through the RW
// mapping land in the same pages the RX mapping fetches from — W^X applies to
// mappings, not inodes, so no runtime permission transition ever occurs.
// MAP_PRIVATE would COW on write and break write visibility, so both mappings
// are MAP_SHARED.
bool TryDualMap(void* backing, size_t size, void** outAlias) {
    const int fd = static_cast<int>(::syscall(SYS_memfd_create, "kudroid-exec", 0));
    if (fd < 0) return false;
    if (::ftruncate(fd, static_cast<off_t>(size)) != 0) {
        ::close(fd);
        return false;
    }
    void* alias = ::mmap(nullptr, size, PROT_READ | PROT_EXEC, MAP_SHARED,
                         fd, 0);
    if (alias == MAP_FAILED) {
        ::close(fd);
        return false;
    }
    // Re-map the caller's backing over the memfd so both views share pages.
    void* rw = ::mmap(backing, size, PROT_READ | PROT_WRITE,
                      MAP_SHARED | MAP_FIXED, fd, 0);
    if (rw != backing) {
        ::munmap(alias, size);
        ::close(fd);
        return false;
    }
    ::close(fd);
    *outAlias = alias;
    return true;
}
#else
// No aliasing primitive on this platform; dual-map is unavailable.
bool TryDualMap(void*, size_t, void**) { return false; }
#endif  // __APPLE__ / __linux__

// ── Prepared exec arena (iOS 26+ TXM/SPTM) ──────────────────────────────────
//
// Executable addresses are prepared once; writable views share their pages.
struct PreparedArena {
    void* backing = nullptr;  // RW view
    void* alias = nullptr;    // RX view, prepared
    size_t size = 0;
    std::atomic<size_t> used{0};
    bool reusable = false;
    bool active = false;
    bool lazyWrites = false;
    std::mutex aliasesMutex;
    std::map<uintptr_t, ExecMemory::Region> writeAliases;
    std::atomic<size_t> writeMappedBytes{0};
};

#if defined(__APPLE__)
PreparedArena& ArenaState() {
    static PreparedArena arena;
    return arena;
}

struct GuestArena {
    void* write = nullptr;
    void* address = nullptr;
    size_t size = 0;
    std::atomic<size_t> used{0};
    std::atomic<bool> active{false};
};

GuestArena& GuestArenaState() {
    static GuestArena arena;
    return arena;
}

struct GuestTransitionRecord {
    const char* phase = "before-detach";
    int prot = -1;
    int result = 0;
    int error = 0;
    vm_prot_t beforeCurrent = 0;
    vm_prot_t beforeMaximum = 0;
    vm_prot_t current = 0;
    vm_prot_t maximum = 0;
    bool valid = false;
};

struct GuestProbeStatus : GuestTransitionRecord {
    const char* stage = "not-probed";
    GuestTransitionRecord transitions[8]{};
    size_t transitionCount = 0;
};

GuestProbeStatus& LastGuestProbe() {
    static GuestProbeStatus status;
    return status;
}

bool ClaimArenaBytes(std::atomic<size_t>& used, size_t capacity, size_t size,
                     size_t* offset) {
    size_t current = used.load(std::memory_order_relaxed);
    do {
        if (current > capacity || size > capacity - current) return false;
    } while (!used.compare_exchange_weak(current, current + size,
                                         std::memory_order_relaxed));
    *offset = current;
    return true;
}

bool ArenaCarve(size_t size, void** outWrite, void** outExec, size_t* outSize) {
    PreparedArena& a = ArenaState();
    if (!a.active) return false;
    if (size == 0 || size > SIZE_MAX - (PageSize() - 1)) return false;
    const size_t rounded = RoundUp(size, PageSize());
    size_t offset = 0;
    if (!ClaimArenaBytes(a.used, a.size, rounded, &offset)) return false;
    void* write = a.backing ? static_cast<char*>(a.backing) + offset : nullptr;
    void* exec = static_cast<char*>(a.alias) + offset;
    if (a.lazyWrites && !RemapWritable(exec, rounded, &write)) {
        errno = ENOMEM;
        return false;
    }
    // Make owned pages nonreclaimable before any caller reads or writes them.
    if (a.reusable) {
        const int savedErrno = errno;
        if (::madvise(write, rounded, MADV_FREE_REUSE) != 0) {
            const int failure = errno;
            if (a.lazyWrites) ::munmap(write, rounded);
            errno = failure;
            return false;
        }
        errno = savedErrno;
    }
    if (a.lazyWrites) {
        try {
            std::lock_guard<std::mutex> lock(a.aliasesMutex);
            if (!a.writeAliases.emplace(reinterpret_cast<uintptr_t>(write),
                    ExecMemory::Region{write, exec, rounded}).second) {
                ::munmap(write, rounded);
                errno = ENOMEM;
                return false;
            }
        } catch (...) {
            ::munmap(write, rounded);
            errno = ENOMEM;
            return false;
        }
        a.writeMappedBytes.fetch_add(rounded, std::memory_order_relaxed);
    }
    *outWrite = write;
    *outExec = exec;
    *outSize = rounded;
    return true;
}

bool ArenaAlias(const void* p, size_t size, void** exec = nullptr, uintptr_t* end = nullptr) {
    PreparedArena& a = ArenaState();
    if (!a.active || p == nullptr || size == 0) return false;
    const uintptr_t address = reinterpret_cast<uintptr_t>(p);
    if (!a.lazyWrites) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(a.backing);
        if (address < base || address - base >= a.size || size > a.size - (address - base)) return false;
        if (exec) *exec = static_cast<char*>(a.alias) + (address - base);
        if (end) *end = base + a.size;
        return true;
    }
    std::lock_guard<std::mutex> lock(a.aliasesMutex);
    auto it = a.writeAliases.upper_bound(address);
    if (it == a.writeAliases.begin()) return false;
    --it;
    const size_t offset = address - it->first;
    if (offset >= it->second.size || size > it->second.size - offset) return false;
    if (exec) *exec = static_cast<char*>(it->second.execView) + offset;
    if (end) *end = it->first + it->second.size;
    return true;
}

bool ArenaContains(const void* p) { return ArenaAlias(p, 1); }

#else
bool ArenaCarve(size_t, void**, void**, size_t*) { return false; }
bool ArenaContains(const void*) { return false; }
#endif  // __APPLE__

// Execute the probe code through `exec` under a SIGBUS/SIGSEGV guard. Returns
// true only if the fetch and both instructions completed.
bool FetchProbe(void* exec) {
    static sigjmp_buf probe_buf;

    struct sigaction sa {};
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sa.sa_sigaction = [](int, siginfo_t*, void*) {
        siglongjmp(probe_buf, 1);
    };
    struct sigaction oldbus {}, oldsegv {};
    sigaction(SIGBUS, &sa, &oldbus);
    sigaction(SIGSEGV, &sa, &oldsegv);

    volatile bool ok = false;
    if (sigsetjmp(probe_buf, 1) == 0) {
        using Fn = void (*)(void);
        reinterpret_cast<Fn>(exec)();
        ok = true;
    }

    sigaction(SIGBUS, &oldbus, nullptr);
    sigaction(SIGSEGV, &oldsegv, nullptr);
    return ok;
}

