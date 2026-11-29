// ---- gap discovery -------------------------------------------------------
// FDE-less code (hand-tuned DSP compiled without unwind tables) still needs
// entries. Candidates: prologue shapes, thunk branches, and fallthrough
// after terminal control flow. Every candidate is validated by code-likeness
// (pools fail it) and by the span rules downstream.
bool isEntryWord(std::uint32_t w) {
    const unsigned b = w >> 24;
    if ((w & 0xFFC003E0) == 0xA98003E0) return true;  // stp *,*,[sp,#-x] (spill)
    if ((w & 0xFF0003FF) == 0xD10003FF) return true;  // sub sp,sp,#x
    // Store (64-bit) with Rn=SP: the mask clears imm9, the index bits and Rt, so this
    // covers the unscaled/pre/post-index forms. The constant used to be 0xF81003E0, which
    // has bit 20 set — inside the masked-out range — so the test was never true (gcc
    // reports the tautology) and this prologue shape was never recognised.
    if ((w & 0xFFC003E0) == 0xF80003E0) return true;  // str *,[sp,#-x]
    if (w == 0x910003FD) return true;                 // mov x29,sp
    if (b == 0x90 || b == 0xB0 || b == 0xD0 || b == 0xF0) return true;  // adrp
    if ((b & 0xFC) == 0x14) return true;              // b (thunk)
    if (w == 0xD503237F || w == 0xD503245F) return true;  // pacibsp / bti c
    return false;
}

// Fraction of known-class words over the chunk (first 256): real code scores
// above 95%, pools and embedded data blobs (addresses, floats, high-entropy
// words) score about half.
bool looksLikeCode(const std::uint32_t* code, std::size_t nwords) {
    std::size_t n = nwords < 256 ? nwords : 256;
    if (n == 0) return false;
    std::size_t known = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (decode(code[i]).known) ++known;
    }
    return known * 100 >= n * 85;
}

// Registers a word reads or writes (integer lanes only). Unknown words
// report every register-shaped slot as a read — conservative for callers
// that must not disturb a live value.
struct RegTouch {
    std::uint32_t defs = 0;
    std::uint32_t uses = 0;
};

RegTouch regTouch(std::uint32_t w) {
    RegTouch t;
    const Decoded d = decode(w);
    if (!d.known) {
        t.uses = (1u << ((w >> 0) & 31)) | (1u << ((w >> 5) & 31)) |
                 (1u << ((w >> 16) & 31)) | (1u << ((w >> 10) & 31));
        t.uses &= 0x7FFFFFFFu;  // 31 is not a register
        return t;
    }
    for (unsigned k = 0; k < d.npatch; ++k) {
        const unsigned r = (w >> d.at[k]) & 31;
        if (r >= 31) continue;
        ((d.defmask >> k) & 1 ? t.defs : t.uses) |= 1u << r;
    }
    for (unsigned k = 0; k < d.nuse; ++k) {
        const unsigned r = (w >> d.useonly[k]) & 31;
        if (r < 31) t.uses |= 1u << r;
    }
    for (unsigned k = 0; k < d.ndef; ++k) {
        const unsigned r = (w >> d.defonly[k]) & 31;
        if (r < 31) t.defs |= 1u << r;
    }
    return t;
}

// A register is free for span [a, b] iff no instruction inside the window
// touches it AND it has no live range crossing the window: defined before
// the span and read after it (or read before and defined after — symmetric
// hazard through the same physical register is impossible for a value both
// written and read around an untouched window, but the def-before/read-after
// shape is the one a rename would corrupt, and read-before/def-after is
// harmless since the span's write would be overwritten first... it is NOT
// harmless for the span's own value: the later def overwrites the substitute
// mid-span? No — the def is outside the window; the span's uses all read the
// substitute before it. Only def-before + use-after destroys a crossing
// value). Calls inside the span are rejected before allocation, so clobber
// survival is not a concern here.
bool hasCall(std::uint32_t w) {
    const unsigned b = w >> 24;
    return (b & 0xFC) == 0x94 ||
           (w & 0xFFFFFC1F) == 0xD63F0000 ||
           (w & 0xFFFFFC00) == 0xD73F0800 ||
           (w & 0xFFFFFC00) == 0xD73F0C00 ||
           (w & 0xFFFFFC1F) == 0xD63F081F ||
           (w & 0xFFFFFC1F) == 0xD63F0C1F;
}

