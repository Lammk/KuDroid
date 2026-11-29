typedef int32_t SLresult;
#define SL_RESULT_SUCCESS 0
#define SL_RESULT_PARAMETER_INVALID 2
#define SL_RESULT_RESOURCE_ERROR 4
#define SL_RESULT_BUFFER_INSUFFICIENT 7
#define SL_RESULT_CONTENT_UNSUPPORTED 9

typedef void* SLObjectItf;
typedef void* SLEngineItf;
typedef void* SLAndroidSimpleBufferQueueItf;
typedef void* SLPlayItf;
typedef void* SLVolumeItf;
typedef void* SLInterfaceID;
typedef void* SLboolean;

struct SLDataFormat_PCM {
    uint32_t formatType;      // SL_DATAFORMAT_PCM = 3
    uint32_t numChannels;
    uint32_t samplesPerSec;   // milliHz in OpenSL ES
    uint32_t bitsPerSample;
    uint32_t containerSize;
    uint32_t channelMask;
    uint32_t endianness;
};
struct SLDataSource {
    const void* pLocator;
    const void* pFormat;
};

struct SLDataFormat_PCM_EX {
    SLDataFormat_PCM pcm;
    uint32_t representation;
};

#define SL_PLAYSTATE_STOPPED 1
#define SL_PLAYSTATE_PAUSED  2
#define SL_PLAYSTATE_PLAYING 3

constexpr size_t kRingBufferFrames = 8192;
constexpr int kAudioQueueNumBuffers = 3;
constexpr size_t kAudioQueueFramesPerBuffer = 512;
// How full a blocking (AudioTrack-style) writer keeps the ring. A writer that blocks only
// when the ring is full keeps it full, which put kRingBufferFrames between a sound being
// mixed and heard: a third of a second at the 24 kHz a mixer commonly runs at.
constexpr double kBlockingFillSeconds = 0.08;
// Raw PCM capture cap (seconds of source audio) for KUDROID_AUDIO_DUMP.
constexpr uint64_t kDumpMaxSeconds = 10;

// PCM dumps require an explicit diagnostic opt-in.
constexpr int kDumpMaxFiles = 3;
static bool audio_dump_enabled() {
    static const bool enabled = [] {
        const char* v = std::getenv("KUDROID_AUDIO_DUMP");
        return v && std::strcmp(v, "1") == 0;
    }();
    return enabled;
}

struct AudioPlayer {
    std::mutex controlMtx;
    std::timed_mutex writeMtx;
    std::mutex mtx;
    std::condition_variable cv;
    bool shutdown = false;
    bool workerRunning = false;
    int32_t outputError = 0;
    void* callback = nullptr;   // SLAndroidSimpleBufferQueueCallback
    void* context = nullptr;
    void* aaudioDataCallback = nullptr;
    void* aaudioUserData = nullptr;
    uint32_t playState = SL_PLAYSTATE_STOPPED;
    std::atomic<uint32_t> aaudioState{3};  // AAUDIO_STREAM_STATE_OPENED
    void* iface = nullptr;
    uint32_t pendingCount = 0;
    bool aaudioCallbackLogged = false;

    double sampleRate = 48000.0;
    uint32_t channels = 2;
    uint32_t bitsPerSample = 16;
    bool floatSamples = false;
    float volume = 1.0f;

    uint64_t bufferCapacityBytes = 0;

    std::atomic<uint64_t> framesWritten{0};
    std::atomic<uint64_t> framesPlayed{0};

    // Source-format PCM capture (KUDROID_AUDIO_DUMP).
    std::FILE* dumpFile = nullptr;
    uint64_t dumpBytes = 0;
    uint64_t dumpHeaderBytes = 0;
    // Output-queue callback only: the previous buffer ended short, so the next one
    // starts from silence.
    bool aqWasSilent = false;

    ~AudioPlayer() {
        if (dumpFile) std::fclose(dumpFile);
    }

    // Interleaved 16-bit PCM ring buffer.
    std::vector<int16_t> ring;
    // AAudio callback output in the stream's source format before conversion.
    std::vector<uint8_t> aaudioScratch;
    size_t ringHead = 0;
    size_t ringCount = 0;

    uint64_t framesRead = 0;
    std::deque<uint64_t> bufferEnds;
    uint32_t queueIndex = 0;
    uint64_t generation = 0;

