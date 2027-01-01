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

#include "audio.h"
#include <cmath>
#include <cstring>
#include "common.h"

// ------------------------------------------------------------------------------------------------
// helpers
// ------------------------------------------------------------------------------------------------
float Audio::frnd() {
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 17;
    rngState_ ^= rngState_ << 5;
    return (rngState_ >> 8) * (1.f / 16777216.f);
}

static inline float polyblep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}

static float midiHz(float m) { return 440.f * std::pow(2.f, (m - 69.f) / 12.f); }

static const float BPM = 140.f;

// ------------------------------------------------------------------------------------------------
// device
// ------------------------------------------------------------------------------------------------
bool Audio::init() {
    SDL_AudioSpec want, have;
    std::memset(&want, 0, sizeof(want));
    want.freq = 44100;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
#ifdef __EMSCRIPTEN__
    want.samples = 2048;
#else
    want.samples = 1024;
#endif
    want.callback = &Audio::callback;
    want.userdata = this;
    dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!dev_) {
        SDL_Log("Audio disabled: %s", SDL_GetError());
        return false;
    }
    rate_ = have.freq > 0 ? have.freq : 44100;
    setupFx();
    SDL_PauseAudioDevice(dev_, 0);
    return true;
}

void Audio::setupFx() {
    float k = rate_ / 44100.f;
    // ping-pong delay: dotted eighth
    dlyLen_ = int(rate_ * 60.f / BPM * 0.75f);
    dlyL_.assign(size_t(dlyLen_ + 1), 0.f);
    dlyR_.assign(size_t(dlyLen_ + 1), 0.f);
    dlyPos_ = 0;
    // Freeverb-style plate
    const int combs[6] = {1116, 1188, 1277, 1356, 1422, 1491};
    const int aps[3] = {556, 441, 341};
    for (int i = 0; i < 6; ++i) {
        combL_[i].b.assign(size_t(combs[i] * k * 1.3f), 0.f);
        combR_[i].b.assign(size_t((combs[i] + 23) * k * 1.3f), 0.f);
    }
    for (int i = 0; i < 3; ++i) {
        apL_[i].b.assign(size_t(aps[i] * k), 0.f);
        apR_[i].b.assign(size_t((aps[i] + 23) * k), 0.f);
    }
    newSection();
}

void Audio::shutdown() {
    if (dev_ && dev_ != 0x7fffffff) SDL_CloseAudioDevice(dev_);
    dev_ = 0;
}

void SDLCALL Audio::callback(void* ud, Uint8* stream, int len) {
    Audio* a = static_cast<Audio*>(ud);
    a->mix(reinterpret_cast<float*>(stream), len / int(sizeof(float) * 2));
}

void Audio::addVoice(const Voice& v) {
    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    int oldestIdx = 0;
    for (int i = 0; i < MAXV; ++i) {
        if (!voices_[i].active) { slot = i; break; }
        uint32_t a = voices_[i].age + (voices_[i].music ? 0x40000000u : 0);
        if (a < oldest) { oldest = a; oldestIdx = i; }
    }
    if (slot < 0) slot = oldestIdx;
    Voice& d = voices_[slot];
    d = v;
    d.active = true;
    d.t = 0;
    d.age = ++ageCounter_;
    for (int i = 0; i < 7; ++i) d.ph[i] = frnd();
    if (d.uni < 1) d.uni = 1;
    if (d.uni > 7) d.uni = 7;
    for (int u = 0; u < d.uni; ++u) {
        float spread = d.uni > 1 ? (float(u) / (d.uni - 1) - 0.5f) : 0.f;
        d.ratio[u] = std::pow(2.f, spread * d.detune / 1200.f);
        d.panU[u] = 0.5f + spread * d.width;
    }
}

void Audio::setMusicIntensity(float v) { intensityTarget_ = clampf(v, 0.f, 1.f); }

