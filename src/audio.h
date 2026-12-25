#pragma once
#include <stdint.h>

// Thread-safe 48 kHz 6-channel audio mixer for Micropolis 360.
// Plays original Micropolis G.711 mu-law SFX with stereo panning + gentle ambient pad.

void audio_init();
void audio_shutdown();
void audio_play_sfx(const char *name, float pan /* -1..1 */, float gain /* 0..1 */);
void audio_set_sfx_volume(float vol /* 0..1 */);
void audio_set_music_volume(float vol /* 0..1 */);
void audio_set_paused(bool paused);
void audio_mix_frame(float *out_6ch_256); // 6 * 256 planar floats (L, R, C, LFE, BL, BR)