// Caller-saved integer candidates (x16/x17 excluded: linker veneers;
// x29/SP excluded structurally, x30 as last-resort fallback).
unsigned pickFreeReg(std::uint32_t used) {
    static const unsigned kOrder[] = {15, 14, 13, 12, 11, 10, 9, 8,
                                      7,  6,  5,  4,  3,  2,  1,  0, 30};
    for (unsigned r : kOrder) {
        if ((used & (1u << r)) == 0) return r;
    }
    return 31;
}

// One word's x18 touch: define kills the incoming value, use reads it.
// Memory traffic and unrecognized-but-x18-shaped words count as use.
struct Touch {
    bool known = true;
    bool use = false;
    bool def = false;
};

Touch touch18(std::uint32_t w) {
    Touch t;
    const Decoded d = decode(w);
    t.known = d.known;
    if (!d.known) {
        t.use = ((w >> 0) & 31) == kX18 || ((w >> 5) & 31) == kX18 ||
                ((w >> 16) & 31) == kX18 || ((w >> 10) & 31) == kX18;
        return t;
    }
    for (unsigned k = 0; k < d.npatch; ++k) {
        if (((w >> d.at[k]) & 31) == kX18)
            (((d.defmask >> k) & 1) ? t.def : t.use) = true;
    }
    for (unsigned k = 0; k < d.nuse; ++k) {
        if (((w >> d.useonly[k]) & 31) == kX18) t.use = true;
    }
    if ((d.used & (1u << kX18)) && !t.def && !t.use) t.use = true;
    return t;
}

// Successor walk for exit liveness. complete = whole function (FDE path):
// exits die per NDK convention (return/tail-call kill scratch). Otherwise
// (gap path) only ret/calls and jumps into FDE-covered functions die;
// anything else leaving the window escapes.
enum class Edge { Next, Dies, Escapes };

bool coveredContains(
    const std::vector<std::pair<std::size_t, std::size_t>>& covered,
    std::size_t t) {
    std::size_t lo = 0, hi = covered.size();
    while (lo < hi) {
        const std::size_t m = lo + (hi - lo) / 2;
        if (covered[m].first <= t)
            lo = m + 1;
        else
            hi = m;
    }
    return lo > 0 && covered[lo - 1].second > t;
}

Edge succEdge(const std::uint32_t* win, std::size_t n, std::size_t i,
              std::vector<std::size_t>& out, bool complete,
              const std::vector<std::pair<std::size_t, std::size_t>>* covered) {
    const std::uint32_t w = win[i];
    const unsigned b = w >> 24;
    auto target = [&](long t) {
        if (t >= 0 && static_cast<std::size_t>(t) < n) {
            out.push_back(static_cast<std::size_t>(t));
            return Edge::Next;
        }
        if (complete) return Edge::Dies;
        if (covered != nullptr && t >= 0 &&
            coveredContains(*covered, static_cast<std::size_t>(t)))
            return Edge::Dies;  // tail-call into a known function
        return Edge::Escapes;
    };
    if (b == 0xD6) {
        // ret dies everywhere; blr is a call (scratch dies per NDK
        // convention); br/eret jump unknown: tail-call dies in a whole
        // function, but mid-gap they may land in unrenamed code.
        if ((w & 0xFFFFFC1Fu) == 0xD65F0000u) return Edge::Dies;  // ret
        if (((w >> 16) & 0xFF) == 0x3F) return Edge::Dies;    // blr(+auth)
        if (((w >> 5) & 31) == 30) return Edge::Dies;  // br x30: return
        return complete ? Edge::Dies : Edge::Escapes;  // br/eret
    }
    if ((b & 0xFC) == 0x94) return Edge::Dies;  // bl: scratch dies at call
    if ((b & 0xFC) == 0x14) {
        const std::int32_t imm =
            static_cast<std::int32_t>((w & 0x03FFFFFF) << 6) >> 4;
        return target(static_cast<long>(i) + imm / 4);
    }
    if (b == 0x54 || (b & 0x7F) == 0x34 || (b & 0x7F) == 0x35 ||
        (b & 0x7E) == 0x36) {
        std::int32_t off = 0;
        if (b == 0x54)
            off = static_cast<std::int32_t>(((w >> 5) & 0x7FFFF) << 13) >> 11;
        else if ((b & 0x7E) == 0x36)
            off = static_cast<std::int32_t>(((w >> 5) & 0x3FFF) << 18) >> 16;
        else
            off = static_cast<std::int32_t>(((w >> 5) & 0x7FFFF) << 13) >> 11;
        Edge e = target(static_cast<long>(i) + off / 4);
        if (e == Edge::Escapes) return Edge::Escapes;
        return target(static_cast<long>(i) + 1);
    }
    if (!decode(w).known) {
        // Every branch encoding (direct/indirect/exception) decodes, so an
        // unrecognized word falls through; x18-shaped may hide a lane.
        const Touch t = touch18(w);
        if (t.use) return Edge::Escapes;
    }
    return target(static_cast<long>(i) + 1);
}