    bool started = false;

#if defined(__APPLE__)
    AudioQueueRef aq = nullptr;
    AudioQueueBufferRef aqBuffers[kAudioQueueNumBuffers] = {nullptr};
    void* aqUserData = nullptr;
    size_t aqBufferFrames[kAudioQueueNumBuffers] = {};
    uint64_t aqBufferGeneration[kAudioQueueNumBuffers] = {};
    bool aqResetting = false;
    bool aqNeedsReset = false;
#endif
};

static std::mutex g_players_mtx;
static std::unordered_map<void*, std::shared_ptr<AudioPlayer>> g_players;
static thread_local AudioPlayer* g_audioCallbackPlayer = nullptr;
static std::atomic<bool> g_hostAudioSuspended{false};

static std::unique_lock<std::mutex> player_control_lock(AudioPlayer* p) {
    std::unique_lock<std::mutex> lock(p->controlMtx, std::defer_lock);
    if (g_audioCallbackPlayer == p) (void) lock.try_lock();
    else lock.lock();
    return lock;
}

static std::shared_ptr<AudioPlayer> find_player(void* iface) {
    std::lock_guard<std::mutex> lock(g_players_mtx);
    auto it = g_players.find(iface);
    return it != g_players.end() ? it->second : nullptr;
}

#if defined(__APPLE__)
static bool apple_activate_audio_session() {
    Class cls = objc_getClass("AVAudioSession");
    if (!cls) return false;
    SEL selShared = sel_registerName("sharedInstance");
    id session = reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend)(cls, selShared);
    if (!session) return false;
    SEL selSetActive = sel_registerName("setActive:error:");
    const BOOL active = reinterpret_cast<BOOL (*)(id, SEL, BOOL, void*)>(objc_msgSend)(
        session, selSetActive, YES, nullptr);
    if (!active) std::fprintf(stderr, "[KuDroidAudio] session activation failed\n");
    return active;
}
#else
extern "C" void kudroid_audio_session_suspend(void) {}
extern "C" void kudroid_audio_session_resume(void) {}
#endif

static uint32_t player_bytes_per_frame(const AudioPlayer* p) {
    const uint32_t ch = (p->channels > 0 && p->channels <= 8) ? p->channels : 2;
    const uint32_t bytes = (p->bitsPerSample > 0 ? (p->bitsPerSample / 8) : 2) * ch;
    return bytes > 0 ? bytes : 4;
}

struct AudioRead {
    size_t frames = 0;
    size_t callbacks = 0;
    void* callback = nullptr;
    void* context = nullptr;
    uint64_t generation = 0;
};

// Called with the ring mutex held.
static AudioRead player_read_pcm(AudioPlayer* p, int16_t* out, size_t wanted) {
    AudioRead r;
    r.generation = p->generation;
    if (p->shutdown || p->playState != SL_PLAYSTATE_PLAYING ||
        g_hostAudioSuspended.load(std::memory_order_acquire)) return r;
    r.frames = std::min(p->ringCount, wanted);
    const size_t ch = p->channels;
    if (out && r.frames) {
        const size_t first = std::min(r.frames, kRingBufferFrames - p->ringHead);
        std::memcpy(out, p->ring.data() + p->ringHead * ch, first * ch * sizeof(int16_t));
        if (first < r.frames) {
            std::memcpy(out + first * ch, p->ring.data(),
                        (r.frames - first) * ch * sizeof(int16_t));
        }
    }
    p->ringHead = (p->ringHead + r.frames) % kRingBufferFrames;
    p->ringCount -= r.frames;
    p->framesRead += r.frames;
    while (!p->bufferEnds.empty() && p->bufferEnds.front() <= p->framesRead) {
        p->bufferEnds.pop_front();
        ++p->queueIndex;
        ++r.callbacks;
    }
    p->pendingCount = static_cast<uint32_t>(p->bufferEnds.size());
    r.callback = p->callback;
    r.context = p->context;
    r.generation = p->generation;
    return r;
}

static void dispatch_audio_callbacks(AudioPlayer* p, const AudioRead& read) {
    if (!read.callback) return;
    struct CallbackScope {
        AudioPlayer* previous;
        explicit CallbackScope(AudioPlayer* current) : previous(g_audioCallbackPlayer) {
            g_audioCallbackPlayer = current;
        }
        ~CallbackScope() { g_audioCallbackPlayer = previous; }
    } scope(p);
    for (size_t i = 0; i < read.callbacks; ++i) {
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            if (p->shutdown || p->generation != read.generation || p->callback != read.callback) break;
        }
        reinterpret_cast<void (*)(void*, void*)>(read.callback)(p->iface, read.context);
    }
}