// ------------------------------------------------------------------------------------------------
// voice rendering
// ------------------------------------------------------------------------------------------------
void Audio::renderVoice(Voice& v, float& outL, float& outR) {
    const float sr = float(rate_);
    if (v.t >= v.dur) { v.active = false; return; }
    float sw = v.sweep > 0 ? std::min(1.f, v.t / v.sweep) : v.t / v.dur;
    float f = v.f0 * std::pow(v.f1 / v.f0, sw);
    if (v.vibDepth > 0) f *= 1.f + v.vibDepth * std::sin(v.t * v.vibRate * TAU) * std::min(1.f, v.t * 4.f);

    float L = 0, R = 0;
    int n = v.uni;
    for (int u = 0; u < n; ++u) {
        float fu = f * v.ratio[u];
        float dt = fu / sr;
        float& ph = v.ph[u];
        ph += dt;
        if (ph >= 1.f) ph -= std::floor(ph);
        float s;
        switch (v.wave) {
            case 0: s = std::sin(ph * TAU); break;
            case 1: {
                s = ph < v.duty ? 1.f : -1.f;
                s += polyblep(ph, dt);
                float p2 = ph + 1.f - v.duty;
                p2 -= std::floor(p2);
                s -= polyblep(p2, dt);
                break;
            }
            case 2: s = 2.f * ph - 1.f - polyblep(ph, dt); break;
            case 3: s = 4.f * std::fabs(ph - 0.5f) - 1.f; break;
            default: s = frnd() * 2.f - 1.f; break;
        }
        float p = v.panU[u];
        L += s * (1.f - p);
        R += s * p;
    }
    float norm = 1.f / std::sqrt(float(n));
    L *= norm * 2.f;
    R *= norm * 2.f;
    if (v.wave == 4 && n == 1 && v.width > 0) R = frnd() * 2.f - 1.f;  // decorrelated stereo noise

    if (v.ftype) {
        float cs = v.csweep > 0 ? std::min(1.f, v.t / v.csweep) : v.t / v.dur;
        float fc = v.c0 * std::pow(v.c1 / v.c0, cs);
        fc = clampf(fc, 20.f, sr * 0.2f);
        // Chamberlin SVF, 2x oversampled
        float ff = 2.f * std::sin(PI * fc / (sr * 2.f));
        float q = 2.f * (1.f - v.res * 0.96f);
        float hL = 0, hR = 0;
        for (int i = 0; i < 2; ++i) {
            v.lowL += ff * v.bandL;
            hL = L - v.lowL - q * v.bandL;
            v.bandL += ff * hL;
            v.lowR += ff * v.bandR;
            hR = R - v.lowR - q * v.bandR;
            v.bandR += ff * hR;
        }
        if (v.ftype == 1) { L = v.lowL; R = v.lowR; }
        else if (v.ftype == 2) { L = hL; R = hR; }
        else { L = v.bandL; R = v.bandR; }
    }

    float env;
    if (v.t < v.att) env = v.t / v.att;
    else env = v.sus + (1.f - v.sus) * std::exp(-(v.t - v.att) / v.dec);
    float rem = v.dur - v.t;
    if (rem < v.rel) env *= rem / v.rel;
    env *= v.vol;

    float pl = std::sqrt(1.f - v.pan), pr = std::sqrt(v.pan);
    outL = L * env * pl * 1.41f;
    outR = R * env * pr * 1.41f;
    v.t += 1.f / sr;
}

// ------------------------------------------------------------------------------------------------
// sound effects
// ------------------------------------------------------------------------------------------------
static Audio::Voice V(int wave, float f0, float f1, float dur, float vol) {
    Audio::Voice v;
    v.wave = wave;
    v.f0 = f0;
    v.f1 = f1;
    v.dur = dur;
    v.vol = vol;
    v.dec = dur * 0.35f;
    return v;
}

