// Guest TLS fast-path rewriter: inline stack-guard folding (both callee-saved
// FDE-scoped CSE and straight-line patterns) plus pre/post-image TSD stubs for
// remaining `mrs xR, tpidr_el0` reads.
#include "kudroid/ElfX18.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

namespace kudroid {
namespace {

constexpr std::uint16_t kCookieHigh16 =
    static_cast<std::uint16_t>((kStackGuardCookie >> 48) & 0xFFFFu);
static_assert((kStackGuardCookie & 0x0000FFFFFFFFFFFFULL) == 0,
              "kStackGuardCookie must fit in a single lsl #48 movz halfword");

constexpr std::uint32_t kNopInsn = 0xD503201Fu;
constexpr std::size_t kTlsStubBytes = 32;
constexpr std::size_t kMaxFoldGap = 12;

#if defined(__APPLE__) && defined(__aarch64__)
std::mutex& s_tlsStubMutex() {
    static std::mutex mtx;
    return mtx;
}
#endif

std::int64_t sign_extend(std::uint32_t value, unsigned bits) {
    const std::uint32_t sign = 1u << (bits - 1);
    return static_cast<std::int64_t>((value ^ sign) - sign);
}

bool match_tpidr_read(std::uint32_t w, unsigned* regOut) {
    if ((w & 0xFFFFFFE0u) == 0xD53BD040u) {
        *regOut = w & 0x1Fu;
        return true;
    }
    if ((w & 0xFFE0001Fu) == 0xD4200000u) {
        const unsigned imm = (w >> 5) & 0xFFFFu;
        if (imm >= 0x1000u && imm < 0x1020u) {
            *regOut = imm - 0x1000u;
            return true;
        }
    }
    return false;
}

// Match `ldr xD, [xR, #0x28]` (unsigned offset) or `ldur xD, [xR, #0x28]`.
bool match_stack_guard_load(std::uint32_t w, unsigned baseReg, unsigned* dstRegOut) {
    if ((w & 0xFFFFFC00u) != 0xF9401400u && (w & 0xFFFFFC00u) != 0xF8428000u) return false;
    const unsigned rn = (w >> 5) & 0x1Fu;
    if (rn != baseReg) return false;
    *dstRegOut = w & 0x1Fu;
    return true;
}

std::uint32_t encode_movz_lsl48(unsigned reg, std::uint16_t imm16) {
    return 0xD2E00000u | (static_cast<std::uint32_t>(imm16) << 5) | (reg & 0x1Fu);
}

std::uint32_t encode_mov_reg(unsigned dst, unsigned src) {
    return 0xAA0003E0u | ((src & 0x1Fu) << 16) | (dst & 0x1Fu);
}

// Conservative integer-GPR mask decoder covering all common AArch64 encodings.
// Returns false if the encoding is unrecognized (caller must fall back to raw
// 5-bit slot matching).
bool decode_gpr_mask(std::uint32_t w, bool allowControlFlow, std::uint32_t* usedMaskOut) {
    std::uint32_t mask = 0;
    auto mark = [&](unsigned r) {
        if (r < 31) mask |= (1u << r);
    };
    const unsigned b = w >> 24;
    const unsigned rd = w & 31u;
    const unsigned rn = (w >> 5) & 31u;
    const unsigned rm = (w >> 16) & 31u;
    const unsigned ra = (w >> 10) & 31u;

    const bool isControlOrSys =
        b == 0xD4 || b == 0xD5 || b == 0xD6 || b == 0xD7 || b == 0x54 ||
        (b & 0xFC) == 0x14 || (b & 0xFC) == 0x94 ||
        (b & 0x7E) == 0x34 || (b & 0x7E) == 0x36;
    if (isControlOrSys) {
        if (!allowControlFlow) return false;
        if (b == 0xD6) mark(rn);
        else if (b == 0xD7) { mark(rn); mark(rd); }
        else if ((b & 0x7E) == 0x34 || (b & 0x7E) == 0x36) mark(rd);
        else if (b == 0xD5) {
            if ((w & 0xFFFFE000u) != 0xD5032000u) mark(rd);
        }
        *usedMaskOut = mask;
        return true;
    }

    // ADR / ADRP.
    if ((b & 0x1F) == 0x10) {
        mark(rd);
        *usedMaskOut = mask;
        return true;
    }
    // ADD / SUB immediate (+flags).
    if (b == 0x11 || b == 0x31 || b == 0x51 || b == 0x71 ||
        b == 0x91 || b == 0xB1 || b == 0xD1 || b == 0xF1) {
        mark(rd);
        mark(rn);
        *usedMaskOut = mask;
        return true;
    }
    // Data-processing immediate (logical, move wide, bitfield, extract).
    if (((w >> 25) & 0xFu) == 9u) {
        const unsigned op = (w >> 23) & 3u;
        mark(rd);
        if (op != 1u) mark(rn);
        if (op == 3u) mark(rm);
        *usedMaskOut = mask;
        return true;
    }
    // Logical / ADD-SUB register.
    if (b == 0x0A || b == 0x2A || b == 0x4A || b == 0x6A || b == 0x8A || b == 0xAA ||
        b == 0xCA || b == 0xEA || b == 0x0B || b == 0x2B || b == 0x4B || b == 0x6B ||
        b == 0x8B || b == 0xAB || b == 0xCB || b == 0xEB) {
        mark(rd);
        mark(rn);
        mark(rm);
        *usedMaskOut = mask;
        return true;
    }
    // ADCS/SBCS and CCMN/CCMP.
    if ((b & 0x3F) == 0x3A) {
        mark(rn);
        if (((w >> 22) & 1u) == 0u) {
            mark(rd);
            mark(rm);
        } else if ((w & (1u << 11)) == 0u) {
            mark(rm);
        }
        *usedMaskOut = mask;
        return true;
    }
    // Conditional select / multiply.
    if (b == 0x1A || b == 0x5A || b == 0x9A || b == 0xDA || b == 0x1B || b == 0x9B) {
        mark(rd);
        mark(rn);
        mark(rm);
        if (b == 0x1B || b == 0x9B) mark(ra);
        *usedMaskOut = mask;
        return true;
    }
    // Single loads / stores.
    if ((b & 0x3A) == 0x38) {
        const bool simd = (w & (1u << 26)) != 0;
        const bool unsignedOff = (b & 1u) != 0;
        const bool bit21 = (w & (1u << 21)) != 0;
        const unsigned op2 = (w >> 10) & 3u;
        if (!simd) mark(rd);
        mark(rn);
        if (!unsignedOff && bit21 && (op2 == 0u || op2 == 2u)) mark(rm);
        *usedMaskOut = mask;
        return true;
    }
    // Pair loads / stores (integer and SIMD).
    if ((b & 0x3E) == 0x28) {
        mark(rd);
        mark(ra);
        mark(rn);
        *usedMaskOut = mask;
        return true;
    }
    if ((b & 0x3E) == 0x2C) {
        mark(rn);
        *usedMaskOut = mask;
        return true;
    }
    // SIMD structure loads / stores.
    if (b == 0x0C || b == 0x0D || b == 0x4C || b == 0x4D) {
        mark(rn);
        if ((w & (1u << 23)) != 0 && rm != 31u) mark(rm);
        *usedMaskOut = mask;
        return true;
    }
    // PC-relative literal loads.
    if ((b & 0x3F) == 0x18) {
        if (((w >> 30) & 3u) != 3u) mark(rd);
        *usedMaskOut = mask;
        return true;
    }
    if ((b & 0x3F) == 0x1C) {
        *usedMaskOut = 0;
        return true;
    }
    // Advanced SIMD / scalar FP.
    if ((b & 0x1F) == 0x0E) {
        if ((w & 0xBFE08400u) == 0x0E000400u) {
            const unsigned imm4 = (w >> 11) & 0xFu;
            if (imm4 == 1u || imm4 == 3u) mark(rn);
            else if (imm4 == 5u || imm4 == 7u) mark(rd);
        }
        *usedMaskOut = mask;
        return true;
    }
    if (((b & 0x9F) == 0x0F) || b == 0x5F || b == 0x7F || b == 0x5E || b == 0x7E) {
        *usedMaskOut = 0;
        return true;
    }
    if ((b & 0x7F) == 0x1E) {
        const bool bit21 = (w & (1u << 21)) != 0;
        if (!(bit21 && ((w >> 10) & 0x3Fu) != 0)) {
            const unsigned opcode = (w >> 16) & 7u;
            if (bit21) {
                if (opcode <= 1u || opcode == 4u || opcode == 5u || opcode == 6u) mark(rd);
                else mark(rn);
            } else {
                const unsigned rmode = (w >> 19) & 3u;
                if (rmode == 3u && opcode <= 1u) mark(rd);
                else if (rmode == 0u && (opcode == 2u || opcode == 3u)) mark(rn);
            }
        }
        *usedMaskOut = mask;
        return true;
    }
    return false;
}

bool raw_mentions_reg(std::uint32_t w, unsigned reg) {
    return (w & 31u) == reg || ((w >> 5) & 31u) == reg ||
           ((w >> 16) & 31u) == reg || ((w >> 10) & 31u) == reg;
}

// Match 64-bit integer stack-frame save (`stp`/`str`/`stur`) of `reg` to [sp/x29, ...].
bool is_stack_save_of_reg(std::uint32_t w, unsigned reg) {
    const unsigned b = w >> 24;
    const unsigned rt = w & 31u;
    const unsigned rn = (w >> 5) & 31u;
    const unsigned rt2 = (w >> 10) & 31u;
    if (rn != 31u && rn != 29u) return false;
    // 64-bit STP / STNP (bits[31:30]==10, V==0, L==0).
    if ((b & 0xFEu) == 0xA8u && ((w >> 22) & 1u) == 0u) {
        return rt == reg || rt2 == reg;
    }
    // 64-bit STR / STUR (size==11, V==0, opc==00).
    if ((w & 0xFFC00000u) == 0xF9000000u ||
        ((w & 0xFFE00C00u) == 0xF8000000u) ||
        ((w & 0xFFE00C00u) == 0xF8000400u) ||
        ((w & 0xFFE00C00u) == 0xF8000C00u)) {
        return rt == reg;
    }
    return false;
}

// Match 64-bit integer stack-frame restore (`ldp`/`ldr`/`ldur`) of `reg` from [sp/x29, ...].
bool is_stack_restore_of_reg(std::uint32_t w, unsigned reg) {
    const unsigned b = w >> 24;
    const unsigned rt = w & 31u;
    const unsigned rn = (w >> 5) & 31u;
    const unsigned rt2 = (w >> 10) & 31u;
    if (rn != 31u && rn != 29u) return false;
    // 64-bit LDP / LDNP (bits[31:30]==10, V==0, L==1).
    if ((b & 0xFEu) == 0xA8u && ((w >> 22) & 1u) == 1u) {
        return rt == reg || rt2 == reg;
    }
    // 64-bit LDR / LDUR (size==11, V==0, opc==01).
    if ((w & 0xFFC00000u) == 0xF9400000u ||
        ((w & 0xFFE00C00u) == 0xF8400000u) ||
        ((w & 0xFFE00C00u) == 0xF8400400u) ||
        ((w & 0xFFE00C00u) == 0xF8400C00u)) {
        return rt == reg;
    }
    return false;
}

// True when `w` unconditionally writes the entire 64-bit register `reg` without reading it.
bool unconditionally_overwrites_reg(std::uint32_t w, unsigned reg) {
    const unsigned rd = w & 31u;
    const unsigned rn = (w >> 5) & 31u;
    const unsigned rt2 = (w >> 10) & 31u;
    const unsigned rm = (w >> 16) & 31u;
    // 64-bit or 32-bit LDR xR/wR, [xBase, #uimm] (32-bit zero-extends to 64 bits)
    if ((w & 0xBFC00000u) == 0xB9400000u) return rd == reg && rn != reg;
    // 64-bit or 32-bit LDUR xR/wR, [xBase, #simm9]
    if ((w & 0xBFE00C00u) == 0xB8400000u) return rd == reg && rn != reg;
    // 64-bit non-writeback LDP xA, xB, [xBase, #simm7]
    if ((w & 0xFFC00000u) == 0xA9400000u) return (rd == reg || rt2 == reg) && rn != reg;
    // 64-bit or 32-bit MOVZ / MOVN #imm
    if ((w & 0x7F800000u) == 0x52800000u || (w & 0x7F800000u) == 0x12800000u) return rd == reg;
    // Unshifted register MOV (ORR xR/wR, xzr/wzr, xRm/wRm)
    if ((w & 0x7FE0FFE0u) == 0x2A0003E0u) return rd == reg && rm != reg;
    // ADR / ADRP xR, label
    if ((w & 0x1F000000u) == 0x10000000u) return rd == reg;
    // 64-bit ADD/SUB (and ADDS/SUBS) xR, xBase, #imm
    if ((w & 0x9F000000u) == 0x91000000u) return rd == reg && rn != reg;
    return false;
}

void mark_pc_rel_targets(const std::uint32_t* words, std::size_t count,
                         std::vector<std::uint8_t>* targetsOut) {
    targetsOut->assign((count + 7) / 8, 0);
    auto markTarget = [&](std::int64_t idx) {
        if (idx >= 0 && static_cast<std::size_t>(idx) < count) {
            const auto u = static_cast<std::size_t>(idx);
            (*targetsOut)[u >> 3] |= static_cast<std::uint8_t>(1u << (u & 7u));
        }
    };
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t w = words[i];
        const std::int64_t base = static_cast<std::int64_t>(i);
        if ((w & 0x7C000000u) == 0x14000000u) {
            markTarget(base + sign_extend(w & 0x03FFFFFFu, 26));
        } else if ((w & 0xFF000010u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
            markTarget(base + sign_extend((w >> 5) & 0x7FFFFu, 19));
        } else if ((w & 0x7E000000u) == 0x36000000u) {
            markTarget(base + sign_extend((w >> 5) & 0x3FFFu, 14));
        } else if ((w & 0x9F000000u) == 0x10000000u) {
            const std::uint32_t imm21 = (((w >> 5) & 0x7FFFFu) << 2) | ((w >> 29) & 3u);
            const std::int64_t byteOff = sign_extend(imm21, 21);
            if ((byteOff & 3) == 0) markTarget(base + (byteOff >> 2));
        }
    }
}

bool is_self_contained_leaf_fde(const std::uint32_t* words, std::size_t count,
                                std::size_t* entryLimitOut) {
    std::size_t limit = count;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t w = words[i];
        const unsigned b = w >> 24;
        const std::int64_t base = static_cast<std::int64_t>(i);
        if ((b & 0xFCu) == 0x94u) {
            // Allow only a trailing noreturn BL (such as __stack_chk_fail) as the final word.
            if (i + 1 != count) return false;
            if (i < limit) limit = i;
            continue;
        }
        if (b == 0xD7u) return false;
        if (b == 0xD4u && (w & 0xFFE0001Fu) != 0xD4200000u) return false;
        if (b == 0xD6u) {
            if (w != 0xD65F03C0u && w != 0xD65F0BFFu && w != 0xD65F0FFFu) return false;
            if (i < limit) limit = i;
            continue;
        }
        std::int64_t target = -1;
        bool isBranch = false;
        if ((b & 0xFCu) == 0x14u) {
            isBranch = true;
            target = base + sign_extend(w & 0x03FFFFFFu, 26);
        } else if ((w & 0xFF000010u) == 0x54000000u || (b & 0x7Eu) == 0x34u) {
            isBranch = true;
            target = base + sign_extend((w >> 5) & 0x7FFFFu, 19);
        } else if ((b & 0x7Eu) == 0x36u) {
            isBranch = true;
            target = base + sign_extend((w >> 5) & 0x3FFFu, 14);
        }
        if (isBranch) {
            if (target < 0 || static_cast<std::size_t>(target) >= count) return false;
            if (i < limit) limit = i;
            const auto t = static_cast<std::size_t>(target);
            if (t < limit) limit = t;
        } else if ((w & 0x9F000000u) == 0x10000000u) {
            const std::uint32_t imm21 = (((w >> 5) & 0x7FFFFu) << 2) | ((w >> 29) & 3u);
            const std::int64_t byteOff = sign_extend(imm21, 21);
            if ((byteOff & 3) == 0) {
                const std::int64_t adrIdx = base + (byteOff >> 2);
                if (adrIdx >= 0 && static_cast<std::size_t>(adrIdx) < limit) {
                    limit = static_cast<std::size_t>(adrIdx);
                }
            }
        }
    }
    *entryLimitOut = limit;
    return true;
}

#if defined(__APPLE__) && defined(__aarch64__)
struct VeneerSlot {
    std::uint32_t* word;
    const std::uint8_t* exec;
    bool used = false;
};

bool in_range_b(const void* from, const void* to) {
    const std::intptr_t d = static_cast<const std::uint8_t*>(to) -
                            static_cast<const std::uint8_t*>(from);
    constexpr std::intptr_t kLim = static_cast<std::intptr_t>(1) << 27;
    return (d & 3) == 0 && d >= -kLim && d < kLim;
}

std::uint32_t encode_b(const void* from, const void* to) {
    const std::intptr_t d = (static_cast<const std::uint8_t*>(to) -
                             static_cast<const std::uint8_t*>(from)) >> 2;
    return 0x14000000u | (static_cast<std::uint32_t>(d) & 0x03FFFFFFu);
}

std::uint32_t encode_mrs_tsd(unsigned rd) {
    return 0xD53BD060u | (rd & 31u);
}

std::uint32_t encode_and_tsd(unsigned rd) {
    return 0x927DF000u | ((rd & 31u) << 5) | (rd & 31u);
}

std::uint32_t encode_ldr_slot(unsigned rt, unsigned rn, std::int64_t off) {
    return 0xF9400000u | ((static_cast<std::uint32_t>(off) >> 3) << 10) |
           ((rn & 31u) << 5) | (rt & 31u);
}
#endif

}  // namespace