// Forward exit liveness: the value live after word d (absolute index, inside
// [rs,re)) dies on every path iff no unrenamed use can observe it. Words in
// [rs,re) are renamed (uses continue, defs kill); ret/calls kill per NDK
// convention (caller-saved scratch); anything else leaving the window kills
// the rewrite, not the value. Bounded: exhaustion is an escape.
bool trailingDies(const std::uint32_t* win, std::size_t n, std::size_t rs,
                  std::size_t re, std::size_t d, bool complete,
                  const std::vector<std::pair<std::size_t, std::size_t>>*
                      covered) {
    std::vector<char> seen(n, 0);
    std::vector<std::size_t> wl;
    {
        std::vector<std::size_t> first;
        if (succEdge(win, n, d, first, complete, covered) == Edge::Escapes)
            return false;
        wl = std::move(first);
    }
    std::size_t visits = 0;
    while (!wl.empty()) {
        const std::size_t i = wl.back();
        wl.pop_back();
        if (i >= n || seen[i]) continue;
        seen[i] = 1;
        if (++visits > 2048) return false;
        const Touch t = touch18(win[i]);
        if (t.use && (i < rs || i >= re)) return false;  // unrenamed observer
        // Unshaped unknowns fall through (all branch classes decode); shaped
        // ones set t.use above. In-range words are pre-checked, so an
        // in-range use reads the renamed value and stays live.
        if (t.def) continue;  // redefined: this path carries a new value
        std::vector<std::size_t> nx;
        if (succEdge(win, n, i, nx, complete, covered) == Edge::Escapes)
            return false;
        for (std::size_t s : nx) {
            if (!seen[s]) wl.push_back(s);
        }
    }
    return true;
}

// True when control can leave the window at word i other than through a
// return or a call: a direct branch to an address outside it, an indirect
// jump, or a fall-through off the end. Register values at such an exit are
// consumed by code this pass cannot see.
bool exitsWindow(const std::uint32_t* code, std::size_t n, std::size_t i) {
    const std::uint32_t w = code[i];
    const unsigned b = w >> 24;
    auto outside = [&](long t) { return t < 0 || static_cast<std::size_t>(t) >= n; };
    if (b == 0xD6) {
        if ((w & 0xFFFFFC1Fu) == 0xD65F0000u) return false;  // ret
        if (((w >> 16) & 0xFF) == 0x3F) return false;        // blr: a call
        return ((w >> 5) & 31) != 30;                        // br x30 returns
    }
    if ((b & 0xFC) == 0x94) return false;  // bl
    if ((b & 0xFC) == 0x14) {
        const std::int32_t imm = static_cast<std::int32_t>((w & 0x03FFFFFF) << 6) >> 4;
        return outside(static_cast<long>(i) + imm / 4);
    }
    if (b == 0x54 || (b & 0x7F) == 0x34 || (b & 0x7F) == 0x35 || (b & 0x7E) == 0x36) {
        std::int32_t off = 0;
        if ((b & 0x7E) == 0x36)
            off = static_cast<std::int32_t>(((w >> 5) & 0x3FFF) << 18) >> 16;
        else
            off = static_cast<std::int32_t>(((w >> 5) & 0x7FFFF) << 13) >> 11;
        return outside(static_cast<long>(i) + off / 4) || i + 1 >= n;
    }
    return i + 1 >= n;
}

