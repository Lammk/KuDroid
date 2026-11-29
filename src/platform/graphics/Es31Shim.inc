// GLES 3.1 compatibility on a 3.0 driver.






static bool es31_compat_enabled() {
    auto& vfs = VFSPathRemapper::getInstance(false);
    const uint64_t gen = vfs.packageGeneration();
    static std::atomic<uint64_t> cachedGen{0};
    static std::atomic<bool> cachedDecision{false};
    if (__builtin_expect(cachedGen.load(std::memory_order_acquire) == gen, 1)) {
        return cachedDecision.load(std::memory_order_relaxed);
    }
    static std::mutex mutex;
    static std::string decidedFor;
    static std::string decidedRoot;
    std::lock_guard<std::mutex> lock(mutex);
    if (cachedGen.load(std::memory_order_relaxed) == gen) {
        return cachedDecision.load(std::memory_order_relaxed);
    }
    const std::string pkg = vfs.packageName();
    if (pkg.empty()) {
        cachedDecision.store(false, std::memory_order_relaxed);
        cachedGen.store(gen, std::memory_order_release);
        return false;
    }
    const std::string root = vfs.androidRoot();
    if (decidedFor != pkg || decidedRoot != root) {
        decidedFor = pkg;
        decidedRoot = root;
        std::ifstream in(root + "/es31_packages.txt");
        std::stringstream text;
        text << in.rdbuf();
        const bool decision = kudroid::gles31_package_listed(text.str(), pkg);
        cachedDecision.store(decision, std::memory_order_relaxed);
        KLOG(kInfo, "KuDroidGPU", "ES 3.1 compat %s for %s", decision ? "enabled" : "off", pkg.c_str());
    }
    cachedGen.store(gen, std::memory_order_release);
    return cachedDecision.load(std::memory_order_relaxed);
}

namespace {

constexpr unsigned kGlUniformBuffer = 0x8A11;
constexpr unsigned kGlUniformBufferBinding = 0x8A28;
constexpr unsigned kGlMaxUniformBufferBindings = 0x8A2F;
constexpr unsigned kGlMaxUniformBlockSize = 0x8A30;
constexpr unsigned kGlUniformBufferOffsetAlignment = 0x8A34;
constexpr unsigned kGlShaderStorageBuffer = 0x90D2;
constexpr unsigned kGlShaderStorageBufferBinding = 0x90D3;
constexpr unsigned kGlMaxVertexShaderStorageBlocks = 0x90D6;
constexpr unsigned kGlMaxFragmentShaderStorageBlocks = 0x90DA;
constexpr unsigned kGlMaxCombinedShaderStorageBlocks = 0x90DC;
constexpr unsigned kGlMaxShaderStorageBufferBindings = 0x90DD;
constexpr unsigned kGlMaxShaderStorageBlockSize = 0x90DE;
constexpr unsigned kGlShaderStorageBufferOffsetAlignment = 0x90DF;
constexpr unsigned kGlInvalidIndex = 0xFFFFFFFFu;
constexpr unsigned kReservedSsboSlots = 8;

struct Es31ShaderMeta {
    std::vector<kudroid::Es31BufferBinding> ssboBindings;
    std::vector<kudroid::Es31UniformBinding> uboBindings;
    std::vector<kudroid::Es31UniformBinding> samplerBindings;
    bool pendingDelete = false;
};

struct Es31ActiveSsbo {
    std::string blockName;
    unsigned uniformBlockIndex = kGlInvalidIndex;
    unsigned guestBinding = 0;
};

struct Es31ProgramMeta {
    std::vector<unsigned> attachedShaders;
    std::vector<Es31ActiveSsbo> activeSsbos;
    std::vector<unsigned> guestUboToHost;
};

struct Es31ShareGroup {
    std::unordered_map<unsigned, Es31ShaderMeta> shaders;
    std::unordered_map<unsigned, Es31ProgramMeta> programs;
    std::unordered_map<unsigned, size_t> ssboAllocBytes;
};

struct Es31ContextState {
    std::shared_ptr<Es31ShareGroup> group;
    unsigned boundSsbo = 0;
    bool limitsLoaded = false;
    unsigned maxUboBlockBytes = 16384;
    unsigned maxUboBindings = 24;
    unsigned uboOffsetAlignment = 256;
};

std::mutex g_es31StateMutex;
std::unordered_map<void*, Es31ContextState> g_es31Contexts;
std::atomic<bool> g_es31HasAnySsbo{false};

void* es31_current_context() {
    using Fn = void* (*)(void);
    static auto fn = reinterpret_cast<Fn>(get_egl_func("eglGetCurrentContext"));
    return fn ? fn() : nullptr;
}

Es31ContextState& es31_context_locked(void* ctx) {
    auto it = g_es31Contexts.find(ctx);
    if (it == g_es31Contexts.end()) {
        Es31ContextState state;
        state.group = std::make_shared<Es31ShareGroup>();
        it = g_es31Contexts.emplace(ctx, std::move(state)).first;
    }
    return it->second;
}

void es31_query_limits(unsigned* maxBlockBytes, unsigned* maxBindings, unsigned* offsetAlign) {
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        const auto& st = es31_context_locked(ctx);
        if (st.limitsLoaded) {
            if (maxBlockBytes) *maxBlockBytes = st.maxUboBlockBytes;
            if (maxBindings) *maxBindings = st.maxUboBindings;
            if (offsetAlign) *offsetAlign = st.uboOffsetAlignment;
            return;
        }
    }
    using GetInt = void (*)(unsigned, int*);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    int blk = 16384, binds = 24, align = 256;
    if (getInt) {
        getInt(kGlMaxUniformBlockSize, &blk);
        getInt(kGlMaxUniformBufferBindings, &binds);
        getInt(kGlUniformBufferOffsetAlignment, &align);
    }
    const unsigned clampedBlk = static_cast<unsigned>(std::clamp(blk, 16384, 65536));
    const unsigned clampedBinds = static_cast<unsigned>(std::max(binds, 12));
    const unsigned clampedAlign = static_cast<unsigned>(std::max(align, 16));
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& st = es31_context_locked(ctx);
        st.maxUboBlockBytes = clampedBlk;
        st.maxUboBindings = clampedBinds;
        st.uboOffsetAlignment = clampedAlign;
        st.limitsLoaded = true;
    }
    if (maxBlockBytes) *maxBlockBytes = clampedBlk;
    if (maxBindings) *maxBindings = clampedBinds;
    if (offsetAlign) *offsetAlign = clampedAlign;
}

