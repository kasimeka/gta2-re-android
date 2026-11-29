// Native Android AAudio mixer for GTA2 (SFX samples + IMA ADPCM WAV streams).
#include "sound/audio.h"
#include "common/alloc_check.h"

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_AUDIO", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_AUDIO", __VA_ARGS__)

namespace
{
// Output speakers: stereo, or 5.1 (FL, FR, FC, LFE, BL, BR) when the system spatializes it (sound3d slice).
constexpr int kMaxOutChannels = 6;
// Frames mixed per pass; a callback asking for more is mixed in several passes.
constexpr int kMixFrames = 2048;

struct ActiveSample
{
    std::vector<int16_t> pcm; // interleaved stereo or mono converted to mono/stereo
    int channels = 1;
    double pos = 0.0;
    int rate = 22050; // Hz the game plays it at; stepped through at rate / the output's rate
    int loops = 1; // 0 = infinite
    int loopStart = 0;
    int loopEnd = 0;
    float gainL = 1.0f;
    float gainR = 1.0f;
    // A sound placed around the listener (3D): its downmix goes to each output speaker at these gains.
    bool placed = false;
    std::array<float, kMaxOutChannels> speakerGains{};
    bool playing = false;
};

struct ActiveStream
{
    std::vector<int16_t> pcm;
    int channels = 1;
    int sampleRate = 22050; // the file's
    int rate = 22050;       // Hz it plays at (the game may change it); stepped through at rate / the output's rate
    double pos = 0.0;
    int loops = 1;
    float gain = 1.0f;
    bool playing = false;
};

std::mutex gAudioMu;
std::unordered_map<int, ActiveSample> gSamples;
std::unordered_map<int, ActiveStream> gStreams;
std::atomic<float> gMasterVol{1.0f};
AAudioStream* gOutStream = nullptr;
// The open stream's rate, the device's own (asking for another puts a resampler and the slow path in between).
std::atomic<int> gOutRate{48000};
int gOutChannels = 2; // of the open stream; set before it opens (gta2_audio_set_output_channels)

// IMA ADPCM tables
const int kImaIndexTable[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
const int kImaStepTable[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

inline int16_t ImaStep(uint8_t nibble, int& predictor, int& stepIdx)
{
    int step = kImaStepTable[stepIdx];
    int diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    if (nibble & 8)
        predictor -= diff;
    else
        predictor += diff;
    predictor = std::clamp(predictor, -32768, 32767);
    stepIdx = std::clamp(stepIdx + kImaIndexTable[nibble & 0xF], 0, 88);
    return static_cast<int16_t>(predictor);
}

bool LoadWavFile(const char* path, ActiveStream& out)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 44)
    {
        fclose(f);
        return false;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    fread(buf.data(), 1, buf.size(), f);
    fclose(f);

    if (memcmp(buf.data(), "RIFF", 4) != 0 || memcmp(buf.data() + 8, "WAVE", 4) != 0)
    {
        return false;
    }

    uint16_t audioFmt = 1, channels = 1, blockAlign = 2, bitsPerSample = 16;
    uint32_t sampleRate = 22050;
    const uint8_t* dataPtr = nullptr;
    uint32_t dataSize = 0;

    size_t off = 12;
    while (off + 8 <= buf.size())
    {
        uint32_t csz = 0;
        memcpy(&csz, buf.data() + off + 4, 4);
        if (off + 8 + csz > buf.size()) csz = static_cast<uint32_t>(buf.size() - off - 8);
        if (memcmp(buf.data() + off, "fmt ", 4) == 0 && csz >= 16)
        {
            memcpy(&audioFmt, buf.data() + off + 8, 2);
            memcpy(&channels, buf.data() + off + 10, 2);
            memcpy(&sampleRate, buf.data() + off + 12, 4);
            memcpy(&blockAlign, buf.data() + off + 20, 2);
            memcpy(&bitsPerSample, buf.data() + off + 22, 2);
        }
        else if (memcmp(buf.data() + off, "data", 4) == 0)
        {
            dataPtr = buf.data() + off + 8;
            dataSize = csz;
        }
        off += 8 + csz + (csz & 1);
    }

    if (!dataPtr || dataSize == 0 || channels == 0 || sampleRate == 0) return false;

    out.channels = channels;
    out.sampleRate = static_cast<int>(sampleRate);
    out.rate = out.sampleRate;
    out.pcm.clear();

    if (audioFmt == 1) // PCM
    {
        if (bitsPerSample == 16)
        {
            size_t count = dataSize / 2;
            out.pcm.resize(count);
            memcpy(out.pcm.data(), dataPtr, count * 2);
        }
        else if (bitsPerSample == 8)
        {
            out.pcm.resize(dataSize);
            for (size_t i = 0; i < dataSize; ++i)
            {
                out.pcm[i] = static_cast<int16_t>((static_cast<int>(dataPtr[i]) - 128) << 8);
            }
        }
        return !out.pcm.empty();
    }
    else if (audioFmt == 0x11 && blockAlign >= 4 * channels) // IMA ADPCM
    {
        const uint32_t numBlocks = dataSize / blockAlign;
        out.pcm.reserve(static_cast<size_t>(numBlocks) * blockAlign * 2);
        for (uint32_t b = 0; b < numBlocks; ++b)
        {
            const uint8_t* blk = dataPtr + static_cast<size_t>(b) * blockAlign;
            int pred[2] = {0, 0};
            int idx[2] = {0, 0};
            for (int c = 0; c < channels && c < 2; ++c)
            {
                int16_t p = 0;
                memcpy(&p, blk + c * 4, 2);
                pred[c] = p;
                idx[c] = std::clamp<int>(blk[c * 4 + 2], 0, 88);
                out.pcm.push_back(static_cast<int16_t>(pred[c]));
            }
            const uint8_t* p = blk + channels * 4;
            const uint8_t* end = blk + blockAlign;
            if (channels == 1)
            {
                while (p < end)
                {
                    uint8_t byte = *p++;
                    out.pcm.push_back(ImaStep(byte & 0xF, pred[0], idx[0]));
                    out.pcm.push_back(ImaStep(byte >> 4, pred[0], idx[0]));
                }
            }
            else
            {
                while (p + 8 <= end)
                {
                    int16_t l[8], r[8];
                    for (int i = 0; i < 4; ++i)
                    {
                        uint8_t byte = p[i];
                        l[i * 2] = ImaStep(byte & 0xF, pred[0], idx[0]);
                        l[i * 2 + 1] = ImaStep(byte >> 4, pred[0], idx[0]);
                    }
                    for (int i = 0; i < 4; ++i)
                    {
                        uint8_t byte = p[4 + i];
                        r[i * 2] = ImaStep(byte & 0xF, pred[1], idx[1]);
                        r[i * 2 + 1] = ImaStep(byte >> 4, pred[1], idx[1]);
                    }
                    for (int i = 0; i < 8; ++i)
                    {
                        out.pcm.push_back(l[i]);
                        out.pcm.push_back(r[i]);
                    }
                    p += 8;
                }
            }
        }
        return !out.pcm.empty();
    }
    return false;
}

// Mixes frames [0, numFrames) of everything playing into mix (numFrames * nch floats, zeroed), advancing each.
void MixInto(float* mix, int numFrames, int nch, double outRate)
{
    for (auto& kv : gSamples)
    {
        ActiveSample& s = kv.second;
        if (!s.playing || s.pcm.empty()) continue;
        const int totalFrames = static_cast<int>(s.pcm.size()) / s.channels;
        if (totalFrames <= 0) continue;
        const int endFrame = (s.loopEnd > 0 && s.loopEnd <= totalFrames) ? s.loopEnd : totalFrames;
        const int startFrame = (s.loopStart >= 0 && s.loopStart < endFrame) ? s.loopStart : 0;
        const double step = s.rate / outRate;

        for (int i = 0; i < numFrames; ++i)
        {
            int idx = static_cast<int>(s.pos);
            if (idx >= endFrame)
            {
                if (s.loops == 0 || --s.loops > 0)
                {
                    s.pos = static_cast<double>(startFrame);
                    idx = startFrame;
                }
                else
                {
                    s.playing = false;
                    break;
                }
            }
            float l = 0.0f, r = 0.0f;
            if (s.channels == 1)
            {
                float v = s.pcm[idx] * (1.0f / 32768.0f);
                l = v;
                r = v;
            }
            else
            {
                l = s.pcm[idx * 2] * (1.0f / 32768.0f);
                r = s.pcm[idx * 2 + 1] * (1.0f / 32768.0f);
            }
            float* frame = &mix[static_cast<size_t>(i) * nch];
            if (s.placed)
            {
                const float mono = 0.5f * (l + r);
                for (int c = 0; c < nch; ++c)
                {
                    frame[c] += mono * s.speakerGains[c];
                }
            }
            else
            {
                frame[0] += l * s.gainL;
                frame[1] += r * s.gainR;
            }
            s.pos += step;
        }
    }

    for (auto& kv : gStreams)
    {
        ActiveStream& st = kv.second;
        if (!st.playing || st.pcm.empty()) continue;
        const int totalFrames = static_cast<int>(st.pcm.size()) / st.channels;
        if (totalFrames <= 0) continue;
        const double step = st.rate / outRate;

        for (int i = 0; i < numFrames; ++i)
        {
            int idx = static_cast<int>(st.pos);
            if (idx >= totalFrames)
            {
                if (st.loops == 0 || --st.loops > 0)
                {
                    st.pos = 0.0;
                    idx = 0;
                }
                else
                {
                    st.playing = false;
                    break;
                }
            }
            float l = 0.0f, r = 0.0f;
            if (st.channels == 1)
            {
                float v = st.pcm[idx] * (1.0f / 32768.0f);
                l = v;
                r = v;
            }
            else
            {
                l = st.pcm[idx * 2] * (1.0f / 32768.0f);
                r = st.pcm[idx * 2 + 1] * (1.0f / 32768.0f);
            }
            mix[static_cast<size_t>(i) * nch] += l * st.gain;
            mix[static_cast<size_t>(i) * nch + 1] += r * st.gain;
            st.pos += step;
        }
    }
}

// The audio thread: no allocation, one lock per pass.
aaudio_data_callback_result_t AudioCallback(AAudioStream*, void*, void* audioData, int32_t numFrames)
{
    static std::array<float, size_t{kMixFrames} * kMaxOutChannels> mix;
    const AllocCheck::Counts allocsBefore = AllocCheck::ThisThread();
    auto* out = static_cast<int16_t*>(audioData);
    const int nch = gOutChannels;
    const double outRate = gOutRate.load(std::memory_order_relaxed);
    const float master = gMasterVol.load(std::memory_order_relaxed);
    for (int done = 0; done < numFrames;)
    {
        const int frames = std::min(numFrames - done, kMixFrames);
        std::fill_n(mix.begin(), static_cast<size_t>(frames) * nch, 0.0f);
        {
            std::lock_guard<std::mutex> lk(gAudioMu);
            MixInto(mix.data(), frames, nch, outRate);
        }
        int16_t* dst = out + static_cast<ptrdiff_t>(done) * nch;
        for (int i = 0; i < frames * nch; ++i)
        {
            dst[i] = static_cast<int16_t>(std::clamp(mix[static_cast<size_t>(i)] * master, -1.0f, 1.0f) * 32767.0f);
        }
        done += frames;
    }
    AllocCheck::AssertNoneSince(allocsBefore, "audio callback");
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void ComputeGains(int volume, int pan, float& gainL, float& gainR)
{
    const float v = std::clamp(volume, 0, 127) / 127.0f;
    const float p = std::clamp(pan, 0, 127) / 127.0f; // 0 = left, 64 = center, 127 = right
    gainL = v * std::min(1.0f, 2.0f * (1.0f - p));
    gainR = v * std::min(1.0f, 2.0f * p);
}
} // namespace

extern "C" {

void gta2_audio_init()
{
    if (gOutStream) return;
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) return;

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    // Six channels are taken as 5.1; the game usage lets the system spatialize them for headphones.
    AAudioStreamBuilder_setChannelCount(builder, gOutChannels);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
    // The device's own rate (none requested) and normal buffers: callbacks every 10-20 ms rather than every couple,
    // still well inside one 33 ms game step.
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setDataCallback(builder, AudioCallback, nullptr);

    aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &gOutStream);
    AAudioStreamBuilder_delete(builder);
    if (res == AAUDIO_OK && gOutStream)
    {
        gOutRate.store(AAudioStream_getSampleRate(gOutStream), std::memory_order_relaxed);
        AAudioStream_requestStart(gOutStream);
        LOGI("AAudio mixer started at %d Hz, %d channels, %d frames a burst", gOutRate.load(), gOutChannels,
             AAudioStream_getFramesPerBurst(gOutStream));
    }
    else
    {
        LOGE("AAudio openStream failed: %d", res);
        gOutStream = nullptr;
    }
}

void gta2_audio_shutdown()
{
    if (gOutStream)
    {
        AAudioStream_requestStop(gOutStream);
        AAudioStream_close(gOutStream);
        gOutStream = nullptr;
    }
    gta2_audio_reset();
}

void gta2_audio_reset()
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    gSamples.clear();
    gStreams.clear();
}

