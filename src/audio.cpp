#include "audio.h"
#include "generated/assets_sounds.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

#ifdef __XSDK__
#include "xsdk/kernel.h"
#include "xsdk/thread.h"
#include "xsdk/audio.h"
#include "xsdk/log.h"
#include <atomic>
#elif defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <chrono>
#include <thread>
#elif defined(__PSP__)
#include <pspaudio.h>
#include <pspthreadman.h>
#include <atomic>
#else
#include <atomic>
#endif

#ifdef __PSP__
static const uint32_t AUDIO_RATE = 44100;
#else
static const uint32_t AUDIO_RATE = 48000;
#endif
static const uint32_t AUDIO_BLOCK = 256;
static const uint32_t MAX_VOICES = 16;

struct Voice {
    std::atomic<bool> active;
    const uint8_t *data;
    uint32_t count;
    double pos;
    double step;
    float left_gain;
    float right_gain;
};

static Voice g_voices[MAX_VOICES];
static float g_mulaw_lut[256];
static std::atomic<float> g_sfx_vol{0.80f};
static std::atomic<float> g_music_vol{0.25f};
static std::atomic<bool> g_paused{false};
static std::atomic<uint32_t> g_next_voice{0};

// Gentle warm Rhodes/pad ambient progression (C - Am - F - G in soothing low octaves)
#ifndef __PSP__
static double g_phase[4] = { 0, 0, 0, 0 };
static double g_lfo_phase = 0.0;
#endif
static uint32_t g_chord_samples = 0;
static int g_chord_idx = 0;

static const float CHORD_FREQS[4][4] = {
    { 130.81f, 164.81f, 196.00f, 246.94f }, // Cmaj7
    { 110.00f, 130.81f, 164.81f, 196.00f }, // Am7
    {  87.31f, 130.81f, 164.81f, 220.00f }, // Fmaj7
    {  98.00f, 123.47f, 146.83f, 196.00f }, // G
};

static float decode_mulaw_sample(uint8_t u) {
    u = (uint8_t)~u;
    int sign = (u & 0x80);
    int exp = (u >> 4) & 0x07;
    int mant = u & 0x0F;
    int mag = ((mant << 3) + 0x84) << exp;
    int pcm = sign ? (0x84 - mag) : (mag - 0x84);
    return (float)pcm / 32768.0f;
}

static void normalize_name(const char *in, char *out, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 1 < max_len; ++i) {
        char c = in[i];
        if (c == '-' || c == '_' || c == ' ') continue;
        out[j++] = (char)tolower((unsigned char)c);
    }
    out[j] = '\0';
}

static const EmbeddedSound *find_sound(const char *raw_name) {
    if (!raw_name || !raw_name[0]) return nullptr;
    char norm[48];
    normalize_name(raw_name, norm, sizeof(norm));
    // Map engine aliases to packed SFX names
    const char *lookup = norm;
    if (strcmp(norm, "foghornlow") == 0) lookup = "honkhonklow";
    else if (strcmp(norm, "oops") == 0 || strcmp(norm, "oop") == 0) lookup = "sorry";
    else if (strcmp(norm, "explosionhi") == 0) lookup = "explosionhigh";
    else if (strcmp(norm, "honkhonkhi") == 0) lookup = "honkhonkhigh";

    for (uint32_t i = 0; i < EMBEDDED_SOUND_COUNT; ++i) {
        if (strcmp(EMBEDDED_SOUNDS[i].name, lookup) == 0) {
            return &EMBEDDED_SOUNDS[i];
        }
    }
    return nullptr;
}

#ifdef __XSDK__
static std::atomic<bool> g_audio_running{false};
static HANDLE g_audio_thread = 0;

static uint32_t audio_feeder_proc(void *arg) {
    (void)arg;
    while (g_audio_running.load(std::memory_order_acquire)) {
        float *frame = nullptr;
        NTSTATUS st = xsdk_audio_next_frame(200, &frame);
        if (st == STATUS_IO_TIMEOUT) continue;
        if (!NT_SUCCESS(st) || !frame) break;
        audio_mix_frame(frame);
        xsdk_audio_queue_frame();
    }
    return 0;
}
#elif defined(_WIN32)
static const int WIN_AUDIO_BUFS = 4;
static const int WIN_AUDIO_FRAMES = AUDIO_BLOCK * 2; // 512 stereo frames per buffer (~10.7 ms)
static HWAVEOUT g_win_wo = nullptr;
static WAVEHDR g_win_hdr[WIN_AUDIO_BUFS]{};
static int16_t g_win_pcm[WIN_AUDIO_BUFS][WIN_AUDIO_FRAMES * 2]{};
static std::atomic<bool> g_win_audio_running{false};
static std::thread g_win_audio_thread;

