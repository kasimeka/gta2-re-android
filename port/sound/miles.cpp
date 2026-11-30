// Miles Sound System calls used by the game (55 of them), over the port's AAudio
// mixer (sound/audio.cpp).
//
// Effects: the game points samples at PCM inside its loaded sound bank; each
// handle owns a mixer voice, which plays that PCM in place.
// Status ("is it still playing?") is answered here from the sample's real
// duration on the wall clock, so game logic keeps the original pacing even
// while the mixer is paused.
// Streams (speech, radio, music) are IMA ADPCM WAV files decoded and played
// by the mixer on a stream voice; their status and position come from there.
#include "3rdParty/mss.h"
#include "common/normalise_path.h"
#include "sound/audio.h"
#include "sound3d/sound3d.h"
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <optional>
#include <type_traits>

extern "C" double gta2_port_now_ms();



namespace
{
struct Sample
{
    PortAudio::SampleVoice voice;
    const void* data = nullptr;
    U32 len = 0;
    S32 rate = 22050;
    S32 format = DIG_F_MONO_16;
    S32 loops = 1;
    S32 loopStart = 0;
    S32 loopEnd = -1;
    S32 volume = 127;
    S32 pan = 64;
    double startMs = -1;
    bool stopped = false;
    // 3D samples: placed around the listener by the sound3d slice. Miles axes: x right, z ahead, in blocks.
    bool is3d = false;
    F32 x = 0.0f;
    F32 z = 0.0f;
    F32 minDist = 1.0f;
    F32 maxDist = 16.0f;
};

struct Stream
{
    PortAudio::StreamVoice voice;
    S32 loops = 1;
    S32 rate = 22050;
    S32 volume = 127;
};

double Now()
{
    return gta2_port_now_ms();
}

U32 Status(const Sample* s)
{
    if (!s || s->startMs < 0 || s->stopped)
    {
        return SMP_DONE;
    }
    if (s->loops == 0)
    {
        return SMP_PLAYING; // loops until ended
    }
    const int bytesPerFrame = ((s->format & DIG_F_16BITS_MASK) ? 2 : 1) * ((s->format & DIG_F_STEREO_MASK) ? 2 : 1);
    const double ms = s->rate > 0 ? 1000.0 * s->len / (static_cast<double>(s->rate) * bytesPerFrame) * s->loops : 0;
    return Now() - s->startMs < ms ? SMP_PLAYING : SMP_DONE;
}

bool Playing(const Sample* s)
{
    return Status(s) == SMP_PLAYING;
}

static_assert(std::is_same_v<PortSound3d::SpeakerGains, PortAudio::SpeakerGains>);

PortAudio::Mix MixOf(const Sample* s)
{
    if (s->is3d)
    {
        return PortSound3d::Place(s->x, s->z, s->minDist, s->maxDist, s->volume, gta2_audio_output_channels());
    }
    return PortAudio::Panned(s->volume, s->pan);
}

std::optional<uint32_t> RateHz(S32 rate)
{
    return rate > 0 ? std::optional<uint32_t>{static_cast<uint32_t>(rate)} : std::nullopt;
}

// Miles loop count: 0 loops until ended.
PortAudio::Plays PlaysOf(S32 loops)
{
    return loops == 0 ? PortAudio::Plays{PortAudio::Forever{}} : PortAudio::Plays{static_cast<uint32_t>(std::max<S32>(loops, 1))};
}

PortAudio::PcmView PcmOf(const Sample* s)
{
    return {{static_cast<const uint8_t*>(s->data), s->data ? s->len : 0},
            (s->format & DIG_F_16BITS_MASK) ? PortAudio::Bits::Sixteen : PortAudio::Bits::Eight,
            (s->format & DIG_F_STEREO_MASK) ? PortAudio::Layout::Stereo : PortAudio::Layout::Mono};
}

void Start(Sample* s)
{
    s->startMs = Now();
    s->stopped = false;
    const PortAudio::PcmView pcm = PcmOf(s);
    const std::optional<uint32_t> rate = RateHz(s->rate);
    const uint32_t frames = pcm.Frames();
    if (!rate || frames == 0)
    {
        return;
    }
    // Miles' loop block, in frames here; an end of -1 (or past the data) is the sample's end.
    const auto end = static_cast<uint32_t>(s->loopEnd);
    const auto start = static_cast<uint32_t>(s->loopStart);
    const uint32_t loopEnd = s->loopEnd > 0 && end <= frames ? end : frames;
    const uint32_t loopStart = s->loopStart >= 0 && start < loopEnd ? start : 0;
    PortAudio::StartSample(s->voice, {pcm, *rate, PlaysOf(s->loops), loopStart, loopEnd}, MixOf(s));
}

void Stop(Sample* s)
{
    if (Playing(s))
    {
        PortAudio::StopSample(s->voice);
    }
    s->stopped = true;
}

void Update(Sample* s)
{
    if (Playing(s))
    {
        PortAudio::TuneSample(s->voice, RateHz(s->rate), MixOf(s));
    }
}

void Release(Sample* s)
{
    PortAudio::ReleaseSampleVoice(s->voice);
    delete s;
}

Sample* AsSample(void* h)
{
    return static_cast<Sample*>(h);
}

Stream* AsStream(HSTREAM h)
{
    return reinterpret_cast<Stream*>(h);
}

void Tune(const Stream* s)
{
    PortAudio::TuneStream(s->voice, RateHz(s->rate), std::clamp<S32>(s->volume, 0, 127) / 127.0f);
}

int gDriver;
} // namespace