unsigned es31_ssbo_slots_available(unsigned maxUboBindings) {
    return std::min(kReservedSsboSlots, maxUboBindings / 2);
}

unsigned es31_ssbo_ubo_slot(unsigned guestIndex, unsigned maxUboBindings) {
    const unsigned slots = es31_ssbo_slots_available(maxUboBindings);
    if (slots == 0) return 0;
    const unsigned clamped = guestIndex < slots ? guestIndex : (slots - 1);
    return (maxUboBindings - 1) - clamped;
}

bool es31_shader_referenced_locked(const Es31ShareGroup& group, unsigned shader) {
    for (const auto& kv : group.programs) {
        const auto& attached = kv.second.attachedShaders;
        if (std::find(attached.begin(), attached.end(), shader) != attached.end()) return true;
    }
    return false;
}

bool es31_program_ubo_map(unsigned program, std::vector<unsigned>* outGuestToHost) {
    if (!g_es31HasAnySsbo.load(std::memory_order_relaxed) || !es31_compat_enabled()) return false;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    const auto& group = *es31_context_locked(ctx).group;
    auto it = group.programs.find(program);
    if (it == group.programs.end() || it->second.activeSsbos.empty()) return false;
    if (outGuestToHost) *outGuestToHost = it->second.guestUboToHost;
    return true;
}

unsigned es31_guest_to_host_ubo(const std::vector<unsigned>& guestToHost, unsigned guestIndex) {
    return guestIndex < guestToHost.size() ? guestToHost[guestIndex] : kGlInvalidIndex;
}

int es31_host_to_guest_ubo(const std::vector<unsigned>& guestToHost, int hostIndex) {
    if (hostIndex < 0) return -1;
    const unsigned target = static_cast<unsigned>(hostIndex);
    for (size_t i = 0; i < guestToHost.size(); ++i) {
        if (guestToHost[i] == target) return static_cast<int>(i);
    }
    return -1;
}

}  // namespace

static void es31_context_created(void* ctx, void* shareCtx) {
    if (!ctx) return;
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    Es31ContextState state;
    if (shareCtx) {
        auto it = g_es31Contexts.find(shareCtx);
        if (it != g_es31Contexts.end()) state.group = it->second.group;
    }
    if (!state.group) state.group = std::make_shared<Es31ShareGroup>();
    g_es31Contexts[ctx] = std::move(state);
}

static void es31_context_destroyed(void* ctx) {
    if (!ctx) return;
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    g_es31Contexts.erase(ctx);
}

static void es31_shader_attached(unsigned program, unsigned shader) {
    if (!es31_compat_enabled()) return;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    auto& group = *es31_context_locked(ctx).group;
    auto& attached = group.programs[program].attachedShaders;
    if (std::find(attached.begin(), attached.end(), shader) == attached.end()) {
        attached.push_back(shader);
    }
}

static void es31_shader_detached(unsigned program, unsigned shader) {
    if (!es31_compat_enabled()) return;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    auto& group = *es31_context_locked(ctx).group;
    auto pit = group.programs.find(program);
    if (pit != group.programs.end()) {
        auto& attached = pit->second.attachedShaders;
        attached.erase(std::remove(attached.begin(), attached.end(), shader), attached.end());
    }
    auto sit = group.shaders.find(shader);
    if (sit != group.shaders.end() && sit->second.pendingDelete &&
        !es31_shader_referenced_locked(group, shader)) {
        group.shaders.erase(sit);
    }
}

static void es31_shader_deleted(unsigned shader) {
    if (!es31_compat_enabled()) return;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    auto& group = *es31_context_locked(ctx).group;
    auto sit = group.shaders.find(shader);
    if (sit == group.shaders.end()) return;
    if (es31_shader_referenced_locked(group, shader)) {
        sit->second.pendingDelete = true;
    } else {
        group.shaders.erase(sit);
    }
}

static void es31_program_deleted(unsigned program) {
    if (!es31_compat_enabled()) return;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    auto& group = *es31_context_locked(ctx).group;
    auto pit = group.programs.find(program);
    if (pit == group.programs.end()) return;
    std::vector<unsigned> detached = std::move(pit->second.attachedShaders);
    group.programs.erase(pit);
    for (unsigned s : detached) {
        auto sit = group.shaders.find(s);
        if (sit != group.shaders.end() && sit->second.pendingDelete &&
            !es31_shader_referenced_locked(group, s)) {
            group.shaders.erase(sit);
        }
    }
}

