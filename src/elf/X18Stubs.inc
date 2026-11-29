// -----------------------------------------------------------------------------
// Virtual x18 stubs for ranges without a safe replacement register.
// -----------------------------------------------------------------------------

constexpr size_t kStubBytes = 64;

#if defined(__APPLE__) && defined(__aarch64__)
static int64_t g_vx18_off = -1;
static std::once_flag g_vx18_once;
static bool vx18_init() {
    std::call_once(g_vx18_once, [] {
        pthread_key_t key;
        if (pthread_key_create(&key, nullptr) != 0) return;
        const uintptr_t sentinel = 0x5a5a1234deadbeefull;
        if (pthread_setspecific(key, reinterpret_cast<void*>(sentinel)) != 0) {
            pthread_key_delete(key);
            return;
        }
        uintptr_t base;
        __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(base));
        const auto* tsd = reinterpret_cast<const volatile uintptr_t*>(base & ~uintptr_t(7));
        int64_t off = -1;
        for (int i = 0; i < 520; ++i) {
            if (tsd[i] == sentinel) { off = static_cast<int64_t>(i * 8); break; }
        }
        pthread_setspecific(key, nullptr);
        if (off < 0 || off > 32760) { pthread_key_delete(key); return; }
        g_vx18_off = off;
    });
    return g_vx18_off >= 0;
}
#else
static int64_t g_vx18_off = 32;
static thread_local uint64_t g_fallback_vx18 = 0;
static bool vx18_init() {
    return true;
}
#endif

static inline uint32_t e_stur(unsigned rt, int imm) {
    return 0xF8000000u | ((static_cast<uint32_t>(imm) & 0x1FFu) << 12) | (31u << 5) | rt;
}
static inline uint32_t e_ldur(unsigned rt, int imm) {
    return 0xF8400000u | ((static_cast<uint32_t>(imm) & 0x1FFu) << 12) | (31u << 5) | rt;
}
static inline uint32_t e_mrs_tsd(unsigned rt) {
    return 0xD53BD060u | rt;
}
static inline uint32_t e_and_tsd(unsigned r) {
    return 0x927DF000u | (r << 5) | r;
}
static inline uint32_t e_ldr_slot(unsigned rt, unsigned rn, int64_t off) {
    return 0xF9400000u | ((static_cast<uint32_t>(off / 8) & 0xFFFu) << 10) | (rn << 5) | rt;
}
static inline uint32_t e_str_slot(unsigned rt, unsigned rn, int64_t off) {
    return 0xF9000000u | ((static_cast<uint32_t>(off / 8) & 0xFFFu) << 10) | (rn << 5) | rt;
}
static int e_mov64(uint32_t* out, unsigned rd, uint64_t v) {
    int n = 0;
    out[n++] = 0xD2800000u | (static_cast<uint32_t>(v & 0xFFFF) << 5) | rd;
    for (int sh = 1; sh < 4; ++sh) {
        uint64_t part = (v >> (16 * sh)) & 0xFFFF;
        if (part) out[n++] = 0xF2800000u | (static_cast<uint32_t>(sh) << 21) | (static_cast<uint32_t>(part) << 5) | rd;
    }
    return n;
}
static inline bool in_range_b(const uint8_t* from, const uint8_t* to) {
    int64_t o = (reinterpret_cast<int64_t>(to) - reinterpret_cast<int64_t>(from)) / 4;
    return o > -(1 << 25) && o < (1 << 25);
}
static inline uint32_t e_b(const uint8_t* from, const uint8_t* to) {
    return 0x14000000u | (static_cast<uint32_t>((reinterpret_cast<int64_t>(to) - reinterpret_cast<int64_t>(from)) / 4) & 0x03FFFFFFu);
}
static unsigned pick_scratch(uint32_t used, unsigned avoid) {
    static const unsigned order[] = {16, 17, 15, 14, 13, 12, 11, 10, 9};
    for (unsigned r : order) {
        if (!(used & (1u << r)) && r != avoid) return r;
    }
    return 31;
}
static uint32_t subst_x18(uint32_t insn, const Decoded& d, unsigned to) {
    uint32_t out = insn;
    for (unsigned k = 0; k < d.npatch; ++k) {
        unsigned pos = d.at[k];
        if (((out >> pos) & 31u) == kX18) {
            out = (out & ~(31u << pos)) | ((to & 31u) << pos);
        }
    }
    return out;
}

