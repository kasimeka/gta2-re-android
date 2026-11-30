// Miles Sound System calls used by the game (55 of them), over the port's AAudio
// mixer (sound/audio.cpp).
//
// Effects: the game points samples at PCM inside its loaded sound bank; on
// start the bytes and parameters go to the mixer, which plays them.
// Status ("is it still playing?") is answered here from the sample's real
// duration on the wall clock, so game logic keeps the original pacing even
// while the mixer is paused.
// Streams (speech, radio, music) are IMA ADPCM WAV files decoded and played
// by the mixer; their status and position come from there.
#include "3rdParty/mss.h"
#include "common/normalise_path.h"
#include "sound/audio.h"
#include "sound3d/sound3d.h"
#include <stdlib.h>
#include <string.h>

#include <array>

extern "C" double gta2_port_now_ms();



namespace
{
struct Sample
{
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
    S32 loops = 1;
    S32 rate = 22050;
    S32 volume = 127;
};

double Now()
{
    return gta2_port_now_ms();
}

int Id(const void* p)
{
    return static_cast<int>(reinterpret_cast<intptr_t>(p));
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

void Place(const Sample* s)
{
    const PortSound3d::SpeakerGains gains =
        PortSound3d::Place(s->x, s->z, s->minDist, s->maxDist, s->volume, gta2_audio_output_channels());
    gta2_audio_sample_place(Id(s), gains.data());
}

void Start(Sample* s)
{
    s->startMs = Now();
    s->stopped = false;
    gta2_audio_sample_start(Id(s), s->data, static_cast<int>(s->len), s->rate, s->format, s->loops, s->loopStart, s->loopEnd,
                         s->volume, s->pan);
    if (s->is3d)
    {
        Place(s);
    }
}

void Stop(Sample* s)
{
    if (Playing(s))
    {
        gta2_audio_sample_stop(Id(s));
    }
    s->stopped = true;
}

void Update(Sample* s)
{
    if (Playing(s))
    {
        gta2_audio_sample_update(Id(s), s->volume, s->pan, s->rate);
        if (s->is3d)
        {
            Place(s);
        }
    }
}

Sample* AsSample(void* h)
{
    return static_cast<Sample*>(h);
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
    return reinterpret_cast<HSAMPLE>(new Sample());
}
void AILCALL AIL_release_sample_handle(HSAMPLE S)
{
    if (!S) return;
    Stop(AsSample(S));
    delete AsSample(S);
}
void AILCALL AIL_init_sample(HSAMPLE S)
{
    if (!S) return;
    Stop(AsSample(S));
    *AsSample(S) = Sample();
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
    Sample* s = new Sample();
    s->is3d = true;
    return reinterpret_cast<H3DSAMPLE>(s);
}
void AILCALL AIL_release_3D_sample_handle(H3DSAMPLE S)
{
    Stop(reinterpret_cast<Sample*>(S));
    delete reinterpret_cast<Sample*>(S);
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
    Stream* s = new Stream();
    if (!gta2_audio_stream_open(Id(s), path.data()))
    {
        delete s;
        return nullptr; // missing or unreadable file: the game handles a null stream
    }
    return reinterpret_cast<HSTREAM>(s);
}
void AILCALL AIL_close_stream(HSTREAM s)
{
    gta2_audio_stream_close(Id(s));
    delete reinterpret_cast<Stream*>(s);
}
void AILCALL AIL_start_stream(HSTREAM s)
{
    gta2_audio_stream_start(Id(s), reinterpret_cast<Stream*>(s)->loops);
}
S32 AILCALL AIL_stream_status(HSTREAM s)
{
    return gta2_audio_stream_playing(Id(s)) ? SMP_PLAYING : SMP_DONE;
}
void AILCALL AIL_set_stream_loop_count(HSTREAM s, S32 count)
{
    reinterpret_cast<Stream*>(s)->loops = count;
}
void AILCALL AIL_set_stream_ms_position(HSTREAM s, S32 ms)
{
    gta2_audio_stream_seek(Id(s), ms);
}
void AILCALL AIL_stream_ms_position(HSTREAM s, S32 FAR* total, S32 FAR* current)
{
    if (total)
    {
        *total = gta2_audio_stream_ms(Id(s), 0);
    }
    if (current)
    {
        *current = gta2_audio_stream_ms(Id(s), 1);
    }
}
void AILCALL AIL_set_stream_playback_rate(HSTREAM s, S32 rate)
{
    Stream* st = reinterpret_cast<Stream*>(s);
    st->rate = rate;
    gta2_audio_stream_set(Id(s), st->volume, st->rate);
}
S32 AILCALL AIL_stream_playback_rate(HSTREAM s)
{
    return reinterpret_cast<Stream*>(s)->rate;
}
void AILCALL AIL_set_stream_volume(HSTREAM s, S32 volume)
{
    Stream* st = reinterpret_cast<Stream*>(s);
    st->volume = volume;
    gta2_audio_stream_set(Id(s), st->volume, st->rate);
}
S32 AILCALL AIL_stream_volume(HSTREAM s)
{
    return reinterpret_cast<Stream*>(s)->volume;
}

} // extern "C"