static void es31_program_linked(unsigned program) {
    if (!es31_compat_enabled()) return;
    using GetProgIv = void (*)(unsigned, unsigned, int*);
    auto getProgIv = reinterpret_cast<GetProgIv>(GL_FUNC_CACHED("glGetProgramiv"));
    if (!getProgIv) return;
    int linked = 0;
    getProgIv(program, 0x8B82 /* GL_LINK_STATUS */, &linked);
    if (!linked) return;

    std::vector<kudroid::Es31BufferBinding> ssbos;
    std::vector<kudroid::Es31UniformBinding> ubos;
    std::vector<kudroid::Es31UniformBinding> samplers;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& group = *es31_context_locked(ctx).group;
        auto pit = group.programs.find(program);
        if (pit == group.programs.end()) return;
        for (unsigned s : pit->second.attachedShaders) {
            auto sit = group.shaders.find(s);
            if (sit == group.shaders.end()) continue;
            ssbos.insert(ssbos.end(), sit->second.ssboBindings.begin(), sit->second.ssboBindings.end());
            ubos.insert(ubos.end(), sit->second.uboBindings.begin(), sit->second.uboBindings.end());
            samplers.insert(samplers.end(), sit->second.samplerBindings.begin(), sit->second.samplerBindings.end());
        }
        pit->second.activeSsbos.clear();
        pit->second.guestUboToHost.clear();
    }
    if (ssbos.empty() && ubos.empty() && samplers.empty()) return;

    unsigned maxBindings = 24;
    es31_query_limits(nullptr, &maxBindings, nullptr);
    using GetBlockIdx = unsigned (*)(unsigned, const char*);
    using BindBlock = void (*)(unsigned, unsigned, unsigned);
    auto getBlockIdx = reinterpret_cast<GetBlockIdx>(GL_FUNC_CACHED("glGetUniformBlockIndex"));
    auto bindBlock = reinterpret_cast<BindBlock>(GL_FUNC_CACHED("glUniformBlockBinding"));

    std::vector<Es31ActiveSsbo> active;
    if (getBlockIdx && bindBlock) {
        for (const auto& b : ssbos) {
            const unsigned idx = getBlockIdx(program, b.blockName.c_str());
            if (idx == kGlInvalidIndex) continue;
            bool duplicate = false;
            for (const auto& existing : active) {
                if (existing.uniformBlockIndex == idx) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) continue;
            const unsigned slot = es31_ssbo_ubo_slot(b.binding, maxBindings);
            bindBlock(program, idx, slot);
            active.push_back({b.blockName, idx, b.binding});
        }
        for (const auto& u : ubos) {
            const unsigned idx = getBlockIdx(program, u.name.c_str());
            if (idx != kGlInvalidIndex) bindBlock(program, idx, u.binding);
        }
    }

    if (!samplers.empty()) {
        using GetInt = void (*)(unsigned, int*);
        using UseProg = void (*)(unsigned);
        using GetLoc = int (*)(unsigned, const char*);
        using Uniform1i = void (*)(int, int);
        auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
        auto useProg = reinterpret_cast<UseProg>(GL_FUNC_CACHED("glUseProgram"));
        auto getLoc = reinterpret_cast<GetLoc>(GL_FUNC_CACHED("glGetUniformLocation"));
        auto uniform1i = reinterpret_cast<Uniform1i>(GL_FUNC_CACHED("glUniform1i"));
        if (getInt && useProg && getLoc && uniform1i) {
            int prevProg = 0;
            getInt(0x8B8D /* GL_CURRENT_PROGRAM */, &prevProg);
            useProg(program);
            for (const auto& s : samplers) {
                const int loc = getLoc(program, s.name.c_str());
                if (loc >= 0) uniform1i(loc, static_cast<int>(s.binding));
            }
            useProg(static_cast<unsigned>(prevProg));
        }
    }

    if (!active.empty()) {
        int hostBlocks = 0;
        getProgIv(program, 0x8A36 /* GL_ACTIVE_UNIFORM_BLOCKS */, &hostBlocks);
        std::vector<unsigned> guestUboToHost;
        if (hostBlocks > 0) {
            guestUboToHost.reserve(static_cast<size_t>(hostBlocks));
            for (int h = 0; h < hostBlocks; ++h) {
                const unsigned hostIdx = static_cast<unsigned>(h);
                bool isSsbo = false;
                for (const auto& s : active) {
                    if (s.uniformBlockIndex == hostIdx) {
                        isSsbo = true;
                        break;
                    }
                }
                if (!isSsbo) guestUboToHost.push_back(hostIdx);
            }
        }
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& meta = es31_context_locked(ctx).group->programs[program];
        meta.activeSsbos = std::move(active);
        meta.guestUboToHost = std::move(guestUboToHost);
        g_es31HasAnySsbo.store(true, std::memory_order_release);
    }
}

static void es31_filter_program_iv(unsigned program, unsigned pname, int* params) {
    if (!params || pname != 0x8A36 /* GL_ACTIVE_UNIFORM_BLOCKS */) return;
    std::vector<unsigned> map;
    if (es31_program_ubo_map(program, &map)) *params = static_cast<int>(map.size());
}

static unsigned es31_uniform_block_index(unsigned program, unsigned hostIdx) {
    if (hostIdx == kGlInvalidIndex) return kGlInvalidIndex;
    std::vector<unsigned> map;
    if (!es31_program_ubo_map(program, &map)) return hostIdx;
    const int guestIdx = es31_host_to_guest_ubo(map, static_cast<int>(hostIdx));
    return guestIdx >= 0 ? static_cast<unsigned>(guestIdx) : kGlInvalidIndex;
}

static unsigned es31_translate_ubo_index(unsigned program, unsigned guestIdx) {
    std::vector<unsigned> map;
    if (!es31_program_ubo_map(program, &map)) return guestIdx;
    return es31_guest_to_host_ubo(map, guestIdx);
}

static bool es31_bind_ssbo(unsigned target, unsigned buffer) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    g_es31HasAnySsbo.store(true, std::memory_order_release);
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    es31_context_locked(ctx).boundSsbo = buffer;
    return true;
}

static void es31_delete_buffers(int n, const unsigned* buffers) {
    if (!buffers || n <= 0 || !g_es31HasAnySsbo.load(std::memory_order_relaxed) ||
        !es31_compat_enabled()) return;
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    auto& st = es31_context_locked(ctx);
    for (int i = 0; i < n; ++i) {
        if (st.boundSsbo == buffers[i]) st.boundSsbo = 0;
        st.group->ssboAllocBytes.erase(buffers[i]);
    }
}

static bool es31_ssbo_buffer_data(unsigned target, long size, const void* data, unsigned usage) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    unsigned bound = 0;
    unsigned minBytes = 16384;
    bool needLimits = false;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        const auto& st = es31_context_locked(ctx);
        bound = st.boundSsbo;
        if (st.limitsLoaded) minBytes = st.maxUboBlockBytes;
        else needLimits = true;
    }
    if (bound == 0) return true;
    if (needLimits) es31_query_limits(&minBytes, nullptr, nullptr);

    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using BufData = void (*)(unsigned, long, const void*, unsigned);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto bufData = reinterpret_cast<BufData>(GL_FUNC_CACHED("glBufferData"));
    if (!getInt || !bindBuf || !bufData) return true;

    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBuf(kGlUniformBuffer, bound);
    size_t allocBytes = size > 0 ? static_cast<size_t>(size) : 0;
    if (size >= 0 && allocBytes < minBytes) {
        // Pad small SSBO allocations to the UBO declaration size so draws never read short buffers.
        static thread_local std::vector<uint8_t> scratch;
        static thread_local size_t scratchDirtyBytes = 0;
        if (scratch.size() < minBytes) {
            scratch.assign(minBytes, 0);
            scratchDirtyBytes = 0;
        }
        if (data && allocBytes > 0) {
            std::memcpy(scratch.data(), data, allocBytes);
            if (scratchDirtyBytes > allocBytes) {
                std::memset(scratch.data() + allocBytes, 0, scratchDirtyBytes - allocBytes);
            }
            scratchDirtyBytes = allocBytes;
        } else if (scratchDirtyBytes > 0) {
            std::memset(scratch.data(), 0, scratchDirtyBytes);
            scratchDirtyBytes = 0;
        }
        bufData(kGlUniformBuffer, static_cast<long>(minBytes), scratch.data(), usage);
        allocBytes = minBytes;
    } else {
        bufData(kGlUniformBuffer, size, data, usage);
    }
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        es31_context_locked(ctx).group->ssboAllocBytes[bound] = allocBytes;
    }
    return true;
}