static bool emit_x18_stub(uint32_t insn, const Decoded& d, const uint8_t* pcExec,
                          uint8_t* stubWrite, const uint8_t* stubExec, size_t& stubUsed, size_t stubCap) {
    if (!vx18_init() || g_vx18_off < 0) return false;
    if (stubUsed + kStubBytes > stubCap) return false;

    uint8_t* rw = stubWrite + stubUsed;
    const uint8_t* rx = stubExec + stubUsed;
    if (!in_range_b(pcExec, rx)) return false;

    uint32_t c[kStubBytes / 4];
    int n = 0;
    const uint8_t* back = pcExec + 4;
    uint32_t used = d.used;

#define EMIT(w) do { if (n >= static_cast<int>(kStubBytes / 4)) return false; c[n++] = (w); } while(0)
#define EMIT_B(to) do { if (!in_range_b(rx + n * 4, (to))) return false; EMIT(e_b(rx + n * 4, (to))); } while(0)

    if ((insn & 0x9F000000u) == 0x90000000u || (insn & 0x9F000000u) == 0x10000000u ||
        ((insn & 0x3F000000u) == 0x18000000u && ((insn >> 30) & 3u) != 3u)) {
        uint64_t value = 0;
        bool literalLoad = false;
        if ((insn & 0x9F000000u) == 0x90000000u || (insn & 0x9F000000u) == 0x10000000u) {
            bool page = (insn & 0x80000000u) != 0;
            int64_t imm = static_cast<int64_t>((((insn >> 5) & 0x7FFFFu) << 2) | ((insn >> 29) & 3u));
            if (imm & 0x100000) imm -= 0x200000;
            uintptr_t tp = page ? (reinterpret_cast<uintptr_t>(pcExec) & ~static_cast<uintptr_t>(0xFFF)) + static_cast<uintptr_t>(imm * 4096)
                                : reinterpret_cast<uintptr_t>(pcExec) + static_cast<uintptr_t>(imm);
            value = tp;
        } else {
            int64_t imm = static_cast<int64_t>((insn >> 5) & 0x7FFFFu);
            if (imm & 0x40000) imm -= 0x80000;
            value = reinterpret_cast<std::uint64_t>(pcExec + imm * 4);
            literalLoad = true;
        }
        unsigned S = 16, T = 17;
        EMIT(e_stur(S, -16)); EMIT(e_stur(T, -8));
        n += e_mov64(c + n, S, value);
        if (literalLoad) {
            const uint32_t opc = (insn >> 30) & 3u;
            const uint32_t loadOp = (opc == 1u) ? 0xF9400000u : (opc == 2u ? 0xB9800000u : 0xB9400000u);
            EMIT(loadOp | (S << 5) | S);
        }
        EMIT(e_mrs_tsd(T)); EMIT(e_and_tsd(T)); EMIT(e_str_slot(S, T, g_vx18_off));
        EMIT(e_ldur(T, -8)); EMIT(e_ldur(S, -16));
        EMIT_B(back);
    } else if ((insn & 0xFFFFFC1Fu) == 0xD61F0000u) {  // br x18
        EMIT(e_mrs_tsd(17)); EMIT(e_and_tsd(17)); EMIT(e_ldr_slot(17, 17, g_vx18_off));
        EMIT(0xD61F0000u | (17u << 5));
    } else if ((insn & 0x7E000000u) == 0x34000000u || (insn & 0x7E000000u) == 0x36000000u) {  // cbz/cbnz/tbz/tbnz
        bool is_tb = (insn & 0x7E000000u) == 0x36000000u;
        int64_t imm = is_tb ? static_cast<int64_t>((insn >> 5) & 0x3FFFu) : static_cast<int64_t>((insn >> 5) & 0x7FFFFu);
        int64_t sign = is_tb ? 0x2000 : 0x40000;
        if (imm & sign) imm -= sign * 2;
        const uint8_t* target = pcExec + imm * 4;
        unsigned S = 16;
        EMIT(e_stur(S, -16));
        EMIT(e_mrs_tsd(S)); EMIT(e_and_tsd(S)); EMIT(e_ldr_slot(S, S, g_vx18_off));
        uint32_t field_mask = is_tb ? (0x3FFFu << 5) : (0x7FFFFu << 5);
        EMIT((insn & ~(field_mask | 0x1Fu)) | (3u << 5) | S);
        EMIT(e_ldur(S, -16));
        EMIT_B(back);
        EMIT(e_ldur(S, -16));
        if (!in_range_b(rx + n * 4, target)) return false;
        EMIT_B(target);
    } else {
        unsigned S = pick_scratch(used, 31);
        unsigned T = pick_scratch(used, S);
        if (S >= 31 || T >= 31) return false;
        EMIT(e_stur(S, -16)); EMIT(e_stur(T, -8));
        EMIT(e_mrs_tsd(S)); EMIT(e_and_tsd(S)); EMIT(e_ldr_slot(S, S, g_vx18_off));
        EMIT(subst_x18(insn, d, S));
        EMIT(e_mrs_tsd(T)); EMIT(e_and_tsd(T)); EMIT(e_str_slot(S, T, g_vx18_off));
        EMIT(e_ldur(T, -8)); EMIT(e_ldur(S, -16));
        EMIT_B(back);
    }

#undef EMIT
#undef EMIT_B

    std::memcpy(rw, c, static_cast<size_t>(n) * 4);
    for (int i = n; i < static_cast<int>(kStubBytes / 4); ++i) {
        reinterpret_cast<uint32_t*>(rw)[i] = 0xD503201Fu;  // nop
    }
    stubUsed += kStubBytes;
    return true;
}