std::uint64_t elf_tls_fold_fde_stack_guard(std::uint32_t* words, std::size_t count) {
    if (words == nullptr || count < 2) return 0;

    std::size_t leafEntryLimit = 0;
    const bool leafFde = is_self_contained_leaf_fde(words, count, &leafEntryLimit);

    // Find callee-saved registers (x19..x28) or leaf-local temporaries (x9..x15)
    // that receive tpidr_el0 in this FDE.
    std::uint32_t candidateMask = 0;
    for (std::size_t i = 0; i < count; ++i) {
        unsigned r = 31;
        if (match_tpidr_read(words[i], &r)) {
            if ((r >= 19 && r <= 28) || (leafFde && r >= 9 && r <= 15)) {
                candidateMask |= (1u << r);
            }
        }
    }
    if (candidateMask == 0) return 0;

    std::uint64_t folded = 0;
    for (unsigned r = 9; r <= 28; ++r) {
        if ((candidateMask & (1u << r)) == 0) continue;
        const bool calleeSaved = (r >= 19 && r <= 28);

        std::vector<std::size_t> mrsSites;
        std::vector<std::pair<std::size_t, unsigned>> loadSites;
        std::size_t firstMrs = count;
        bool rejected = false;

        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t w = words[i];
            unsigned reg = 31;
            if (match_tpidr_read(w, &reg) && reg == r) {
                if (firstMrs == count) {
                    if (!calleeSaved && i >= leafEntryLimit) {
                        rejected = true;
                        break;
                    }
                    firstMrs = i;
                }
                mrsSites.push_back(i);
                continue;
            }
            unsigned dst = 31;
            if (match_stack_guard_load(w, r, &dst)) {
                if (firstMrs == count || dst >= 31) {
                    rejected = true;
                    break;
                }
                loadSites.emplace_back(i, dst);
                continue;
            }
            if (calleeSaved && is_stack_save_of_reg(w, r)) {
                // Prologue save must precede the first TP load; reject post-mrs spills.
                if (firstMrs != count) {
                    rejected = true;
                    break;
                }
                continue;
            }
            if (calleeSaved && is_stack_restore_of_reg(w, r)) {
                if (firstMrs == count) {
                    rejected = true;
                    break;
                }
                continue;
            }
            std::uint32_t used = 0;
            if (!decode_gpr_mask(w, true, &used)) {
                if (raw_mentions_reg(w, r)) {
                    rejected = true;
                    break;
                }
            } else if ((used & (1u << r)) != 0) {
                rejected = true;
                break;
            }
        }

        if (rejected || mrsSites.empty() || loadSites.empty()) continue;

        const std::uint32_t loadCookie = encode_movz_lsl48(r, kCookieHigh16);
        for (std::size_t idx : mrsSites) words[idx] = loadCookie;
        for (const auto& load : loadSites) {
            words[load.first] =
                load.second == r ? kNopInsn : encode_mov_reg(load.second, r);
        }
        folded += mrsSites.size();
    }
    return folded;
}

