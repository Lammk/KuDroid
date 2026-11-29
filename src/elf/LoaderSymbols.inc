void* ElfLoader::getSymbolAddress(const char* symbolName) {
    if (!base_ || symbolName == nullptr || *symbolName == '\0') {
        return nullptr;
    }
    // Answered from the index built at load time, not by re-parsing the file.





    if (!symbolIndexBuilt_) buildSymbolIndex();
    const auto it = symbolIndex_.find(symbolName);
    if (it == symbolIndex_.end()) return nullptr;
    // st_value is an offset from the load origin; base_ was adjusted by -minVaddr.
    return static_cast<char*>(base_) + it->second;
}

std::string ElfLoader::testExecution() {
    if (!base_) {
        return "[kudroid_core] EXECUTION FAILED: Library not loaded (call map first)";
    }

    void* addr = getSymbolAddress("kudroid_add");
    if (!addr) {
        return "[kudroid_core] EXECUTION FAILED: Symbol 'kudroid_add' not found";
    }

    // signature: int kudroid_add(int, int)
    int (*add_func)(int, int) = reinterpret_cast<int (*)(int, int)>(addr);
    int result = add_func(40, 20);

    return "[kudroid_core] EXECUTION SUCCESS: kudroid_add(40, 20) = " +
           std::to_string(result);
}

void ElfLoader::executeInit() {
    if (!base_) return;

    // execute dt_init if present
    if (init_func_ != 0) {
        void (*init)() = reinterpret_cast<void (*)()>(
            static_cast<char*>(base_) + init_func_);
        init();
    }

    // execute dt_init_array if present
    if (init_array_ != 0 && init_arraysz_ > 0) {
        auto** array = reinterpret_cast<void (**)()>(
            static_cast<char*>(base_) + init_array_);
        size_t count = init_arraysz_ / sizeof(void*);
        for (size_t i = 0; i < count; ++i) {
            void (*func)() = array[i];
            if (func != nullptr && func != reinterpret_cast<void(*)()>(-1) && func != reinterpret_cast<void(*)()>(0xffffffffffffffffULL)) {
                func();
            }
        }
    }
}

void ElfLoader::executeFini() {
    if (!base_) return;

    // execute dt_fini_array if present (in reverse order according to elf specification)
    if (fini_array_ != 0 && fini_arraysz_ > 0) {
        auto** array = reinterpret_cast<void (**)()>(
            static_cast<char*>(base_) + fini_array_);
        size_t count = fini_arraysz_ / sizeof(void*);
        for (size_t i = count; i > 0; --i) {
            void (*func)() = array[i - 1];
            if (func != nullptr && func != reinterpret_cast<void(*)()>(-1) && func != reinterpret_cast<void(*)()>(0xffffffffffffffffULL)) {
                func();
            }
        }
    }

    // execute dt_fini if ​​present
    if (fini_func_ != 0) {
        void (*fini)() = reinterpret_cast<void (*)()>(
            static_cast<char*>(base_) + fini_func_);
        fini();
    }
}

extern "C" void __register_frame(void*);
extern "C" void __deregister_frame(void*);

void ElfLoader::registerEhFrame() {
    if (!base_ || eh_frame_vaddr_ == 0) return;

    // eh_frame_vaddr_ points to .eh_frame_hdr (pt_gnu_eh_frame)
    auto* hdr = reinterpret_cast<const uint8_t*>(static_cast<char*>(base_) + eh_frame_vaddr_);
    // Bounds check: read minimum 8 bytes (version+3 enc + 4 byte pointer).
    if (eh_frame_memsz_ < 8) return;

    // header format:
    // uint8_t version; (must be 1)
    // uint8_t eh_frame_ptr_enc;
    // uint8_t fde_count_enc;
    // uint8_t table_enc;

    if (hdr[0] != 1) return; // unknown version

    // dw_eh_pe_pcrel | dw_eh_pe_sdata4 (0x1b) is the most common
    if (hdr[1] == 0x1B) {
        // pointer is a 32-bit signed offset from the pointer's address
        const int32_t* ptr_addr = reinterpret_cast<const int32_t*>(hdr + 4);
        int32_t offset = *ptr_addr;
        void* eh_frame_actual = reinterpret_cast<void*>(
            reinterpret_cast<uintptr_t>(ptr_addr) + offset);

        __register_frame(eh_frame_actual);
    }
}