static void win_audio_feeder_proc() {
    float tmp_6ch[AUDIO_BLOCK * 6];
    while (g_win_audio_running.load(std::memory_order_acquire)) {
        bool wrote_any = false;
        for (int b = 0; b < WIN_AUDIO_BUFS; ++b) {
            if (g_win_hdr[b].dwFlags & WHDR_INQUEUE) continue;
            int16_t *dst = g_win_pcm[b];
            for (int half = 0; half < 2; ++half) {
                audio_mix_frame(tmp_6ch);
                const float *fl = tmp_6ch + AUDIO_BLOCK * 0;
                const float *fr = tmp_6ch + AUDIO_BLOCK * 1;
                int base = half * (int)AUDIO_BLOCK * 2;
                for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
                    float l = fl[i];
                    float r = fr[i];
                    if (l > 1.0f) l = 1.0f; else if (l < -1.0f) l = -1.0f;
                    if (r > 1.0f) r = 1.0f; else if (r < -1.0f) r = -1.0f;
                    dst[base + i * 2 + 0] = (int16_t)(l * 32767.0f);
                    dst[base + i * 2 + 1] = (int16_t)(r * 32767.0f);
                }
            }
            waveOutWrite(g_win_wo, &g_win_hdr[b], sizeof(WAVEHDR));
            wrote_any = true;
        }
        if (!wrote_any) {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }
}
#elif defined(__PSP__)
static const int PSP_AUDIO_FRAMES = AUDIO_BLOCK * 4; // 1024 stereo frames (~23.2 ms, multiple of 64)
static int g_psp_ch = -1;
static SceUID g_psp_audio_thid = -1;
static std::atomic<bool> g_psp_audio_running{false};
static int16_t __attribute__((aligned(16))) g_psp_pcm[2][PSP_AUDIO_FRAMES * 2];
static float g_psp_sin_lut[256];
static float g_psp_phase01[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float g_psp_lfo01 = 0.0f;

static inline float psp_fast_sin(float phase01) {
    float p = phase01 * 256.0f;
    int i0 = ((int)p) & 255;
    int i1 = (i0 + 1) & 255;
    float frac = p - (float)((int)p);
    return g_psp_sin_lut[i0] + (g_psp_sin_lut[i1] - g_psp_sin_lut[i0]) * frac;
}

static int psp_audio_thread(SceSize, void *) {
    float tmp_6ch[AUDIO_BLOCK * 6];
    int buf = 0;
    while (g_psp_audio_running.load(std::memory_order_acquire)) {
        int16_t *dst = g_psp_pcm[buf];
        for (int q = 0; q < 4; ++q) {
            audio_mix_frame(tmp_6ch);
            const float *fl = tmp_6ch + AUDIO_BLOCK * 0;
            const float *fr = tmp_6ch + AUDIO_BLOCK * 1;
            int base = q * (int)AUDIO_BLOCK * 2;
            for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
                float l = fl[i];
                float r = fr[i];
                if (l > 1.0f) l = 1.0f; else if (l < -1.0f) l = -1.0f;
                if (r > 1.0f) r = 1.0f; else if (r < -1.0f) r = -1.0f;
                dst[base + i * 2 + 0] = (int16_t)(l * 32767.0f);
                dst[base + i * 2 + 1] = (int16_t)(r * 32767.0f);
            }
        }
        sceAudioOutputBlocking(g_psp_ch, PSP_AUDIO_VOLUME_MAX, dst);
        buf ^= 1;
    }
    sceKernelExitDeleteThread(0);
    return 0;
}
#endif