void gta2_audio_set_paused(int paused)
{
    if (paused)
    {
        if (gOutStream)
        {
            AAudioStream_requestPause(gOutStream);
        }
        return;
    }
    if (gOutStream)
    {
        aaudio_stream_state_t st = AAudioStream_getState(gOutStream);
        if (st == AAUDIO_STREAM_STATE_DISCONNECTED ||
            st == AAUDIO_STREAM_STATE_CLOSED ||
            st == AAUDIO_STREAM_STATE_CLOSING ||
            st == AAUDIO_STREAM_STATE_UNKNOWN)
        {
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
        else
        {
            aaudio_result_t r = AAudioStream_requestStart(gOutStream);
            if (r == AAUDIO_OK)
            {
                return;
            }
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
    }
    gta2_audio_init();
}

void gta2_audio_set_master_volume(int volume)
{
    gMasterVol.store(std::clamp(volume, 0, 127) / 127.0f, std::memory_order_relaxed);
}

void gta2_audio_sample_start(int id, const void* data, int len, int rate, int format, int loops, int loopStart, int loopEnd,
                             int volume, int pan)
{
    if (!data || len <= 0 || rate <= 0) return;
    const bool is16 = (format & 1) != 0;   // DIG_F_16BITS_MASK
    const bool isStereo = (format & 2) != 0; // DIG_F_STEREO_MASK

    ActiveSample s;
    s.channels = isStereo ? 2 : 1;
    s.rate = rate;
    s.loops = loops;
    s.loopStart = loopStart;
    s.loopEnd = loopEnd;
    ComputeGains(volume, pan, s.gainL, s.gainR);
    s.playing = true;

    if (is16)
    {
        const int count = len / 2;
        s.pcm.resize(count);
        memcpy(s.pcm.data(), data, static_cast<size_t>(count) * 2);
    }
    else
    {
        const auto* src = static_cast<const uint8_t*>(data);
        s.pcm.resize(len);
        for (int i = 0; i < len; ++i)
        {
            s.pcm[i] = static_cast<int16_t>((static_cast<int>(src[i]) - 128) << 8);
        }
    }

    std::lock_guard<std::mutex> lk(gAudioMu);
    gSamples[id] = std::move(s);
}

void gta2_audio_sample_update(int id, int volume, int pan, int rate)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gSamples.find(id);
    if (it != gSamples.end())
    {
        ComputeGains(volume, pan, it->second.gainL, it->second.gainR);
        if (rate > 0) it->second.rate = rate;
    }
}

void gta2_audio_set_output_channels(int channels)
{
    const int wanted = channels == kMaxOutChannels ? kMaxOutChannels : 2;
    if (wanted == gOutChannels)
    {
        return;
    }
    const bool wasOpen = gOutStream != nullptr;
    if (wasOpen)
    {
        AAudioStream_requestStop(gOutStream);
        AAudioStream_close(gOutStream);
        gOutStream = nullptr;
    }
    gOutChannels = wanted;
    if (wasOpen)
    {
        gta2_audio_init(); // what was playing carries on in the new layout
    }
}

int gta2_audio_output_channels()
{
    return gOutChannels;
}

void gta2_audio_sample_place(int id, const float* speakerGains)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gSamples.find(id);
    if (it != gSamples.end())
    {
        it->second.placed = true;
        std::copy(speakerGains, speakerGains + kMaxOutChannels, it->second.speakerGains.begin());
    }
}