void Audio::play(Sfx s, float vol, float pitch) {
    if (!dev_ || !sfxOn_) return;
    Voice vs[6];
    int n = 0;
    float p = pitch;
    float pan = 0.5f;
    switch (s) {
        case Sfx::Shoot: {
            Voice a = V(1, 1800 * p, 600 * p, 0.09f, 0.05f);
            a.duty = 0.3f; a.sweep = 0.06f; a.dec = 0.03f;
            a.ftype = 1; a.c0 = 6000; a.c1 = 1200; a.res = 0.2f;
            a.uni = 2; a.detune = 18; a.width = 0.6f; a.dly = 0.06f;
            vs[n++] = a;
            Voice t = V(4, 1, 1, 0.025f, 0.035f);
            t.ftype = 2; t.c0 = t.c1 = 5000; t.dec = 0.008f;
            vs[n++] = t;
            break;
        }
        case Sfx::Explode: {
            pan = 0.3f + frnd() * 0.4f;
            Voice nz = V(4, 1, 1, 0.6f, 0.38f);
            nz.ftype = 1; nz.c0 = 7000 * p; nz.c1 = 160; nz.csweep = 0.35f; nz.res = 0.35f;
            nz.dec = 0.13f; nz.width = 1; nz.rev = 0.25f;
            vs[n++] = nz;
            Voice th = V(0, 170 * p, 42, 0.32f, 0.45f);
            th.sweep = 0.12f; th.dec = 0.1f;
            vs[n++] = th;
            Voice cr = V(2, 220 * p, 55 * p, 0.25f, 0.12f);
            cr.ftype = 1; cr.c0 = 3000; cr.c1 = 200; cr.res = 0.5f; cr.uni = 3; cr.detune = 40; cr.width = 0.8f;
            cr.dec = 0.07f;
            vs[n++] = cr;
            break;
        }
        case Sfx::ExplodeBig: {
            Voice nz = V(4, 1, 1, 1.6f, 0.5f);
            nz.ftype = 1; nz.c0 = 9000 * p; nz.c1 = 90; nz.csweep = 1.0f; nz.res = 0.4f;
            nz.dec = 0.35f; nz.width = 1; nz.rev = 0.45f; nz.dly = 0.15f;
            vs[n++] = nz;
            Voice th = V(0, 130 * p, 28, 1.0f, 0.75f);
            th.sweep = 0.4f; th.dec = 0.35f;
            vs[n++] = th;
            Voice gr = V(2, 110 * p, 30, 0.9f, 0.2f);
            gr.ftype = 1; gr.c0 = 2500; gr.c1 = 100; gr.res = 0.6f; gr.uni = 5; gr.detune = 60; gr.width = 1;
            gr.dec = 0.3f; gr.rev = 0.3f;
            vs[n++] = gr;
            break;
        }
        case Sfx::PlayerDie: {
            Voice nz = V(4, 1, 1, 3.0f, 0.6f);
            nz.ftype = 1; nz.c0 = 12000; nz.c1 = 60; nz.csweep = 2.2f; nz.res = 0.5f;
            nz.dec = 0.8f; nz.width = 1; nz.rev = 0.6f;
            vs[n++] = nz;
            Voice sw = V(2, 900, 35, 2.2f, 0.28f);
            sw.uni = 7; sw.detune = 70; sw.width = 1; sw.ftype = 1; sw.c0 = 6000; sw.c1 = 150; sw.res = 0.55f;
            sw.dec = 0.9f; sw.rev = 0.5f; sw.dly = 0.3f;
            vs[n++] = sw;
            Voice sub = V(0, 110, 22, 1.8f, 0.9f);
            sub.dec = 0.6f;
            vs[n++] = sub;
            break;
        }
        case Sfx::Bomb: {
            Voice sub = V(0, 95, 20, 2.4f, 1.0f);
            sub.sweep = 1.6f; sub.dec = 0.9f; sub.att = 0.005f;
            vs[n++] = sub;
            Voice wash = V(4, 1, 1, 3.0f, 0.55f);
            wash.ftype = 1; wash.c0 = 14000; wash.c1 = 80; wash.csweep = 2.5f; wash.res = 0.3f;
            wash.dec = 1.0f; wash.width = 1; wash.rev = 0.7f;
            vs[n++] = wash;
            Voice zap = V(2, 55, 1800, 0.7f, 0.22f);
            zap.uni = 7; zap.detune = 50; zap.width = 1; zap.ftype = 1; zap.c0 = 300; zap.c1 = 9000;
            zap.res = 0.7f; zap.sus = 0.6f; zap.rel = 0.4f; zap.rev = 0.5f; zap.dly = 0.35f;
            vs[n++] = zap;
            break;
        }
        case Sfx::Spawn: {
            pan = 0.2f + frnd() * 0.6f;
            Voice a = V(3, 260 * p, 780 * p, 0.25f, 0.06f);
            a.att = 0.06f; a.dec = 0.08f; a.uni = 3; a.detune = 25; a.width = 0.7f; a.dly = 0.2f;
            vs[n++] = a;
            break;
        }
        case Sfx::PowerUp: {
            const float notes[4] = {72, 76, 79, 84};
            for (int i = 0; i < 4; ++i) {
                float hz = midiHz(notes[i]);
                Voice v = V(2, hz, hz, 0.12f + i * 0.07f + 0.25f, 0.11f);
                v.att = 0.002f + i * 0.06f; v.dec = 0.15f; v.uni = 5; v.detune = 22; v.width = 1;
                v.ftype = 1; v.c0 = 7000; v.c1 = 2000; v.res = 0.25f; v.dly = 0.35f; v.rev = 0.25f;
                vs[n++] = v;
            }
            break;
        }
        case Sfx::ExtraLife: {
            const float notes[5] = {67, 72, 76, 79, 88};
            for (int i = 0; i < 5; ++i) {
                float hz = midiHz(notes[i]);
                Voice v = V(3, hz, hz, 0.5f + i * 0.12f, 0.16f);
                v.att = 0.002f + i * 0.08f; v.dec = 0.3f; v.uni = 3; v.detune = 12; v.width = 1;
                v.vibRate = 6; v.vibDepth = 0.006f; v.rev = 0.4f; v.dly = 0.3f;
                vs[n++] = v;
            }
            break;
        }
        case Sfx::Multiplier: {
            Voice v = V(2, 880 * p, 1760 * p, 0.25f, 0.09f);
            v.sweep = 0.08f; v.uni = 3; v.detune = 15; v.width = 1; v.ftype = 1; v.c0 = 8000; v.c1 = 3000;
            v.dly = 0.4f; v.rev = 0.2f; v.dec = 0.08f;
            vs[n++] = v;
            break;
        }
        case Sfx::Absorb: {
            Voice v = V(0, 1000 * p, 120 * p, 0.28f, 0.16f);
            v.dec = 0.12f; v.rev = 0.3f;
            vs[n++] = v;
            Voice w = V(4, 1, 1, 0.2f, 0.1f);
            w.ftype = 3; w.c0 = 3000; w.c1 = 300; w.res = 0.7f;
            vs[n++] = w;
            break;
        }
        case Sfx::TailHit: {
            Voice v = V(1, 3100 * p, 2900 * p, 0.06f, 0.045f);
            v.duty = 0.15f; v.ftype = 3; v.c0 = v.c1 = 3500; v.res = 0.8f; v.dec = 0.02f; v.rev = 0.1f;
            vs[n++] = v;
            break;
        }
        case Sfx::MenuMove: {
            Voice v = V(2, 660, 660, 0.12f, 0.08f);
            v.ftype = 1; v.c0 = 5000; v.c1 = 600; v.dec = 0.04f; v.dly = 0.3f; v.uni = 2; v.detune = 10;
            vs[n++] = v;
            break;
        }
        case Sfx::MenuSelect: {
            Voice v = V(2, 660, 1320, 0.3f, 0.1f);
            v.sweep = 0.06f; v.ftype = 1; v.c0 = 6000; v.c1 = 1500; v.dec = 0.1f; v.dly = 0.35f; v.rev = 0.3f;
            v.uni = 3; v.detune = 15; v.width = 1;
            vs[n++] = v;
            break;
        }
        case Sfx::Burst: {
            Voice r = V(4, 1, 1, 0.7f, 0.35f);
            r.ftype = 2; r.c0 = 200; r.c1 = 6000; r.res = 0.5f; r.sus = 1; r.att = 0.5f; r.rel = 0.15f;
            r.width = 1; r.rev = 0.4f;
            vs[n++] = r;
            Voice b = V(0, 140, 30, 0.9f, 0.7f);
            b.att = 0.45f; b.dec = 0.25f;
            vs[n++] = b;
            break;
        }
        case Sfx::Bounce: {
            Voice v = V(3, 700 * p, 350 * p, 0.07f, 0.06f);
            v.dec = 0.025f; v.dly = 0.15f;
            vs[n++] = v;
            break;
        }
    }
    SDL_LockAudioDevice(dev_);
    for (int i = 0; i < n; ++i) {
        vs[i].vol *= vol;
        if (vs[i].pan == 0.5f) vs[i].pan = pan;
        addVoice(vs[i]);
    }
    SDL_UnlockAudioDevice(dev_);
}