void audio_init() {
    for (int i = 0; i < 256; ++i) {
        g_mulaw_lut[i] = decode_mulaw_sample((uint8_t)i);
    }
    for (uint32_t i = 0; i < MAX_VOICES; ++i) {
        g_voices[i].active.store(false, std::memory_order_relaxed);
    }
    g_chord_samples = 0;
    g_chord_idx = 0;

#ifdef __XSDK__
    NTSTATUS st = xsdk_audio_open(0);
    if (NT_SUCCESS(st)) {
        g_audio_running.store(true, std::memory_order_release);
        st = xsdk_thread_create_on(&g_audio_thread, 0, audio_feeder_proc, nullptr, 2);
        if (!NT_SUCCESS(st)) {
            xsdk_log_write("audio: thread create failed: 0x%08X", (unsigned)st);
            g_audio_running.store(false, std::memory_order_release);
            xsdk_audio_close();
        }
    } else {
        xsdk_log_write("audio: xsdk_audio_open failed: 0x%08X", (unsigned)st);
    }
#elif defined(_WIN32)
    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = AUDIO_RATE;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = (WORD)(wfx.nChannels * (wfx.wBitsPerSample / 8));
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    if (waveOutOpen(&g_win_wo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        for (int b = 0; b < WIN_AUDIO_BUFS; ++b) {
            memset(&g_win_hdr[b], 0, sizeof(WAVEHDR));
            g_win_hdr[b].lpData = (LPSTR)g_win_pcm[b];
            g_win_hdr[b].dwBufferLength = (DWORD)sizeof(g_win_pcm[b]);
            waveOutPrepareHeader(g_win_wo, &g_win_hdr[b], sizeof(WAVEHDR));
        }
        g_win_audio_running.store(true, std::memory_order_release);
        g_win_audio_thread = std::thread(win_audio_feeder_proc);
    }
#elif defined(__PSP__)
    for (int i = 0; i < 256; ++i) {
        g_psp_sin_lut[i] = sinf((float)i * (6.283185307f / 256.0f));
    }
    g_psp_phase01[0] = g_psp_phase01[1] = g_psp_phase01[2] = g_psp_phase01[3] = 0.0f;
    g_psp_lfo01 = 0.0f;
    g_psp_ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, PSP_AUDIO_FRAMES, PSP_AUDIO_FORMAT_STEREO);
    if (g_psp_ch >= 0) {
        g_psp_audio_running.store(true, std::memory_order_release);
        g_psp_audio_thid = sceKernelCreateThread("m360_audio", psp_audio_thread, 0x18, 0x8000, 0, nullptr);
        if (g_psp_audio_thid >= 0) {
            sceKernelStartThread(g_psp_audio_thid, 0, nullptr);
        } else {
            g_psp_audio_running.store(false, std::memory_order_release);
            sceAudioChRelease(g_psp_ch);
            g_psp_ch = -1;
        }
    }
#endif
}

void audio_shutdown() {
#ifdef __XSDK__
    g_audio_running.store(false, std::memory_order_release);
    xsdk_audio_close();
    if (g_audio_thread != 0) {
        NtWaitForSingleObjectEx(g_audio_thread, 0, 0, nullptr);
        NtClose(g_audio_thread);
        g_audio_thread = 0;
    }
#elif defined(_WIN32)
    if (g_win_audio_running.exchange(false, std::memory_order_acq_rel)) {
        if (g_win_audio_thread.joinable()) g_win_audio_thread.join();
    }
    if (g_win_wo) {
        waveOutReset(g_win_wo);
        for (int b = 0; b < WIN_AUDIO_BUFS; ++b) {
            if (g_win_hdr[b].dwFlags & WHDR_PREPARED) {
                waveOutUnprepareHeader(g_win_wo, &g_win_hdr[b], sizeof(WAVEHDR));
            }
        }
        waveOutClose(g_win_wo);
        g_win_wo = nullptr;
    }
#elif defined(__PSP__)
    g_psp_audio_running.store(false, std::memory_order_release);
    if (g_psp_audio_thid >= 0) {
        sceKernelWaitThreadEnd(g_psp_audio_thid, nullptr);
        sceKernelDeleteThread(g_psp_audio_thid);
        g_psp_audio_thid = -1;
    }
    if (g_psp_ch >= 0) {
        sceAudioChRelease(g_psp_ch);
        g_psp_ch = -1;
    }
#endif
}

void audio_set_sfx_volume(float vol) {
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    g_sfx_vol.store(vol, std::memory_order_relaxed);
}

void audio_set_music_volume(float vol) {
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    g_music_vol.store(vol, std::memory_order_relaxed);
}

void audio_set_paused(bool paused) {
    g_paused.store(paused, std::memory_order_relaxed);
}