void ElfLoader::deregisterEhFrame() {
    if (!base_ || eh_frame_vaddr_ == 0) return;

    auto* hdr = reinterpret_cast<const uint8_t*>(static_cast<char*>(base_) + eh_frame_vaddr_);
    if (eh_frame_memsz_ < 8) return;
    if (hdr[0] != 1) return;

    if (hdr[1] == 0x1B) {
        const int32_t* ptr_addr = reinterpret_cast<const int32_t*>(hdr + 4);
        int32_t offset = *ptr_addr;
        void* eh_frame_actual = reinterpret_cast<void*>(
            reinterpret_cast<uintptr_t>(ptr_addr) + offset);

        __deregister_frame(eh_frame_actual);
    }
}

// Guest module registry for crash-handler symbolication.
// Writes take the lock at load time; reads in the crash handler are lock-free best effort.
namespace {
struct GuestModule {
    std::uintptr_t base = 0;
    std::size_t    size = 0;
    std::string    path;
    // Heap-stable copy for dladdr dli_fname across vector reallocations.
    std::shared_ptr<const std::string> stable_path;
    std::uintptr_t fbase = 0;
    const Elf64Sym* dynsym = nullptr;
    std::size_t    dynsym_count = 0;
    const char*    dynstr = nullptr;
    std::size_t    dynstr_size = 0;
    // The mapped program header table, for dl_iterate_phdr. Zero until the module's
    // headers are registered, which happens right after mapping.
    const void*    phdrs = nullptr;
    unsigned short phnum = 0;
    std::vector<kudroid::GuestMappedSegment> mappings;
};
std::mutex g_guestMtx;
std::vector<GuestModule> g_guestModules;

// Lock-free mirror of the module ranges.
//
// The vector above is the source of truth but needs g_guestMtx, and the only
// consumer that cannot afford to wait for it is the fatal-signal path: a fault
// handler asking "is this pc guest code?" must not block behind a dlopen that
// is itself wedged. A fixed array of published [base, end) pairs answers that
// question with plain atomic loads -- no lock, no allocation, nothing that can
// touch storage a concurrent dlopen might be reallocating. A real run registers
// eight modules; the cap is headroom, and a guest with more than this still gets
// correct answers for the first kGuestRangeMax and the same diagnostics the
// vector gives.
constexpr int kGuestRangeMax = 256;
std::atomic<std::uintptr_t> g_guestRangeBase[kGuestRangeMax];
std::atomic<std::uintptr_t> g_guestRangeEnd[kGuestRangeMax];
std::atomic<int> g_guestRangeCount{0};

void guest_range_publish(std::uintptr_t base, std::size_t size) {
    const int n = g_guestRangeCount.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) {
        if (g_guestRangeBase[i].load(std::memory_order_relaxed) == base) {
            g_guestRangeEnd[i].store(base + size, std::memory_order_release);
            return;
        }
    }
    if (n >= kGuestRangeMax) return;
    g_guestRangeBase[n].store(base, std::memory_order_relaxed);
    g_guestRangeEnd[n].store(base + size, std::memory_order_relaxed);
    // Release: a reader that sees the new count also sees the pair above it.
    g_guestRangeCount.store(n + 1, std::memory_order_release);
}
} // namespace

#include "GuestMappings.inc"

extern "C" bool kudroid_guest_module_contains(void* addr) {
    if (!addr) return false;
    const auto a = reinterpret_cast<std::uintptr_t>(addr);
    const int n = g_guestRangeCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        const auto base = g_guestRangeBase[i].load(std::memory_order_relaxed);
        const auto end = g_guestRangeEnd[i].load(std::memory_order_relaxed);
        if (a >= base && a < end) return true;
    }
    return false;
}

