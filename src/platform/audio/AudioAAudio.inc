// ─────────────────────────────────────────────────────────────────────────────
// AAudio Implementations
// ─────────────────────────────────────────────────────────────────────────────
#define AAUDIO_FORMAT_PCM_I16 1
#define AAUDIO_FORMAT_PCM_FLOAT 2

struct AAudioStreamImpl {
    std::shared_ptr<AudioPlayer> player;
    int32_t sampleRate = 48000;
    int32_t channels = 2;
    int32_t format = AAUDIO_FORMAT_PCM_I16;
    int32_t framesPerBurst = static_cast<int32_t>(kAudioQueueFramesPerBuffer);
    int32_t bufferCapacityFrames = 2 * static_cast<int32_t>(kAudioQueueFramesPerBuffer);
    int32_t bufferSizeFrames = static_cast<int32_t>(kAudioQueueFramesPerBuffer);
};

struct AAudioBuilderState {
    int32_t sampleRate = 48000;
    int32_t channels = 2;
    int32_t format = AAUDIO_FORMAT_PCM_I16;
    void* dataCallback = nullptr;
    void* userData = nullptr;
    int32_t bufferCapacityFrames = 0;
};

constexpr int32_t kAAudioOk = 0;
constexpr int32_t kAAudioErrorNull = -899;
constexpr int32_t kAAudioErrorInvalidArgument = -898;
constexpr int32_t kAAudioErrorInvalidHandle = -892;

static std::mutex g_builderMtx;
static std::unordered_map<void*, AAudioBuilderState> g_builderStates;
static int g_builderIds = 0;
static std::mutex g_streams_mtx;
static std::unordered_map<void*, std::shared_ptr<AAudioStreamImpl>> g_streams;

static std::shared_ptr<AAudioStreamImpl> find_stream(void* stream) {
    std::lock_guard<std::mutex> lock(g_streams_mtx);
    auto it = g_streams.find(stream);
    return it != g_streams.end() ? it->second : nullptr;
}

template <typename Fn>
static void with_builder(void* builder, Fn&& fn) {
    std::lock_guard<std::mutex> lock(g_builderMtx);
    auto it = g_builderStates.find(builder);
    if (it != g_builderStates.end()) fn(it->second);
}

