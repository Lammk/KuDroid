constexpr unsigned kX18 = 18;

struct Decoded {
    std::uint32_t used = 0;  // integer regs touched (bit r = x_r, r < 31)
    // Patchable 5-bit field offsets holding a register number.
    std::uint8_t at[4] = {0, 0, 0, 0};
    std::uint8_t npatch = 0;
    std::uint8_t defmask = 0;  // bit k set when at[k] defines (writes)
    // Positions known to hold a register but never patched (opaque to us).
    std::uint8_t useonly[4] = {0, 0, 0, 0};
    std::uint8_t nuse = 0;
    std::uint8_t defonly[4] = {0, 0, 0, 0};
    std::uint8_t ndef = 0;
    bool known = true;  // false: encoding not recognized
};

void markUsed(Decoded& d, unsigned reg) {
    if (reg < 31) d.used |= 1u << reg;
}

void markPatch(Decoded& d, unsigned bitoff, unsigned reg, bool isDef) {
    markUsed(d, reg);
    if (d.npatch < 4) {
        d.at[d.npatch] = static_cast<std::uint8_t>(bitoff);
        if (isDef) d.defmask |= static_cast<std::uint8_t>(1u << d.npatch);
        ++d.npatch;
    }
}

void markUseOnly(Decoded& d, unsigned bitoff, unsigned reg) {
    markUsed(d, reg);
    if (d.nuse < 4) d.useonly[d.nuse++] = static_cast<std::uint8_t>(bitoff);
}

