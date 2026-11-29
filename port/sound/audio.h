#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void gta2_audio_init();
void gta2_audio_shutdown();
void gta2_audio_reset();
void gta2_audio_set_paused(int paused);
void gta2_audio_set_master_volume(int volume);

void gta2_audio_sample_start(int id, const void* data, int len, int rate, int format, int loops, int loopStart, int loopEnd,
                             int volume, int pan);
void gta2_audio_sample_update(int id, int volume, int pan, int rate);
void gta2_audio_sample_stop(int id);

// Output layout: 2 (stereo) or 6 (5.1: FL, FR, FC, LFE, BL, BR). Reopens the stream when it changes.
void gta2_audio_set_output_channels(int channels);
int gta2_audio_output_channels();
// A playing sample placed around the listener: its downmix goes to each output speaker at these 6 gains
// (volume included); only the first gta2_audio_output_channels() are heard.
void gta2_audio_sample_place(int id, const float* speakerGains);

int gta2_audio_stream_open(int id, const char* path);
void gta2_audio_stream_close(int id);
void gta2_audio_stream_start(int id, int loops);
int gta2_audio_stream_playing(int id);
void gta2_audio_stream_set(int id, int volume, int rate);
void gta2_audio_stream_seek(int id, int ms);
int gta2_audio_stream_ms(int id, int which);

#ifdef __cplusplus
}
#endif
