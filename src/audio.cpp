// 乱纪·七响 — procedural audio implementation (all sounds synthesized, no assets)
#include "audio.h"
#include "game.h"
#include <cmath>
#include <cstring>
#include <cstdlib>

static inline float oscSin(float ph) { return std::sin(ph); }
static inline float oscSq(float ph) { return std::sin(ph) >= 0.f ? 1.f : -1.f; }
static inline float oscSaw(float ph) { float t = ph / TAU; t -= std::floor(t); return 2.f * t - 1.f; }
static inline float oscTri(float ph) { float t = ph / TAU; t -= std::floor(t); return 4.f * std::fabs(t - 0.5f) - 1.f; }
static inline float clampf1(float x) { return x < -1.f ? -1.f : (x > 1.f ? 1.f : x); }

bool Audio::init() {
    if (csInit_) return ready_;
    InitializeCriticalSection(&cs_);
    csInit_ = true;
    WAVEFORMATEX wf;
    std::memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 1;
    wf.nSamplesPerSec = SR;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2;
    wf.nAvgBytesPerSec = SR * 2;
    MMRESULT mr = waveOutOpen(&hwo_, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL);
    if (mr != MMSYSERR_NOERROR) { hwo_ = nullptr; ready_ = false; return false; }
    for (int i = 0; i < NBUF; ++i) {
        std::memset(&hdr_[i], 0, sizeof(WAVEHDR));
        hdr_[i].lpData = (LPSTR)buf_[i];
        hdr_[i].dwBufferLength = BLOCK * 2;
        inUse_[i] = false;
    }
    voiceCount_ = 0;
    ready_ = true;
    update();
    return true;
}

void Audio::shutdown() {
    if (!csInit_) return;
    EnterCriticalSection(&cs_);
    if (hwo_) {
        waveOutReset(hwo_);
        for (int i = 0; i < NBUF; ++i) {
            if (inUse_[i]) { waveOutUnprepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR)); inUse_[i] = false; }
        }
        waveOutClose(hwo_);
        hwo_ = nullptr;
    }
    ready_ = false;
    LeaveCriticalSection(&cs_);
    DeleteCriticalSection(&cs_);
    csInit_ = false;
}

void Audio::setMuted(bool m) { muted_ = m; }

void Audio::addVoice(int kind, float amp, float f0, float f1, float dur, float delay) {
    if (voiceCount_ >= MAXV) return;
    Voice& v = voices_[voiceCount_++];
    std::memset(&v, 0, sizeof(v));
    v.kind = kind; v.amp = amp; v.f0 = f0; v.f1 = f1; v.dur = dur; v.delay = delay;
    v.t = -delay;
    v.rng = 0x9E3779B9u ^ (uint32_t)(kind * 7919 + voiceCount_ * 104729);
    if (v.rng == 0) v.rng = 1;
}

void Audio::play(int id) {
    if (!csInit_) return;
    EnterCriticalSection(&cs_);
    switch (id) {
    case SFX_SHOT:    addVoice(0, 0.105f, 900.f, 420.f, 0.10f, 0.f); addVoice(1, 0.05f, 0.f, 0.f, 0.045f, 0.f); break;
    case SFX_HIT:     addVoice(1, 0.11f, 190.f, 90.f, 0.06f, 0.f); break;
    case SFX_KILL:    addVoice(2, 0.17f, 560.f, 120.f, 0.17f, 0.f); break;
    case SFX_HURT:    addVoice(3, 0.30f, 250.f, 65.f, 0.30f, 0.f); addVoice(4, 0.14f, 80.f, 40.f, 0.34f, 0.f); break;
    case SFX_ESHOT:   addVoice(5, 0.14f, 1020.f, 330.f, 0.15f, 0.f); break;
    case SFX_SPAWN:   addVoice(6, 0.065f, 210.f, 540.f, 0.13f, 0.f); break;
    case SFX_SLAM:    addVoice(7, 0.36f, 90.f, 34.f, 0.44f, 0.f); addVoice(8, 0.12f, 0.f, 0.f, 0.22f, 0.f); break;
    case SFX_UPGRADE: addVoice(9, 0.22f, 0.f, 0.f, 0.46f, 0.f); break;
    case SFX_WAVE:    addVoice(10, 0.20f, 0.f, 0.f, 0.70f, 0.f); break;
    case SFX_CLEAR:   addVoice(11, 0.18f, 0.f, 0.f, 0.38f, 0.f); break;
    case SFX_DASH:    addVoice(12, 0.13f, 340.f, 1100.f, 0.17f, 0.f); break;
    case SFX_UI:      addVoice(13, 0.12f, 900.f, 900.f, 0.05f, 0.f); break;
    case SFX_VICTORY: addVoice(14, 0.24f, 0.f, 0.f, 0.95f, 0.f); break;
    case SFX_DEFEAT:  addVoice(3, 0.30f, 360.f, 55.f, 0.85f, 0.f); addVoice(15, 0.10f, 0.f, 0.f, 0.80f, 0.f); break;
    }
    LeaveCriticalSection(&cs_);
}