extern "C" int32_t bionic_AAudio_createStreamBuilder(void** builder) {
    if (!builder) return kAAudioErrorNull;
    std::lock_guard<std::mutex> lock(g_builderMtx);
    void* id = reinterpret_cast<void*>(static_cast<uintptr_t>(++g_builderIds));
    g_builderStates[id] = AAudioBuilderState();
    *builder = id;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setDirection(void* builder, int32_t direction) {
    (void)builder; (void)direction;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setPerformanceMode(void* builder, int32_t mode) {
    (void)builder; (void)mode;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setSampleRate(void* builder, int32_t sampleRate) {
    with_builder(builder, [&](AAudioBuilderState& st) { st.sampleRate = sampleRate; });
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setChannelCount(void* builder, int32_t channelCount) {
    with_builder(builder, [&](AAudioBuilderState& st) { st.channels = channelCount; });
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setFormat(void* builder, int32_t format) {
    with_builder(builder, [&](AAudioBuilderState& st) { st.format = format; });
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setDataCallback(void* builder, void* callback, void* userData) {
    with_builder(builder, [&](AAudioBuilderState& st) {
        st.dataCallback = callback;
        st.userData = userData;
    });
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setErrorCallback(void* builder, void* callback, void* userData) {
    (void)builder; (void)callback; (void)userData;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setBufferCapacityInFrames(void* builder,
                                                                       int32_t frames) {
    with_builder(builder, [&](AAudioBuilderState& st) { st.bufferCapacityFrames = frames; });
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setDeviceId(void* builder, int32_t deviceId) {
    (void)builder; (void)deviceId;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setUsage(void* builder, int32_t usage) {
    (void)builder; (void)usage;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_setInputPreset(void* builder, int32_t preset) {
    (void)builder; (void)preset;
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_openStream(void* builder, void** stream) {
    if (!stream) return kAAudioErrorNull;
    AAudioBuilderState st;
    {
        std::lock_guard<std::mutex> lock(g_builderMtx);
        auto it = g_builderStates.find(builder);
        if (it == g_builderStates.end()) return kAAudioErrorInvalidHandle;
        st = it->second;
    }
    auto impl = std::make_shared<AAudioStreamImpl>();
    // Resolve AAUDIO_UNSPECIFIED (0) to concrete defaults so stream getters never return 0.
    impl->sampleRate = st.sampleRate > 0 ? st.sampleRate : 48000;
    impl->channels = st.channels > 0 ? st.channels : 2;
    if (impl->channels > 8) return kAAudioErrorInvalidArgument;
    impl->format = (st.format == AAUDIO_FORMAT_PCM_FLOAT) ? AAUDIO_FORMAT_PCM_FLOAT : AAUDIO_FORMAT_PCM_I16;
    if (st.bufferCapacityFrames > 0) {
        impl->bufferCapacityFrames = std::max(st.bufferCapacityFrames, impl->framesPerBurst);
    }
    auto player = std::make_shared<AudioPlayer>();
    player->iface = player.get();
    player->sampleRate = static_cast<double>(impl->sampleRate);
    player->channels = static_cast<uint32_t>(impl->channels);
    player->bitsPerSample = (impl->format == AAUDIO_FORMAT_PCM_FLOAT) ? 32 : 16;
    player->floatSamples = impl->format == AAUDIO_FORMAT_PCM_FLOAT;
    player->aaudioDataCallback = st.dataCallback;
    player->aaudioUserData = st.userData;
    impl->player = player;
    std::fprintf(stderr, "[KuDroidAudio] AAudio open rate=%d channels=%d format=%d mode=%s\n",
                 impl->sampleRate, impl->channels, impl->format,
                 st.dataCallback != nullptr ? "callback" : "write");
    {
        std::lock_guard<std::mutex> lock(g_streams_mtx);
        g_streams[player.get()] = impl;
    }
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        g_players[player.get()] = player;
    }
    *stream = player.get();
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStreamBuilder_delete(void* builder) {
    std::lock_guard<std::mutex> lock(g_builderMtx);
    g_builderStates.erase(builder);
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStream_requestStart(void* stream) {
    auto impl = find_stream(stream);
    if (!impl) return kAAudioErrorInvalidHandle;
    impl->player->aaudioState.store(5, std::memory_order_release);  // AAUDIO_STREAM_STATE_STARTED
    int32_t result = set_player_state(impl->player.get(), SL_PLAYSTATE_PLAYING);
    if (result != 0) impl->player->aaudioState.store(11, std::memory_order_release);
    return result;
}

extern "C" int32_t bionic_AAudioStream_requestStop(void* stream) {
    auto impl = find_stream(stream);
    if (!impl) return kAAudioErrorInvalidHandle;
    impl->player->aaudioState.store(11, std::memory_order_release);  // AAUDIO_STREAM_STATE_STOPPED
    return set_player_state(impl->player.get(), SL_PLAYSTATE_STOPPED);
}

extern "C" int32_t bionic_AAudioStream_close(void* stream) {
    auto impl = find_stream(stream);
    if (!impl) return kAAudioErrorInvalidHandle;
    impl->player->aaudioState.store(13, std::memory_order_release);  // AAUDIO_STREAM_STATE_CLOSED
    close_player(impl->player);
    {
        std::lock_guard<std::mutex> lock(g_streams_mtx);
        g_streams.erase(stream);
    }
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        g_players.erase(stream);
    }
    return kAAudioOk;
}

extern "C" int32_t bionic_AAudioStream_getSampleRate(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->sampleRate : 48000;
}

extern "C" int32_t bionic_AAudioStream_getChannelCount(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->channels : 2;
}

extern "C" int32_t bionic_AAudioStream_getFormat(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->format : AAUDIO_FORMAT_PCM_I16;
}

extern "C" int32_t bionic_AAudioStream_getFramesPerBurst(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->framesPerBurst : static_cast<int32_t>(kAudioQueueFramesPerBuffer);
}

extern "C" int32_t bionic_AAudioStream_getBufferCapacityInFrames(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->bufferCapacityFrames : 2 * static_cast<int32_t>(kAudioQueueFramesPerBuffer);
}

extern "C" int32_t bionic_AAudioStream_getBufferSizeInFrames(void* stream) {
    auto impl = find_stream(stream);
    return impl ? impl->bufferSizeFrames : static_cast<int32_t>(kAudioQueueFramesPerBuffer);
}

extern "C" int32_t bionic_AAudioStream_setBufferSizeInFrames(void* stream, int32_t frames) {
    (void)frames;
    auto impl = find_stream(stream);
    if (!impl) return kAAudioErrorInvalidHandle;
    impl->bufferSizeFrames = impl->framesPerBurst;
    return impl->bufferSizeFrames;
}

extern "C" int32_t bionic_AAudioStream_getState(void* stream) {
    auto impl = find_stream(stream);
    return impl ? static_cast<int32_t>(impl->player->aaudioState.load(std::memory_order_acquire)) : 0;
}

extern "C" int32_t bionic_AAudioStream_getXRunCount(void* stream) {
    (void)stream;
    return 0;
}

extern "C" int32_t bionic_AAudioStream_getDeviceId(void* stream) {
    (void)stream;
    return 0;
}

extern "C" int32_t bionic_AAudioStream_read(void* stream, void* buffer, int32_t numFrames,
                                            int64_t timeoutNanoseconds) {
    (void)stream; (void)buffer; (void)numFrames; (void)timeoutNanoseconds;
    return 0;
}

extern "C" int32_t bionic_AAudioStream_write(void* stream, const void* buffer,
                                             int32_t numFrames, int64_t timeoutNanoseconds) {
    auto impl = find_stream(stream);
    if (!impl) return kAAudioErrorInvalidHandle;
    const size_t bytesPerFrame = ((impl->format == AAUDIO_FORMAT_PCM_FLOAT) ? 4u : 2u) *
                                 static_cast<size_t>(impl->channels > 0 ? impl->channels : 2);
    if (numFrames < 0 || static_cast<size_t>(numFrames) > INT32_MAX / bytesPerFrame) {
        return kAAudioErrorInvalidArgument;
    }
    const uint32_t byteSize = static_cast<uint32_t>(static_cast<size_t>(numFrames) * bytesPerFrame);
    int32_t writtenBytes = player_write_pcm(impl->player.get(), buffer, byteSize,
                                           timeoutNanoseconds > 0, false, timeoutNanoseconds);
    return (writtenBytes > 0) ? (writtenBytes / static_cast<int32_t>(bytesPerFrame)) : 0;
}

extern "C" void kudroid_audio_reset(void) {
    std::vector<std::shared_ptr<AudioPlayer>> players;
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        players.reserve(g_players.size());
        for (const auto& kv : g_players) players.push_back(kv.second);
        g_players.clear();
    }
    {
        std::lock_guard<std::mutex> lock(g_streams_mtx);
        g_streams.clear();
    }
    {
        std::lock_guard<std::mutex> lock(g_builderMtx);
        g_builderStates.clear();
    }
    for (auto& p : players) close_player(p);
}