// Decode one instruction for integer-register use. Patch positions are only
// recorded where the field is CERTAIN to be a register; anywhere else a value
// of 18 forces the whole function to be skipped.
Decoded decode(std::uint32_t w) {
    Decoded d;
    const unsigned b = w >> 24;
    const unsigned rd = (w >> 0) & 31;
    const unsigned rn = (w >> 5) & 31;
    const unsigned rm = (w >> 16) & 31;
    const unsigned ra = (w >> 10) & 31;

    // Branches with register: br/blr/ret read Rn@9:5 only (bits[20:16] are
    // fixed opcode bits, not a register — left alone).
    if (b == 0xD6) {
        markPatch(d, 5, rn, false);
        return d;
    }
    // Authenticated branches: BRAA/BRAAZ/BLRAA/BLRAAZ/RETAA/RETAB/ERETAA.
    // Layout (capstone-verified: 0xD71F0812 = braa x0, x18): target Rn@9:5,
    // modifier Rm@4:0 — NOT @20:16 (those bits are fixed opcode 11111, and
    // there is no third register despite the audit's Rm@16 claim). Both
    // patch sites fire only when the field actually reads x18. Z/ERET forms
    // read nothing. Without this case they fell to unknown and skipped the
    // whole function (safe but lost rewrites); worse, a future reader of
    // this table could misplace the modifier and leave a live x18 that async
    // delivery zeroes.
    if (b == 0xD7) {
        markPatch(d, 5, rn, false);
        markPatch(d, 0, rd, false);
        return d;
    }
    // b/bl span four top bytes each (condition/offset bits, no registers).
    if ((b & 0xFC) == 0x14 || (b & 0xFC) == 0x94) return d;
    // cbz/cbnz (test only).
    if ((b & 0x7F) == 0x34 || (b & 0x7F) == 0x35) {
        markPatch(d, 0, rd, false);
        return d;
    }
    // b.cond has a condition code, not Rt, in [4:0].
    if (b == 0x54) return d;
    // tbz/tbnz (test only).
    if ((b & 0x7E) == 0x36) {
        markPatch(d, 0, rd, false);
        return d;
    }
    // adr/adrp (define).
    if ((b & 0x1F) == 0x10) {
        markPatch(d, 0, rd, true);
        return d;
    }
    // add/sub immediate (+flags): Rd defines, Rn reads.
    if (b == 0x11 || b == 0x31 || b == 0x51 || b == 0x71 || b == 0x91 || b == 0xB1 ||
        b == 0xD1 || b == 0xF1) {
        markPatch(d, 0, rd, true);
        markPatch(d, 5, rn, false);
        return d;
    }
    // Data-processing immediate group (bits[28:25] == 1001: logical, move wide,
    // bitfield, extract) needs the op field. Bit 28 matters: without it any
    // word with bits[27:25] == 001, such as a float constant in a literal pool,
    // decodes as an instruction and gets rewritten.
    if (((w >> 25) & 0xF) == 9) {
        const unsigned op = (w >> 23) & 3;
        if (op == 1) {
            if (((w >> 29) & 3) == 3) markPatch(d, 0, rd, false);
            markPatch(d, 0, rd, true);  // mov wide
        } else if (op == 3) {
            markPatch(d, 0, rd, true);  // extr
            markPatch(d, 5, rn, false);
            markPatch(d, 16, rm, false);
        } else {
            if (op == 2 && ((w >> 29) & 3) == 1) markPatch(d, 0, rd, false);
            markPatch(d, 0, rd, true);  // logical-imm / bitfield
            markPatch(d, 5, rn, false);
        }
        return d;
    }
    // Logical / add-sub register (+shifted/extended).
    auto isLogicReg = [&] {
        return b == 0x0A || b == 0x2A || b == 0x4A || b == 0x6A || b == 0x8A ||
               b == 0xAA || b == 0xCA || b == 0xEA || b == 0x0B || b == 0x2B ||
               b == 0x4B || b == 0x6B || b == 0x8B || b == 0xAB || b == 0xCB ||
               b == 0xEB;
    };
    if (isLogicReg()) {
        markPatch(d, 0, rd, true);
        markPatch(d, 5, rn, false);
        markPatch(d, 16, rm, false);
        return d;
    }
    // ADCS/SBCS (bit 22 clear) and CCMN/CCMP (bit 22 set). The immediate form of
    // CCMN/CCMP keeps imm5 in bits[20:16], which is not a register.
    if ((b & 0x3F) == 0x3A) {
        if (((w >> 22) & 1) != 0) {
            markPatch(d, 5, rn, false);
            if ((w & (1u << 11)) == 0) markPatch(d, 16, rm, false);
        } else {
            markPatch(d, 0, rd, true);
            markPatch(d, 5, rn, false);
            markPatch(d, 16, rm, false);
        }
        return d;
    }
    // Conditional select / multiply: Ra field is real, except fixed patterns
    // (sdiv Ra=11111) which never equal 18 and are safe to leave marked.
    if (b == 0x1A || b == 0x5A || b == 0x9A || b == 0xDA || b == 0x1B || b == 0x9B) {
        markPatch(d, 0, rd, true);
        markPatch(d, 5, rn, false);
        markPatch(d, 16, rm, false);
        // Multiply-add (madd/msub/smaddl/umaddl...) names a real accumulator register
        // in bits[14:10]; the select/adc group keeps condition and opcode bits there.
        if (b == 0x1B || b == 0x9B) markPatch(d, 10, ra, false);
        else markUseOnly(d, 10, ra);
        return d;
    }
    // Loads/stores, single: size 111 V 00 (unscaled/pre/post/reg-offset/LSE)
    // and size 111 V 01 (unsigned offset). Bit 25 set is not a load/store
    // (ccmp, adcs, ...), which is why the mask keeps bit 1 clear.
    if ((b & 0x3A) == 0x38) {
        const bool simd = (w & (1u << 26)) != 0;
        const bool unsignedOff = (b & 1) != 0;
        const bool bit21 = (w & (1u << 21)) != 0;
        const unsigned op2 = (w >> 10) & 3;
        const unsigned opc = (w >> 22) & 3;
        // PRFM / PRFUM: Rt is a prefetch operation, not a register.
        const bool prefetch = !simd && (b & 0xC0) == 0xC0 && opc == 2 &&
                              (unsignedOff || (!bit21 && op2 == 0) || (bit21 && op2 == 2));
        if (prefetch) {
            markPatch(d, 5, rn, false);
            if (bit21 && op2 == 2) markPatch(d, 16, rm, false);
            return d;
        }
        // LSE atomics (integer only, bit 21 set, bits[11:10] == 00) carry an Rs
        // source the plain forms lack. Plain unscaled forms keep an offset in
        // bits[20:12]; the unsigned-offset form keeps one in bits[21:10].
        const bool lse = !unsignedOff && !simd && bit21 && op2 == 0;
        // Register offset: bit 21 set with bits[11:10] == 10.
        const bool regOffset = !unsignedOff && bit21 && op2 == 2;
        // Nonzero opc or LSE atomic (LDADD/SWP/...) writes Rt when Rt != xzr.
        const bool isLoad = (opc != 0) || lse;
        if (lse) markPatch(d, 16, rm, false);
        if (!simd) markPatch(d, 0, rd, isLoad);
        markPatch(d, 5, rn, false);
        if (regOffset) markPatch(d, 16, rm, false);
        return d;
    }
    // Load register (literal): PC-relative literal load into Rt (integer forms).
    if ((b & 0x3F) == 0x18) {
        const unsigned opc = (w >> 30) & 3;
        if (opc != 3) {
            markPatch(d, 0, rd, true);
        }
        return d;
    }
    if ((b & 0x3F) == 0x1C) {
        // SIMD literal load: target is vector register (Vt), Darwin preserves v18.
        return d;
    }
    // Loads/stores, pair. Integer lanes share top bytes with SIMD lanes;
    // only Rn is an integer register in the SIMD form. Store forms (opc
    // bit22 clear) read their lanes; load forms define them.
    if ((b & 0x3E) == 0x28) {
        const bool isPairLoad = ((w >> 22) & 1) != 0;
        markPatch(d, 0, rd, isPairLoad);
        markPatch(d, 10, ra, isPairLoad);
        markPatch(d, 5, rn, false);
        return d;
    }
    // SIMD pairs (ldnp/stnp/ldp/stp): top bytes 0x2C/0x2D and the 0x6C/0xAC
    // size variants. 0x2E/0x2F share the high bits but are vector arithmetic.
    if ((b & 0x3E) == 0x2C) {
        markPatch(d, 5, rn, false);
        return d;
    }
    // Recognize SIMD structure accesses and translate only the integer base register.



















    if (b == 0x0C || b == 0x0D || b == 0x4C || b == 0x4D) {
        markPatch(d, 5, rn, false);
        // Bit 23 -- not the top byte -- is the post-index bit, so both forms
        // share one of the four top bytes above (ld1 {v0.4h}, [x0] and
        // ld1 {v0.4h}, [x18], x18 are both 0x0C). In the register form Rm@20:16
        // is a second integer register; in the immediate form it is pinned to
        // 31, which is what separates the two (the assembler rejects x31 as a
        // writeback register and allows only the structure size as an
        // immediate, so 31 never names a real register here).
        if ((w & (1u << 23)) != 0 && rm != 31) {
            markPatch(d, 16, rm, false);
        }
        return d;
    }
    // Advanced SIMD / scalar-FP data processing. Vector forms (v18) touch no
    // integer register except the SIMD<->GPR moves; scalar FP crosses between
    // FP lanes and GPRs only in the conversion classes.
    const unsigned bLow5 = b & 0x1F;
    if (bLow5 == 0x0E) {
        // Advanced SIMD copy with a general register: DUP/INS (Rn reads) and
        // SMOV/UMOV (Rd defines). Bit 29 (op) must be clear; set it is INS
        // element, which is vector-to-vector. Darwin preserves v18, so register
        // 18 in any vector lane needs nothing.
        d.known = true;
        if ((w & 0xBFE08400u) == 0x0E000400u) {
            const unsigned imm4 = (w >> 11) & 0xF;
            if (imm4 == 1 || imm4 == 3) markPatch(d, 5, rn, false);
            else if (imm4 == 5 || imm4 == 7) markPatch(d, 0, rd, true);
        }
        return d;
    }
    // Advanced SIMD by-element, shift-by-immediate and modified-immediate forms
    // (top bytes 0x0F/0x2F/0x4F/0x6F) and their scalar counterparts (0x5F/0x7F): vector
    // registers and immediates only. A field equal to 18 here is v18 or an immediate
    // bit, and treating it as unrecognised made every function containing one skip the
    // rewrite and keep its real x18 uses.
    if (((b & 0x9F) == 0x0F) || b == 0x5F || b == 0x7F) {
        d.known = true;
        return d;
    }
    // Advanced SIMD scalar (top bytes 0x5E/0x7E): FP lanes only.
    if (b == 0x5E || b == 0x7E) {
        d.known = true;
        return d;
    }
    if ((b & 0x7F) == 0x1E) {
        // Scalar FP. Only the FP<->integer conversion classes name a GPR; every
        // other class (fadd, fcmp, fcsel, fmov imm, fcvt fp-fp) has bit 21 set
        // and a nonzero bits[15:10], and its Rm is an FP register that must not
        // be read as a GPR.
        //   bit 21 set, bits[15:10] == 0: convert/fmov, opcode = bits[18:16]
        //   bit 21 clear: fixed-point convert, opcode = bits[18:16]
        // Opcodes 0/1/4/5/6 write a GPR (fcvt*, fmov to GPR); 2/3/7 read one
        // (scvtf/ucvtf, fmov from GPR).
        d.known = true;
        const bool bit21 = (w & (1u << 21)) != 0;
        if (bit21 && ((w >> 10) & 0x3F) != 0) return d;
        const unsigned opcode = (w >> 16) & 7;
        if (bit21) {
            if (opcode <= 1 || opcode == 4 || opcode == 5 || opcode == 6) {
                markPatch(d, 0, rd, true);
            } else {
                markPatch(d, 5, rn, false);
            }
            return d;
        }
        const unsigned rmode = (w >> 19) & 3;
        if (rmode == 3 && opcode <= 1) {
            markPatch(d, 0, rd, true);  // fcvtzs/fcvtzu (fixed-point)
        } else if (rmode == 0 && (opcode == 2 || opcode == 3)) {
            markPatch(d, 5, rn, false);  // scvtf/ucvtf (fixed-point)
        }
        return d;
    }
    // System class: mrs defines Rt (bits[21:20] == 3, verified against the
    // TPIDR read shape); msr/sys read it; hints carry 11111 (inert).
    if (b == 0xD5) {
        markPatch(d, 0, rd, ((w >> 20) & 3) == 3);
        return d;
    }
    // SVC/HVC/SMC/ERET/BRK/HLT/DCPS: immediates only.
    if (b == 0xD4) return d;
    // Remaining space (SVE, unallocated, exclusive LDXR/STXR which hide a
    // value lane the bit shapes above do not prove): unknown — slot scan,
    // skip-if-18, never patch.
    d.known = false;
    if (rd == kX18 || rn == kX18 || rm == kX18 || ra == kX18) d.used |= 1u << kX18;
    return d;
}