// ------------------------------------------------------------------------------------------------
// generative soundtrack: 140 BPM, 8-bar sections, layered by intensity
// ------------------------------------------------------------------------------------------------
static const int PROG[2][8][4] = {
    {{57, 60, 64, 67}, {53, 57, 60, 64}, {48, 52, 55, 59}, {55, 59, 62, 66},
     {57, 60, 64, 67}, {53, 57, 60, 64}, {50, 53, 57, 60}, {52, 56, 59, 62}},
    {{57, 60, 64, 71}, {55, 59, 62, 69}, {53, 57, 60, 67}, {52, 56, 59, 64},
     {50, 53, 57, 64}, {53, 57, 60, 67}, {55, 59, 62, 67}, {52, 56, 59, 62}},
};

void Audio::newSection() {
    // generate a 16-step lead motif from chord-tone indices (-1 = rest, 10+ = hold)
    for (int i = 0; i < 16; ++i) {
        float r = frnd();
        if (i % 2 == 1 && r < 0.45f) motif_[i] = -1;
        else if (r < 0.15f && i > 0) motif_[i] = 10;  // tie
        else motif_[i] = int(frnd() * 6.f);           // index into chord tones across 1.5 octaves
    }
    motif_[0] = int(frnd() * 3.f);
}

void Audio::stepMusic() {
    const int s = step_ % 16;
    const int bar = (step_ / 16) % 8;
    const int sec = (step_ / 128);
    if (s == 0 && bar == 0 && step_ > 0) {
        ++section_;
        if (section_ % 2 == 0) newSection();
    }
    const int (*prog)[4] = PROG[(section_ / 2) % 2];
    const int* ch = prog[bar];
    const float I = intensity_;
    const float stepSec = 60.f / BPM / 4.f;
    // section roles: 0 groove, 1 groove+lead, 2 drive (stabs+lead), 3 breakdown (unless intense)
    int role = sec % 4;
    bool breakdown = role == 3 && I < 0.85f;
    bool drive = role == 2 || (role == 3 && !breakdown);
    bool lead = role >= 1 && !breakdown && I > 0.4f;
    bool drums = I > 0.22f && !breakdown;

    // --- kick (also triggers the sidechain pump)
    if (drums && s % 4 == 0) {
        Voice k = V(0, 190, 48, 0.42f, 0.95f);
        k.sweep = 0.07f; k.dec = 0.16f; k.music = true;
        addVoice(k);
        Voice c = V(4, 1, 1, 0.012f, 0.25f);
        c.ftype = 2; c.c0 = c.c1 = 2500; c.dec = 0.004f; c.music = true;
        addVoice(c);
        duckEnv_ = 1.f;
    }
    if (breakdown && s == 0 && bar % 2 == 0 && I > 0.2f) duckEnv_ = 0.6f;

    // --- clap
    if (drums && I > 0.4f && (s == 4 || s == 12)) {
        Voice cl = V(4, 1, 1, 0.22f, 0.36f);
        cl.ftype = 3; cl.c0 = cl.c1 = 1500; cl.res = 0.3f; cl.dec = 0.06f; cl.width = 1; cl.rev = 0.35f;
        cl.music = true;
        addVoice(cl);
        Voice tn = V(3, 200, 180, 0.08f, 0.15f);
        tn.dec = 0.03f; tn.music = true;
        addVoice(tn);
    }
    // --- hats
    if (drums && I > 0.3f) {
        bool open = s % 4 == 2;
        if (open || (I > 0.55f)) {
            Voice h = V(4, 1, 1, open ? 0.16f : 0.05f, open ? 0.13f : (s % 2 ? 0.05f : 0.08f));
            h.ftype = 2; h.c0 = h.c1 = open ? 7000.f : 9000.f; h.res = 0.2f; h.dec = open ? 0.06f : 0.015f;
            h.width = 0.8f; h.pan = open ? 0.55f : 0.42f; h.music = true;
            addVoice(h);
        }
    }
    // --- ride shimmer on drive sections
    if (drive && I > 0.6f && s % 2 == 0) {
        Voice r = V(4, 1, 1, 0.3f, 0.035f);
        r.ftype = 3; r.c0 = r.c1 = 11000; r.res = 0.6f; r.dec = 0.12f; r.pan = 0.62f; r.music = true;
        addVoice(r);
    }

    // --- bass: rolling off-beat 16ths with filter pluck, sidechained
    if (I > 0.12f) {
        bool hit = breakdown ? (s == 0 || s == 8) : (s % 4 != 0 || I < 0.35f);
        if (I < 0.35f && !breakdown) hit = (s % 4 == 2);
        if (hit) {
            int note = ch[0] - 24 + (s % 4 == 3 && I > 0.5f ? 12 : 0);
            float hz = midiHz(float(note));
            Voice b = V(2, hz, hz, stepSec * (breakdown ? 7.f : 0.95f), 0.32f);
            b.uni = 2; b.detune = 9; b.width = 0.2f;
            b.ftype = 1; b.c0 = 400 + 2600 * I; b.c1 = 180; b.csweep = 0.11f; b.res = 0.45f;
            b.dec = 0.12f; b.sus = 0.35f; b.rel = 0.02f; b.duck = true; b.music = true;
            addVoice(b);
            Voice sub = V(0, hz, hz, b.dur, 0.28f);
            sub.sus = 0.8f; sub.dec = 0.1f; sub.duck = true; sub.music = true;
            addVoice(sub);
        }
    }

    // --- pad: wide supersaw chord each bar
    if (s == 0) {
        for (int i = 0; i < 3; ++i) {
            float hz = midiHz(float(ch[i + 1]));
            Voice p = V(2, hz, hz, stepSec * 16.f + 0.3f, drive ? 0.05f : 0.08f);
            p.uni = 7; p.detune = 30; p.width = 1; p.att = 0.25f; p.sus = 0.75f; p.dec = 0.5f; p.rel = 0.35f;
            p.ftype = 1; p.c0 = 700 + 1600 * I; p.c1 = 1200 + 1800 * I; p.res = 0.15f; p.rev = 0.45f;
            p.duck = true; p.music = true;
            addVoice(p);
        }
    }

    // --- chord stabs (drive sections)
    if (drive && I > 0.45f) {
        static const bool stab[16] = {1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0};
        if (stab[s]) {
            for (int i = 0; i < 4; ++i) {
                float hz = midiHz(float(ch[i] + 12));
                Voice st = V(2, hz, hz, 0.22f, 0.06f);
                st.uni = 5; st.detune = 28; st.width = 1; st.dec = 0.07f; st.sus = 0.2f;
                st.ftype = 1; st.c0 = 7000; st.c1 = 900; st.csweep = 0.15f; st.res = 0.3f;
                st.rev = 0.3f; st.dly = 0.25f; st.duck = true; st.music = true;
                addVoice(st);
            }
        }
    }

    // --- arpeggio pluck
    if (I > 0.08f && !(drive && lead)) {
        static const int arp[16] = {0, 1, 2, 3, 2, 1, 2, 3, 4, 3, 2, 1, 2, 3, 4, 5};
        int k = arp[(s + bar * 3) % 16];
        int note = ch[k % 4] + 12 * (k / 4) + 12;
        float hz = midiHz(float(note));
        Voice a = V(2, hz, hz, 0.25f, 0.06f + 0.03f * I);
        a.uni = 2; a.detune = 12; a.width = 0.6f; a.dec = 0.06f;
        a.ftype = 1; a.c0 = 2500 + 4000 * I; a.c1 = 500; a.csweep = 0.12f; a.res = 0.35f;
        a.dly = 0.35f; a.rev = 0.15f; a.pan = (s % 2) ? 0.35f : 0.65f; a.duck = true; a.music = true;
        addVoice(a);
    }

    // --- lead melody from the section motif
    if (lead) {
        int m = motif_[s];
        if (m >= 0 && m < 10) {
            int note = ch[m % 4] + 12 * (m / 4) + 12;
            int len = 1;
            for (int j = s + 1; j < 16 && motif_[j] == 10; ++j) ++len;
            if (s + 1 < 16 && motif_[s + 1] == -1) ++len;
            float hz = midiHz(float(note));
            Voice l = V(2, hz, hz, stepSec * len + 0.05f, 0.075f);
            l.uni = 3; l.detune = 14; l.width = 0.5f; l.att = 0.005f; l.dec = 0.2f; l.sus = 0.55f; l.rel = 0.05f;
            l.ftype = 1; l.c0 = 4500; l.c1 = 2200; l.csweep = 0.2f; l.res = 0.25f;
            l.vibRate = 5.5f; l.vibDepth = 0.005f; l.dly = 0.4f; l.rev = 0.3f; l.music = true;
            addVoice(l);
            Voice o = l;  // octave-up sine layer for sheen
            o.wave = 0; o.uni = 1; o.f0 = o.f1 = hz * 2.f; o.vol = 0.025f; o.ftype = 0;
            addVoice(o);
        }
    }

    // --- riser into the next section, crash on the downbeat
    if (I > 0.4f && bar == 7 && s == 0) {
        Voice r = V(4, 1, 1, stepSec * 16.f, 0.16f);
        r.ftype = 2; r.c0 = 300; r.c1 = 9000; r.res = 0.55f; r.att = stepSec * 15.f; r.sus = 1; r.rel = 0.03f;
        r.width = 1; r.rev = 0.3f; r.music = true;
        addVoice(r);
        Voice sw = V(2, midiHz(float(ch[0] - 12)), midiHz(float(ch[0] + 12)), stepSec * 16.f, 0.05f);
        sw.uni = 5; sw.detune = 35; sw.width = 1; sw.att = stepSec * 15.f; sw.sus = 1; sw.rel = 0.03f;
        sw.ftype = 1; sw.c0 = 400; sw.c1 = 6000; sw.res = 0.4f; sw.music = true;
        addVoice(sw);
    }
    if (I > 0.4f && bar == 0 && s == 0 && step_ > 0 && !breakdown) {
        Voice c = V(4, 1, 1, 2.2f, 0.18f);
        c.ftype = 2; c.c0 = c.c1 = 4000; c.dec = 0.7f; c.width = 1; c.rev = 0.5f; c.music = true;
        addVoice(c);
    }
    ++step_;
}