std::uint64_t elf_tls_fold_stack_guard(std::uint32_t* words, std::size_t count) {
    if (words == nullptr || count < 2) return 0;

    std::vector<std::uint8_t> targets;
    mark_pc_rel_targets(words, count, &targets);
    auto isTarget = [&](std::size_t idx) -> bool {
        return (targets[idx >> 3] & (1u << (idx & 7u))) != 0;
    };

    std::uint64_t folded = 0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        unsigned r = 31;
        if (!match_tpidr_read(words[i], &r) || r >= 31) continue;

        const std::size_t limit = std::min(count - 1, i + kMaxFoldGap);
        std::uint32_t touchedBetween = 0;
        for (std::size_t k = i + 1; k <= limit; ++k) {
            if (isTarget(k)) break;
            unsigned dst = 31;
            if (match_stack_guard_load(words[k], r, &dst)) {
                if (dst == r) {
                    words[i] = encode_movz_lsl48(r, kCookieHigh16);
                    words[k] = kNopInsn;
                    ++folded;
                } else if (dst < 31 && (touchedBetween & (1u << dst)) == 0) {
                    const std::size_t killLimit = std::min(count - 1, k + 10);
                    bool killed = false;
                    for (std::size_t m = k + 1; m <= killLimit; ++m) {
                        if (isTarget(m)) break;
                        if (unconditionally_overwrites_reg(words[m], r)) {
                            killed = true;
                            break;
                        }
                        std::uint32_t postUsed = 0;
                        if (!decode_gpr_mask(words[m], false, &postUsed)) break;
                        if ((postUsed & (1u << r)) != 0) break;
                    }
                    if (killed) {
                        words[i] = encode_movz_lsl48(dst, kCookieHigh16);
                        words[k] = kNopInsn;
                        ++folded;
                    }
                }
                break;
            }
            std::uint32_t used = 0;
            if (!decode_gpr_mask(words[k], false, &used)) break;
            if ((used & (1u << r)) != 0) break;
            touchedBetween |= used;
        }
    }
    return folded;
}