#if !defined(__APPLE__)
static void audio_worker(std::shared_ptr<AudioPlayer> p) {
    if (!p) return;
    while (true) {
        AudioRead read;
        uint64_t generation;
        {
            std::unique_lock<std::mutex> lock(p->mtx);
            p->cv.wait(lock, [&] {
                return p->shutdown || (p->ringCount > 0 && p->playState == SL_PLAYSTATE_PLAYING);
            });
            if (p->shutdown) return;
            generation = p->generation;
            read = player_read_pcm(p.get(), nullptr, kAudioQueueFramesPerBuffer);
        }
        p->cv.notify_all();
        std::this_thread::sleep_for(std::chrono::nanoseconds(
            static_cast<int64_t>(read.frames * 1e9 / p->sampleRate)));
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            if (p->shutdown) return;
            if (generation != p->generation) continue;
            p->framesPlayed.fetch_add(read.frames, std::memory_order_relaxed);
        }
        dispatch_audio_callbacks(p.get(), read);
    }
}
#endif

#if defined(__APPLE__)
static void audio_queue_output_cb(void* userData, AudioQueueRef aq, AudioQueueBufferRef buffer) {
    static thread_local bool t_audioTlsReady = false;
    if (!t_audioTlsReady) {
        t_audioTlsReady = true;
        if (bionic_init_main_thread_tls != nullptr) bionic_init_main_thread_tls();
    }
    const auto p = *static_cast<std::shared_ptr<AudioPlayer>*>(userData);
    if (!p) return;
    AudioRead read;
    auto* out = static_cast<int16_t*>(buffer->mAudioData);
    void* aaudioCallback = nullptr;
    void* aaudioUserData = nullptr;
    bool aaudioFloat = false;
    bool aaudioPlaying = false;
    uint32_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        if (p->shutdown || p->aqResetting) return;
        generation = p->generation;
        aaudioCallback = p->aaudioDataCallback;
        aaudioUserData = p->aaudioUserData;
        aaudioFloat = p->floatSamples;
        aaudioPlaying = (p->playState == SL_PLAYSTATE_PLAYING) &&
                        !g_hostAudioSuspended.load(std::memory_order_acquire);
        for (int i = 0; i < kAudioQueueNumBuffers; ++i) {
            if (p->aqBuffers[i] != buffer) continue;
            if (p->aqBufferGeneration[i] == p->generation) {
                p->framesPlayed.fetch_add(p->aqBufferFrames[i], std::memory_order_relaxed);
            }
            if (aaudioCallback != nullptr) {
                read.frames = kAudioQueueFramesPerBuffer;
                read.generation = generation;
            } else {
                read = player_read_pcm(p.get(), out, kAudioQueueFramesPerBuffer);
            }
            p->aqBufferFrames[i] = read.frames;
            p->aqBufferGeneration[i] = generation;
            break;
        }
    }
    bool stopRequeue = false;
    if (aaudioCallback != nullptr) {
        const size_t ch = p->channels;
        const size_t samples = kAudioQueueFramesPerBuffer * ch;
        std::memset(out, 0, samples * sizeof(int16_t));
        if (!aaudioPlaying) {
            // Stream is stopped or audio session is suspended: emit silence without firing guest callback.
        } else {
            struct CallbackScope {
                AudioPlayer* previous;
                explicit CallbackScope(AudioPlayer* current) : previous(g_audioCallbackPlayer) {
                    g_audioCallbackPlayer = current;
                }
                ~CallbackScope() { g_audioCallbackPlayer = previous; }
            } scope(p.get());
            int32_t result = 0;
            if (aaudioFloat) {
                auto* scratch = reinterpret_cast<float*>(p->aaudioScratch.data());
                if (scratch != nullptr && p->aaudioScratch.size() >= samples * sizeof(float)) {
                    std::memset(scratch, 0, samples * sizeof(float));
                    result = reinterpret_cast<int32_t (*)(void*, void*, void*, int32_t)>(
                        aaudioCallback)(p->iface, aaudioUserData, scratch,
                                        static_cast<int32_t>(kAudioQueueFramesPerBuffer));
                    for (size_t i = 0; i < samples; ++i) {
                        float value = scratch[i];
                        if (!std::isfinite(value)) value = 0;
                        out[i] = static_cast<int16_t>(
                            std::lrintf(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
                    }
                }
            } else {
                result = reinterpret_cast<int32_t (*)(void*, void*, void*, int32_t)>(
                    aaudioCallback)(p->iface, aaudioUserData, out,
                                    static_cast<int32_t>(kAudioQueueFramesPerBuffer));
            }
            if (result == 1) {
                // AAUDIO_CALLBACK_RESULT_STOP: transition to STOPPED and stop re-enqueueing.
                std::lock_guard<std::mutex> lock(p->mtx);
                p->playState = SL_PLAYSTATE_STOPPED;
                p->aaudioState.store(11, std::memory_order_release);  // AAUDIO_STREAM_STATE_STOPPED
                p->aqNeedsReset = true;
                p->cv.notify_all();
                std::memset(out, 0, samples * sizeof(int16_t));
                stopRequeue = true;
            } else if (result != 0) {
                std::memset(out, 0, samples * sizeof(int16_t));
            }
        }
    } else {
        // Ramp the edges of a gap: a hard cut to zero (and a hard start after it) is a
        // broadband click at every stall.
        const size_t ch = p->channels;
        constexpr size_t kRamp = 64;
        const size_t ramp = read.frames < kRamp ? read.frames : kRamp;
        if (read.frames > 0 && p->aqWasSilent) {
            for (size_t f = 0; f < ramp; ++f) {
                const int32_t gain = static_cast<int32_t>((f + 1) * 256 / ramp);
                for (size_t c = 0; c < ch; ++c) {
                    int16_t& v = out[f * ch + c];
                    v = static_cast<int16_t>((v * gain) >> 8);
                }
            }
        }
        if (read.frames > 0 && read.frames < kAudioQueueFramesPerBuffer) {
            for (size_t f = 0; f < ramp; ++f) {
                const int32_t gain = static_cast<int32_t>((ramp - f) * 256 / ramp);
                const size_t at = read.frames - ramp + f;
                for (size_t c = 0; c < ch; ++c) {
                    int16_t& v = out[at * ch + c];
                    v = static_cast<int16_t>((v * gain) >> 8);
                }
            }
        }
        p->aqWasSilent = read.frames < kAudioQueueFramesPerBuffer;
    }
    if (read.frames < kAudioQueueFramesPerBuffer) {
        std::memset(out + read.frames * p->channels, 0,
                    (kAudioQueueFramesPerBuffer - read.frames) * p->channels * sizeof(int16_t));
    }
    buffer->mAudioDataByteSize = static_cast<UInt32>(kAudioQueueFramesPerBuffer * p->channels * 2);
    p->cv.notify_all();
    if (!stopRequeue) {
        const OSStatus st = AudioQueueEnqueueBuffer(aq, buffer, 0, nullptr);
        if (st != noErr) {
            std::lock_guard<std::mutex> lock(p->mtx);
            if (!p->shutdown && p->generation == read.generation) {
                p->aqNeedsReset = true;
                if (!p->aqResetting && !g_hostAudioSuspended.load(std::memory_order_acquire) &&
                    st != kAudioQueueErr_EnqueueDuringReset) p->outputError = -1;
                p->cv.notify_all();
                std::fprintf(stderr, "[KuDroidAudio] enqueue failed status=%d\n", static_cast<int>(st));
            }
        }
    }
    dispatch_audio_callbacks(p.get(), read);
}

// Called with the control mutex held; callbacks only take the ring mutex.
static bool open_audio_queue(AudioPlayer* p) {
    if (p->shutdown) return false;
    if (p->aq) return true;
    if (g_hostAudioSuspended.load(std::memory_order_acquire)) return true;
    if (!apple_activate_audio_session()) return false;
    AudioStreamBasicDescription asbd = {};
    // CoreAudio converts the source sample rate to the hardware rate.
    asbd.mSampleRate = p->sampleRate;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    asbd.mBitsPerChannel = 16;
    asbd.mChannelsPerFrame = p->channels;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = p->channels * 2;
    asbd.mBytesPerPacket = asbd.mBytesPerFrame;
    {
        std::lock_guard<std::mutex> lock(g_players_mtx);
        const auto it = g_players.find(p->iface);
        if (it == g_players.end()) return false;
        p->aqUserData = new std::shared_ptr<AudioPlayer>(it->second);
    }
    OSStatus st = AudioQueueNewOutput(&asbd, audio_queue_output_cb, p->aqUserData,
                                      nullptr, nullptr, 0, &p->aq);
    if (st == noErr && p->aq) {
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            if (p->ring.empty()) p->ring.assign(kRingBufferFrames * p->channels, 0);
            if (p->floatSamples && p->aaudioScratch.empty()) {
                p->aaudioScratch.assign(kAudioQueueFramesPerBuffer * p->channels * sizeof(float), 0);
            }
        }
        const UInt32 bytes = static_cast<UInt32>(kAudioQueueFramesPerBuffer * p->channels * 2);
        for (int i = 0; i < kAudioQueueNumBuffers && st == noErr; ++i) {
            st = AudioQueueAllocateBuffer(p->aq, bytes, &p->aqBuffers[i]);
            if (st != noErr) break;
            std::memset(p->aqBuffers[i]->mAudioData, 0, bytes);
            p->aqBuffers[i]->mAudioDataByteSize = bytes;
            p->aqBufferGeneration[i] = p->generation;
            st = AudioQueueEnqueueBuffer(p->aq, p->aqBuffers[i], 0, nullptr);
        }
        if (st == noErr) st = AudioQueueSetParameter(p->aq, kAudioQueueParam_Volume, p->volume);
        if (st == noErr && p->playState == SL_PLAYSTATE_PLAYING &&
            !g_hostAudioSuspended.load(std::memory_order_acquire)) {
            st = AudioQueueStart(p->aq, nullptr);
            p->started = st == noErr;
        }
    }
    if (st != noErr || !p->aq) {
        std::fprintf(stderr, "[KuDroidAudio] output creation failed status=%d\n", static_cast<int>(st));
        if (p->aq) AudioQueueDispose(p->aq, true);
        p->aq = nullptr;
        for (auto& buffer : p->aqBuffers) buffer = nullptr;
        delete static_cast<std::shared_ptr<AudioPlayer>*>(p->aqUserData);
        p->aqUserData = nullptr;
        return false;
    }
    std::fprintf(stderr, "[KuDroidAudio] output rate=%.0f channels=%u input_bits=%u\n",
                 p->sampleRate, p->channels, p->bitsPerSample);
    return true;
}
#endif

