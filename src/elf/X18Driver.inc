bool elf_x18_enabled() {
    static int enabled = -1;
    if (enabled < 0) {
        const char* v = std::getenv("KUDROID_X18_REWRITE");
        enabled = (v != nullptr && v[0] == '0') ? 0 : 1;
        if (!enabled) {
            std::fprintf(stderr, "[KuDroidELF] x18 rewrite disabled by env\n");
        }
    }
    return enabled != 0;
}

X18Stats elf_x18_rewrite(const void* base, std::uint64_t minVaddr,
                         const std::vector<ElfLoader::Segment>& segments,
                         const std::uint8_t* fileData, std::size_t fileSize,
                         const void* execBase) {
    X18Stats st;
    if (!elf_x18_enabled() || base == nullptr || fileData == nullptr || fileSize < 64) {
        return st;
    }
    // Locate .eh_frame through section headers (file view).
    std::uint64_t shoff = 0;
    std::uint16_t shentsize = 0, shnum = 0, shstrndx = 0;
    std::memcpy(&shoff, fileData + 0x28, 8);
    std::memcpy(&shentsize, fileData + 0x3A, 2);
    std::memcpy(&shnum, fileData + 0x3C, 2);
    std::memcpy(&shstrndx, fileData + 0x3E, 2);
    const std::uint8_t* ehMap = nullptr;
    std::size_t ehLen = 0;
    if (shoff != 0 && shentsize >= 64 && shnum > 0 && shstrndx < shnum &&
        shoff + static_cast<std::uint64_t>(shnum) * shentsize <= fileSize) {
        const std::uint8_t* s = fileData + shoff + shstrndx * shentsize;
        std::uint64_t so = 0, ss = 0;
        std::memcpy(&so, s + 24, 8);
        std::memcpy(&ss, s + 32, 8);
        if (so <= fileSize && ss <= fileSize - so && ss > 0) {
            const char* shstr = reinterpret_cast<const char*>(fileData + so);
            for (std::uint16_t i = 0; i < shnum; ++i) {
                const std::uint8_t* e = fileData + shoff + i * shentsize;
                std::uint32_t name = 0;
                std::uint64_t addr = 0, size = 0;
                std::memcpy(&name, e + 0, 4);
                std::memcpy(&addr, e + 16, 8);
                std::memcpy(&size, e + 32, 8);
                if (name >= ss) continue;
                if (std::strcmp(shstr + name, ".eh_frame") == 0 && size > 16 &&
                    addr >= minVaddr) {
                    ehMap = static_cast<const std::uint8_t*>(base) + (addr - minVaddr);
                    ehLen = static_cast<std::size_t>(size);
                    break;
                }
            }
        }
    }
    if (ehMap == nullptr || ehLen == 0) return st;
    std::vector<x18::FdeRange> ranges;
    x18::walkEhFrame(ehMap, ehLen, ranges);
    const std::uint8_t* img = static_cast<const std::uint8_t*>(base);
    const std::uint64_t imgAddr = reinterpret_cast<std::uint64_t>(img);
    const auto* execImg = execBase != nullptr ? static_cast<const std::uint8_t*>(execBase) : img;
    // Executable sections (SHF_EXECINSTR), in file vaddr coordinates. .rodata and
    // .eh_frame often share the RX segment but are data.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> execSpans;
    if (shoff != 0 && shentsize >= 64 && shnum > 0 &&
        shoff + static_cast<std::uint64_t>(shnum) * shentsize <= fileSize) {
        for (std::uint16_t i = 0; i < shnum; ++i) {
            const std::uint8_t* e = fileData + shoff + i * shentsize;
            std::uint32_t type = 0;
            std::uint64_t flags = 0, addr = 0, size = 0;
            std::memcpy(&type, e + 4, 4);
            std::memcpy(&flags, e + 8, 8);
            std::memcpy(&addr, e + 16, 8);
            std::memcpy(&size, e + 32, 8);
            if (type == 8 /* SHT_NOBITS */ || (flags & 4) == 0 || size == 0) continue;
            execSpans.emplace_back(addr, addr + size);
        }
    }
    std::vector<std::size_t> virtualSites;
    (void)minVaddr;  // addressing is done in runtime coordinates throughout
    for (const auto& r : ranges) {
        if (r.end <= r.start || r.start < imgAddr) {
            ++st.skippedRange;
            continue;
        }
        if (r.personality) {
            ++st.skippedEh;
            static const bool traceEh = [] {
                const char* v = std::getenv("KUDROID_X18_TRACE");
                return v != nullptr && v[0] == '1';
            }();
            if (traceEh) {
                std::fprintf(stderr, "[KuDroidELF] x18 eh %llx-%llx\n",
                             static_cast<unsigned long long>(r.start - imgAddr),
                             static_cast<unsigned long long>(r.end - imgAddr));
            }
            continue;
        }
        // Clip to an EXEC segment (runtime coordinates throughout).
        const std::uint8_t* segBase = nullptr;
        std::size_t segLen = 0;
        for (const auto& seg : segments) {
            if ((seg.flags & 1) == 0) continue;
            const std::uint64_t s0 = imgAddr + (seg.vaddr - minVaddr);
            const std::uint64_t s1 = s0 + seg.filesz;
            if (r.start >= s0 && r.end <= s1) {
                segBase = img + (seg.vaddr - minVaddr);
                segLen = static_cast<std::size_t>(seg.filesz);
                break;
            }
        }
        if (segBase == nullptr) {
            ++st.skippedRange;
            continue;
        }
        const std::size_t segOff =
            static_cast<std::size_t>(r.start - (imgAddr + (segBase - img)));
        const std::size_t len = static_cast<std::size_t>(r.end - r.start);
        if (segOff % 4 != 0 || len % 4 != 0 || segOff + len > segLen) {
            ++st.skippedRange;
            continue;
        }
        ++st.functions;
        const long sites = x18::rewriteRange(
            reinterpret_cast<std::uint32_t*>(const_cast<std::uint8_t*>(segBase) + segOff),
            len / 4, st);
        if (sites > 0) {
            ++st.rewritten;
            st.sites += static_cast<std::uint64_t>(sites);
        } else if (sites < 0) {
            x18::collectVirtualSites(reinterpret_cast<const std::uint32_t*>(segBase + segOff),
                                     len / 4, static_cast<std::size_t>(r.start - imgAddr), virtualSites);
        }
        static int traceOn = -1;
        if (traceOn < 0) {
            const char* v = std::getenv("KUDROID_X18_TRACE");
            traceOn = (v != nullptr && v[0] == '1') ? 1 : 0;
        }
        if (traceOn) {
            // File offset for offline inspection with objdump.
            const std::size_t fileOff =
                static_cast<std::size_t>(segBase - img) + segOff;
            if (sites > 0) {
                std::fprintf(stderr, "[KuDroidELF] x18 range %llx sites=%ld @%zx\n",
                             (unsigned long long)r.start, sites, fileOff);
                continue;
            }
            X18Stats dummy;
            const char* why = "";
            x18::rewriteRange(
                reinterpret_cast<std::uint32_t*>(const_cast<std::uint8_t*>(segBase) +
                                                 segOff),
                len / 4, dummy, &why);
            std::fprintf(stderr, "[KuDroidELF] x18 range %llx skip=%s @%zx\n",
                         (unsigned long long)r.start, why, fileOff);
        }
    }
    // Gap pass: FDE-less code (hand-tuned DSP without unwind tables) gets
    // entries from prologue shapes, ret-fallthrough, and computed targets.
    // Each chunk is likeness-gated (pools fail it) and span-validated.
    for (const auto& seg : segments) {
        if ((seg.flags & 1) == 0) continue;
        const std::uint64_t s0 = imgAddr + (seg.vaddr - minVaddr);
        const std::size_t nwords = static_cast<std::size_t>(seg.filesz) / 4;
        std::uint32_t* words = reinterpret_cast<std::uint32_t*>(
            const_cast<std::uint8_t*>(img) + (seg.vaddr - minVaddr));
        // Covered intervals from the FDE pass above, converted to word
        // indices (ranges are byte addresses).
        std::vector<std::pair<std::size_t, std::size_t>> covered;
        for (const auto& r : ranges) {
            if (r.end <= r.start) continue;
            if (r.start >= s0 && r.end <= s0 + seg.filesz) {
                covered.emplace_back(static_cast<std::size_t>(r.start - s0) / 4,
                                     static_cast<std::size_t>(r.end - s0 + 3) / 4);
            }
        }
        std::sort(covered.begin(), covered.end());
        {
            std::size_t mx = 0;
            for (const auto& c : covered) mx = std::max(mx, c.second);
            std::fprintf(stderr, "[KuDroidELF] covered=%zu maxend=%zu nwords=%zu\n",
                         covered.size(), mx, nwords);
        }
        // Walk the segment; each maximal uncovered run is gap-processed.
        std::size_t cur = 0;
        auto processGap = [&](std::size_t gs, std::size_t ge) {
            if (ge <= gs + 4) return;  // need room for code, not noise
            if (ge > nwords || gs >= nwords) {
                std::fprintf(stderr,
                             "[KuDroidELF] gap OOB gs=%zu ge=%zu nwords=%zu "
                             "segv=%llx segfilesz=%zx ranges=%zu\n",
                             gs, ge, nwords, (unsigned long long)seg.vaddr,
                             static_cast<std::size_t>(seg.filesz),
                             ranges.size());
                return;
            }
            // Prologue-delimited ranges: one substitute per function-like
            // range. x18 flows through loops, so splitting by branch would
            // cut live values; the span + exit-liveness rules validate.
            // Also split after terminal control flow (ret/uncond-b/br):
            // what follows is data, a cold block, or a function entered
            // from outside (tail-called code has no prologue spill).
            // Inter-range flow stays sound: the exit-liveness walk follows
            // it and escapes on any unrenamed observer.
            std::vector<std::size_t> splits;
            splits.push_back(gs);
            for (std::size_t i = gs + 1; i < ge; ++i) {
                const std::uint32_t w = words[i];
                if (x18::isEntryWord(w)) {
                    const unsigned b = w >> 24;
                    if (b == 0x90 || b == 0xB0 || b == 0xD0 || b == 0xF0 ||
                        (b & 0xFC) == 0x14)
                        continue;  // adrp/b-thunks are flow, not entries
                    splits.push_back(i);
                    continue;
                }
                const std::uint32_t pw = words[i - 1];
                const unsigned pb = pw >> 24;
                const bool term =
                    (pb == 0xD6 && ((pw >> 16) & 0xFF) != 0x3F) ||  // ret/br
                    ((pb & 0xFC) == 0x14);                          // b
                if (term && i < ge) splits.push_back(i);
            }
            splits.push_back(ge);
            static int traceGap = -1;
            if (traceGap < 0) {
                const char* v = std::getenv("KUDROID_X18_TRACE");
                traceGap = (v != nullptr && v[0] == '1') ? 1 : 0;
            }
            // Chunks are split at prologues and terminal flow, but a leaf routine has
            // no prologue, so a chunk can swallow a second routine that only a call
            // from elsewhere reaches. Its words look unreachable from the chunk start;
            // when one touches x18 the chunk is split after the terminal instruction
            // that precedes it and both halves are retried.
            std::vector<std::pair<std::size_t, std::size_t>> chunks;
            for (std::size_t s2 = splits.size() - 1; s2 > 0; --s2) {
                chunks.emplace_back(splits[s2 - 1], splits[s2]);
            }
            while (!chunks.empty()) {
                const std::size_t cs = chunks.back().first;
                const std::size_t ce = chunks.back().second;
                chunks.pop_back();
                if (ce <= cs + 1) continue;
                if (!x18::looksLikeCode(words + cs, ce - cs)) {
                    ++st.skippedRange;
                    continue;
                }
                const char* why0 = "";
                std::size_t dataAt = static_cast<std::size_t>(-1);
                X18Stats attempt = st;
                const long sites = x18::rewriteRange(
                    words + cs, ce - cs, attempt, &why0, words + gs, cs - gs,
                    ge - gs, false, &covered, &dataAt);
                if (sites <= 0 && dataAt != static_cast<std::size_t>(-1) && dataAt > 0) {
                    std::size_t cut = 0;
                    for (std::size_t i = dataAt; i > 0; --i) {
                        const std::uint32_t pw = words[cs + i - 1];
                        const unsigned pb = pw >> 24;
                        if ((pb == 0xD6 && ((pw >> 16) & 0xFF) != 0x3F) || (pb & 0xFC) == 0x14) {
                            cut = i;
                            break;
                        }
                    }
                    if (cut > 0 && cut < ce - cs) {
                        chunks.emplace_back(cs + cut, ce);
                        chunks.emplace_back(cs, cs + cut);
                        continue;
                    }
                }
                st = attempt;
                ++st.functions;
                if (sites > 0) {
                    ++st.rewritten;
                    st.sites += static_cast<std::uint64_t>(sites);
                } else if (sites < 0) {
                    x18::collectVirtualSites(words + cs, ce - cs,
                        static_cast<std::size_t>(seg.vaddr - minVaddr) + cs * 4, virtualSites);
                }
                if (traceGap) {
                    const std::size_t fileOff = seg.offset + (cs * 4);
                    if (sites > 0) {
                        std::fprintf(stderr, "[KuDroidELF] x18 gap %zx sites=%ld\n",
                                     fileOff, sites);
                    } else {
                        std::fprintf(stderr, "[KuDroidELF] x18 gap %zx skip=%s\n",
                                     fileOff, why0);
                    }
                }
            }
        };
        // Gaps are clipped to executable sections; without section headers the
        // whole run is used.
        auto flushGap = [&](std::size_t gs, std::size_t ge) {
            if (execSpans.empty()) {
                processGap(gs, ge);
                return;
            }
            for (const auto& span : execSpans) {
                if (span.second <= seg.vaddr || span.first >= seg.vaddr + seg.filesz) continue;
                const std::uint64_t a = std::max<std::uint64_t>(span.first, seg.vaddr + gs * 4);
                const std::uint64_t e = std::min<std::uint64_t>(span.second, seg.vaddr + ge * 4);
                if (e <= a) continue;
                processGap(static_cast<std::size_t>((a - seg.vaddr + 3) / 4),
                           static_cast<std::size_t>((e - seg.vaddr) / 4));
            }
        };
        for (const auto& c : covered) {
            if (c.first > cur) flushGap(cur, c.first);
            if (c.second > cur) cur = c.second;
        }
        if (cur < nwords) flushGap(cur, nwords);
    }

    // Redirect reachable x18 instructions through thread-local virtual state.
    struct StubPoolHolder {
        ExecMemory::Region region;
        size_t used = 0;
    };
    static std::mutex s_stubMtx;
    std::lock_guard<std::mutex> stubLock(s_stubMtx);
    StubPoolHolder pool;
    std::vector<std::pair<std::uint32_t*, std::uint32_t>> pending;
    auto commitPool = [&] {
        if (pending.empty()) return;
        if (!ExecMemory::Commit(pool.region, pool.region.writeView, pool.used)) {
            ExecMemory::BeginWrite();
            for (const auto& patch : pending) *patch.first = patch.second;
            st.stubbedSites -= pending.size();
        }
        ExecMemory::BeginWrite();
        pending.clear();
    };

    std::sort(virtualSites.begin(), virtualSites.end());
    virtualSites.erase(std::unique(virtualSites.begin(), virtualSites.end()), virtualSites.end());
    for (std::size_t offset : virtualSites) {
        auto* word = reinterpret_cast<std::uint32_t*>(const_cast<std::uint8_t*>(img) + offset);
        const std::uint32_t w = *word;
        const x18::Decoded d = x18::decode(w);
        const std::uint8_t* pcExec = execImg + offset;
        if (pool.region.writeView == nullptr ||
            pool.used + x18::kStubBytes > pool.region.size) {
            commitPool();
            ExecMemory::ReleaseWriteView(pool.region);
            pool.region = ExecMemory::Allocate(64 * 1024, true);
            pool.used = 0;
        }
        if (pool.region.writeView == nullptr) break;
        const std::size_t stubAt = pool.used;
        auto* stubWrite = static_cast<std::uint8_t*>(pool.region.writeView);
        const auto* stubExec = static_cast<const std::uint8_t*>(pool.region.execView);
        ExecMemory::BeginWrite();
        if (x18::emit_x18_stub(w, d, pcExec, stubWrite, stubExec,
                               pool.used, pool.region.size)) {
            pending.emplace_back(word, w);
            *word = x18::e_b(pcExec, stubExec + stubAt);
            ++st.stubbedSites;
        }
    }
    commitPool();
    ExecMemory::ReleaseWriteView(pool.region);

    return st;
}