std::vector<std::size_t> elf_tls_collect_padding_nops(
    const std::uint32_t* words, std::size_t count, std::uint64_t segRelBytes,
    const std::vector<std::pair<std::uint64_t, std::uint64_t>>& fdes) {
    std::vector<std::size_t> out;
    if (words == nullptr || count < 2 || fdes.size() < 2) return out;
    const std::uint64_t segEndBytes = segRelBytes + static_cast<std::uint64_t>(count) * 4;

    std::vector<std::pair<std::uint64_t, std::uint64_t>> sorted;
    sorted.reserve(fdes.size());
    for (const auto& fde : fdes) {
        if (fde.second <= fde.first || (fde.first & 3) != 0 || (fde.second & 3) != 0) continue;
        if (fde.second <= segRelBytes || fde.first >= segEndBytes) continue;
        sorted.push_back(fde);
    }
    if (sorted.size() < 2) return out;
    std::sort(sorted.begin(), sorted.end());

    std::vector<std::pair<std::uint64_t, std::uint64_t>> merged;
    merged.reserve(sorted.size());
    for (const auto& r : sorted) {
        if (!merged.empty() && r.first < merged.back().second) {
            if (r.second > merged.back().second) merged.back().second = r.second;
        } else {
            merged.push_back(r);
        }
    }
    if (merged.size() < 2) return out;

    std::vector<std::uint8_t> targets;
    mark_pc_rel_targets(words, count, &targets);
    auto isTarget = [&](std::size_t idx) -> bool {
        return (targets[idx >> 3] & (1u << (idx & 7u))) != 0;
    };

    for (std::size_t k = 0; k + 1 < merged.size(); ++k) {
        const std::uint64_t gapStart = merged[k].second;
        const std::uint64_t gapEnd = merged[k + 1].first;
        if (gapStart < segRelBytes + 4 || gapEnd > segEndBytes || gapEnd <= gapStart) continue;
        const std::uint64_t gapBytes = gapEnd - gapStart;
        if (gapBytes > 12 || (gapBytes & 3) != 0) continue;

        const auto idx0 = static_cast<std::size_t>((gapStart - segRelBytes) / 4);
        const auto idx1 = static_cast<std::size_t>((gapEnd - segRelBytes) / 4);
        const std::uint32_t prevLast = words[idx0 - 1];
        const bool isRet = prevLast == 0xD65F03C0u || prevLast == 0xD65F0BFFu ||
                           prevLast == 0xD65F0FFFu;
        const bool isUncondB = (prevLast & 0xFC000000u) == 0x14000000u;
        if (!isRet && !isUncondB) {
            continue;
        }
        bool allSafeNops = true;
        for (std::size_t j = idx0; j < idx1; ++j) {
            if (words[j] != kNopInsn || isTarget(j)) {
                allSafeNops = false;
                break;
            }
        }
        if (!allSafeNops) continue;
        for (std::size_t j = idx0; j < idx1; ++j) out.push_back(j);
    }
    return out;
}