// One sample of a voice. Called with v.t valid (>= 0 for audible part).
float Audio::voiceSample(Voice& v) {
    const float t = v.t;
    const float sr = 44100.f;
    float s = 0.f;
    switch (v.kind) {
    case 0: { // player shot: descending square + click, short
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = std::exp(-t * 30.f) * (1.f - k * 0.6f);
        s = (oscSq(v.ph) * 0.55f + oscSaw(v.ph * 2.01f) * 0.25f) * env;
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        s += ((float)(int32_t)v.rng / 2147483648.f) * std::exp(-t * 140.f) * 0.7f;
        break;
    }
    case 1: { // hit: noise tick + low thud
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        float env = std::exp(-t * 65.f);
        v.ph += TAU * (v.f0 > 0.f ? (v.f0 + (v.f1 - v.f0) * t / v.dur) : 150.f) / sr;
        s = n * env * 0.65f + oscSin(v.ph) * env * 0.35f;
        break;
    }
    case 2: { // kill: crack + falling blip
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = std::exp(-t * 20.f);
        s = (n * 0.55f + oscSq(v.ph) * 0.45f) * env * (1.f - k * 0.3f);
        break;
    }
    case 3: { // hurt / defeat: saw sweep down
        float k = t / v.dur;
        float f = v.f0 * std::pow(v.f1 / v.f0, k);
        v.ph += TAU * f / sr;
        v.ph2 += TAU * f * 1.5f / sr;
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        float env = std::exp(-t * 6.f) * (1.f - k * 0.85f);
        s = (oscSaw(v.ph) * 0.45f + oscSq(v.ph2) * 0.22f + n * 0.25f * std::exp(-t * 18.f)) * env;
        break;
    }
    case 4: { // low boom
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = std::exp(-t * 9.f) * (1.f - k * 0.5f);
        s = oscSin(v.ph) * env;
        break;
    }
    case 5: { // enemy shot: sine sweep down with a little bite
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = (t < 0.006f ? t / 0.006f : 1.f) * std::exp(-t * 22.f);
        s = (oscSin(v.ph) * 0.75f + oscSq(v.ph * 0.5f) * 0.12f) * env;
        break;
    }
    case 6: { // spawn: rising sine with wobble
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = std::sin(PI * k) * 0.85f;
        s = oscSin(v.ph + 0.4f * std::sin(t * 80.f)) * env;
        break;
    }
    case 7: { // slam: distorted low sine + noise
        float k = t / v.dur;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        float env = std::exp(-t * 8.f) * (1.f - k * 0.4f);
        s = std::tanh((oscSin(v.ph) * 1.6f + n * 0.5f * std::exp(-t * 26.f)) * 1.8f) * env * 0.8f;
        break;
    }
    case 8: { // slam noise tail
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        v.lp += (n - v.lp) * 0.25f;
        s = v.lp * std::exp(-t * 16.f);
        break;
    }
    case 9: { // upgrade arpeggio (C5 E5 G5 C6)
        static const float notes[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
        int note = (int)(t / 0.09f); if (note > 3) note = 3;
        float lt = t - note * 0.09f;
        v.ph += TAU * notes[note] / 44100.f;
        v.ph2 += TAU * notes[note] * 2.f / 44100.f;
        float env = std::exp(-lt * 14.f);
        s = (oscSin(v.ph) * 0.7f + oscTri(v.ph2) * 0.22f) * env * 0.8f;
        if (t > 0.36f) s *= std::max(0.f, 1.f - (t - 0.36f) / 0.10f);
        break;
    }
    case 10: { // wave gong
        v.ph += TAU * 130.81f / 44100.f;
        v.ph2 += TAU * 196.0f / 44100.f;
        v.ph3 += TAU * 261.63f / 44100.f;
        v.ph4 += TAU * 392.0f / 44100.f;
        float env = std::exp(-t * 4.2f);
        s = (oscSin(v.ph) * 0.45f + oscSin(v.ph2) * 0.30f + oscSin(v.ph3) * 0.18f + oscSaw(v.ph4) * 0.08f) * env;
        s += std::sin(t * 31.f) * 0.12f * std::exp(-t * 9.f);
        break;
    }
    case 11: { // wave clear: descending three notes
        static const float notes[3] = { 783.99f, 587.33f, 392.0f };
        int note = (int)(t / 0.11f); if (note > 2) note = 2;
        float lt = t - note * 0.11f;
        v.ph += TAU * notes[note] / 44100.f;
        float env = std::exp(-lt * 13.f);
        s = (oscSin(v.ph) * 0.7f + oscSq(v.ph) * 0.12f) * env * 0.8f;
        if (t > 0.33f) s *= std::max(0.f, 1.f - (t - 0.33f) / 0.05f);
        break;
    }
    case 12: { // dash: noise whoosh + rising sine
        float k = t / v.dur;
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        v.lp += (n - v.lp) * 0.5f;
        float hp = n - v.lp;
        float f = v.f0 + (v.f1 - v.f0) * k;
        v.ph += TAU * f / sr;
        float env = std::sin(PI * k);
        s = (hp * 0.5f + oscSin(v.ph) * 0.4f) * env;
        break;
    }
    case 13: { // UI click
        v.ph += TAU * v.f0 / 44100.f;
        s = oscSq(v.ph) * std::exp(-t * 60.f) * 0.6f;
        break;
    }
    case 14: { // victory fanfare: C E G C E G C
        static const float notes[7] = { 523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f, 1568.f, 2093.f };
        int note = (int)(t / 0.115f); if (note > 6) note = 6;
        float lt = t - note * 0.115f;
        v.ph += TAU * notes[note] / 44100.f;
        v.ph2 += TAU * notes[note] * 0.5f / 44100.f;
        float env = std::exp(-lt * 8.f);
        s = (oscSin(v.ph) * 0.55f + oscTri(v.ph2) * 0.35f + oscSq(v.ph * 2.f) * 0.08f) * env * 0.8f;
        if (t > 0.80f) s *= std::max(0.f, 1.f - (t - 0.80f) / 0.15f);
        break;
    }
    case 15: { // defeat noise swell
        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
        float n = (float)(int32_t)v.rng / 2147483648.f;
        v.lp += (n - v.lp) * 0.12f;
        s = v.lp * std::sin(PI * (t / v.dur)) * 0.9f;
        break;
    }
    }
    return s;
}

void Audio::renderBlock(int16_t* out) {
    if (!csInit_) { std::memset(out, 0, BLOCK * 2); return; }
    EnterCriticalSection(&cs_);
    float mix[BLOCK];
    for (int i = 0; i < BLOCK; ++i) mix[i] = 0.f;
    for (int vIdx = 0; vIdx < voiceCount_; ++vIdx) {
        Voice& v = voices_[vIdx];
        for (int i = 0; i < BLOCK; ++i) {
            v.t += 1.f / (float)SR;
            if (v.t < 0.f) continue;
            if (v.t >= v.dur) break;
            if (!muted_) mix[i] += voiceSample(v) * v.amp;
        }
    }
    // compact finished voices (those whose t has passed dur)
    int live = 0;
    for (int i = 0; i < voiceCount_; ++i) {
        if (voices_[i].t < voices_[i].dur) { if (live != i) voices_[live] = voices_[i]; live++; }
    }
    voiceCount_ = live;
    LeaveCriticalSection(&cs_);
    for (int i = 0; i < BLOCK; ++i) {
        float x = clampf1(mix[i]);
        out[i] = (int16_t)(x * 32767.f * 0.85f);
    }
}

void Audio::update() {
    if (!csInit_ || !hwo_) return;
    for (int i = 0; i < NBUF; ++i) {
        if (inUse_[i]) {
            if (hdr_[i].dwFlags & WHDR_DONE) {
                waveOutUnprepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR));
                inUse_[i] = false;
            } else continue;
        }
        renderBlock(buf_[i]);
        std::memset(&hdr_[i], 0, sizeof(WAVEHDR));
        hdr_[i].lpData = (LPSTR)buf_[i];
        hdr_[i].dwBufferLength = BLOCK * 2;
        if (waveOutPrepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
            if (waveOutWrite(hwo_, &hdr_[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) inUse_[i] = true;
            else waveOutUnprepareHeader(hwo_, &hdr_[i], sizeof(WAVEHDR));
        }
    }
}