void audio_play_sfx(const char *name, float pan, float gain) {
    if (g_sfx_vol.load(std::memory_order_relaxed) <= 0.001f) return;
    const EmbeddedSound *s = find_sound(name);
    if (!s || s->sample_count == 0) return;

    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.5f) gain = 1.5f;

    // Equal-power stereo pan law
    float angle = (pan + 1.0f) * 0.78539816f;
    float lg = cosf(angle) * gain;
    float rg = sinf(angle) * gain;

    uint32_t start = g_next_voice.fetch_add(1, std::memory_order_relaxed) % MAX_VOICES;
    uint32_t chosen = start;
    for (uint32_t k = 0; k < MAX_VOICES; ++k) {
        uint32_t idx = (start + k) % MAX_VOICES;
        if (!g_voices[idx].active.load(std::memory_order_acquire)) {
            chosen = idx;
            break;
        }
    }
    Voice &v = g_voices[chosen];
    v.active.store(false, std::memory_order_release);
    v.data = s->mulaw;
    v.count = s->sample_count;
    v.pos = 0.0;
    v.step = (double)s->sample_rate / (double)AUDIO_RATE;
    v.left_gain = lg;
    v.right_gain = rg;
    v.active.store(true, std::memory_order_release);
}

void audio_mix_frame(float *out) {
    // Clear all 6 planar channels (256 floats each: FL, FR, C, LFE, BL, BR)
    float *fl = out + AUDIO_BLOCK * 0;
    float *fr = out + AUDIO_BLOCK * 1;
    float *fc = out + AUDIO_BLOCK * 2;
    float *lfe = out + AUDIO_BLOCK * 3;
    float *bl = out + AUDIO_BLOCK * 4;
    float *br = out + AUDIO_BLOCK * 5;
    memset(out, 0, sizeof(float) * AUDIO_BLOCK * 6);

    const float sfx_vol = g_sfx_vol.load(std::memory_order_relaxed);
    const float mus_vol = g_paused.load(std::memory_order_relaxed)
                              ? g_music_vol.load(std::memory_order_relaxed) * 0.4f
                              : g_music_vol.load(std::memory_order_relaxed);

    // 1. Mix active SFX voices with linear interpolation
    if (sfx_vol > 0.001f) {
        for (uint32_t vi = 0; vi < MAX_VOICES; ++vi) {
            Voice &v = g_voices[vi];
            if (!v.active.load(std::memory_order_acquire)) continue;
            const uint8_t *d = v.data;
            const uint32_t cnt = v.count;
            const float lg = v.left_gain * sfx_vol * 0.55f;
            const float rg = v.right_gain * sfx_vol * 0.55f;
#ifdef __PSP__
            float pos_f = (float)v.pos;
            const float step_f = (float)v.step;
            for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
                uint32_t i0 = (uint32_t)pos_f;
                if (i0 >= cnt) {
                    v.active.store(false, std::memory_order_release);
                    break;
                }
                uint32_t i1 = (i0 + 1 < cnt) ? (i0 + 1) : i0;
                float frac = pos_f - (float)i0;
                float s0 = g_mulaw_lut[d[i0]];
                float s1 = g_mulaw_lut[d[i1]];
                float smp = s0 + (s1 - s0) * frac;
                fl[i] += smp * lg;
                fr[i] += smp * rg;
                pos_f += step_f;
            }
            v.pos = (double)pos_f;
#else
            double pos = v.pos;
            const double step = v.step;

            for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
                uint32_t i0 = (uint32_t)pos;
                if (i0 >= cnt) {
                    v.active.store(false, std::memory_order_release);
                    break;
                }
                uint32_t i1 = (i0 + 1 < cnt) ? (i0 + 1) : i0;
                float frac = (float)(pos - (double)i0);
                float s0 = g_mulaw_lut[d[i0]];
                float s1 = g_mulaw_lut[d[i1]];
                float smp = s0 + (s1 - s0) * frac;
                fl[i] += smp * lg;
                fr[i] += smp * rg;
                pos += step;
            }
            v.pos = pos;
#endif
        }
    }

    // 2. Gentle warm ambient city synth chord pad (soothing, non-repetitive)
    if (mus_vol > 0.001f) {
        const uint32_t chord_len = AUDIO_RATE * 6; // 6 seconds per chord
        const float pad_gain = mus_vol * 0.055f;
#ifdef __PSP__
        const float inv_rate = 1.0f / (float)AUDIO_RATE;
        const float inv_chord = 1.0f / (float)chord_len;
        const float lfo_inc = 0.16f * inv_rate;
        float inc[4];
        for (int n = 0; n < 4; ++n) inc[n] = CHORD_FREQS[g_chord_idx][n] * inv_rate;

        for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
            g_chord_samples++;
            if (g_chord_samples >= chord_len) {
                g_chord_samples = 0;
                g_chord_idx = (g_chord_idx + 1) & 3;
                for (int n = 0; n < 4; ++n) inc[n] = CHORD_FREQS[g_chord_idx][n] * inv_rate;
            }
            float env_t = (float)g_chord_samples * inv_chord;
            float env = 1.0f;
            if (env_t < 0.18f) env = env_t * (1.0f / 0.18f);
            else if (env_t > 0.82f) env = (1.0f - env_t) * (1.0f / 0.18f);
            env = env * env * (3.0f - 2.0f * env);

            g_psp_lfo01 += lfo_inc;
            if (g_psp_lfo01 >= 1.0f) g_psp_lfo01 -= 1.0f;
            float lfo = 0.82f + 0.18f * psp_fast_sin(g_psp_lfo01);

            float sum_l = 0.0f;
            float sum_r = 0.0f;
            for (int n = 0; n < 4; ++n) {
                float ph = g_psp_phase01[n] + inc[n];
                if (ph >= 1.0f) ph -= 1.0f;
                g_psp_phase01[n] = ph;
                float ph2 = ph + ph;
                if (ph2 >= 1.0f) ph2 -= 1.0f;
                float osc = psp_fast_sin(ph) * 0.72f + psp_fast_sin(ph2) * 0.14f;
                float p = (n & 1) ? 0.65f : 0.35f;
                sum_l += osc * (1.0f - p);
                sum_r += osc * p;
            }
            float sl = sum_l * env * lfo * pad_gain;
            float sr = sum_r * env * lfo * pad_gain;
            fl[i] += sl;
            fr[i] += sr;
            bl[i] += sl * 0.35f;
            br[i] += sr * 0.35f;
        }