static bool es31_ssbo_buffer_sub_data(unsigned target, long offset, long size, const void* data) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    unsigned bound = 0;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        bound = es31_context_locked(ctx).boundSsbo;
    }
    if (bound == 0) return true;
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using BufSub = void (*)(unsigned, long, long, const void*);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto bufSub = reinterpret_cast<BufSub>(GL_FUNC_CACHED("glBufferSubData"));
    if (!getInt || !bindBuf || !bufSub) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBuf(kGlUniformBuffer, bound);
    bufSub(kGlUniformBuffer, offset, size, data);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_ssbo_map_buffer_range(unsigned target, long offset, long length,
                                       unsigned access, void** outPtr) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    *outPtr = nullptr;
    unsigned bound = 0;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        bound = es31_context_locked(ctx).boundSsbo;
    }
    if (bound == 0) return true;
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using MapRange = void* (*)(unsigned, long, long, unsigned);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto mapRange = reinterpret_cast<MapRange>(GL_FUNC_CACHED("glMapBufferRange"));
    if (!getInt || !bindBuf || !mapRange) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBuf(kGlUniformBuffer, bound);
    *outPtr = mapRange(kGlUniformBuffer, offset, length, access);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_ssbo_unmap_buffer(unsigned target, unsigned char* outResult) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    *outResult = 0;
    unsigned bound = 0;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        bound = es31_context_locked(ctx).boundSsbo;
    }
    if (bound == 0) return true;
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using Unmap = unsigned char (*)(unsigned);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto unmap = reinterpret_cast<Unmap>(GL_FUNC_CACHED("glUnmapBuffer"));
    if (!getInt || !bindBuf || !unmap) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBuf(kGlUniformBuffer, bound);
    *outResult = unmap(kGlUniformBuffer);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_ssbo_flush_mapped_range(unsigned target, long offset, long length) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    unsigned bound = 0;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        bound = es31_context_locked(ctx).boundSsbo;
    }
    if (bound == 0) return true;
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using Flush = void (*)(unsigned, long, long);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto flush = reinterpret_cast<Flush>(GL_FUNC_CACHED("glFlushMappedBufferRange"));
    if (!getInt || !bindBuf || !flush) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBuf(kGlUniformBuffer, bound);
    flush(kGlUniformBuffer, offset, length);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_ssbo_bind_buffer_base(unsigned target, unsigned index, unsigned buffer) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    g_es31HasAnySsbo.store(true, std::memory_order_release);
    unsigned maxBindings = 24;
    bool needLimits = false;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& st = es31_context_locked(ctx);
        st.boundSsbo = buffer;
        if (st.limitsLoaded) maxBindings = st.maxUboBindings;
        else needLimits = true;
    }
    if (needLimits) es31_query_limits(nullptr, &maxBindings, nullptr);
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using BindBase = void (*)(unsigned, unsigned, unsigned);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto bindBase = reinterpret_cast<BindBase>(GL_FUNC_CACHED("glBindBufferBase"));
    if (!getInt || !bindBuf || !bindBase) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindBase(kGlUniformBuffer, es31_ssbo_ubo_slot(index, maxBindings), buffer);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_ssbo_bind_buffer_range(unsigned target, unsigned index, unsigned buffer,
                                        long offset, long size) {
    if (target != kGlShaderStorageBuffer || !es31_compat_enabled()) return false;
    g_es31HasAnySsbo.store(true, std::memory_order_release);
    size_t allocBytes = 0;
    unsigned maxBlockBytes = 16384, maxBindings = 24;
    bool needLimits = false;
    void* ctx = es31_current_context();
    {
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& st = es31_context_locked(ctx);
        st.boundSsbo = buffer;
        auto it = st.group->ssboAllocBytes.find(buffer);
        if (it != st.group->ssboAllocBytes.end()) allocBytes = it->second;
        if (st.limitsLoaded) {
            maxBlockBytes = st.maxUboBlockBytes;
            maxBindings = st.maxUboBindings;
        } else {
            needLimits = true;
        }
    }
    if (needLimits) es31_query_limits(&maxBlockBytes, &maxBindings, nullptr);
    long bindSize = size;
    if (offset >= 0 && allocBytes > static_cast<size_t>(offset)) {
        const size_t avail = allocBytes - static_cast<size_t>(offset);
        const size_t want = std::min<size_t>(maxBlockBytes, avail);
        if (bindSize >= 0 && static_cast<size_t>(bindSize) < want) {
            bindSize = static_cast<long>(want);
        }
    }
    using GetInt = void (*)(unsigned, int*);
    using BindBuf = void (*)(unsigned, unsigned);
    using BindRange = void (*)(unsigned, unsigned, unsigned, long, long);
    auto getInt = reinterpret_cast<GetInt>(GL_FUNC_CACHED("glGetIntegerv"));
    auto bindBuf = reinterpret_cast<BindBuf>(GL_FUNC_CACHED("glBindBuffer"));
    auto bindRange = reinterpret_cast<BindRange>(GL_FUNC_CACHED("glBindBufferRange"));
    if (!getInt || !bindBuf || !bindRange) return true;
    int savedUbo = 0;
    getInt(kGlUniformBufferBinding, &savedUbo);
    bindRange(kGlUniformBuffer, es31_ssbo_ubo_slot(index, maxBindings), buffer, offset, bindSize);
    bindBuf(kGlUniformBuffer, static_cast<unsigned>(savedUbo));
    return true;
}