// Returns renamed sites, zero when no rewrite is needed, or -1 to skip
// (reason stored in why when provided).
long rewriteRange(std::uint32_t* code, std::size_t nwords, X18Stats& st,
                  const char** why = nullptr,
                  const std::uint32_t* full = nullptr, std::size_t absStart = 0,
                  std::size_t fullN = 0, bool complete = true,
                  const std::vector<std::pair<std::size_t, std::size_t>>*
                      covered = nullptr,
                  std::size_t* dataAt = nullptr) {
    if (nwords == 0) return 0;
    // Reachability: literal pools sit after unconditional control flow and
    // must never be patched as code. Mark from entry following branches.
    std::vector<char> live(nwords, 0);
    {
        std::vector<std::size_t> stack;
        stack.push_back(0);
        while (!stack.empty()) {
            const std::size_t i = stack.back();
            stack.pop_back();
            if (i >= nwords || live[i]) continue;
            live[i] = 1;
            const std::uint32_t w = code[i];
            const unsigned b = w >> 24;
            auto push = [&](std::size_t j) {
                if (j < nwords && !live[j]) stack.push_back(j);
            };
            if (b == 0xD6) {
                // br/ret/eret end flow; blr returns (bits[23:16] == 0x3F).
                if (((w >> 16) & 0xFF) == 0x3F) {
                    push(i + 1);
                }
                continue;
            }
            if ((b & 0xFC) == 0x14 || (b & 0xFC) == 0x94) {
                if ((b & 0xFC) == 0x14) {
                    // b: direct target only.
                    std::int32_t imm =
                        static_cast<std::int32_t>((w & 0x03FFFFFF) << 6) >> 4;
                    const long t = static_cast<long>(i) + imm / 4;
                    if (t >= 0) {
                        push(static_cast<std::size_t>(t));
                    }
                } else {
                    push(i + 1);  // bl returns
                }
                continue;
            }
            if (b == 0x54 || (b & 0x7F) == 0x34 || (b & 0x7F) == 0x35 ||
                (b & 0x7E) == 0x36) {
                // Conditional: target + fallthrough.
                std::int32_t off = 0;
                if (b == 0x54)
                    off = static_cast<std::int32_t>(((w >> 5) & 0x7FFFF) << 13) >> 11;
                else if ((b & 0x7E) == 0x36)
                    off = static_cast<std::int32_t>(((w >> 5) & 0x3FFF) << 18) >> 16;
                else
                    off = static_cast<std::int32_t>(((w >> 5) & 0x7FFFF) << 13) >> 11;
                const long t = static_cast<long>(i) + off / 4;
                if (t >= 0) {
                    push(static_cast<std::size_t>(t));
                }
                push(i + 1);
                continue;
            }
            push(i + 1);  // straight-line (unknowns have no control flow)
        }
    }
    // Pass 1: decode everything, collecting refs (pos + define/use),
    // calls, mem traffic, and unknowns.
    struct Ref {
        std::size_t idx;
        unsigned pos;
        bool isDef;
    };
    std::vector<Ref> refs;
    std::vector<std::size_t> calls;
    std::uint32_t used = 0;
    std::vector<std::uint32_t> words(code, code + nwords);
    static int traceBlock = -1;
    if (traceBlock < 0) {
        const char* v = std::getenv("KUDROID_X18_TRACE");
        traceBlock = (v != nullptr && v[0] == '1') ? 1 : 0;
    }
    for (std::size_t i = 0; i < nwords; ++i) {
        // Unreachable words are data (literal pools), not code: a word that
        // really touches x18 aborts the rename (it may be code entered from
        // outside); anything else cannot affect x18 flow and is ignored.
        // Decode-aware: crude slot scans mistake offset bits for registers.
        if (!live[i]) {
            const Touch dt = touch18(words[i]);
            if (dt.use || dt.def) {
                ++st.skippedRange;
                if (why) *why = "data";
                if (dataAt) *dataAt = i;
                if (traceBlock)
                    std::fprintf(stderr, "[KuDroidELF] x18 block +%zx\n", i * 4);
                return -1;
            }
            continue;
        }
        const Decoded d = decode(words[i]);
        used |= d.used;
        if (!d.known && maybeX18(words[i])) {
            ++st.skippedUnknown;
            if (why) *why = "unknown";
            if (traceBlock)
                std::fprintf(stderr, "[KuDroidELF] x18 unknown word %08x +%zx\n", words[i],
                             i * 4);
            return -1;
        }
        for (unsigned k = 0; k < d.npatch; ++k) {
            if (((words[i] >> d.at[k]) & 31u) == kX18)
                refs.push_back({i, d.at[k], (d.defmask & (1u << k)) != 0});
        }
        for (unsigned k = 0; k < d.nuse; ++k) {
            const unsigned pos = d.useonly[k];
            if (((words[i] >> pos) & 31) == kX18) {
                // Opaque slot holding x18: cannot rename, cannot ignore.
                ++st.skippedUnknown;
                if (why) *why = "opaque";
                return -1;
            }
        }
        if (hasCall(words[i])) calls.push_back(i);
    }
    if ((used & (1u << kX18)) == 0) return 0;  // x18-free: nothing to do
    // Allocate one register for each value connected by control-flow edges.
    std::vector<std::vector<std::size_t>> next(nwords), previous(nwords);
    std::vector<RegTouch> touches(nwords);
    std::vector<Touch> virtualTouch(nwords);
    long lastX18 = -1;
    for (std::size_t i = 0; i < nwords; ++i) {
        if (!live[i]) continue;
        touches[i] = regTouch(words[i]);
        virtualTouch[i] = touch18(words[i]);
        if (virtualTouch[i].use || virtualTouch[i].def) lastX18 = static_cast<long>(i);
        if (hasCall(words[i])) {
            // Preserve x0..x7 argument registers and x8 indirect-result pointer.
            touches[i].uses |= 0x1FFu;
            touches[i].defs |= 0x4007FFFFu;
            if (i + 1 < nwords && live[i + 1]) next[i].push_back(i + 1);
        } else {
            if ((words[i] & 0xFFFFFC1Fu) == 0xD65F0000u) touches[i].uses |= 3u;
            // Whatever the code past a window exit reads is live here: the
            // argument registers for a tail call out of a whole function,
            // anything at all when the window is only a slice of one.
            //
            // A tail call also hands the callee this function's return address, and
            // x8 may carry its indirect-result pointer: x30 and x8 are live there.
            // Without x30 the allocator's last resort could park a value in it and
            // the callee would return into that value.
            if (exitsWindow(words.data(), nwords, i))
                touches[i].uses |= complete ? (0x1FFu | (1u << 30)) : 0x7FFFFFFFu;
            succEdge(words.data(), nwords, i, next[i], complete, nullptr);
        }
        for (std::size_t j : next[i]) previous[j].push_back(i);
    }
    if (lastX18 >= 0) {
        const std::uint32_t* win = full != nullptr ? full : code;
        const std::size_t wn = full != nullptr ? fullN : nwords;
        const std::size_t rs = full != nullptr ? absStart : 0;
        if (!trailingDies(win, wn, rs, rs + nwords,
                          rs + static_cast<std::size_t>(lastX18), complete, covered)) {
            ++st.skippedNoReg;
            if (why) *why = "liveout";
            return -1;
        }
    }

    std::vector<std::uint32_t> in(nwords), out(nwords);
    std::vector<char> vxIn(nwords), vxOut(nwords), queued(nwords);
    std::vector<std::size_t> work;
    for (std::size_t i = 0; i < nwords; ++i) {
        if (live[i]) { work.push_back(i); queued[i] = 1; }
    }
    while (!work.empty()) {
        const std::size_t i = work.back();
        work.pop_back();
        queued[i] = 0;
        std::uint32_t newOut = 0;
        bool newVxOut = false;
        for (std::size_t j : next[i]) {
            newOut |= in[j];
            newVxOut |= vxIn[j] != 0;
        }
        const std::uint32_t newIn = touches[i].uses | (newOut & ~touches[i].defs);
        const bool newVxIn = virtualTouch[i].use || (newVxOut && !virtualTouch[i].def);
        out[i] = newOut;
        vxOut[i] = newVxOut;
        if (newIn == in[i] && newVxIn == (vxIn[i] != 0)) continue;
        in[i] = newIn;
        vxIn[i] = newVxIn;
        for (std::size_t j : previous[i]) {
            if (!queued[j]) { work.push_back(j); queued[j] = 1; }
        }
    }
    if (vxIn[0]) {
        ++st.skippedNoReg;
        if (why) *why = "livein";
        return -1;
    }
    for (std::size_t i : calls) {
        if (vxIn[i] && vxOut[i]) {
            ++st.skippedNoReg;
            if (why) *why = "callspan";
            return -1;
        }
    }

    // Before/after states merge at joins and across read-modify-write operands.
    std::vector<std::size_t> parent(nwords * 2);
    for (std::size_t i = 0; i < parent.size(); ++i) parent[i] = i;
    auto root = [&](std::size_t i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    };
    auto join = [&](std::size_t a, std::size_t b) {
        parent[root(a)] = root(b);
    };
    for (std::size_t i = 0; i < nwords; ++i) {
        if (!live[i]) continue;
        const Touch& t = virtualTouch[i];
        if ((vxIn[i] && vxOut[i] && !t.def) || (t.use && t.def)) join(2 * i, 2 * i + 1);
        if (vxOut[i]) {
            for (std::size_t j : next[i]) {
                if (vxIn[j]) join(2 * i + 1, 2 * j);
            }
        }
    }
    std::vector<std::uint32_t> busy(nwords * 2);
    std::vector<unsigned> replacement(nwords * 2, 31);
    for (std::size_t i = 0; i < nwords; ++i) {
        if (!live[i]) continue;
        const std::uint32_t touched = decode(words[i]).used | in[i] | out[i];
        if (vxIn[i] || virtualTouch[i].use) busy[root(2 * i)] |= touched;
        if (vxOut[i] || virtualTouch[i].def) busy[root(2 * i + 1)] |= touched;
    }
    std::vector<std::uint8_t> spanSub(nwords, 0xFFu);
    for (const Ref& r : refs) {
        if (((words[r.idx] >> r.pos) & 31) != kX18) continue;
        const std::size_t group = root(2 * r.idx + (r.isDef ? 1 : 0));
        unsigned& sub = replacement[group];
        if (sub == 31) sub = pickFreeReg(busy[group]);
        if (sub == 31) {
            ++st.skippedNoReg;
            if (why) *why = "noreg";
            return -1;
        }
        spanSub[r.idx] = static_cast<std::uint8_t>(sub);
    }
    // Pass 2: patch every recorded field holding 18 (reachable code only).
    long sites = 0;
    for (std::size_t i = 0; i < nwords; ++i) {
        if (!live[i]) continue;
        const std::uint8_t sub = spanSub[i];
        if (sub == 0xFFu) continue;  // no x18 span covers this word
        const Decoded d = decode(words[i]);
        std::uint32_t w = words[i];
        for (unsigned k = 0; k < d.npatch; ++k) {
            const unsigned pos = d.at[k];
            if (((w >> pos) & 31) == kX18) {
                w = (w & ~(31u << pos)) | (sub << pos);
                ++sites;
            }
        }
        code[i] = w;
    }
    return sites;
}

