// Prism Storm
// Copyright (C) 2026 Daniel Radtke
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

// Prism Storm - synthesized audio engine: band-limited oscillators, unison "supersaw" voices,
// resonant filters, stereo delay, reverb, sidechain compression and a generative electronic soundtrack.
// No audio files are needed.
#pragma once
#include <SDL.h>
#include <cstdint>
#include <vector>

enum class Sfx {
    Shoot,
    Explode,
    ExplodeBig,
    PlayerDie,
    Bomb,
    Spawn,
    PowerUp,
    ExtraLife,
    Multiplier,
    Absorb,
    TailHit,
    MenuMove,
    MenuSelect,
    Burst,
    Bounce,
};

class Audio {
public:
    bool init();
    void shutdown();
    void play(Sfx s, float vol = 1.f, float pitch = 1.f);
    void setMusicIntensity(float v);  // 0 = ambient, 1 = full drive
    void setMusicOn(bool on) { musicOn_ = on; }
    void setSfxOn(bool on) { sfxOn_ = on; }
    bool musicOn() const { return musicOn_; }
    bool sfxOn() const { return sfxOn_; }
    bool ok() const { return dev_ != 0; }
#ifdef PRISM_TESTS
    void initOffline(int rate) { rate_ = rate; dev_ = 0x7fffffff; setupFx(); }
    void renderOffline(float* out, int frames) { mix(out, frames); }
#endif

    struct Voice {
        bool active = false;
        int wave = 0;              // 0 sine 1 pulse 2 saw 3 triangle 4 noise
        float f0 = 440, f1 = 440;  // exponential pitch sweep
        float sweep = 0;           // seconds for pitch sweep (0 = whole duration)
        float dur = 0.1f, t = 0, vol = 0.5f;
        float att = 0.002f, dec = 0.1f, sus = 0.f, rel = 0.01f;  // envelope
        float duty = 0.5f;
        int uni = 1;              // unison voices (1..7)
        float detune = 0;         // total unison spread in cents
        float width = 0;          // stereo spread of unison (0..1)
        int ftype = 0;            // 0 none 1 lowpass 2 highpass 3 bandpass
        float c0 = 20000, c1 = 20000, csweep = 0, res = 0;
        float pan = 0.5f;
        float rev = 0, dly = 0;   // effect sends
        bool duck = false;        // sidechained to the kick
        bool music = false;
        float vibRate = 0, vibDepth = 0;
        float ph[7] = {};
        float ratio[7] = {1, 1, 1, 1, 1, 1, 1};
        float panU[7] = {};
        float lowL = 0, bandL = 0, lowR = 0, bandR = 0;
        uint32_t age = 0;
    };

private:
    static void SDLCALL callback(void* ud, Uint8* stream, int len);
    void mix(float* out, int frames);
    void addVoice(const Voice& v);
    void stepMusic();
    void newSection();
    void renderVoice(Voice& v, float& L, float& R);
    void setupFx();
    float frnd();

    SDL_AudioDeviceID dev_ = 0;
    int rate_ = 44100;
    static const int MAXV = 112;
    Voice voices_[MAXV];
    uint32_t ageCounter_ = 0;
    bool musicOn_ = true, sfxOn_ = true;
    float intensity_ = 0.3f, intensityTarget_ = 0.3f;
    double stepPos_ = 0;
    int step_ = 0;
    uint32_t rngState_ = 0x1234567u;
    float duckEnv_ = 0;
    int motif_[16] = {};
    int section_ = 0;

    // effects
    std::vector<float> dlyL_, dlyR_;
    int dlyPos_ = 0, dlyLen_ = 1;
    float dlyLpL_ = 0, dlyLpR_ = 0;
    struct Comb { std::vector<float> b; int i = 0; float store = 0; };
    struct AP { std::vector<float> b; int i = 0; };
    Comb combL_[6], combR_[6];
    AP apL_[3], apR_[3];
    float hpL_ = 0, hpR_ = 0, hpInL_ = 0, hpInR_ = 0;
};