// Appends source-format PCM to a WAV and keeps the header sizes current, so the file
// is playable at any moment. Stops after kDumpMaxSeconds. Called under the write lock.
static void dump_pcm(AudioPlayer* p, const int16_t* pcm, size_t bytes) {
    const uint64_t cap =
        static_cast<uint64_t>(p->sampleRate) * p->channels * 2 * kDumpMaxSeconds;
    if (p->dumpBytes >= cap) {
        if (p->dumpFile) { std::fclose(p->dumpFile); p->dumpFile = nullptr; }
        return;
    }
    if (!p->dumpFile) {
        static std::atomic<int> s_dumpFiles{0};
        if (s_dumpFiles.fetch_add(1, std::memory_order_relaxed) >= kDumpMaxFiles) {
            p->dumpBytes = cap;
            return;
        }
        const char* dir = std::getenv("KUDROID_AUDIO_DUMP_DIR");
        if ((!dir || !*dir) && kudroid_current_log_dir) {
            dir = kudroid_current_log_dir();
        }
        char path[1024];
        std::snprintf(path, sizeof(path), "%s/audio_dump_%p.wav", dir && *dir ? dir : ".",
                      static_cast<void*>(p));
        p->dumpFile = std::fopen(path, "wb");
        if (!p->dumpFile) { p->dumpBytes = cap; return; }
        std::fprintf(stderr, "[KuDroidAudio] dumping source PCM to %s rate=%.0f channels=%u\n",
                     path, p->sampleRate, p->channels);
        const uint8_t blank[44] = {};
        std::fwrite(blank, 1, sizeof(blank), p->dumpFile);
    }
    std::fwrite(pcm, 1, bytes, p->dumpFile);
    p->dumpBytes += bytes;
    // The header is rewritten about twice a second, not per write: this runs on the
    // pump thread and every seek+flush is a syscall pair on the audio path.
    const uint64_t headerEvery = static_cast<uint64_t>(p->sampleRate) * p->channels;
    if (p->dumpBytes < cap && p->dumpBytes - p->dumpHeaderBytes < headerEvery &&
        p->dumpHeaderBytes != 0) {
        return;
    }
    p->dumpHeaderBytes = p->dumpBytes;
    auto le32 = [](uint8_t* d, uint32_t v) { for (int i = 0; i < 4; ++i) d[i] = (v >> (8 * i)) & 0xff; };
    auto le16 = [](uint8_t* d, uint16_t v) { d[0] = v & 0xff; d[1] = v >> 8; };
    uint8_t h[44];
    std::memcpy(h, "RIFF", 4);
    le32(h + 4, static_cast<uint32_t>(36 + p->dumpBytes));
    std::memcpy(h + 8, "WAVEfmt ", 8);
    le32(h + 16, 16);
    le16(h + 20, 1);
    le16(h + 22, static_cast<uint16_t>(p->channels));
    le32(h + 24, static_cast<uint32_t>(p->sampleRate));
    le32(h + 28, static_cast<uint32_t>(p->sampleRate * p->channels * 2));
    le16(h + 32, static_cast<uint16_t>(p->channels * 2));
    le16(h + 34, 16);
    std::memcpy(h + 36, "data", 4);
    le32(h + 40, static_cast<uint32_t>(p->dumpBytes));
    std::fseek(p->dumpFile, 0, SEEK_SET);
    std::fwrite(h, 1, sizeof(h), p->dumpFile);
    std::fseek(p->dumpFile, 0, SEEK_END);
    std::fflush(p->dumpFile);
}