// Collect only reachable instruction sites; executable segments also contain data.
void collectVirtualSites(const std::uint32_t* code, std::size_t nwords,
                         std::size_t imageOffset, std::vector<std::size_t>& sites) {
    std::vector<char> seen(nwords);
    std::vector<std::size_t> work{0};
    std::vector<std::size_t> collected;
    bool computedBranch = false;

    // Returns false when the function cannot be stubbed at all: a virtual x18 lives
    // only in the thread slot, so a function is either stubbed completely or not.
    static const bool traceVirtual = [] {
        const char* v = std::getenv("KUDROID_X18_TRACE");
        return v != nullptr && v[0] == '1';
    }();
    auto fail = [&](std::size_t i, const char* why) {
        if (traceVirtual)
            std::fprintf(stderr, "[KuDroidELF] x18 virtual abort %s word=%08x at=%zx\n", why,
                         code[i], imageOffset + i * 4);
        return false;
    };
    auto consider = [&](std::size_t i) {
        const Decoded d = decode(code[i]);
        bool patchable = false;
        for (unsigned k = 0; k < d.npatch; ++k) {
            patchable |= ((code[i] >> d.at[k]) & 31u) == kX18;
        }
        if (!d.known && maybeX18(code[i])) return fail(i, "unknown");
        for (unsigned k = 0; k < d.nuse; ++k) {
            if (((code[i] >> d.useonly[k]) & 31u) == kX18) return fail(i, "opaque");
        }
        if (patchable) {
            // Calls and stack writeback need more than a single-instruction stub.
            // `br x18` has its own stub (load the virtual value, jump); every other
            // branch through the register is a call or authenticated form.
            const bool plainBrX18 = (code[i] & 0xFFFFFC1Fu) == 0xD61F0000u &&
                                    ((code[i] >> 5) & 31u) == kX18;
            if (!plainBrX18 && ((code[i] >> 24) == 0xD6 || (code[i] >> 24) == 0xD7))
                return fail(i, "branch");
            const unsigned rn = (code[i] >> 5) & 31u;
            const unsigned rd = code[i] & 31u;
            const unsigned b = code[i] >> 24;
            if (rd == 31 && (b == 0x91 || b == 0xD1 || b == 0x8B || b == 0xCB)) return fail(i, "sp-arith");
            if (rn == 31 && (b & 0x3B) == 0x38 && !(code[i] & (1u << 21))) {
                const int offset = static_cast<std::int32_t>(code[i] << 11) >> 23;
                if (((code[i] >> 10) & 3u) != 0 || offset < 0) return fail(i, "sp-writeback");
            }
            if (rn == 31 && (b & 0x3E) == 0x28) {
                const int imm7 = static_cast<std::int32_t>((code[i] >> 15) << 25) >> 25;
                if (((code[i] >> 23) & 3u) != 2 || (code[i] & (1u << 21)) || imm7 < 0) return fail(i, "sp-pair");
            }
            if (rn == 31 && ((b & 0xBF) == 0x0C || (b & 0xBF) == 0x0D)) return fail(i, "sp-simd");
            collected.push_back(imageOffset + i * 4);
        }
        return true;
    };

    while (!work.empty()) {
        const std::size_t i = work.back();
        work.pop_back();
        if (i >= nwords || seen[i]) continue;
        seen[i] = 1;
        if (!consider(i)) return;
        // A jump through a register (switch table) reaches blocks no direct edge
        // names; those blocks read the same virtual x18 and need the same stubs.
        if ((code[i] & 0xFFFFFC1Fu) == 0xD61F0000u && ((code[i] >> 5) & 31u) != 30u) {
            computedBranch = true;
        }
        if (hasCall(code[i])) {
            if (i + 1 < nwords) work.push_back(i + 1);
        } else {
            std::vector<std::size_t> successors;
            succEdge(code, nwords, i, successors, true, nullptr);
            work.insert(work.end(), successors.begin(), successors.end());
        }
    }
    if (computedBranch) {
        // Switch tables live in read-only data, not in the text, so every word left
        // over here is an unreachable-by-edge instruction of this function. Any that
        // touches x18 must be stubbed too; one that cannot be aborts the function.
        for (std::size_t i = 0; i < nwords; ++i) {
            if (seen[i]) continue;
            const Touch t = touch18(code[i]);
            if (!t.use && !t.def) continue;
            if (!consider(i)) return;
        }
    }
    sites.insert(sites.end(), collected.begin(), collected.end());
}