// ------------------------------------------------------------------------------------------------
// mixer + effects
// ------------------------------------------------------------------------------------------------
void Audio::mix(float* out, int frames) {
    const double samplesPerStep = rate_ * 60.0 / BPM / 4.0;
    const float duckDecay = std::exp(-1.f / (rate_ * 0.11f));
    const float fb = 0.42f, damp = 0.35f, revFb = 0.86f, revDamp = 0.3f;
    const float hpA = std::exp(-TAU * 30.f / rate_);
    for (int i = 0; i < frames; ++i) {
        intensity_ += (intensityTarget_ - intensity_) * 0.00002f;
        if (musicOn_) {
            stepPos_ += 1.0;
            if (stepPos_ >= samplesPerStep) {
                stepPos_ -= samplesPerStep;
                stepMusic();
            }
        }
        duckEnv_ *= duckDecay;
        const float duckGain = 1.f - 0.7f * duckEnv_;

        float L = 0, R = 0, revIn = 0, dL = 0, dR = 0;
        for (int v = 0; v < MAXV; ++v) {
            Voice& vc = voices_[v];
            if (!vc.active) continue;
            if (vc.music && !musicOn_) { vc.active = false; continue; }
            float l = 0, r = 0;
            renderVoice(vc, l, r);
            float g = vc.music ? 0.6f : 1.f;
            if (vc.duck) g *= duckGain;
            l *= g;
            r *= g;
            L += l;
            R += r;
            revIn += (l + r) * 0.5f * vc.rev;
            dL += l * vc.dly;
            dR += r * vc.dly;
        }

        // ping-pong delay with damping
        if (!dlyL_.empty()) {
            int rp = dlyPos_;
            float yl = dlyL_[size_t(rp)], yr = dlyR_[size_t(rp)];
            dlyLpL_ += (yl - dlyLpL_) * (1.f - damp);
            dlyLpR_ += (yr - dlyLpR_) * (1.f - damp);
            dlyL_[size_t(rp)] = dL + dlyLpR_ * fb;
            dlyR_[size_t(rp)] = dR + dlyLpL_ * fb;
            dlyPos_ = (dlyPos_ + 1) % dlyLen_;
            L += yl * 0.7f;
            R += yr * 0.7f;
            revIn += (yl + yr) * 0.1f;
        }

        // reverb
        if (!combL_[0].b.empty()) {
            float in = revIn * 0.12f;
            float rl = 0, rr = 0;
            for (int c = 0; c < 6; ++c) {
                Comb& a = combL_[c];
                float y = a.b[size_t(a.i)];
                a.store = y * (1.f - revDamp) + a.store * revDamp;
                a.b[size_t(a.i)] = in + a.store * revFb;
                if (++a.i >= int(a.b.size())) a.i = 0;
                rl += y;
                Comb& b = combR_[c];
                float z = b.b[size_t(b.i)];
                b.store = z * (1.f - revDamp) + b.store * revDamp;
                b.b[size_t(b.i)] = in + b.store * revFb;
                if (++b.i >= int(b.b.size())) b.i = 0;
                rr += z;
            }
            for (int a = 0; a < 3; ++a) {
                AP& x = apL_[a];
                float bo = x.b[size_t(x.i)];
                x.b[size_t(x.i)] = rl + bo * 0.5f;
                rl = bo - rl;
                if (++x.i >= int(x.b.size())) x.i = 0;
                AP& y = apR_[a];
                float bo2 = y.b[size_t(y.i)];
                y.b[size_t(y.i)] = rr + bo2 * 0.5f;
                rr = bo2 - rr;
                if (++y.i >= int(y.b.size())) y.i = 0;
            }
            L += rl;
            R += rr;
        }

        // DC / rumble high-pass, then soft-knee master saturation
        float hl = L - hpInL_ + hpA * hpL_;
        hpInL_ = L;
        hpL_ = hl;
        float hr = R - hpInR_ + hpA * hpR_;
        hpInR_ = R;
        hpR_ = hr;
        out[i * 2] = std::tanh(hl * 0.85f) * 0.95f;
        out[i * 2 + 1] = std::tanh(hr * 0.85f) * 0.95f;
    }
}