extern "C" {

S32 AILCALL AIL_startup(void)
{
    return 1;
}
void AILCALL AIL_shutdown(void)
{
}
S32 AILCALL AIL_set_preference(U32, S32 value)
{
    return value;
}
void AILCALL AIL_delay(S32)
{
}
void FAR* AILCALL AIL_mem_alloc_lock(U32 size)
{
    return malloc(size);
}
void AILCALL AIL_mem_free_lock(void FAR* p)
{
    PortAudio::Sync(); // the sound bank: no voice reads it any more
    free(p);
}
S32 AILCALL AIL_waveOutOpen(HDIGDRIVER FAR* drvr, LPHWAVEOUT FAR*, S32, LPWAVEFORMAT)
{
    *drvr = reinterpret_cast<HDIGDRIVER>(&gDriver);
    gta2_audio_set_master_volume(127);
    gta2_audio_set_paused(0);
    return 0;
}
void AILCALL AIL_waveOutClose(HDIGDRIVER)
{
}
S32 AILCALL AIL_digital_handle_release(HDIGDRIVER)
{
    return 1;
}
S32 AILCALL AIL_digital_handle_reacquire(HDIGDRIVER)
{
    return 1;
}
void AILCALL AIL_set_digital_master_volume(HDIGDRIVER, S32 volume)
{
    gta2_audio_set_master_volume(volume);
}

// 2D samples
HSAMPLE AILCALL AIL_allocate_sample_handle(HDIGDRIVER)
{
    return reinterpret_cast<HSAMPLE>(new Sample{.voice = PortAudio::AcquireSampleVoice()});
}
void AILCALL AIL_release_sample_handle(HSAMPLE S)
{
    if (!S) return;
    Release(AsSample(S));
}
void AILCALL AIL_init_sample(HSAMPLE S)
{
    if (!S) return;
    Stop(AsSample(S));
    *AsSample(S) = Sample{.voice = AsSample(S)->voice};
}
void AILCALL AIL_set_sample_address(HSAMPLE S, void FAR* start, U32 len)
{
    AsSample(S)->data = start;
    AsSample(S)->len = len;
    AsSample(S)->loopStart = 0;
    AsSample(S)->loopEnd = -1;
}
void AILCALL AIL_set_sample_type(HSAMPLE S, S32 format, U32)
{
    AsSample(S)->format = format;
}
void AILCALL AIL_set_sample_playback_rate(HSAMPLE S, S32 rate)
{
    AsSample(S)->rate = rate;
    Update(AsSample(S));
}
void AILCALL AIL_set_sample_volume(HSAMPLE S, S32 volume)
{
    AsSample(S)->volume = volume;
    Update(AsSample(S));
}
void AILCALL AIL_set_sample_pan(HSAMPLE S, S32 pan)
{
    AsSample(S)->pan = pan;
    Update(AsSample(S));
}
void AILCALL AIL_set_sample_loop_count(HSAMPLE S, S32 count)
{
    AsSample(S)->loops = count;
}
void AILCALL AIL_set_sample_loop_block(HSAMPLE S, S32 start, S32 end)
{
    AsSample(S)->loopStart = start;
    AsSample(S)->loopEnd = end;
}
void AILCALL AIL_start_sample(HSAMPLE S)
{
    Start(AsSample(S));
}
void AILCALL AIL_end_sample(HSAMPLE S)
{
    Stop(AsSample(S));
}
U32 AILCALL AIL_sample_status(HSAMPLE S)
{
    return Status(AsSample(S));
}

// 3D samples. With the sound3d slice compiled in, one provider is offered under the name the game looks for
// (cSampleManager::Init3DProvider); without it, none, and the game keeps its 2D sound.
S32 AILCALL AIL_enumerate_3D_providers(HPROENUM FAR* next, HPROVIDER FAR* dest, C8 FAR* FAR* name)
{
    static C8 kName[] = "Microsoft DirectSound3D hardware support";
    if (*next != 0 || !PortSound3d::Available())
    {
        return 0;
    }
    *next = 1;
    *dest = 1;
    *name = kName;
    return 1;
}
M3DRESULT AILCALL AIL_open_3D_provider(HPROVIDER)
{
    return PortSound3d::Available() ? M3D_NOERR : 1;
}
void AILCALL AIL_close_3D_provider(HPROVIDER)
{
}
void AILCALL AIL_3D_provider_attribute(HPROVIDER, C8 FAR* name, void FAR* value)
{
    // The game reads this into one byte (Init3DProvider's u8 count), so only one is written.
    if (value && strcmp(name, "Maximum supported samples") == 0)
    {
        *static_cast<U8*>(value) = 16;
    }
}
void AILCALL AIL_set_3D_provider_preference(HPROVIDER, C8 FAR*, void FAR*)
{
}
H3DSAMPLE AILCALL AIL_allocate_3D_sample_handle(HPROVIDER)
{
    return reinterpret_cast<H3DSAMPLE>(new Sample{.voice = PortAudio::AcquireSampleVoice(), .is3d = true});
}
void AILCALL AIL_release_3D_sample_handle(H3DSAMPLE S)
{
    Release(reinterpret_cast<Sample*>(S));
}
S32 AILCALL AIL_set_3D_sample_info(H3DSAMPLE S, AILSOUNDINFO FAR* info)
{
    Sample* s = reinterpret_cast<Sample*>(S);
    s->data = info->data_ptr;
    s->len = info->data_len;
    s->rate = info->rate;
    s->format = (info->bits == 16 ? DIG_F_16BITS_MASK : 0) | (info->channels == 2 ? DIG_F_STEREO_MASK : 0);
    return 1;
}
void AILCALL AIL_set_3D_sample_playback_rate(H3DSAMPLE S, S32 rate)
{
    reinterpret_cast<Sample*>(S)->rate = rate;
    Update(reinterpret_cast<Sample*>(S));
}
void AILCALL AIL_set_3D_sample_volume(H3DSAMPLE S, S32 volume)
{
    reinterpret_cast<Sample*>(S)->volume = volume;
    Update(reinterpret_cast<Sample*>(S));
}
void AILCALL AIL_set_3D_sample_loop_count(H3DSAMPLE S, U32 loops)
{
    reinterpret_cast<Sample*>(S)->loops = static_cast<S32>(loops);
}
void AILCALL AIL_set_3D_sample_loop_block(H3DSAMPLE S, S32 start, S32 end)
{
    reinterpret_cast<Sample*>(S)->loopStart = start;
    reinterpret_cast<Sample*>(S)->loopEnd = end;
}
void AILCALL AIL_set_3D_sample_float_distances(H3DSAMPLE S, F32 maxDist, F32 minDist, F32, F32)
{
    Sample* s = reinterpret_cast<Sample*>(S);
    s->maxDist = maxDist;
    s->minDist = minDist;
    Update(s);
}
// Relative to the listener: the game passes (x, 0, -y) from the sound to the player (sound_obj).
void AILCALL AIL_set_3D_position(H3DPOBJECT obj, F32 x, F32, F32 z)
{
    Sample* s = reinterpret_cast<Sample*>(obj);
    s->x = x;
    s->z = z;
    Update(s);
}
void AILCALL AIL_start_3D_sample(H3DSAMPLE S)
{
    Start(reinterpret_cast<Sample*>(S));
}
void AILCALL AIL_end_3D_sample(H3DSAMPLE S)
{
    Stop(reinterpret_cast<Sample*>(S));
}
U32 AILCALL AIL_3D_sample_status(H3DSAMPLE S)
{
    return Status(reinterpret_cast<Sample*>(S));
}

// Streams (speech, radio stations, music)
HSTREAM AILCALL AIL_open_stream(HDIGDRIVER, char FAR* filename, S32)
{
    std::array<char, kMaxPath> path;
    NormalisePath(filename, path);
    const std::optional<PortAudio::StreamVoice> voice = PortAudio::OpenStream(path.data());
    if (!voice)
    {
        return nullptr; // missing or unreadable file: the game handles a null stream
    }
    return reinterpret_cast<HSTREAM>(new Stream{.voice = *voice});
}
void AILCALL AIL_close_stream(HSTREAM s)
{
    PortAudio::CloseStream(AsStream(s)->voice);
    delete AsStream(s);
}
void AILCALL AIL_start_stream(HSTREAM s)
{
    PortAudio::PlayStream(AsStream(s)->voice, PlaysOf(AsStream(s)->loops));
}
S32 AILCALL AIL_stream_status(HSTREAM s)
{
    return PortAudio::StreamPlaying(AsStream(s)->voice) ? SMP_PLAYING : SMP_DONE;
}
void AILCALL AIL_set_stream_loop_count(HSTREAM s, S32 count)
{
    AsStream(s)->loops = count;
}
void AILCALL AIL_set_stream_ms_position(HSTREAM s, S32 ms)
{
    PortAudio::SeekStream(AsStream(s)->voice, static_cast<uint32_t>(std::max<S32>(ms, 0)));
}
void AILCALL AIL_stream_ms_position(HSTREAM s, S32 FAR* total, S32 FAR* current)
{
    if (total)
    {
        *total = static_cast<S32>(PortAudio::StreamLengthMs(AsStream(s)->voice));
    }
    if (current)
    {
        *current = static_cast<S32>(PortAudio::StreamPositionMs(AsStream(s)->voice));
    }
}
void AILCALL AIL_set_stream_playback_rate(HSTREAM s, S32 rate)
{
    AsStream(s)->rate = rate;
    Tune(AsStream(s));
}
S32 AILCALL AIL_stream_playback_rate(HSTREAM s)
{
    return AsStream(s)->rate;
}
void AILCALL AIL_set_stream_volume(HSTREAM s, S32 volume)
{
    AsStream(s)->volume = volume;
    Tune(AsStream(s));
}
S32 AILCALL AIL_stream_volume(HSTREAM s)
{
    return AsStream(s)->volume;
}

} // extern "C"