// Standard integer-reg slot scan for unrecognized encodings.
bool maybeX18(std::uint32_t w) {
    return ((w >> 0) & 31) == kX18 || ((w >> 5) & 31) == kX18 ||
           ((w >> 16) & 31) == kX18 || ((w >> 10) & 31) == kX18;
}

// ---- .eh_frame walk ------------------------------------------------------
// Minimal reader: CIE augmentation (personality 'P'?) + FDE pc ranges.
// Anything undecodable skips the single record, never the pass.
struct FdeRange {
    std::uint64_t start = 0;
    std::uint64_t end = 0;
    bool personality = false;
};

std::uint64_t readUleb(const std::uint8_t* p, const std::uint8_t* end, size_t& n) {
    std::uint64_t r = 0;
    unsigned s = 0;
    n = 0;
    while (p + n < end) {
        const unsigned b = p[n++];
        r |= static_cast<std::uint64_t>(b & 0x7F) << s;
        s += 7;
        if ((b & 0x80) == 0) break;
    }
    return r;
}

// Length field of an FDE range: address-sized for the encoding family.
// pcrel+sdata4 (0x1B, the Android arm64 standard) is a 4-byte signed length.
bool readRangeLen(const std::uint8_t* p, const std::uint8_t* end, unsigned enc,
                  std::uint64_t& out, size_t& n) {
    n = 0;
    if (enc == 0x1B) {
        if (p + 4 > end) return false;
        std::int32_t v = 0;
        std::memcpy(&v, p, 4);
        out = static_cast<std::uint64_t>(v);
        n = 4;
        return true;
    }
    const unsigned fmt = enc & 0x0F;
    if (fmt == 0x0B) {  // uleb128
        out = readUleb(p, end, n);
        return n > 0;
    }
    unsigned bytes = 0;
    if (fmt == 0x00 || fmt == 0x04 || fmt == 0x03) {
        bytes = 8;
    } else if (fmt == 0x0A) {
        bytes = 4;
    } else if (fmt == 0x02) {
        bytes = 2;
    } else {
        return false;
    }
    if (p + bytes > end) return false;
    out = 0;
    std::memcpy(&out, p, bytes);
    n = bytes;
    return true;
}

