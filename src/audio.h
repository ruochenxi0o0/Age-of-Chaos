// 乱纪·七响 — procedural audio (winmm waveOut, zero audio assets)
#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>

class Audio {
public:
    bool init();
    void shutdown();
    void setMuted(bool m);
    bool muted() const { return muted_; }
    void play(int sfxId);   // SfxId from game.h
    void update();          // call once per frame: refills finished queue blocks
private:
    static const int SR = 44100;
    static const int BLOCK = 4096;
    static const int NBUF = 4;
    static const int MAXV = 30;
    struct Voice {
        int kind;
        float amp, f0, f1, dur, delay, t;
        float ph, ph2, ph3, ph4;
        uint32_t rng;
        float lp;
    };
    HWAVEOUT hwo_ = nullptr;
    WAVEHDR hdr_[NBUF];
    int16_t buf_[NBUF][BLOCK];
    bool inUse_[NBUF];
    bool muted_ = false;
    bool ready_ = false;
    CRITICAL_SECTION cs_;
    bool csInit_ = false;
    Voice voices_[MAXV];
    int voiceCount_ = 0;
    float voiceSample(Voice& v);
    void addVoice(int kind, float amp, float f0, float f1, float dur, float delay);
    void renderBlock(int16_t* out);
};