static int32_t player_write_pcm(AudioPlayer* p, const void* data, uint32_t sizeBytes,
                                bool blocking = true, bool submittedBuffer = false,
                                int64_t timeoutNanos = -1) {
    if (!p || !data || sizeBytes == 0) return 0;
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::nanoseconds(timeoutNanos > 0 ? timeoutNanos : 0);
    std::unique_lock<std::timed_mutex> writer(p->writeMtx, std::defer_lock);
    if (blocking && timeoutNanos < 0) writer.lock();
    else if (!(blocking ? writer.try_lock_until(deadline) : writer.try_lock())) {
        return submittedBuffer ? -2 : 0;
    }
    const size_t ch = p->channels;
    const size_t bpf = player_bytes_per_frame(p);
    const size_t frames = sizeBytes / bpf;
    if (!frames) return 0;
    // Reused per thread: no allocation on the steady-state write path.
    static thread_local std::vector<int16_t> converted;
    converted.resize(frames * ch);
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < converted.size(); ++i) {
        if (p->bitsPerSample == 16) {
            std::memcpy(&converted[i], bytes + i * 2, 2);
        } else if (p->bitsPerSample == 32 && p->floatSamples) {
            float value;
            std::memcpy(&value, bytes + i * 4, 4);
            if (!std::isfinite(value)) value = 0;
            converted[i] = static_cast<int16_t>(std::lrintf(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
        } else if (p->bitsPerSample == 32) {
            int32_t value;
            std::memcpy(&value, bytes + i * 4, 4);
            converted[i] = static_cast<int16_t>(value / 65536);
        } else if (p->bitsPerSample == 8) {
            converted[i] = static_cast<int16_t>((static_cast<int>(bytes[i]) - 128) * 256);
        } else return -2;
    }
    if (audio_dump_enabled()) dump_pcm(p, converted.data(), converted.size() * sizeof(int16_t));
#if defined(__APPLE__)
    {
        auto control = player_control_lock(p);
        if (!control.owns_lock()) return -1;
        if (!open_audio_queue(p)) return -1;
    }
#endif
    size_t written = 0;
    std::unique_lock<std::mutex> lock(p->mtx);
    if (p->shutdown) return -3;
    if (p->outputError) return p->outputError;
    if (p->ring.empty()) p->ring.resize(kRingBufferFrames * ch);
    // Buffer-queue submissions must be accepted whole.
    if (submittedBuffer && frames > kRingBufferFrames - p->ringCount) return -2;
    const uint64_t generation = p->generation;
    // Buffer-queue submissions are whole buffers the app sized itself, non-blocking
    // writers learn the room from the return value, and a stream that is not playing yet
    // may prefill the whole ring; only a blocking write to a playing stream is held to the
    // shorter fill level.
    const size_t shortFill = std::min(
        kRingBufferFrames,
        std::max<size_t>(static_cast<size_t>(p->sampleRate * kBlockingFillSeconds),
                         2 * kAudioQueueFramesPerBuffer));
    while (written < frames) {
        if (p->shutdown || p->outputError || generation != p->generation) break;
        const size_t fillLimit =
            (blocking && !submittedBuffer && p->playState == SL_PLAYSTATE_PLAYING)
                ? shortFill
                : kRingBufferFrames;
        const size_t room = fillLimit > p->ringCount ? fillLimit - p->ringCount : 0;
        if (!room) {
            if (!blocking || p->playState != SL_PLAYSTATE_PLAYING ||
                g_hostAudioSuspended.load(std::memory_order_acquire)) break;
            if (timeoutNanos >= 0) {
                if (p->cv.wait_until(lock, deadline) == std::cv_status::timeout) break;
            } else p->cv.wait(lock);
            continue;
        }
        const size_t count = std::min(room, frames - written);
        const size_t tail = (p->ringHead + p->ringCount) % kRingBufferFrames;
        const size_t first = std::min(count, kRingBufferFrames - tail);
        std::memcpy(p->ring.data() + tail * ch, converted.data() + written * ch,
                    first * ch * sizeof(int16_t));
        if (first < count) {
            std::memcpy(p->ring.data(), converted.data() + (written + first) * ch,
                        (count - first) * ch * sizeof(int16_t));
        }
        p->ringCount += count;
        written += count;
        p->framesWritten.fetch_add(count, std::memory_order_relaxed);
        if (submittedBuffer) {
            p->bufferEnds.push_back(p->framesWritten.load(std::memory_order_relaxed));
            p->pendingCount = static_cast<uint32_t>(p->bufferEnds.size());
        }
#if !defined(__APPLE__)
        if (!p->workerRunning) {
            p->workerRunning = true;
            std::thread(audio_worker, find_player(p->iface)).detach();
        }
#endif
        p->cv.notify_all();
    }
    return written ? static_cast<int32_t>(written * bpf) :
                     p->shutdown ? -3 : p->outputError;
}

// Called with the ring mutex held.
static void reset_audio_ring(AudioPlayer* p) {
    ++p->generation;
    p->outputError = 0;
    p->ringHead = p->ringCount = 0;
    p->framesRead = 0;
    p->bufferEnds.clear();
    p->pendingCount = p->queueIndex = 0;
    p->framesWritten.store(0, std::memory_order_relaxed);
    p->framesPlayed.store(0, std::memory_order_relaxed);
    p->cv.notify_all();
}

#if defined(__APPLE__)
static OSStatus reset_audio_output(AudioPlayer* p) {
    if (!p->aq) return noErr;
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        p->aqResetting = true;
        p->aqNeedsReset = true;
    }
    p->started = false;
    OSStatus st = AudioQueueStop(p->aq, true);
    if (st == noErr) st = AudioQueueReset(p->aq);
    for (int i = 0; i < kAudioQueueNumBuffers && st == noErr; ++i) {
        auto* buffer = p->aqBuffers[i];
        p->aqBufferFrames[i] = 0;
        p->aqBufferGeneration[i] = p->generation;
        std::memset(buffer->mAudioData, 0, buffer->mAudioDataBytesCapacity);
        buffer->mAudioDataByteSize = buffer->mAudioDataBytesCapacity;
        st = AudioQueueEnqueueBuffer(p->aq, buffer, 0, nullptr);
    }
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        p->aqResetting = false;
        p->aqNeedsReset = st != noErr;
    }
    return st;
}