bool readEncoded(const std::uint8_t* p, const std::uint8_t* end, unsigned enc,
                 std::uint64_t& out, size_t& n) {
    n = 0;
    if (enc == 0x1B) {  // pcrel + sdata4: 4-byte signed (caller adds the base)
        if (p + 4 > end) return false;
        std::int32_t v = 0;
        std::memcpy(&v, p, 4);
        out = static_cast<std::uint64_t>(static_cast<std::int64_t>(v));
        n = 4;
        return true;
    }
    const unsigned fmt = enc & 0x0F;
    if (fmt == 0x00 || fmt == 0x04) {  // absptr (assume 8 bytes on arm64)
        if (p + 8 > end) return false;
        std::memcpy(&out, p, 8);
        n = 8;
        return true;
    }
    if (fmt == 0x0B) {  // uleb128
        out = readUleb(p, end, n);
        return n > 0;
    }
    if (fmt == 0x0A) {  // udata4
        if (p + 4 > end) return false;
        std::uint32_t v;
        std::memcpy(&v, p, 4);
        out = v;
        n = 4;
        return true;
    }
    if (fmt == 0x02) {  // udata2
        if (p + 2 > end) return false;
        std::uint16_t v;
        std::memcpy(&v, p, 2);
        out = v;
        n = 2;
        return true;
    }
    return false;
}