static bool es31_get_integerv(unsigned pname, int* params) {
    if (!params || !es31_compat_enabled()) return false;
    if (pname == 0x8A2E /* GL_MAX_UNIFORM_BUFFER_BINDINGS */) {
        unsigned maxBindings = 24;
        es31_query_limits(nullptr, &maxBindings, nullptr);
        const unsigned reserved = es31_ssbo_slots_available(maxBindings);
        *params = static_cast<int>(maxBindings > reserved ? (maxBindings - reserved) : 1u);
        return true;
    }
    if (pname != kGlShaderStorageBufferBinding) return false;
    // Only answer the current SSBO binding state; do not advertise fake ES 3.1
    // storage-block capability limits that would steer engines into compute paths.
    if (!g_es31HasAnySsbo.load(std::memory_order_relaxed)) {
        *params = 0;
        return true;
    }
    void* ctx = es31_current_context();
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    *params = static_cast<int>(es31_context_locked(ctx).boundSsbo);
    return true;
}

static void es31_reset_state() {
    std::lock_guard<std::mutex> lock(g_es31StateMutex);
    g_es31Contexts.clear();
    g_es31HasAnySsbo.store(false, std::memory_order_release);
}

static void es31_compat_shader(unsigned shader, std::string& source) {
    static std::atomic<unsigned> downgraded{0}, ssboRewritten{0}, unsupported{0};
    unsigned maxBlockBytes = 16384;
    es31_query_limits(&maxBlockBytes, nullptr, nullptr);
    kudroid::Es31DowngradeResult res = kudroid::gles31_downgrade_shader(source, maxBlockBytes);
    switch (res.status) {
        case kudroid::ShaderDowngrade::Downgraded: {
            const unsigned n = downgraded.fetch_add(1, std::memory_order_relaxed) + 1;
            if (!res.ssboBindings.empty()) {
                const unsigned s = ssboRewritten.fetch_add(1, std::memory_order_relaxed) + 1;
                if (s <= 8 || s % 100 == 0) {
                    KLOG(kInfo, "KuDroidGPU",
                         "ES 3.1 compat: shader %u emulated %zu read-only SSBO(s) as UBO (%u so far)",
                         shader, res.ssboBindings.size(), s);
                }
            }
            if (n == 1 || n % 500 == 0)
                KLOG(kInfo, "KuDroidGPU", "ES 3.1 compat: %u shaders rewritten to 300 es", n);
            void* ctx = es31_current_context();
            std::lock_guard<std::mutex> lock(g_es31StateMutex);
            auto& group = *es31_context_locked(ctx).group;
            if (!res.ssboBindings.empty() || !res.uboBindings.empty() || !res.samplerBindings.empty()) {
                Es31ShaderMeta meta;
                meta.ssboBindings = std::move(res.ssboBindings);
                meta.uboBindings = std::move(res.uboBindings);
                meta.samplerBindings = std::move(res.samplerBindings);
                group.shaders[shader] = std::move(meta);
            } else {
                group.shaders.erase(shader);
            }
            break;
        }
        case kudroid::ShaderDowngrade::Unsupported: {
            const unsigned n = unsupported.fetch_add(1, std::memory_order_relaxed) + 1;
            if (n <= 8 || n % 500 == 0)
                KLOG(kInfo, "KuDroidGPU", "ES 3.1 compat: shader %u needs %s, left as is (%u so far)",
                     shader, kudroid::gles31_unsupported_feature(source), n);
            // Preserve bounded shader evidence without changing compilation.
            if (n <= 8 && source.size() <= 65536 && kudroid_current_log_dir) {
                const char* directory = kudroid_current_log_dir();
                if (directory && *directory) {
                    static std::mutex shaderLogMutex;
                    std::lock_guard<std::mutex> lock(shaderLogMutex);
                    std::ofstream out(std::string(directory) + "/gles_unsupported_shaders.log",
                                      std::ios::binary | std::ios::app);
                    if (out) {
                        out << "shader=" << shader << " bytes=" << source.size()
                            << " feature=" << kudroid::gles31_unsupported_feature(source) << '\n';
                        out.write(source.data(), static_cast<std::streamsize>(source.size()));
                        out << "\nend-shader\n";
                    }
                }
            }
            break;
        }
        case kudroid::ShaderDowngrade::NotApplicable:
            break;
    }
}

namespace {

constexpr unsigned kInterfaceUniform = 0x92E1;
constexpr unsigned kInterfaceUniformBlock = 0x92E2;
constexpr unsigned kInterfaceProgramInput = 0x92E3;
constexpr unsigned kInterfaceShaderStorageBlock = 0x92E6;

// The 3.0 queries the interface calls are answered from.
struct Es31Queries {
    void (*programiv)(unsigned, unsigned, int*);
    void (*activeUniform)(unsigned, unsigned, int, int*, int*, unsigned*, char*);
    void (*activeAttrib)(unsigned, unsigned, int, int*, int*, unsigned*, char*);
    void (*uniformsiv)(unsigned, int, const unsigned*, unsigned, int*);
    void (*blockiv)(unsigned, unsigned, unsigned, int*);
    void (*blockName)(unsigned, unsigned, int, int*, char*);
    unsigned (*blockIndex)(unsigned, const char*);
    void (*uniformIndices)(unsigned, int, const char* const*, unsigned*);
    int (*uniformLocation)(unsigned, const char*);
    int (*attribLocation)(unsigned, const char*);
    bool ok;
};

const Es31Queries& es31_queries() {
    static const Es31Queries table = [] {
        Es31Queries t{};
        t.programiv = reinterpret_cast<decltype(t.programiv)>(get_gl_func("glGetProgramiv"));
        t.activeUniform = reinterpret_cast<decltype(t.activeUniform)>(get_gl_func("glGetActiveUniform"));
        t.activeAttrib = reinterpret_cast<decltype(t.activeAttrib)>(get_gl_func("glGetActiveAttrib"));
        t.uniformsiv = reinterpret_cast<decltype(t.uniformsiv)>(get_gl_func("glGetActiveUniformsiv"));
        t.blockiv = reinterpret_cast<decltype(t.blockiv)>(get_gl_func("glGetActiveUniformBlockiv"));
        t.blockName = reinterpret_cast<decltype(t.blockName)>(get_gl_func("glGetActiveUniformBlockName"));
        t.blockIndex = reinterpret_cast<decltype(t.blockIndex)>(get_gl_func("glGetUniformBlockIndex"));
        t.uniformIndices = reinterpret_cast<decltype(t.uniformIndices)>(get_gl_func("glGetUniformIndices"));
        t.uniformLocation = reinterpret_cast<decltype(t.uniformLocation)>(get_gl_func("glGetUniformLocation"));
        t.attribLocation = reinterpret_cast<decltype(t.attribLocation)>(get_gl_func("glGetAttribLocation"));
        t.ok = t.programiv && t.activeUniform && t.activeAttrib && t.uniformsiv && t.blockiv &&
               t.blockName && t.blockIndex && t.uniformIndices && t.uniformLocation && t.attribLocation;
        return t;
    }();
    return table;
}

// The name of a uniform or vertex input by index, empty when the index is invalid.
std::string es31_resource_name(const Es31Queries& q, unsigned program, unsigned iface, unsigned index) {
    int maxLength = 0;
    q.programiv(program, iface == kInterfaceUniform ? 0x8B87 /* ACTIVE_UNIFORM_MAX_LENGTH */
                                                    : 0x8B8A /* ACTIVE_ATTRIBUTE_MAX_LENGTH */, &maxLength);
    if (maxLength <= 0 || maxLength > 4096) return {};
    std::vector<char> name(static_cast<size_t>(maxLength) + 1, '\0');
    int length = 0, size = 0;
    unsigned type = 0;
    if (iface == kInterfaceUniform) q.activeUniform(program, index, maxLength, &length, &size, &type, name.data());
    else q.activeAttrib(program, index, maxLength, &length, &size, &type, name.data());
    return std::string(name.data());
}

}  // namespace