#else
        const double two_pi = 6.283185307179586;

        for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
            g_chord_samples++;
            if (g_chord_samples >= chord_len) {
                g_chord_samples = 0;
                g_chord_idx = (g_chord_idx + 1) & 3;
            }
            float env_t = (float)g_chord_samples / (float)chord_len;
            // Smooth crossfade envelope at start and end of chord
            float env = 1.0f;
            if (env_t < 0.18f) env = env_t / 0.18f;
            else if (env_t > 0.82f) env = (1.0f - env_t) / 0.18f;
            env = env * env * (3.0f - 2.0f * env);

            g_lfo_phase += two_pi * 0.16 / (double)AUDIO_RATE;
            if (g_lfo_phase > two_pi) g_lfo_phase -= two_pi;
            float lfo = 0.82f + 0.18f * sinf((float)g_lfo_phase);

            const float *notes = CHORD_FREQS[g_chord_idx];
            float sum_l = 0.0f;
            float sum_r = 0.0f;
            for (int n = 0; n < 4; ++n) {
                g_phase[n] += two_pi * (double)notes[n] / (double)AUDIO_RATE;
                if (g_phase[n] > two_pi) g_phase[n] -= two_pi;
                float osc = sinf((float)g_phase[n]) * 0.72f + sinf((float)(g_phase[n] * 2.0)) * 0.14f;
                float p = (n & 1) ? 0.65f : 0.35f;
                sum_l += osc * (1.0f - p);
                sum_r += osc * p;
            }
            float sl = sum_l * env * lfo * pad_gain;
            float sr = sum_r * env * lfo * pad_gain;
            fl[i] += sl;
            fr[i] += sr;
            bl[i] += sl * 0.35f;
            br[i] += sr * 0.35f;
        }
#endif
    }

    // 3. Soft limiter & gentle center/surround fold
    for (uint32_t i = 0; i < AUDIO_BLOCK; ++i) {
        float l = fl[i];
        float r = fr[i];
        if (l > 0.92f) l = 0.92f;
        else if (l < -0.92f) l = -0.92f;
        if (r > 0.92f) r = 0.92f;
        else if (r < -0.92f) r = -0.92f;
        fl[i] = l;
        fr[i] = r;
        fc[i] = (l + r) * 0.18f;
        lfe[i] = 0.0f;
        bl[i] += l * 0.12f;
        br[i] += r * 0.12f;
    }
}