void walkEhFrame(const std::uint8_t* eh, std::size_t ehLen, std::vector<FdeRange>& out) {
    const std::uint8_t* end = eh + ehLen;
    struct CieInfo {
        std::size_t off = 0;
        bool personality = false;
        unsigned rangeEnc = 0x1B;
    };
    std::vector<CieInfo> cies;
    const std::uint8_t* p = eh;
    while (p + 4 <= end) {
        std::uint32_t len;
        std::memcpy(&len, p, 4);
        if (len == 0) break;
        const std::uint8_t* rec = nullptr;
        const std::uint8_t* recEnd = nullptr;
        if (len == 0xFFFFFFFFu) {
            // 64-bit DWARF length: not expected, but skip cleanly.
            if (p + 12 > end) break;
            std::uint64_t len64 = 0;
            std::memcpy(&len64, p + 4, 8);
            rec = p + 12;
            if (len64 > static_cast<std::uint64_t>(end - rec)) break;
            recEnd = rec + static_cast<std::size_t>(len64);
        } else {
            rec = p + 4;
            recEnd = rec + len;
            if (recEnd > end) break;
        }
        std::uint32_t cid;
        std::memcpy(&cid, rec, 4);
        if (cid == 0) {
            // CIE: version, augmentation, code/data factors, return column,
            // optional augmentation data (z...).
            const std::uint8_t* o = rec + 4 + 1;
            const std::uint8_t* z = o;
            while (o < recEnd && *o != '\0') ++o;
            std::string aug(reinterpret_cast<const char*>(z),
                            static_cast<size_t>(o - z));
            ++o;  // NUL
            size_t n = 0;
            readUleb(o, recEnd, n);
            o += n;  // code alignment
            readUleb(o, recEnd, n);
            o += n;  // data alignment (signedness irrelevant to length)
            readUleb(o, recEnd, n);
            o += n;  // return column
            bool hasP = false;
            unsigned rangeEnc = 0x1B;
            const size_t zpos = aug.find('z');
            if (zpos != std::string::npos) {
                size_t alen = 0;
                const std::uint64_t al = readUleb(o, recEnd, alen);
                o += alen;
                const std::uint8_t* ae = o;
                for (size_t i = zpos + 1; i < aug.size() && o < recEnd;) {
                    const char ch = aug[i++];
                    if (ch == 'P') {
                        hasP = true;
                        const unsigned penc = *o++;
                        std::uint64_t dummy = 0;
                        size_t dn = 0;
                        if (!readEncoded(o, recEnd, penc, dummy, dn)) break;
                        o += dn;
                    } else if (ch == 'L') {
                        ++o;
                    } else if (ch == 'R') {
                        rangeEnc = *o++;
                    } else {
                        break;
                    }
                }
                (void)al;
                (void)ae;
            }
            cies.push_back({static_cast<std::size_t>(rec - 4 - eh), hasP, rangeEnc});
        } else {
            // FDE: CIE pointer is (field address - cid).
            const std::size_t cieOff = static_cast<std::size_t>((rec - eh)) - cid;
            bool hasP = false;
            unsigned rangeEnc = 0x1B;
            for (const auto& c : cies) {
                if (c.off == cieOff) {
                    hasP = c.personality;
                    rangeEnc = c.rangeEnc;
                    break;
                }
            }
            const std::uint8_t* o = rec + 4;
            std::uint64_t loc = 0, rng = 0;
            size_t n = 0;
            const bool isPcrel = (rangeEnc & 0x70) == 0x10;
            if (!readEncoded(o, recEnd, rangeEnc, loc, n)) {
                p = recEnd;
                continue;
            }
            const std::uint8_t* field = o;
            o += n;
            if (isPcrel) loc += reinterpret_cast<std::uint64_t>(field);
            if (!readRangeLen(o, recEnd, rangeEnc, rng, n)) {
                p = recEnd;
                continue;
            }
            if (rng > 0 && rng < 0x1000000) {
                out.push_back({loc, loc + rng, hasP});
            }
        }
        p = recEnd;
    }
}