extern "C" void bionic_glGetProgramInterfaceiv(unsigned program, unsigned iface, unsigned pname, int* params) {
    if (!es31_compat_enabled()) {
        using Fn = void (*)(unsigned, unsigned, unsigned, int*);
        if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetProgramInterfaceiv"))) f(program, iface, pname, params);
        return;
    }
    if (!params) return;
    *params = 0;
    const Es31Queries& q = es31_queries();
    if (!q.ok) return;
    const bool count = pname == 0x92F5;      // GL_ACTIVE_RESOURCES
    const bool maxName = pname == 0x92F6;    // GL_MAX_NAME_LENGTH
    if (iface == kInterfaceUniform) {
        if (count) q.programiv(program, 0x8B86, params);
        else if (maxName) q.programiv(program, 0x8B87, params);
    } else if (iface == kInterfaceUniformBlock) {
        std::vector<unsigned> uboMap;
        const bool remapped = es31_program_ubo_map(program, &uboMap);
        int blocks = 0;
        if (remapped) {
            blocks = static_cast<int>(uboMap.size());
        } else {
            q.programiv(program, 0x8A36, &blocks);  // GL_ACTIVE_UNIFORM_BLOCKS
        }
        if (count) *params = blocks;
        else if (maxName) q.programiv(program, 0x8A35, params);
        else if (pname == 0x92F7) {             // GL_MAX_NUM_ACTIVE_VARIABLES
            for (int i = 0; i < blocks; ++i) {
                const unsigned hostIdx = remapped ? uboMap[static_cast<size_t>(i)] : static_cast<unsigned>(i);
                int members = 0;
                q.blockiv(program, hostIdx, 0x8A42, &members);
                if (members > *params) *params = members;
            }
        }
    } else if (iface == kInterfaceProgramInput) {
        if (count) q.programiv(program, 0x8B89, params);
        else if (maxName) q.programiv(program, 0x8B8A, params);
    } else if (iface == kInterfaceShaderStorageBlock) {
        std::vector<Es31ActiveSsbo> active;
        {
            void* ctx = es31_current_context();
            std::lock_guard<std::mutex> lock(g_es31StateMutex);
            const auto& group = *es31_context_locked(ctx).group;
            auto it = group.programs.find(program);
            if (it != group.programs.end()) active = it->second.activeSsbos;
        }
        if (count) *params = static_cast<int>(active.size());
        else if (maxName) {
            int best = 0;
            for (const auto& b : active) {
                const int len = static_cast<int>(b.blockName.size()) + 1;
                if (len > best) best = len;
            }
            *params = best;
        } else if (pname == 0x92F7) {
            for (const auto& b : active) {
                int members = 0;
                q.blockiv(program, b.uniformBlockIndex, 0x8A42, &members);
                if (members > *params) *params = members;
            }
        }
    }
}

extern "C" unsigned bionic_glGetProgramResourceIndex(unsigned program, unsigned iface, const char* name) {
    if (!es31_compat_enabled()) {
        using Fn = unsigned (*)(unsigned, unsigned, const char*);
        auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetProgramResourceIndex"));
        return f ? f(program, iface, name) : 0xFFFFFFFFu;
    }
    const Es31Queries& q = es31_queries();
    if (!name || !q.ok) return 0xFFFFFFFFu;
    if (iface == kInterfaceUniform) {
        unsigned index = 0xFFFFFFFFu;
        q.uniformIndices(program, 1, &name, &index);
        return index;
    }
    if (iface == kInterfaceUniformBlock) return es31_uniform_block_index(program, q.blockIndex(program, name));
    if (iface == kInterfaceProgramInput) {
        int count = 0;
        q.programiv(program, 0x8B89, &count);
        for (int i = 0; i < count; ++i)
            if (es31_resource_name(q, program, iface, static_cast<unsigned>(i)) == name) return static_cast<unsigned>(i);
    }
    if (iface == kInterfaceShaderStorageBlock) {
        void* ctx = es31_current_context();
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        const auto& group = *es31_context_locked(ctx).group;
        auto it = group.programs.find(program);
        if (it != group.programs.end()) {
            const auto& active = it->second.activeSsbos;
            for (size_t i = 0; i < active.size(); ++i) {
                if (active[i].blockName == name) return static_cast<unsigned>(i);
            }
        }
    }
    return 0xFFFFFFFFu;
}

extern "C" int bionic_glGetProgramResourceLocation(unsigned program, unsigned iface, const char* name) {
    if (!es31_compat_enabled()) {
        using Fn = int (*)(unsigned, unsigned, const char*);
        auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetProgramResourceLocation"));
        return f ? f(program, iface, name) : -1;
    }
    const Es31Queries& q = es31_queries();
    if (!name || !q.ok) return -1;
    if (iface == kInterfaceUniform) return q.uniformLocation(program, name);
    if (iface == kInterfaceProgramInput) return q.attribLocation(program, name);
    return -1;
}