std::vector<std::pair<std::uint64_t, std::uint64_t>> elf_collect_fde_ranges(
    const void* base, std::uint64_t minVaddr,
    const std::uint8_t* fileData, std::size_t fileSize) {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> out;
    if (base == nullptr || fileData == nullptr || fileSize < 64) return out;
    std::uint64_t shoff = 0;
    std::uint16_t shentsize = 0, shnum = 0, shstrndx = 0;
    std::memcpy(&shoff, fileData + 0x28, 8);
    std::memcpy(&shentsize, fileData + 0x3A, 2);
    std::memcpy(&shnum, fileData + 0x3C, 2);
    std::memcpy(&shstrndx, fileData + 0x3E, 2);
    if (shoff == 0 || shentsize < 64 || shnum == 0 || shstrndx >= shnum ||
        shoff + static_cast<std::uint64_t>(shnum) * shentsize > fileSize) {
        return out;
    }
    const std::uint8_t* s = fileData + shoff + shstrndx * shentsize;
    std::uint64_t so = 0, ss = 0;
    std::memcpy(&so, s + 24, 8);
    std::memcpy(&ss, s + 32, 8);
    if (so > fileSize || ss > fileSize - so || ss == 0) return out;
    const char* shstr = reinterpret_cast<const char*>(fileData + so);
    const std::uint8_t* ehMap = nullptr;
    std::size_t ehLen = 0;
    for (std::uint16_t i = 0; i < shnum; ++i) {
        const std::uint8_t* e = fileData + shoff + i * shentsize;
        std::uint32_t name = 0;
        std::uint64_t addr = 0, size = 0;
        std::memcpy(&name, e + 0, 4);
        std::memcpy(&addr, e + 16, 8);
        std::memcpy(&size, e + 32, 8);
        if (name >= ss) continue;
        if (std::strcmp(shstr + name, ".eh_frame") == 0 && size > 16 && addr >= minVaddr) {
            ehMap = static_cast<const std::uint8_t*>(base) + (addr - minVaddr);
            ehLen = static_cast<std::size_t>(size);
            break;
        }
    }
    if (ehMap == nullptr || ehLen == 0) return out;
    std::vector<x18::FdeRange> ranges;
    x18::walkEhFrame(ehMap, ehLen, ranges);
    const std::uint64_t imgAddr = reinterpret_cast<std::uint64_t>(base);
    out.reserve(ranges.size());
    for (const auto& r : ranges) {
        if (r.end > r.start && r.start >= imgAddr) {
            out.emplace_back(r.start - imgAddr, r.end - imgAddr);
        }
    }
    return out;
}

std::uint64_t elf_x18_get() {
#if defined(__APPLE__) && defined(__aarch64__)
    if (!x18::vx18_init() || x18::g_vx18_off < 0) return 0;
    uintptr_t base;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(base));
    return *reinterpret_cast<const volatile uint64_t*>((base & ~static_cast<uintptr_t>(7)) + static_cast<uintptr_t>(x18::g_vx18_off));
#else
    return x18::g_fallback_vx18;
#endif
}

void elf_x18_set(std::uint64_t val) {
#if defined(__APPLE__) && defined(__aarch64__)
    if (!x18::vx18_init() || x18::g_vx18_off < 0) return;
    uintptr_t base;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(base));
    *reinterpret_cast<volatile uint64_t*>((base & ~static_cast<uintptr_t>(7)) + static_cast<uintptr_t>(x18::g_vx18_off)) = val;
#else
    x18::g_fallback_vx18 = val;
#endif
}

