// ─────────────────────────────────────────────────────────────────────────────
// android.media.AudioTrack Native Bindings
// ─────────────────────────────────────────────────────────────────────────────

#define ANDROID_ENCODING_PCM_16BIT 2
#define ANDROID_ENCODING_PCM_8BIT  3
#define ANDROID_ENCODING_PCM_FLOAT 4

static uint32_t android_bits_per_sample(int32_t encoding) {
    switch (encoding) {
        case ANDROID_ENCODING_PCM_8BIT:  return 8;
        case ANDROID_ENCODING_PCM_FLOAT: return 32;
        case ANDROID_ENCODING_PCM_16BIT:
        default:                         return 16;
    }
}

static int32_t host_output_sample_rate() {
    return 48000;
}

extern "C" int32_t bionic_kudroid_audiotrack_min_buffer_size(int32_t sampleRateInHz,
                                                            int32_t channelCount,
                                                            int32_t encoding) {
    if (encoding < 0) return host_output_sample_rate();
    if (sampleRateInHz <= 0 || channelCount <= 0) return 0;
    const uint32_t bytesPerFrame = (android_bits_per_sample(encoding) / 8) *
                                   static_cast<uint32_t>(channelCount);
    if (bytesPerFrame == 0) return 0;
    const uint32_t frames = static_cast<uint32_t>(sampleRateInHz) / 50;
    return static_cast<int32_t>(frames * bytesPerFrame);
}

extern "C" int64_t bionic_kudroid_audiotrack_create(int32_t sampleRateInHz,
                                                    int32_t channelCount,
                                                    int32_t encoding,
                                                    int32_t bufferSizeInBytes) {
    if (sampleRateInHz <= 0 || channelCount <= 0 || channelCount > 8) return 0;

    auto player = std::make_shared<AudioPlayer>();
    player->iface = player.get();
    player->sampleRate = static_cast<double>(sampleRateInHz);
    player->channels = static_cast<uint32_t>(channelCount > 8 ? 8 : channelCount);
    player->bitsPerSample = android_bits_per_sample(encoding);
    player->floatSamples = encoding == ANDROID_ENCODING_PCM_FLOAT;
    {
        const uint32_t bpf = player_bytes_per_frame(player.get());
        const uint64_t minBytes = static_cast<uint64_t>(sampleRateInHz / 50) * bpf;
        player->bufferCapacityBytes = bufferSizeInBytes > 0
            ? std::max<uint64_t>(static_cast<uint64_t>(bufferSizeInBytes), minBytes)
            : minBytes;
    }
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        g_players[player.get()] = player;
    }
    return static_cast<int64_t>(reinterpret_cast<uintptr_t>(player.get()));
}

static std::shared_ptr<AudioPlayer> audiotrack_find(int64_t track) {
    if (track == 0) return nullptr;
    return find_player(reinterpret_cast<void*>(static_cast<uintptr_t>(track)));
}

extern "C" int32_t bionic_kudroid_audiotrack_write(int64_t track, const void* data,
                                                   int32_t sizeInBytes) {
    return bionic_kudroid_audiotrack_write_mode(track, data, sizeInBytes, true);
}

extern "C" int32_t bionic_kudroid_audiotrack_write_mode(int64_t track, const void* data,
                                                       int32_t sizeInBytes, bool blocking) {
    auto p = audiotrack_find(track);
    if (!p || sizeInBytes < 0) return -3;  // ERROR_INVALID_OPERATION
    if (sizeInBytes == 0) return 0;
    return player_write_pcm(p.get(), data, sizeInBytes, blocking);
}

extern "C" int32_t bionic_kudroid_audiotrack_play(int64_t track) {
    auto p = audiotrack_find(track);
    return p ? set_player_state(p.get(), SL_PLAYSTATE_PLAYING, false) : -3;
}

extern "C" int32_t bionic_kudroid_audiotrack_pause(int64_t track) {
    auto p = audiotrack_find(track);
    return p ? set_player_state(p.get(), SL_PLAYSTATE_PAUSED, false) : -3;
}

extern "C" int32_t bionic_kudroid_audiotrack_stop(int64_t track) {
    auto p = audiotrack_find(track);
    return p ? set_player_state(p.get(), SL_PLAYSTATE_STOPPED, true) : -3;
}

extern "C" int32_t bionic_kudroid_audiotrack_flush(int64_t track) {
    auto p = audiotrack_find(track);
    if (!p) return -3;
    std::lock_guard<std::mutex> control(p->controlMtx);
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        if (p->playState == SL_PLAYSTATE_PLAYING) return 0;
        reset_audio_ring(p.get());
    }
#if defined(__APPLE__)
    if (reset_audio_output(p.get()) != noErr) return -1;
#endif
    return 0;
}

extern "C" int32_t bionic_kudroid_audiotrack_release(int64_t track) {
    auto p = audiotrack_find(track);
    if (!p) return -3;
    void* const iface = p->iface;
    close_player(p);
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        g_players.erase(iface);
    }
    return 0;
}

extern "C" int32_t bionic_kudroid_audiotrack_set_volume(int64_t track, float volume) {
    auto p = audiotrack_find(track);
    if (!p) return -3;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    std::lock_guard<std::mutex> control(p->controlMtx);
    p->volume = volume;
#if defined(__APPLE__)
    if (p->aq) AudioQueueSetParameter(p->aq, kAudioQueueParam_Volume, volume);
#endif
    return 0;
}

extern "C" int32_t bionic_kudroid_audiotrack_head_position(int64_t track) {
    auto p = audiotrack_find(track);
    if (!p) return 0;
    const uint64_t frames = p->framesPlayed.load(std::memory_order_relaxed);
    return static_cast<int32_t>(static_cast<uint32_t>(frames));
}

