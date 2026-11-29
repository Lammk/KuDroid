// ─────────────────────────────────────────────────────────────────────────────
// OpenSL ES Implementations
// ─────────────────────────────────────────────────────────────────────────────

extern "C" SLresult bionic_slCreateEngine(SLObjectItf* pEngine, uint32_t numOptions,
                                          const void* pEngineOptions,
                                          uint32_t numInterfaces,
                                          const SLInterfaceID* pInterfaceIds,
                                          const void* pInterfaceRequired) {
    (void)numOptions; (void)pEngineOptions; (void)numInterfaces;
    (void)pInterfaceIds; (void)pInterfaceRequired;
    if (!pEngine) return SL_RESULT_PARAMETER_INVALID;
    static int dummyEngine = 1;
    *pEngine = &dummyEngine;
    return SL_RESULT_SUCCESS;
}

extern "C" void bionic_slObjectDestroy(SLObjectItf self) {
    if (!self) return;
    std::shared_ptr<AudioPlayer> player;
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        auto it = g_players.find(self);
        if (it != g_players.end()) {
            player = it->second;
            g_players.erase(it);
        }
    }
    if (!player) return;

    close_player(player);
}

extern "C" SLresult bionic_slObjectRealize(SLObjectItf self, SLboolean async) {
    (void)self; (void)async;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slObjectGetInterface(SLObjectItf self,
                                                const SLInterfaceID iid,
                                                void* pInterface) {
    (void)self; (void)iid;
    if (!pInterface) return SL_RESULT_PARAMETER_INVALID;
    *reinterpret_cast<void**>(pInterface) = self;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slEngineCreateAudioPlayer(SLEngineItf self,
                                                     SLObjectItf* pPlayer,
                                                     const void* pSrc,
                                                     const void* pSink,
                                                     uint32_t numInterfaces,
                                                     const SLInterfaceID* pInterfaceIds,
                                                     const void* pInterfaceRequired) {
    (void)self; (void)pSrc; (void)pSink; (void)numInterfaces;
    (void)pInterfaceIds; (void)pInterfaceRequired;
    if (!pPlayer) return SL_RESULT_PARAMETER_INVALID;

    auto player = std::make_shared<AudioPlayer>();
    player->iface = player.get();

    {
        const auto* src = static_cast<const SLDataSource*>(pSrc);
        if (src && src->pFormat) {
            const auto* fmt = static_cast<const SLDataFormat_PCM*>(src->pFormat);
            if (fmt->numChannels > 0) player->channels = fmt->numChannels;
            if (fmt->samplesPerSec > 1000000) {
                player->sampleRate = static_cast<double>(fmt->samplesPerSec) / 1000.0;
            } else if (fmt->samplesPerSec > 0) {
                player->sampleRate = static_cast<double>(fmt->samplesPerSec);
            }
            if (fmt->bitsPerSample == 8 || fmt->bitsPerSample == 16 || fmt->bitsPerSample == 32) {
                player->bitsPerSample = fmt->bitsPerSample;
            }
            if (fmt->formatType == 4) {
                player->floatSamples = static_cast<const SLDataFormat_PCM_EX*>(src->pFormat)->representation == 3;
            }
            if (player->sampleRate < 8000.0 || player->sampleRate > 192000.0) {
                player->sampleRate = 44100.0;
            }
            if (player->channels == 0 || player->channels > 8) player->channels = 2;
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        g_players[player.get()] = player;
    }
    *pPlayer = player.get();
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slEngineCreateOutputMix(SLEngineItf self,
                                                   SLObjectItf* pMix,
                                                   uint32_t numInterfaces,
                                                   const SLInterfaceID* pInterfaceIds,
                                                   const void* pInterfaceRequired) {
    (void)self; (void)numInterfaces; (void)pInterfaceIds; (void)pInterfaceRequired;
    if (!pMix) return SL_RESULT_PARAMETER_INVALID;
    static int dummyMix = 1;
    *pMix = &dummyMix;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slAndroidSimpleBufferQueueRegisterCallback(
    SLAndroidSimpleBufferQueueItf self, void* callback, void* pContext) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    std::lock_guard<std::mutex> lock(player->mtx);
    player->callback = callback;
    player->context = pContext;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slAndroidSimpleBufferQueueEnqueue(
    SLAndroidSimpleBufferQueueItf self, const void* pBuffer, uint32_t size) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    int32_t res = player_write_pcm(player.get(), pBuffer, size, false, true);
    if (res == -2) return SL_RESULT_BUFFER_INSUFFICIENT;
    if (res < 0) return SL_RESULT_RESOURCE_ERROR;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slAndroidSimpleBufferQueueClear(
    SLAndroidSimpleBufferQueueItf self) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    std::lock_guard<std::mutex> lock(player->mtx);
    reset_audio_ring(player.get());
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slAndroidSimpleBufferQueueGetState(
    SLAndroidSimpleBufferQueueItf self, uint32_t* pState) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    std::lock_guard<std::mutex> lock(player->mtx);
    if (pState) {
        pState[0] = player->pendingCount;
        pState[1] = player->queueIndex;
    }
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slPlaySetPlayState(SLPlayItf self, uint32_t state) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    if (state < SL_PLAYSTATE_STOPPED || state > SL_PLAYSTATE_PLAYING) return SL_RESULT_PARAMETER_INVALID;
    return set_player_state(player.get(), state) == 0 ? SL_RESULT_SUCCESS : SL_RESULT_RESOURCE_ERROR;
}

extern "C" SLresult bionic_slPlayGetPlayState(SLPlayItf self, uint32_t* pState) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    std::lock_guard<std::mutex> lock(player->mtx);
    if (pState) *pState = player->playState;
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slPlayGetPosition(SLPlayItf self, uint32_t* position) {
    auto player = find_player(self);
    if (!player || !position) return SL_RESULT_PARAMETER_INVALID;
    *position = static_cast<uint32_t>(player->framesPlayed.load(std::memory_order_relaxed) * 1000.0 / player->sampleRate);
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slVolumeSetVolumeLevel(SLVolumeItf self, int32_t millibel) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    const float db = static_cast<float>(millibel) / 100.0f;
    const float linear = (db >= -150.0f) ? std::pow(10.0f, db / 20.0f) : 0.0f;
    auto control = player_control_lock(player.get());
    if (!control.owns_lock()) return SL_RESULT_RESOURCE_ERROR;
    player->volume = linear;
#if defined(__APPLE__)
    if (player->aq) AudioQueueSetParameter(player->aq, kAudioQueueParam_Volume, linear);
#endif
    return SL_RESULT_SUCCESS;
}

extern "C" SLresult bionic_slVolumeGetVolumeLevel(SLVolumeItf self, int32_t* pLevel) {
    auto player = find_player(self);
    if (!player) return SL_RESULT_PARAMETER_INVALID;
    if (pLevel) {
        const float lin = player->volume;
        if (lin <= 0.0f) *pLevel = -9600;
        else *pLevel = static_cast<int32_t>(std::round(2000.0f * std::log10(lin)));
    }
    return SL_RESULT_SUCCESS;
}