std::size_t elf_tls_estimate_pre_pool_bytes(const std::uint8_t* fileData, std::size_t fileSize,
                                            std::uint64_t minVaddr,
                                            const std::vector<ElfLoader::Segment>& segments) {
    if (fileData == nullptr || fileSize == 0) return 0;
    std::uint64_t maxExecEnd = 0;
    for (const auto& seg : segments) {
        if ((seg.flags & 1) == 0) continue;
        const std::uint64_t end = (seg.vaddr - minVaddr) + seg.filesz;
        if (end > maxExecEnd) maxExecEnd = end;
    }
    constexpr std::uint64_t kLargeThreshold = 120ull << 20;
    constexpr std::uint64_t kPostReach = 116ull << 20;
    if (maxExecEnd <= kLargeThreshold) return 0;
    const std::uint64_t lowCutoff = maxExecEnd - kPostReach;

    std::size_t lowNonCanarySites = 0;
    for (const auto& seg : segments) {
        if ((seg.flags & 1) == 0) continue;
        if (seg.offset > fileSize || seg.filesz > fileSize - seg.offset) continue;
        const std::uint64_t segRel = seg.vaddr - minVaddr;
        if (segRel >= lowCutoff) continue;
        const std::uint64_t scanBytes = std::min(seg.filesz, lowCutoff - segRel);
        const std::size_t n = static_cast<std::size_t>(scanBytes / 4);
        const auto* words = reinterpret_cast<const std::uint32_t*>(fileData + seg.offset);
        for (std::size_t i = 0; i < n; ++i) {
            if ((words[i] & 0xFFFFFFE0u) != 0xD53BD040u) continue;
            const unsigned r = words[i] & 0x1Fu;
            bool likelyCanary = false;
            for (std::size_t k = 1; k <= 6 && i + k < n; ++k) {
                unsigned dst = 31;
                if (match_stack_guard_load(words[i + k], r, &dst) && dst == r) {
                    likelyCanary = true;
                    break;
                }
            }
            if (!likelyCanary) ++lowNonCanarySites;
        }
    }
    if (lowNonCanarySites == 0) return 0;
    constexpr std::size_t kMaxPreSites = 131072;
    const std::size_t count =
        std::min(lowNonCanarySites + lowNonCanarySites / 2 + 1024, kMaxPreSites);
    return count * kTlsStubBytes;
}