void gta2_audio_sample_stop(int id)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gSamples.find(id);
    if (it != gSamples.end()) it->second.playing = false;
}

int gta2_audio_stream_open(int id, const char* path)
{
    if (!path) return 0;
    ActiveStream st;
    if (!LoadWavFile(path, st)) return 0;
    std::lock_guard<std::mutex> lk(gAudioMu);
    gStreams[id] = std::move(st);
    return 1;
}

void gta2_audio_stream_close(int id)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    gStreams.erase(id);
}

void gta2_audio_stream_start(int id, int loops)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gStreams.find(id);
    if (it != gStreams.end())
    {
        it->second.loops = loops;
        it->second.playing = true;
    }
}

int gta2_audio_stream_playing(int id)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gStreams.find(id);
    return (it != gStreams.end() && it->second.playing) ? 1 : 0;
}

void gta2_audio_stream_set(int id, int volume, int rate)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gStreams.find(id);
    if (it != gStreams.end())
    {
        it->second.gain = std::clamp(volume, 0, 127) / 127.0f;
        if (rate > 0) it->second.rate = rate;
    }
}

void gta2_audio_stream_seek(int id, int ms)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gStreams.find(id);
    if (it != gStreams.end())
    {
        it->second.pos = std::max(0.0, ms * 0.001 * it->second.sampleRate);
    }
}

int gta2_audio_stream_ms(int id, int which)
{
    std::lock_guard<std::mutex> lk(gAudioMu);
    auto it = gStreams.find(id);
    if (it == gStreams.end() || it->second.sampleRate <= 0) return 0;
    const ActiveStream& st = it->second;
    const int totalFrames = static_cast<int>(st.pcm.size()) / std::max(1, st.channels);
    if (which == 0)
    {
        return static_cast<int>(totalFrames * 1000.0 / st.sampleRate);
    }
    return static_cast<int>(st.pos * 1000.0 / st.sampleRate);
}

} // extern "C"