extern "C" void bionic_glGetProgramResourceName(unsigned program, unsigned iface, unsigned index, int bufSize,
                                                int* length, char* name) {
    if (!es31_compat_enabled()) {
        using Fn = void (*)(unsigned, unsigned, unsigned, int, int*, char*);
        if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetProgramResourceName")))
            f(program, iface, index, bufSize, length, name);
        return;
    }
    if (length) *length = 0;
    if (name && bufSize > 0) name[0] = '\0';
    const Es31Queries& q = es31_queries();
    if (!q.ok || bufSize <= 0 || !name) return;
    int written = 0;
    if (iface == kInterfaceUniformBlock) {
        const unsigned hostIdx = es31_translate_ubo_index(program, index);
        if (hostIdx == kGlInvalidIndex) return;
        q.blockName(program, hostIdx, bufSize, &written, name);
        if (length) *length = written;
    } else if (iface == kInterfaceUniform || iface == kInterfaceProgramInput) {
        const std::string text = es31_resource_name(q, program, iface, index);
        const int copied = std::min(static_cast<int>(text.size()), bufSize - 1);
        std::memcpy(name, text.data(), static_cast<size_t>(copied));
        name[copied] = '\0';
        if (length) *length = copied;
    } else if (iface == kInterfaceShaderStorageBlock) {
        std::string text;
        {
            void* ctx = es31_current_context();
            std::lock_guard<std::mutex> lock(g_es31StateMutex);
            const auto& group = *es31_context_locked(ctx).group;
            auto it = group.programs.find(program);
            if (it != group.programs.end() && index < it->second.activeSsbos.size()) {
                text = it->second.activeSsbos[index].blockName;
            }
        }
        const int copied = std::min(static_cast<int>(text.size()), bufSize - 1);
        if (copied > 0) std::memcpy(name, text.data(), static_cast<size_t>(copied));
        name[copied] = '\0';
        if (length) *length = copied;
    }
}

extern "C" void bionic_glGetProgramResourceiv(unsigned program, unsigned iface, unsigned index, int propCount,
                                              const unsigned* props, int bufSize, int* length, int* params) {
    if (!es31_compat_enabled()) {
        using Fn = void (*)(unsigned, unsigned, unsigned, int, const unsigned*, int, int*, int*);
        if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetProgramResourceiv")))
            f(program, iface, index, propCount, props, bufSize, length, params);
        return;
    }
    if (length) *length = 0;
    const Es31Queries& q = es31_queries();
    if (!q.ok || !props || !params || propCount <= 0 || bufSize <= 0) return;

    std::vector<unsigned> uboMap;
    const bool hasUboMap = (iface == kInterfaceUniform || iface == kInterfaceUniformBlock) &&
                           es31_program_ubo_map(program, &uboMap);
    const unsigned hostBlockIndex =
        (iface == kInterfaceUniformBlock && hasUboMap) ? es31_guest_to_host_ubo(uboMap, index) : index;
    if (iface == kInterfaceUniformBlock && hostBlockIndex == kGlInvalidIndex) return;

    int written = 0;
    std::string name;
    int arraySize = 0;
    unsigned type = 0;
    if (iface == kInterfaceProgramInput) {
        // Vertex inputs only answer through the attribute query.
        int nameLength = 0;
        std::vector<char> buffer(256, '\0');
        q.activeAttrib(program, index, static_cast<int>(buffer.size()), &nameLength, &arraySize, &type, buffer.data());
        name.assign(buffer.data());
    }
    for (int i = 0; i < propCount && written < bufSize; ++i) {
        const unsigned prop = props[i];
        int value = 0;
        if (iface == kInterfaceUniform) {
            unsigned mapped = 0;
            switch (prop) {
                case 0x92FA: mapped = 0x8A37; break;  // TYPE
                case 0x92FB: mapped = 0x8A38; break;  // ARRAY_SIZE
                case 0x92F9: mapped = 0x8A39; break;  // NAME_LENGTH
                case 0x92FD: mapped = 0x8A3A; break;  // BLOCK_INDEX
                case 0x92FC: mapped = 0x8A3B; break;  // OFFSET
                case 0x92FE: mapped = 0x8A3C; break;  // ARRAY_STRIDE
                case 0x92FF: mapped = 0x8A3D; break;  // MATRIX_STRIDE
                case 0x9300: mapped = 0x8A3E; break;  // IS_ROW_MAJOR
                default: break;
            }
            if (mapped) {
                q.uniformsiv(program, 1, &index, mapped, &value);
                if (prop == 0x92FD && hasUboMap) value = es31_host_to_guest_ubo(uboMap, value);
            } else if (prop == 0x930E) {              // LOCATION
                const std::string text = es31_resource_name(q, program, iface, index);
                value = text.empty() ? -1 : q.uniformLocation(program, text.c_str());
            } else if (prop == 0x9306 || prop == 0x930A) value = 1;  // referenced by vertex / fragment
            else if (prop == 0x9301) value = -1;      // ATOMIC_COUNTER_BUFFER_INDEX
        } else if (iface == kInterfaceUniformBlock) {
            unsigned mapped = 0;
            switch (prop) {
                case 0x9302: mapped = 0x8A3F; break;  // BUFFER_BINDING
                case 0x9303: mapped = 0x8A40; break;  // BUFFER_DATA_SIZE
                case 0x92F9: mapped = 0x8A41; break;  // NAME_LENGTH
                case 0x9304: mapped = 0x8A42; break;  // NUM_ACTIVE_VARIABLES
                case 0x9306: mapped = 0x8A44; break;  // REFERENCED_BY_VERTEX_SHADER
                case 0x930A: mapped = 0x8A46; break;  // REFERENCED_BY_FRAGMENT_SHADER
                default: break;
            }
            if (prop == 0x9305) {                     // ACTIVE_VARIABLES: one entry per member
                int members = 0;
                q.blockiv(program, hostBlockIndex, 0x8A42, &members);
                if (members > 0 && members <= 4096) {
                    std::vector<int> indices(static_cast<size_t>(members), 0);
                    q.blockiv(program, hostBlockIndex, 0x8A43, indices.data());
                    for (int m = 0; m < members && written < bufSize; ++m) params[written++] = indices[m];
                }
                continue;
            }
            if (mapped) q.blockiv(program, hostBlockIndex, mapped, &value);
        } else if (iface == kInterfaceProgramInput) {
            if (prop == 0x92FA) value = static_cast<int>(type);
            else if (prop == 0x92FB) value = arraySize;
            else if (prop == 0x92F9) value = name.empty() ? 0 : static_cast<int>(name.size()) + 1;
            else if (prop == 0x930E) value = name.empty() ? -1 : q.attribLocation(program, name.c_str());
            else if (prop == 0x9306) value = 1;
        } else if (iface == kInterfaceShaderStorageBlock) {
            Es31ActiveSsbo ssbo{};
            bool found = false;
            {
                void* ctx = es31_current_context();
                std::lock_guard<std::mutex> lock(g_es31StateMutex);
                const auto& group = *es31_context_locked(ctx).group;
                auto it = group.programs.find(program);
                if (it != group.programs.end() && index < it->second.activeSsbos.size()) {
                    ssbo = it->second.activeSsbos[index];
                    found = true;
                }
            }
            if (prop == 0x9305) {
                if (found) {
                    int members = 0;
                    q.blockiv(program, ssbo.uniformBlockIndex, 0x8A42, &members);
                    if (members > 0 && members <= 4096) {
                        std::vector<int> indices(static_cast<size_t>(members), 0);
                        q.blockiv(program, ssbo.uniformBlockIndex, 0x8A43, indices.data());
                        for (int m = 0; m < members && written < bufSize; ++m) params[written++] = indices[m];
                    }
                }
                continue;
            }
            if (found) {
                if (prop == 0x9302) value = static_cast<int>(ssbo.guestBinding);
                else if (prop == 0x9303) q.blockiv(program, ssbo.uniformBlockIndex, 0x8A40, &value);
                else if (prop == 0x92F9) value = static_cast<int>(ssbo.blockName.size()) + 1;
                else if (prop == 0x9304) q.blockiv(program, ssbo.uniformBlockIndex, 0x8A42, &value);
                else if (prop == 0x9306) q.blockiv(program, ssbo.uniformBlockIndex, 0x8A44, &value);
                else if (prop == 0x930A) q.blockiv(program, ssbo.uniformBlockIndex, 0x8A46, &value);
            }
        }
        params[written++] = value;
    }
    if (length) *length = written;
}