// Called with the control mutex held.
static OSStatus start_audio_output(AudioPlayer* p) {
    if (g_hostAudioSuspended.load(std::memory_order_acquire)) return noErr;
    bool needsReset;
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        needsReset = p->aqNeedsReset || p->outputError != 0;
    }
    OSStatus st = needsReset ? reset_audio_output(p) : noErr;
    if (st == noErr) {
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            p->outputError = 0;
        }
        st = AudioQueueStart(p->aq, nullptr);
    }
    p->started = st == noErr;
    if (st != noErr) {
        std::lock_guard<std::mutex> lock(p->mtx);
        p->outputError = -1;
        p->aqNeedsReset = true;
        std::fprintf(stderr, "[KuDroidAudio] output restart failed status=%d\n", static_cast<int>(st));
    }
    p->cv.notify_all();
    return st;
}

static std::vector<std::shared_ptr<AudioPlayer>> snapshot_audio_players() {
    std::lock_guard<std::mutex> lock(g_players_mtx);
    std::vector<std::shared_ptr<AudioPlayer>> players;
    players.reserve(g_players.size());
    for (const auto& kv : g_players) players.push_back(kv.second);
    return players;
}

extern "C" void kudroid_audio_session_suspend(void) {
    g_hostAudioSuspended.store(true, std::memory_order_release);
    size_t paused = 0;
    for (const auto& p : snapshot_audio_players()) {
        auto control = player_control_lock(p.get());
        if (!control.owns_lock()) continue;
        if (p->aq && p->started) {
            ++paused;
            const OSStatus st = AudioQueuePause(p->aq);
            if (st != noErr) {
                std::lock_guard<std::mutex> lock(p->mtx);
                p->aqNeedsReset = true;
                std::fprintf(stderr, "[KuDroidAudio] output pause failed status=%d\n", static_cast<int>(st));
            }
        }
        p->started = false;
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            p->cv.notify_all();
        }
    }
    std::fprintf(stderr, "[KuDroidAudio] session suspended outputs=%zu\n", paused);
}