extern "C" int32_t bionic_kudroid_audiotrack_latency_frames(int64_t track) {
    auto p = audiotrack_find(track);
    if (!p) return 0;
    const uint64_t written = p->framesWritten.load(std::memory_order_relaxed);
    const uint64_t played = p->framesPlayed.load(std::memory_order_relaxed);
    const uint64_t queued = written >= played ? written - played : 0;
    return static_cast<int32_t>(queued > static_cast<uint64_t>(INT32_MAX) ? INT32_MAX : queued);
}

const SymbolEntry kAudioSymbols[] = {
    // OpenSL ES public entry points (slCreateEngine + SL_IID_*) are exported by OpenSlShim.
    // Keep internal backend helpers exported only under non-conflicting names.
    {"slObjectDestroy", reinterpret_cast<void*>(&bionic_slObjectDestroy)},
    {"slObjectRealize", reinterpret_cast<void*>(&bionic_slObjectRealize)},
    {"slObjectGetInterface", reinterpret_cast<void*>(&bionic_slObjectGetInterface)},
    {"slEngineCreateAudioPlayer", reinterpret_cast<void*>(&bionic_slEngineCreateAudioPlayer)},
    {"slEngineCreateOutputMix", reinterpret_cast<void*>(&bionic_slEngineCreateOutputMix)},
    {"slAndroidSimpleBufferQueueRegisterCallback", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueRegisterCallback)},
    {"slAndroidSimpleBufferQueueEnqueue", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueEnqueue)},
    {"slAndroidSimpleBufferQueueClear", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueClear)},
    {"slAndroidSimpleBufferQueueGetState", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueGetState)},
    {"slBufferQueueRegisterCallback", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueRegisterCallback)},
    {"slBufferQueueEnqueue", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueEnqueue)},
    {"slBufferQueueClear", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueClear)},
    {"slBufferQueueGetState", reinterpret_cast<void*>(&bionic_slAndroidSimpleBufferQueueGetState)},
    {"slPlaySetPlayState", reinterpret_cast<void*>(&bionic_slPlaySetPlayState)},
    {"slPlayGetPlayState", reinterpret_cast<void*>(&bionic_slPlayGetPlayState)},
    {"slVolumeSetVolumeLevel", reinterpret_cast<void*>(&bionic_slVolumeSetVolumeLevel)},
    {"slVolumeGetVolumeLevel", reinterpret_cast<void*>(&bionic_slVolumeGetVolumeLevel)},

    // AAudio
    {"AAudio_createStreamBuilder", reinterpret_cast<void*>(&bionic_AAudio_createStreamBuilder)},
    {"AAudioStreamBuilder_setDirection", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setDirection)},
    {"AAudioStreamBuilder_setPerformanceMode", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setPerformanceMode)},
    {"AAudioStreamBuilder_setSampleRate", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setSampleRate)},
    {"AAudioStreamBuilder_setChannelCount", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setChannelCount)},
    {"AAudioStreamBuilder_setFormat", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setFormat)},
    {"AAudioStreamBuilder_setDataCallback", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setDataCallback)},
    {"AAudioStreamBuilder_setErrorCallback", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setErrorCallback)},
    {"AAudioStreamBuilder_setBufferCapacityInFrames", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setBufferCapacityInFrames)},
    {"AAudioStreamBuilder_setDeviceId", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setDeviceId)},
    {"AAudioStreamBuilder_setUsage", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setUsage)},
    {"AAudioStreamBuilder_setInputPreset", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_setInputPreset)},
    {"AAudioStreamBuilder_openStream", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_openStream)},
    {"AAudioStreamBuilder_delete", reinterpret_cast<void*>(&bionic_AAudioStreamBuilder_delete)},
    {"AAudioStream_requestStart", reinterpret_cast<void*>(&bionic_AAudioStream_requestStart)},
    {"AAudioStream_requestStop", reinterpret_cast<void*>(&bionic_AAudioStream_requestStop)},
    {"AAudioStream_close", reinterpret_cast<void*>(&bionic_AAudioStream_close)},
    {"AAudioStream_getSampleRate", reinterpret_cast<void*>(&bionic_AAudioStream_getSampleRate)},
    {"AAudioStream_getChannelCount", reinterpret_cast<void*>(&bionic_AAudioStream_getChannelCount)},
    {"AAudioStream_getFormat", reinterpret_cast<void*>(&bionic_AAudioStream_getFormat)},
    {"AAudioStream_getFramesPerBurst", reinterpret_cast<void*>(&bionic_AAudioStream_getFramesPerBurst)},
    {"AAudioStream_getBufferCapacityInFrames", reinterpret_cast<void*>(&bionic_AAudioStream_getBufferCapacityInFrames)},
    {"AAudioStream_getBufferSizeInFrames", reinterpret_cast<void*>(&bionic_AAudioStream_getBufferSizeInFrames)},
    {"AAudioStream_setBufferSizeInFrames", reinterpret_cast<void*>(&bionic_AAudioStream_setBufferSizeInFrames)},
    {"AAudioStream_getState", reinterpret_cast<void*>(&bionic_AAudioStream_getState)},
    {"AAudioStream_getXRunCount", reinterpret_cast<void*>(&bionic_AAudioStream_getXRunCount)},
    {"AAudioStream_getDeviceId", reinterpret_cast<void*>(&bionic_AAudioStream_getDeviceId)},
    {"AAudioStream_read", reinterpret_cast<void*>(&bionic_AAudioStream_read)},
    {"AAudioStream_write", reinterpret_cast<void*>(&bionic_AAudioStream_write)},
};