extern "C" void bionic_glGetActiveUniformBlockiv(unsigned program, unsigned uniformBlockIndex,
                                                 unsigned pname, int* params) {
    using Fn = void (*)(unsigned, unsigned, unsigned, int*);
    if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetActiveUniformBlockiv"))) {
        f(program, es31_translate_ubo_index(program, uniformBlockIndex), pname, params);
    }
}

extern "C" void bionic_glGetActiveUniformBlockName(unsigned program, unsigned uniformBlockIndex,
                                                   int bufSize, int* length, char* uniformBlockName) {
    using Fn = void (*)(unsigned, unsigned, int, int*, char*);
    if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetActiveUniformBlockName"))) {
        f(program, es31_translate_ubo_index(program, uniformBlockIndex), bufSize, length, uniformBlockName);
    }
}

extern "C" void bionic_glGetActiveUniformsiv(unsigned program, int uniformCount,
                                             const unsigned* uniformIndices, unsigned pname, int* params) {
    using Fn = void (*)(unsigned, int, const unsigned*, unsigned, int*);
    auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetActiveUniformsiv"));
    if (!f) return;
    f(program, uniformCount, uniformIndices, pname, params);
    if (params && uniformCount > 0 && pname == 0x8A3A /* GL_UNIFORM_BLOCK_INDEX */) {
        std::vector<unsigned> uboMap;
        if (es31_program_ubo_map(program, &uboMap)) {
            for (int i = 0; i < uniformCount; ++i) {
                params[i] = es31_host_to_guest_ubo(uboMap, params[i]);
            }
        }
    }
}

extern "C" void bionic_glShaderStorageBlockBinding(unsigned program, unsigned blockIndex,
                                                   unsigned binding) {
    if (!es31_compat_enabled()) {
        using Fn = void (*)(unsigned, unsigned, unsigned);
        if (auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glShaderStorageBlockBinding")))
            f(program, blockIndex, binding);
        return;
    }
    unsigned uboIdx = kGlInvalidIndex;
    {
        void* ctx = es31_current_context();
        std::lock_guard<std::mutex> lock(g_es31StateMutex);
        auto& group = *es31_context_locked(ctx).group;
        auto it = group.programs.find(program);
        if (it != group.programs.end() && blockIndex < it->second.activeSsbos.size()) {
            it->second.activeSsbos[blockIndex].guestBinding = binding;
            uboIdx = it->second.activeSsbos[blockIndex].uniformBlockIndex;
        }
    }
    if (uboIdx == kGlInvalidIndex) return;
    unsigned maxBindings = 24;
    es31_query_limits(nullptr, &maxBindings, nullptr);
    using BindBlock = void (*)(unsigned, unsigned, unsigned);
    if (auto bindBlock = reinterpret_cast<BindBlock>(GL_FUNC_CACHED("glUniformBlockBinding"))) {
        bindBlock(program, uboIdx, es31_ssbo_ubo_slot(binding, maxBindings));
    }
}

// Indexed 3.1 limits (compute work-group sizes/counts, SSBO bindings) are
// invalid on an ES 3.0 context; answer 0 directly without setting GL_INVALID_ENUM.
extern "C" void bionic_glGetIntegeri_v(unsigned target, unsigned index, int* data) {
    if (es31_compat_enabled()) {
        switch (target) {
            case 0x91BE: // GL_MAX_COMPUTE_WORK_GROUP_COUNT
            case 0x91BF: // GL_MAX_COMPUTE_WORK_GROUP_SIZE
            case 0x90D3: // GL_SHADER_STORAGE_BUFFER_BINDING
            case 0x90D4: // GL_SHADER_STORAGE_BUFFER_START
            case 0x90D5: // GL_SHADER_STORAGE_BUFFER_SIZE
                if (data) *data = 0;
                return;
            default:
                break;
        }
    }
    using Fn = void (*)(unsigned, unsigned, int*);
    auto f = reinterpret_cast<Fn>(GL_FUNC_CACHED("glGetIntegeri_v"));
    if (f) f(target, index, data);
}