extern "C" void kudroid_audio_session_resume(void) {
    if (!apple_activate_audio_session()) return;
    g_hostAudioSuspended.store(false, std::memory_order_release);
    size_t resumed = 0;
    for (const auto& p : snapshot_audio_players()) {
        auto control = player_control_lock(p.get());
        if (!control.owns_lock()) continue;
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            if (p->shutdown || p->playState != SL_PLAYSTATE_PLAYING) continue;
        }
        if (p->aq) {
            if (start_audio_output(p.get()) == noErr) ++resumed;
        } else if (open_audio_queue(p.get()) && p->started) ++resumed;
    }
    std::fprintf(stderr, "[KuDroidAudio] session resumed outputs=%zu\n", resumed);
}
#endif

static int32_t set_player_state(AudioPlayer* p, uint32_t state, bool reset = false) {
    auto control = player_control_lock(p);
    if (!control.owns_lock()) return -1;
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        if (p->shutdown) return -3;
        p->playState = state;
        if (reset) reset_audio_ring(p);
        p->cv.notify_all();
    }
#if defined(__APPLE__)
    if (state == SL_PLAYSTATE_PLAYING && p->aaudioDataCallback != nullptr && !p->aq) {
        if (!open_audio_queue(p)) {
            std::lock_guard<std::mutex> lock(p->mtx);
            p->outputError = -1;
            p->cv.notify_all();
            return -1;
        }
    }
    if (p->aq) {
        OSStatus st = reset ? reset_audio_output(p) : noErr;
        if (st == noErr && state == SL_PLAYSTATE_PLAYING &&
            !g_hostAudioSuspended.load(std::memory_order_acquire)) {
            st = start_audio_output(p);
        } else {
            if (st == noErr && p->started) st = AudioQueuePause(p->aq);
            p->started = false;
        }
        if (st != noErr) {
            std::lock_guard<std::mutex> lock(p->mtx);
            p->outputError = -1;
            p->cv.notify_all();
            return -1;
        }
    }
#endif
    return 0;
}

static void close_player(std::shared_ptr<AudioPlayer> p) {
    if (g_audioCallbackPlayer == p.get()) {
        {
            std::lock_guard<std::mutex> lock(p->mtx);
            p->shutdown = true;
            p->cv.notify_all();
        }
        // Synchronous disposal must complete off the callback thread.
        std::thread([p] { close_player(p); }).detach();
        return;
    }
    std::lock_guard<std::mutex> control(p->controlMtx);
    {
        std::lock_guard<std::mutex> lock(p->mtx);
        p->shutdown = true;
        p->cv.notify_all();
    }
#if defined(__APPLE__)
    if (p->aq) AudioQueueDispose(p->aq, true);
    p->aq = nullptr;
    for (auto& buffer : p->aqBuffers) buffer = nullptr;
    delete static_cast<std::shared_ptr<AudioPlayer>*>(p->aqUserData);
    p->aqUserData = nullptr;
#endif
}