// bionic's dl_phdr_info, as a guest compiled against <link.h> expects it.
//
// Only the first four fields are read by any unwinder, but the struct must be the right
// SIZE too: the callback receives it and bionic passes sizeof(dl_phdr_info), so a short
// struct would have the guest read past the end of ours.
namespace {
struct GuestDlPhdrInfo {
    std::uintptr_t   dlpi_addr;      // load bias — what to add to a p_vaddr
    const char*      dlpi_name;
    const void*      dlpi_phdr;
    unsigned short   dlpi_phnum;
    // Present in bionic since API 21 and part of the struct's size even when unused.
    unsigned long long dlpi_adds;
    unsigned long long dlpi_subs;
    std::size_t      dlpi_tls_modid;
    void*            dlpi_tls_data;
};
} // namespace

extern "C" int kudroid_iterate_guest_phdrs(
    int (*callback)(void* info, std::size_t size, void* data), void* data) {
    if (!callback) return 0;

    // A snapshot under the lock, then the callback outside it. The guest's unwinder can
    // throw from inside the callback, and holding the mutex across that would deadlock the
    // next load — as well as any nested dl_iterate_phdr the unwinder chooses to make.
    std::vector<GuestModule> snapshot;
    {
        std::lock_guard<std::mutex> lock(g_guestMtx);
        snapshot = g_guestModules;
    }

    for (const auto& m : snapshot) {
        if (!m.phdrs || m.phnum == 0) continue;
        GuestDlPhdrInfo info{};
        // base_ was already adjusted to the logical origin (see map()), so a p_vaddr plus
        // this base is the final address — which is exactly what dlpi_addr means.
        info.dlpi_addr = m.base;
        info.dlpi_name = m.path.c_str();
        info.dlpi_phdr = m.phdrs;
        info.dlpi_phnum = m.phnum;
        const int r = callback(&info, sizeof(info), data);
        // Non-zero stops the walk and is the callback's result, per the contract. The
        // unwinder returns non-zero the moment it finds the module holding the PC.
        if (r != 0) return r;
    }
    return 0;
}

extern "C" bool kudroid_lookup_guest_module(void* addr, char* out, std::size_t outSize) {
    if (!addr || !out || outSize == 0) return false;
    const auto a = reinterpret_cast<std::uintptr_t>(addr);

    // try_lock, not lock, and not an unlocked read either.
    //
    // Every caller is a diagnostic — a stall report, a crash backtrace, the thread
    // sampler — so two rules apply that do not apply to normal code. It must never
    // block, because a guest thread wedged inside dlopen holds this mutex and waiting
    // on it would hang the very report meant to explain that wedge. And it must not
    // read the vector unlocked, which is what it did before: a concurrent dlopen can
    // reallocate the backing store, and iterating through a freed buffer turns a
    // diagnostic into the crash. Failing to name the module is a fine outcome; the
    // caller falls back to the raw address, which is still resolvable by hand.
    std::unique_lock<std::mutex> lock(g_guestMtx, std::try_to_lock);
    if (!lock.owns_lock()) return false;

    for (const auto& m : g_guestModules) {
        if (a >= m.base && a < m.base + m.size) {
            const auto off = a - m.base;
            int n = snprintf(out, outSize, "0x%llx %s+0x%llx",
                             (unsigned long long)a, m.path.c_str(),
                             (unsigned long long)off);
            if (n > 0 && static_cast<std::size_t>(n) < outSize) return true;
            // Found, but the caller's buffer cannot hold the full path. Reporting
            // that as "not a guest module" is what made a guest SIGSEGV take the
            // host-fatal path: the container's install path alone is longer than
            // the crash gate's buffer. Retry with the file name, which is what
            // identifies the module anyway, and only give up if even that fails.
            const char* name = m.path.c_str();
            const char* const slash = std::strrchr(name, '/');
            if (slash != nullptr) name = slash + 1;
            n = snprintf(out, outSize, "0x%llx %s+0x%llx",
                         (unsigned long long)a, name, (unsigned long long)off);
            return n > 0 && static_cast<std::size_t>(n) < outSize;
        }
    }
    return false;
}