TlsStubStats elf_tls_stub_rewrite(void* writeBase, const void* execBase, std::uint64_t minVaddr,
                                  const std::vector<ElfLoader::Segment>& segments,
                                  std::int64_t tsdSlotOffset, std::int64_t tlsPointerOffset,
                                  const ExecMemory::Region& prePool,
                                  const std::uint8_t* fileData, std::size_t fileSize) {
    TlsStubStats st;
#if defined(__APPLE__) && defined(__aarch64__)
    if (writeBase == nullptr || execBase == nullptr || tsdSlotOffset < 0 ||
        tsdSlotOffset > 32760 || (tsdSlotOffset & 7) != 0) {
        return st;
    }
    std::uint32_t addTemplate;
    if (tlsPointerOffset >= 0 && tlsPointerOffset < 4096) {
        addTemplate = 0x91000000u | (static_cast<std::uint32_t>(tlsPointerOffset) << 10);
    } else if (tlsPointerOffset > 0 && tlsPointerOffset % 4096 == 0 &&
               tlsPointerOffset / 4096 < 4096) {
        addTemplate = 0x91400000u |
                      (static_cast<std::uint32_t>(tlsPointerOffset / 4096) << 10);
    } else {
        return st;
    }

    // Pass 1A: FDE-scoped stack-guard CSE folding.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> fdes;
    if (fileData != nullptr && fileSize >= 64) {
        fdes = elf_collect_fde_ranges(writeBase, minVaddr, fileData, fileSize);
        for (const auto& fde : fdes) {
            if (fde.second <= fde.first || (fde.first & 3) != 0 || (fde.second & 3) != 0) continue;
            for (const auto& seg : segments) {
                if ((seg.flags & 1) == 0) continue;
                const std::uint64_t s0 = seg.vaddr - minVaddr;
                const std::uint64_t s1 = s0 + seg.filesz;
                if (fde.first >= s0 && fde.second <= s1) {
                    auto* words = reinterpret_cast<std::uint32_t*>(
                        static_cast<std::uint8_t*>(writeBase) + fde.first);
                    st.folded += elf_tls_fold_fde_stack_guard(
                        words, static_cast<std::size_t>((fde.second - fde.first) / 4));
                    break;
                }
            }
        }
    }

    // Pass 1B: segment-wide straight-line stack-guard folding (caller-saved / FDE-less).
    for (const auto& seg : segments) {
        if ((seg.flags & 1) == 0) continue;
        const std::uint64_t rel = seg.vaddr - minVaddr;
        auto* words = reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(writeBase) + rel);
        st.folded += elf_tls_fold_stack_guard(words, static_cast<std::size_t>(seg.filesz) / 4);
    }

    // Pass 2: collect remaining (non-canary) TLS read traps.
    struct Site {
        std::uint32_t* word;
        const std::uint8_t* exec;
        unsigned reg;
    };
    std::vector<Site> sites;
    for (const auto& seg : segments) {
        if ((seg.flags & 1) == 0) continue;
        const std::uint64_t rel = seg.vaddr - minVaddr;
        auto* words = reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(writeBase) + rel);
        const auto* exec = static_cast<const std::uint8_t*>(execBase) + rel;
        const std::size_t n = static_cast<std::size_t>(seg.filesz) / 4;
        for (std::size_t i = 0; i < n; ++i) {
            if ((words[i] & 0xFFE0001Fu) != 0xD4200000u) continue;
            const unsigned imm = (words[i] >> 5) & 0xFFFFu;
            if (imm < 0x1000u || imm >= 0x1020u) continue;
            sites.push_back({&words[i], exec + i * 4, imm - 0x1000u});
        }
    }
    st.sites = st.folded + sites.size();
    if (sites.empty()) return st;

    // Collect verified dead inter-FDE NOP alignment slots only for large images
    // where mid-segment sites exceed the +/-128 MiB direct branch reach.
    std::vector<VeneerSlot> veneers;
    {
        std::uint64_t maxSpan = 0;
        for (const auto& seg : segments) {
            const std::uint64_t end = (seg.vaddr - minVaddr) + seg.memsz;
            if (end > maxSpan) maxSpan = end;
        }
        if (maxSpan > (120ull << 20) && fdes.size() >= 2) {
            for (const auto& seg : segments) {
                if ((seg.flags & 1) == 0) continue;
                const std::uint64_t rel = seg.vaddr - minVaddr;
                auto* words =
                    reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(writeBase) + rel);
                const auto* exec = static_cast<const std::uint8_t*>(execBase) + rel;
                const std::size_t n = static_cast<std::size_t>(seg.filesz) / 4;
                const auto nopIdx = elf_tls_collect_padding_nops(words, n, rel, fdes);
                for (std::size_t idx : nopIdx) {
                    veneers.push_back({&words[idx], exec + idx * 4, false});
                }
            }
        }
    }

    struct PoolDraft {
        ExecMemory::Region region{};
        std::size_t used = 0;
        std::uint64_t emitted = 0;
        std::vector<std::pair<std::uint32_t*, std::uint32_t>> patched;
        std::vector<std::size_t> usedVeneers;
    };

    auto emitDirect = [&](PoolDraft& draft, const std::vector<Site>& batch,
                          std::vector<Site>* missed) {
        if (batch.empty() || draft.region.writeView == nullptr ||
            draft.region.execView == nullptr || draft.region.size < kTlsStubBytes) {
            if (missed) missed->insert(missed->end(), batch.begin(), batch.end());
            return;
        }
        ExecMemory::BeginWrite();
        auto* stubWrite = static_cast<std::uint8_t*>(draft.region.writeView);
        const auto* stubExec = static_cast<const std::uint8_t*>(draft.region.execView);
        for (const Site& site : batch) {
            if (draft.used + kTlsStubBytes > draft.region.size) {
                if (missed) missed->push_back(site);
                continue;
            }
            const std::uint8_t* at = stubExec + draft.used;
            if (!in_range_b(site.exec, at) || !in_range_b(at + 20, site.exec + 4) ||
                !in_range_b(at + 28, site.exec + 4)) {
                if (missed) missed->push_back(site);
                continue;
            }
            const unsigned r = site.reg;
            std::uint32_t code[kTlsStubBytes / 4];
            code[0] = encode_mrs_tsd(r);
            code[1] = encode_and_tsd(r);
            code[2] = encode_ldr_slot(r, r, tsdSlotOffset);
            code[3] = 0xB4000000u | (3u << 5) | r;  // cbz xN, slow path
            code[4] = addTemplate | (r << 5) | r;
            code[5] = encode_b(at + 20, site.exec + 4);
            code[6] = 0xD4200000u | ((0x1000u + r) << 5);  // slow path
            code[7] = encode_b(at + 28, site.exec + 4);
            std::memcpy(stubWrite + draft.used, code, sizeof(code));
            draft.patched.emplace_back(site.word, *site.word);
            *site.word = encode_b(site.exec, at);
            draft.used += kTlsStubBytes;
            ++draft.emitted;
        }
    };

    auto emitRelayed = [&](PoolDraft& draft, const std::vector<Site>& batch,
                           std::vector<VeneerSlot>* relaySlots,
                           std::vector<Site>* missed) {
        if (batch.empty() || draft.region.writeView == nullptr ||
            draft.region.execView == nullptr || relaySlots == nullptr ||
            relaySlots->size() < 2) {
            if (missed) missed->insert(missed->end(), batch.begin(), batch.end());
            return;
        }
        ExecMemory::BeginWrite();
        auto* stubWrite = static_cast<std::uint8_t*>(draft.region.writeView);
        const auto* stubExec = static_cast<const std::uint8_t*>(draft.region.execView);
        std::size_t baseCursor = 0;
        for (const Site& site : batch) {
            if (draft.used + kTlsStubBytes > draft.region.size) {
                if (missed) missed->push_back(site);
                continue;
            }
            const std::uint8_t* at = stubExec + draft.used;
            while (baseCursor < relaySlots->size()) {
                const VeneerSlot& v = (*relaySlots)[baseCursor];
                if (v.used) {
                    ++baseCursor;
                    continue;
                }
                if (site.exec > v.exec && !in_range_b(v.exec, site.exec + 4)) {
                    ++baseCursor;
                    continue;
                }
                if (at > v.exec && !in_range_b(v.exec, at)) {
                    ++baseCursor;
                    continue;
                }
                break;
            }
            std::size_t inIdx = relaySlots->size();
            std::size_t outIdx = relaySlots->size();
            std::size_t scanned = 0;
            for (std::size_t j = baseCursor; j < relaySlots->size() && scanned < 16384; ++j) {
                const VeneerSlot& v = (*relaySlots)[j];
                if (v.used) continue;
                ++scanned;
                if (v.exec > site.exec && !in_range_b(site.exec, v.exec)) break;
                if (v.exec > at && !in_range_b(at + 20, v.exec)) break;
                if (inIdx == relaySlots->size() &&
                    in_range_b(site.exec, v.exec) && in_range_b(v.exec, at)) {
                    inIdx = j;
                    continue;
                }
                if (outIdx == relaySlots->size() && j != inIdx &&
                    in_range_b(at + 20, v.exec) && in_range_b(at + 28, v.exec) &&
                    in_range_b(v.exec, site.exec + 4)) {
                    outIdx = j;
                }
                if (inIdx != relaySlots->size() && outIdx != relaySlots->size()) break;
            }
            if (inIdx == relaySlots->size() || outIdx == relaySlots->size()) {
                if (missed) missed->push_back(site);
                continue;
            }
            VeneerSlot& vIn = (*relaySlots)[inIdx];
            VeneerSlot& vOut = (*relaySlots)[outIdx];
            vIn.used = true;
            vOut.used = true;
            draft.usedVeneers.push_back(inIdx);
            draft.usedVeneers.push_back(outIdx);

            const unsigned r = site.reg;
            std::uint32_t code[kTlsStubBytes / 4];
            code[0] = encode_mrs_tsd(r);
            code[1] = encode_and_tsd(r);
            code[2] = encode_ldr_slot(r, r, tsdSlotOffset);
            code[3] = 0xB4000000u | (3u << 5) | r;
            code[4] = addTemplate | (r << 5) | r;
            code[5] = encode_b(at + 20, vOut.exec);
            code[6] = 0xD4200000u | ((0x1000u + r) << 5);
            code[7] = encode_b(at + 28, vOut.exec);
            std::memcpy(stubWrite + draft.used, code, sizeof(code));

            draft.patched.emplace_back(vIn.word, *vIn.word);
            draft.patched.emplace_back(vOut.word, *vOut.word);
            draft.patched.emplace_back(site.word, *site.word);
            *vIn.word = encode_b(vIn.exec, at);
            *vOut.word = encode_b(vOut.exec, site.exec + 4);
            *site.word = encode_b(site.exec, vIn.exec);
            draft.used += kTlsStubBytes;
            ++draft.emitted;
        }
    };

    auto commitDraft = [&](PoolDraft& draft) -> std::uint64_t {
        if (draft.used == 0) return 0;
        if (!ExecMemory::Commit(draft.region, draft.region.writeView, draft.used)) {
            ExecMemory::BeginWrite();
            for (auto it = draft.patched.rbegin(); it != draft.patched.rend(); ++it) {
                *it->first = it->second;
            }
            for (std::size_t idx : draft.usedVeneers) veneers[idx].used = false;
            return 0;
        }
        ExecMemory::BeginWrite();
        return draft.emitted;
    };

    // Direct-first across both pools so veneers are reserved strictly for mid-image sites.
    std::lock_guard<std::mutex> lock(s_tlsStubMutex());
    PoolDraft preDraft;
    preDraft.region = prePool;
    std::vector<Site> afterPreDirect;
    if (prePool.writeView != nullptr && prePool.execView != nullptr && prePool.size >= kTlsStubBytes) {
        emitDirect(preDraft, sites, &afterPreDirect);
    } else {
        afterPreDirect = std::move(sites);
    }

    PoolDraft postDraft;
    std::vector<Site> middleSites;
    if (!afterPreDirect.empty()) {
        postDraft.region = ExecMemory::Allocate(afterPreDirect.size() * kTlsStubBytes, true);
        emitDirect(postDraft, afterPreDirect, &middleSites);
    }

    std::vector<Site> afterPreRelay;
    if (!middleSites.empty()) {
        emitRelayed(preDraft, middleSites, &veneers, &afterPreRelay);
    }
    std::vector<Site> stillMissed;
    if (!afterPreRelay.empty()) {
        emitRelayed(postDraft, afterPreRelay, &veneers, &stillMissed);
    }

    const std::uint64_t preCommitted = commitDraft(preDraft);
    const std::uint64_t postCommitted = commitDraft(postDraft);
    if (postDraft.region.writeView != nullptr || postDraft.region.execView != nullptr) {
        ExecMemory::ReleaseWriteView(postDraft.region);
    }
    st.stubbed = preCommitted + postCommitted;
    st.outOfRange = (st.sites - st.folded) - st.stubbed;
#else
    (void)writeBase; (void)execBase; (void)minVaddr; (void)segments;
    (void)tsdSlotOffset; (void)tlsPointerOffset; (void)prePool;
    (void)fileData; (void)fileSize;
#endif
    return st;
}

}  // namespace
