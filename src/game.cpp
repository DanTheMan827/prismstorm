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

#include "game.h"
#include <cstdio>
#include <cstring>
#include "font.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifdef PRISM_WASM
extern "C" __attribute__((import_module("env"), import_name("js_load_hiscore"))) double js_load_hiscore();
extern "C" __attribute__((import_module("env"), import_name("js_save_hiscore"))) void js_save_hiscore(double v);
#endif

Rng g_rng;

// ---------------------------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------------------------
static const Color C_DRIFTER{0.20f, 0.85f, 1.00f};
static const Color C_HUNTER{1.00f, 0.25f, 0.75f};
static const Color C_WEAVER{0.55f, 1.00f, 0.20f};
static const Color C_SPLITTER{1.00f, 0.62f, 0.10f};
static const Color C_SHARD{1.00f, 0.42f, 0.15f};
static const Color C_LEECH{1.00f, 0.15f, 0.25f};
static const Color C_SPARK{0.70f, 0.85f, 1.00f};
static const Color C_EEL{1.00f, 0.90f, 0.20f};
static const Color C_KITE{1.00f, 0.38f, 0.22f};
static const Color C_WARDEN{0.72f, 0.42f, 1.00f};
static const Color C_MOTH{0.55f, 1.00f, 0.78f};
static const Color C_PLAYER{0.85f, 0.95f, 1.00f};
static const Color C_BULLET{1.00f, 0.88f, 0.45f};

static const Color PU_COL[PU_COUNT] = {
    {0.3f, 1.0f, 0.4f},  // life
    {1.0f, 0.3f, 0.3f},  // bomb
    {1.0f, 1.0f, 1.0f},  // points
    {1.0f, 0.9f, 0.2f},  // cannon
    {0.2f, 0.9f, 1.0f},  // velocity
    {1.0f, 0.55f, 0.15f},  // super
    {1.0f, 0.5f, 1.0f},  // bounce
    {0.5f, 1.0f, 0.8f},  // side
    {0.8f, 0.6f, 1.0f},  // back
    {0.6f, 0.7f, 1.0f},  // shield
};
static const char* PU_GLYPH[PU_COUNT] = {"+", "*", "$", "C", "V", "H", "B", "=", "<", "O"};
static const char* PU_NAME[PU_COUNT] = {"EXTRA LIFE", "EXTRA BOMB", "5,000 POINTS", "CANNON UP", "VELOCITY UP",
                                        "HEAVY ROUNDS", "RICOCHET", "FLANK GUNS", "TAIL GUN", "SHIELD"};
static float puDuration(int t) { return t == PU_SHIELD ? 10.f : 20.f; }

// Enemy outlines in unit space
static const Vec2 SH_HEX[6] = {{1, 0}, {0.5f, 0.866f}, {-0.5f, 0.866f}, {-1, 0}, {-0.5f, -0.866f}, {0.5f, -0.866f}};
static const Vec2 SH_TRI_IN[3] = {{0.45f, 0}, {-0.225f, 0.39f}, {-0.225f, -0.39f}};
static const Vec2 SH_ARROW[4] = {{1.25f, 0}, {-0.85f, -0.85f}, {-0.3f, 0}, {-0.85f, 0.85f}};
static const Vec2 SH_STAR[8] = {{1, 0},  {0.3f, 0.3f},  {0, 1},  {-0.3f, 0.3f},
                                {-1, 0}, {-0.3f, -0.3f}, {0, -1}, {0.3f, -0.3f}};
static const Vec2 SH_SHARD[3] = {{1.1f, 0}, {-0.7f, -0.75f}, {-0.7f, 0.75f}};
static const Vec2 SH_PENT[5] = {{1, 0}, {0.309f, 0.951f}, {-0.809f, 0.588f}, {-0.809f, -0.588f}, {0.309f, -0.951f}};
static const Vec2 SH_CHEV[3] = {{-0.6f, -0.8f}, {0.5f, 0}, {-0.6f, 0.8f}};

static const Vec2 SH_KITE[4] = {{1.35f, 0}, {0, -0.62f}, {-0.75f, 0}, {0, 0.62f}};
static const Vec2 SH_TRI[3] = {{1.15f, 0}, {-0.6f, -1.0f}, {-0.6f, 1.0f}};
// Player: a split-wing dart
static const Vec2 SH_PLAYER[7] = {{1.3f, 0},    {-0.2f, -0.95f}, {-0.9f, -0.75f}, {-0.35f, 0},
                                  {-0.9f, 0.75f}, {-0.2f, 0.95f},  {1.3f, 0}};

static std::string fmtNum(long long v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", v);
    std::string s(buf), out;
    int n = int(s.size());
    for (int i = 0; i < n; ++i) {
        out += s[i];
        int rem = n - 1 - i;
        if (rem > 0 && rem % 3 == 0) out += ',';
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// Grid (spring lattice)
// ---------------------------------------------------------------------------------------------
void Grid::init(float w, float h, float sp) {
    cols = int(w / sp) + 1;
    rows = int(h / sp) + 1;
    spacing = sp;
    float sx = w / (cols - 1), sy = h / (rows - 1);
    size_t n = size_t(cols * rows);
    pos.assign(n, {});
    vel.assign(n, {});
    rest.assign(n, {});
    acc.assign(n, {});
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x) rest[size_t(y * cols + x)] = pos[size_t(y * cols + x)] = {x * sx, y * sy};
}

void Grid::update(float dt) {
    const float kA = 9.f, kN = 65.f;
    const float damp = std::exp(-2.6f * dt);
    for (int y = 1; y < rows - 1; ++y)
        for (int x = 1; x < cols - 1; ++x) {
            int i = y * cols + x;
            Vec2 d = pos[i] - rest[i];
            Vec2 f = d * -kA;
            const int nb[4] = {i - 1, i + 1, i - cols, i + cols};
            for (int k : nb) f += ((pos[k] - rest[k]) - d) * kN;
            acc[i] = f;
        }
    float maxD = spacing * 2.6f;
    for (int y = 1; y < rows - 1; ++y)
        for (int x = 1; x < cols - 1; ++x) {
            int i = y * cols + x;
            vel[i] += acc[i] * dt;
            vel[i] *= damp;
            pos[i] += vel[i] * dt;
            Vec2 d = pos[i] - rest[i];
            if (len2(d) > maxD * maxD) {
                pos[i] = rest[i] + clampLen(d, maxD);
                vel[i] *= 0.5f;
            }
        }
}

void Grid::impulse(Vec2 c, float radius, float strength) {
    if (cols < 3) return;
    float sx = rest[1].x - rest[0].x, sy = rest[size_t(cols)].y - rest[0].y;
    int x0 = std::max(1, int((c.x - radius) / sx));
    int x1 = std::min(cols - 2, int((c.x + radius) / sx) + 1);
    int y0 = std::max(1, int((c.y - radius) / sy));
    int y1 = std::min(rows - 2, int((c.y + radius) / sy) + 1);
    float r2 = radius * radius;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            int i = y * cols + x;
            Vec2 d = pos[i] - c;
            float dd = len2(d);
            if (dd >= r2) continue;
            float dist = std::sqrt(dd);
            float f = 1.f - dist / radius;
            Vec2 dir = dist > 0.01f ? d / dist : randDir();
            if (strength < 0) f = std::min(f, dist / 40.f + 0.05f);  // gentle near the center of a pull
            vel[i] += dir * (strength * f);
        }
}

void Grid::render(Renderer& r, Color base, float time) {
    (void)time;
    const Color hot{0.35f, 0.75f, 1.0f, 1.f};
    auto draw = [&](int i, int j, bool major) {
        float s = (len(pos[i] - rest[i]) + len(pos[j] - rest[j])) / (2.f * spacing);
        s = std::min(1.2f, s);
        Color c = lerp(base, hot, std::min(1.f, s));
        c.a = base.a * (major ? 1.f : 0.45f) + s * 0.55f;
        r.softLine(pos[i], pos[j], c, major ? 2.6f : 1.4f);
    };
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x) {
            int i = y * cols + x;
            if (x + 1 < cols) draw(i, i + 1, y % 4 == 0);
            if (y + 1 < rows) draw(i, i + cols, x % 4 == 0);
        }
}

// ---------------------------------------------------------------------------------------------
// Game
// ---------------------------------------------------------------------------------------------
Game::Game(Renderer& r, Audio& a, InputManager& i) : R(r), A(a), in(i) {
    grid_.init(ARENA_W, ARENA_H, 32.f);
    particles_.reserve(6000);
    for (int k = 0; k < 360; ++k) stars_.push_back({{frange(0, 2600), frange(0, 2000)}, frange(0.15f, 0.7f), frand() * TAU});
    pp_ = {ARENA_W / 2, ARENA_H / 2};
    cam_ = pp_;
    loadHiScore();
#if defined(__EMSCRIPTEN__) || defined(PRISM_WASM)
    canQuit = false;
#endif
}

void Game::loadHiScore() {
#if defined(PRISM_WASM)
    hiScore_ = (long long)js_load_hiscore();
#elif defined(__EMSCRIPTEN__)
    hiScore_ = (long long)EM_ASM_DOUBLE({
        try { var v = localStorage.getItem('prismstorm_hiscore'); return v ? parseFloat(v) : 0; } catch (e) { return 0; }
    });
#else
    char* base = SDL_GetPrefPath("PrismStorm", "PrismStorm");
    if (!base) return;
    std::string path = std::string(base) + "hiscore.txt";
    SDL_free(base);
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        long long v = 0;
        if (std::fscanf(f, "%lld", &v) == 1) hiScore_ = v;
        std::fclose(f);
    }
#endif
}

void Game::saveHiScore() {
#if defined(PRISM_WASM)
    js_save_hiscore(double(hiScore_));
#elif defined(__EMSCRIPTEN__)
    EM_ASM({ try { localStorage.setItem('prismstorm_hiscore', String($0)); } catch (e) {} }, double(hiScore_));
#else
    char* base = SDL_GetPrefPath("PrismStorm", "PrismStorm");
    if (!base) return;
    std::string path = std::string(base) + "hiscore.txt";
    SDL_free(base);
    if (FILE* f = std::fopen(path.c_str(), "w")) {
        std::fprintf(f, "%lld\n", hiScore_);
        std::fclose(f);
    }
#endif
}

void Game::startGame() {
    enemies_.clear();
    pending_.clear();
    bullets_.clear();
    powerups_.clear();
    popups_.clear();
    pp_ = {ARENA_W / 2, ARENA_H / 2};
    pv_ = {0, 0};
    alive_ = true;
    invuln_ = 2.f;
    lives_ = 3;
    bombs_ = 3;
    score_ = 0;
    nextLife_ = 75000;
    nextBomb_ = 100000;
    nextPowerUp_ = 10000;
    powerUpCount_ = 0;
    cannonLvl_ = velocityLvl_ = 0;
    kills_ = 0;
    mult_ = 1;
    gameTime_ = 0;
    spawnCd_ = 1.2f;
    patternCd_ = 10.f;
    patternCount_ = 0;
    newHi_ = false;
    for (float& t : puTime_) t = 0;
    state_ = State::Playing;
    grid_.impulse(pp_, 500, 900);
    A.play(Sfx::MenuSelect);
}

// ---------------------------------------------------------------------------------------------
// Update
// ---------------------------------------------------------------------------------------------
void Game::update(float dt) {
    time_ += dt;
    if (in.toggleMusic) A.setMusicOn(!A.musicOn());
    if (in.toggleSfx) A.setSfxOn(!A.sfxOn());

    switch (state_) {
        case State::Title:
            updateTitle(dt);
            A.setMusicIntensity(0.3f);
            break;
        case State::Playing:
            if (in.pause) {
                state_ = State::Paused;
                menuSel_ = 0;
                A.play(Sfx::MenuMove);
                break;
            }
            updatePlaying(dt);
            A.setMusicIntensity(0.45f + std::min(0.55f, enemies_.size() / 140.f + gameTime_ / 420.f));
            break;
        case State::Paused: {
            A.setMusicIntensity(0.12f);
            int nItems = canQuit ? 6 : 5;
            if (in.pause || in.back) {
                state_ = State::Playing;
                break;
            }
            if (in.up) { menuSel_ = (menuSel_ + nItems - 1) % nItems; A.play(Sfx::MenuMove); }
            if (in.down) { menuSel_ = (menuSel_ + 1) % nItems; A.play(Sfx::MenuMove); }
            if (in.confirm || in.left || in.right) {
                A.play(Sfx::MenuSelect);
                switch (menuSel_) {
                    case 0: if (in.confirm) state_ = State::Playing; break;
                    case 1: A.setMusicOn(!A.musicOn()); break;
                    case 2: A.setSfxOn(!A.sfxOn()); break;
                    case 3: if (in.confirm) fullscreenRequested = true; break;
                    case 4:
                        if (in.confirm) {
                            if (score_ > hiScore_) { hiScore_ = score_; saveHiScore(); }
                            state_ = State::Title;
                            enemies_.clear();
                            bullets_.clear();
                            powerups_.clear();
                        }
                        break;
                    case 5: if (in.confirm) quitRequested = true; break;
                }
            }
            break;
        }
        case State::GameOver:
            A.setMusicIntensity(0.1f);
            gameOverT_ += dt;
            updateParticles(dt);
            updateEnemies(dt);
            grid_.update(dt);
            if (gameOverT_ > 1.5f && (in.confirm || in.pause)) {
                state_ = State::Title;
                enemies_.clear();
                A.play(Sfx::MenuSelect);
            }
            break;
    }
    in.beginFrame();  // consume one-shot input
}

void Game::updateTitle(float dt) {
    titleT_ += dt;
    alive_ = false;
    pp_ = Vec2{ARENA_W / 2, ARENA_H / 2} + Vec2{std::cos(titleT_ * 0.4f) * 300, std::sin(titleT_ * 0.55f) * 200};
    titleDemoCd_ -= dt;
    if (titleDemoCd_ <= 0) {
        titleDemoCd_ = 0.7f;
        if (enemies_.size() < 26) {
            static const EType demo[] = {EType::Drifter, EType::Hunter, EType::Weaver, EType::Splitter, EType::Kite,
                                         EType::Eel};
            EType t = demo[irand(0, 5)];
            spawnEnemy(t, randomSpawnPos(0));
        }
        if (enemies_.size() > 10 && frand() < 0.6f) killEnemy(enemies_[size_t(irand(0, int(enemies_.size()) - 1))], false);
        if (frand() < 0.3f) {
            Vec2 p{frange(100, ARENA_W - 100), frange(100, ARENA_H - 100)};
            grid_.impulse(p, 260, 700);
        }
    }
    updateEnemies(dt);
    updateParticles(dt);
    grid_.update(dt);
    cam_ = {ARENA_W / 2, ARENA_H / 2};
    if (in.confirm) startGame();
    if (in.back && canQuit && titleT_ > 0.5f) quitRequested = true;
}

void Game::updatePlaying(float dt) {
    if (alive_) gameTime_ += dt;
    for (float& t : puTime_) t = std::max(0.f, t - dt);
    bombFlash_ = std::max(0.f, bombFlash_ - dt * 1.5f);
    deathFlash_ = std::max(0.f, deathFlash_ - dt * 1.2f);
    shake_ = std::max(0.f, shake_ - dt * 2.5f);

    updatePlayer(dt);
    if (alive_) updateDirector(dt);
    updateBullets(dt);
    updateEnemies(dt);
    collide();
    updatePowerups(dt);
    updateParticles(dt);
    grid_.update(dt);

    // bomb shockwave
    if (bombFlash_ > 0) {
        float rr = (1.f - bombFlash_ / 1.f) * 2600.f;
        for (auto& e : enemies_)
            if (!e.dead && len(e.p - bombCenter_) < rr) killEnemy(e, false, false);
    }

    for (auto& g : rings_) { g.life -= dt; g.r = g.maxR * (1.f - g.life / g.maxLife); }
    rings_.erase(std::remove_if(rings_.begin(), rings_.end(), [](const Ring& g) { return g.life <= 0; }), rings_.end());
    // shield shoves the grid around the ship
    if (alive_ && puTime_[PU_SHIELD] > 0) {
        shieldPulse_ -= dt;
        if (shieldPulse_ <= 0) { shieldPulse_ = 0.05f; grid_.impulse(pp_, 90, 120); }
    }
    for (auto& p : popups_) { p.life -= dt; p.p.y -= 30 * dt; }
    popups_.erase(std::remove_if(popups_.begin(), popups_.end(), [](const Popup& p) { return p.life <= 0; }),
                  popups_.end());

    // camera
    float scale = viewScale();
    float halfW = R.width() / scale * 0.5f, halfH = R.height() / scale * 0.5f;
    const float margin = 70.f;
    Vec2 target = alive_ ? pp_ : cam_;
    Vec2 c = lerp(cam_, target, std::min(1.f, 5.f * dt));
    if (halfW * 2 >= ARENA_W + 2 * margin) c.x = ARENA_W / 2;
    else c.x = clampf(c.x, halfW - margin, ARENA_W - halfW + margin);
    if (halfH * 2 >= ARENA_H + 2 * margin) c.y = ARENA_H / 2;
    else c.y = clampf(c.y, halfH - margin, ARENA_H - halfH + margin);
    cam_ = c;
}

void Game::updatePlayer(float dt) {
    if (!alive_) {
        respawn_ -= dt;
        if (respawn_ <= 0) {
            if (lives_ < 0) {
                state_ = State::GameOver;
                gameOverT_ = 0;
                if (score_ > hiScore_) { hiScore_ = score_; newHi_ = true; }
                saveHiScore();
                return;
            }
            alive_ = true;
            pp_ = {ARENA_W / 2, ARENA_H / 2};
            pv_ = {0, 0};
            invuln_ = 2.5f;
            spawnCd_ = 1.0f;
            grid_.impulse(pp_, 400, -500);
            A.play(Sfx::Spawn, 2.f, 0.5f);
        }
        return;
    }
    invuln_ = std::max(0.f, invuln_ - dt);

    const float speed = 450.f;
    Vec2 target = in.move * speed;
    pv_ += (target - pv_) * std::min(1.f, 16.f * dt);
    pp_ += pv_ * dt;
    const float pr = 14.f;
    pp_.x = clampf(pp_.x, pr, ARENA_W - pr);
    pp_.y = clampf(pp_.y, pr, ARENA_H - pr);

    // the moving ship ripples the grid; stronger the faster it goes, nothing when it stops
    float moveAmt = std::min(1.f, len(pv_) / speed);
    if (moveAmt > 0.05f) grid_.impulse(pp_, 70, 1000.f * moveAmt * dt);

    // exhaust
    if (len2(pv_) > 400.f && frand() < 0.8f) {
        Vec2 back = -norm(pv_);
        Particle p;
        p.p = pp_ + back * 12.f;
        p.v = rotate(back, frange(-0.35f, 0.35f)) * frange(120, 260) + pv_ * 0.3f;
        p.c = lerp(Color{1.f, 0.6f, 0.2f}, Color{1, 1, 0.6f}, frand());
        p.life = p.maxLife = frange(0.15f, 0.35f);
        p.w = 1.6f;
        p.len = 0.03f;
        if (particles_.size() < 6000) particles_.push_back(p);
    }

    // aiming & firing
    Vec2 aim{0, 0};
    bool firing = in.fireHeld;
    if (in.aimMode == AimMode::Mouse) {
        float scale = viewScale();
        Vec2 mw = (in.mousePx - Vec2{R.width() * 0.5f, R.height() * 0.5f}) / scale + cam_;
        aim = mw - pp_;
    } else {
        aim = in.aimDir;
    }
    if (firing && len2(aim) > 1e-4f) {
        float target = angleOf(aim);
        pAng_ = target;
        fireCd_ -= dt;
        if (fireCd_ <= 0) {
            fire();
            fireCd_ += 0.1f * (1.f - 0.1f * cannonLvl_) * (1.f - 0.12f * velocityLvl_);
            if (fireCd_ < 0) fireCd_ = 0;
        }
    } else {
        fireCd_ = std::max(0.f, fireCd_ - dt);
        if (len2(pv_) > 900.f) {
            float target = angleOf(pv_);
            pAng_ += wrapAngle(target - pAng_) * std::min(1.f, 12.f * dt);
        }
    }

    if (in.bomb) useBomb();
}

void Game::fire() {
    Vec2 dir = fromAngle(pAng_);
    Vec2 side = perp(dir);
    const float spd = 1150.f * (1.f + 0.15f * velocityLvl_);
    int bounces = puTime_[PU_BOUNCE] > 0 ? 3 : 0;
    int pierce = puTime_[PU_SUPER] > 0 ? 3 : 0;
    Color col = C_BULLET;
    float blen = 16.f + 4.f * velocityLvl_, bw = 3.f;
    if (velocityLvl_ > 0) col = lerp(C_BULLET, PU_COL[PU_VELOCITY], 0.3f * velocityLvl_);
    if (bounces) { col = PU_COL[PU_BOUNCE]; blen = 12.f; bw = 4.f; }
    if (pierce) { col = PU_COL[PU_SUPER]; blen = 34.f; bw = 5.f; }
    auto add = [&](Vec2 d, Vec2 off, float da) {
        Bullet b;
        b.p = pp_ + d * 14.f + off;
        b.v = rotate(d, da + frange(-0.012f, 0.012f)) * (pierce ? spd * 1.15f : spd);
        b.life = 1.3f;
        b.bounces = bounces;
        b.pierce = pierce;
        b.c = col;
        b.len = blen;
        b.w = bw;
        b.wob = frand() * TAU;
        bullets_.push_back(b);
    };
    // forward cannon: 2 / 3 / 4 / 5 streams as the cannon level rises
    switch (cannonLvl_) {
        case 0: add(dir, side * 7.f, 0); add(dir, side * -7.f, 0); break;
        case 1: add(dir, {0, 0}, 0); add(dir, {0, 0}, 0.08f); add(dir, {0, 0}, -0.08f); break;
        case 2:
            add(dir, side * 6.f, 0.03f); add(dir, side * -6.f, -0.03f);
            add(dir, side * 6.f, 0.12f); add(dir, side * -6.f, -0.12f);
            break;
        default:
            for (int i = -2; i <= 2; ++i) add(dir, {0, 0}, i * 0.075f);
            break;
    }
    if (puTime_[PU_SIDE] > 0) {
        add(side, {0, 0}, 0); add(-side, {0, 0}, 0);
    }
    if (puTime_[PU_BACK] > 0) {
        add(-dir, side * 6.f, 0); add(-dir, side * -6.f, 0);
    }
    if (cannonLvl_ || velocityLvl_ || bounces || pierce) {
        for (int i = 0; i < 2 && particles_.size() < 6000; ++i) {
            Particle q;
            q.p = pp_ + dir * 16.f;
            q.v = rotate(dir, frange(-0.4f, 0.4f)) * frange(250, 520) + pv_;
            q.c = col;
            q.life = q.maxLife = frange(0.06f, 0.16f);
            q.w = 2.f;
            q.len = 0.03f;
            particles_.push_back(q);
        }
    }
    A.play(Sfx::Shoot, 1.f, pierce ? 0.7f : frange(0.95f, 1.05f) * (1.f + 0.06f * velocityLvl_));
}

void Game::awardPowerUp() {
    ++powerUpCount_;
    // choose what this milestone gives
    struct W { int t; float w; };
    W table[] = {
        {PU_CANNON, cannonLvl_ < 3 ? 5.f : 0.f}, {PU_VELOCITY, velocityLvl_ < 3 ? 4.f : 0.f},
        {PU_SUPER, 2.5f}, {PU_BOUNCE, 2.5f}, {PU_SIDE, 3.f}, {PU_BACK, 3.f}, {PU_SHIELD, 2.f},
        {PU_BOMB, 1.5f}, {PU_LIFE, 0.8f}, {PU_POINTS, 1.5f},
    };
    float tot = 0;
    for (auto& w : table) tot += w.w;
    float pick = frand() * tot;
    int ty = PU_POINTS;
    for (auto& w : table) {
        if (pick < w.w) { ty = w.t; break; }
        pick -= w.w;
    }
    if (powerUpCount_ == 1) ty = PU_CANNON;  // first milestone always upgrades the gun
    Vec2 at = randomSpawnPos(250.f);
    powerups_.push_back({at, {0, 0}, ty, 12.f, 0});
    addRing(at, 160.f, PU_COL[ty], 0.6f, 3.f);
    grid_.impulse(at, 200, -500);
    A.play(Sfx::Spawn, 2.f, 0.7f);
    popups_.push_back({pp_ + Vec2{0, -46}, "POWER UP!", 1.4f, PU_COL[ty]});
}

void Game::updateBullets(float dt) {
    // cache leech positions for curving bullets
    for (auto& b : bullets_) {
        if (b.dead) continue;
        for (auto& e : enemies_) {
            if (e.type != EType::Leech || !e.active || e.spawn > 0 || e.dead) continue;
            Vec2 d = e.p - b.p;
            float dist = len(d);
            if (dist < 260.f && dist > 1.f) b.v += d / dist * ((1.f - dist / 260.f) * 2600.f * dt);
        }
        b.p += b.v * dt;
        b.life -= dt;
        bool hitWall = false;
        if (b.p.x < 0) { b.p.x = 0; b.v.x = std::fabs(b.v.x); hitWall = true; }
        if (b.p.x > ARENA_W) { b.p.x = ARENA_W; b.v.x = -std::fabs(b.v.x); hitWall = true; }
        if (b.p.y < 0) { b.p.y = 0; b.v.y = std::fabs(b.v.y); hitWall = true; }
        if (b.p.y > ARENA_H) { b.p.y = ARENA_H; b.v.y = -std::fabs(b.v.y); hitWall = true; }
        if (hitWall) {
            if (b.bounces > 0) {
                --b.bounces;
                A.play(Sfx::Bounce, 0.5f, frange(0.9f, 1.2f));
                addRing(b.p, 26.f, b.c, 0.25f, 2.f);
                sparkBurst(b.p, b.v, b.c, 5, 300);
                grid_.impulse(b.p, 70, 260);
            } else {
                b.dead = true;
                sparkBurst(b.p, b.v * -1.f, C_BULLET, 6, 260);
                grid_.impulse(b.p, 50, 120);
            }
        }
        if (b.life <= 0) b.dead = true;
        // wake: radius wider than the grid spacing so every bullet ripples the lines it crosses;
        // strength is per second (scaled by dt) so the push is the same at any step rate
        if (!b.dead) grid_.impulse(b.p, 46, 3000.f * dt);
    }
    bullets_.erase(std::remove_if(bullets_.begin(), bullets_.end(), [](const Bullet& b) { return b.dead; }),
                   bullets_.end());
}

Enemy& Game::spawnEnemy(EType t, Vec2 p) {
    Enemy e;
    e.type = t;
    e.p = p;
    e.ang = frand() * TAU;
    switch (t) {
        case EType::Drifter: e.r = 17; e.col = C_DRIFTER; e.score = 25; e.aux = frand() * TAU; e.spin = frange(-1.5f, 1.5f); break;
        case EType::Hunter: e.r = 15; e.col = C_HUNTER; e.score = 50; break;
        case EType::Weaver: e.r = 15; e.col = C_WEAVER; e.score = 100; break;
        case EType::Splitter: e.r = 18; e.col = C_SPLITTER; e.score = 100; e.spin = frange(2.f, 3.5f) * (frand() < 0.5f ? -1 : 1); e.aux = frand() * TAU; break;
        case EType::Shard: e.r = 9; e.col = C_SHARD; e.score = 50; e.aux = frand() < 0.5f ? -1.f : 1.f; break;
        case EType::Leech: e.r = 20; e.col = C_LEECH; e.score = 150; e.hp = 14; e.v = randDir() * 15.f; break;
        case EType::Spark: e.r = 7; e.col = C_SPARK; e.score = 10; e.spawn = 0.25f; break;
        case EType::Eel:
            e.r = 14; e.col = C_EEL; e.score = 100; e.hp = 3;
            e.segs.assign(16, p);
            e.ang = angleOf(Vec2{ARENA_W / 2, ARENA_H / 2} - p);
            break;
        case EType::Kite: e.r = 14; e.col = C_KITE; e.score = 100; break;
        case EType::Warden:
            e.r = 17; e.col = C_WARDEN; e.score = 150; e.hp = 3;
            e.aux = frand() < 0.5f ? -1.f : 1.f; e.timer = frange(2.f, 3.5f);
            break;
        case EType::Moth: e.r = 9; e.col = C_MOTH; e.score = 10; e.aux = frand() * TAU; e.spawn = 0.4f; break;
        default: break;
    }
    pending_.push_back(e);
    if (state_ == State::Playing) A.play(Sfx::Spawn, 0.6f, frange(0.8f, 1.3f));
    return pending_.back();
}

Vec2 Game::randomSpawnPos(float minDist) {
    Vec2 p;
    for (int i = 0; i < 30; ++i) {
        p = {frange(40, ARENA_W - 40), frange(40, ARENA_H - 40)};
        if (len(p - pp_) >= minDist) return p;
    }
    // fall back: opposite corner from player
    p = {pp_.x < ARENA_W / 2 ? ARENA_W - 60 : 60.f, pp_.y < ARENA_H / 2 ? ARENA_H - 60 : 60.f};
    return p;
}

void Game::spawnPattern() {
    float t = gameTime_;
    int kind = patternCount_ < 2 ? patternCount_ : irand(0, 5);
    ++patternCount_;
    switch (kind) {
        case 0: {  // corner swarms
            int n = 3 + int(t / 40);
            EType ty = t > 50 ? EType::Hunter : EType::Drifter;
            const Vec2 corners[4] = {{50, 50}, {ARENA_W - 50, 50}, {50, ARENA_H - 50}, {ARENA_W - 50, ARENA_H - 50}};
            for (auto c : corners) {
                if (len(c - pp_) < 250) continue;
                for (int i = 0; i < n; ++i) spawnEnemy(ty, c + randDir() * frange(0, 40));
            }
            break;
        }
        case 1: {  // ring around the player
            int n = 10 + int(t / 20);
            n = std::min(n, 28);
            EType ty = t > 70 ? EType::Weaver : EType::Drifter;
            for (int i = 0; i < n; ++i) {
                Vec2 p = pp_ + fromAngle(TAU * i / n) * 360.f;
                p.x = clampf(p.x, 30, ARENA_W - 30);
                p.y = clampf(p.y, 30, ARENA_H - 30);
                if (len(p - pp_) > 200) spawnEnemy(ty, p);
            }
            break;
        }
        case 2: {  // moth flocks from two opposite edges
            int n = 8 + int(t / 20);
            n = std::min(n, 24);
            bool horiz = frand() < 0.5f;
            for (int side = 0; side < 2; ++side) {
                Vec2 c = horiz ? Vec2{side ? ARENA_W - 60 : 60.f, frange(150, ARENA_H - 150)}
                               : Vec2{frange(150, ARENA_W - 150), side ? ARENA_H - 60 : 60.f};
                if (len(c - pp_) < 250) continue;
                for (int i = 0; i < n; ++i) spawnEnemy(EType::Moth, c + randDir() * frange(0, 70));
            }
            break;
        }
        case 3: {  // spark rush from the far side
            Vec2 c{pp_.x < ARENA_W / 2 ? ARENA_W - 80 : 80.f, frange(100, ARENA_H - 100)};
            int n = 20 + int(t / 10);
            n = std::min(n, 60);
            for (int i = 0; i < n; ++i) spawnEnemy(EType::Spark, c + randDir() * frange(0, 90));
            break;
        }
        case 4: {  // splitter cluster
            Vec2 c = randomSpawnPos(450);
            int n = 4 + int(t / 60);
            for (int i = 0; i < n; ++i) spawnEnemy(EType::Splitter, c + randDir() * frange(0, 70));
            break;
        }
        default: {  // hunter line from an edge
            int n = 10 + int(t / 25);
            n = std::min(n, 26);
            bool top = pp_.y > ARENA_H / 2;
            for (int i = 0; i < n; ++i) spawnEnemy(EType::Hunter, {(i + 0.5f) * ARENA_W / n, top ? 40.f : ARENA_H - 40});
            break;
        }
    }
}

void Game::updateDirector(float dt) {
    float t = gameTime_;
    size_t maxEnemies = size_t(std::min(340.f, 30.f + t * 2.2f));
    spawnCd_ -= dt;
    if (spawnCd_ <= 0 && enemies_.size() + pending_.size() < maxEnemies) {
        float interval = std::max(0.14f, 0.85f - t * 0.006f);
        spawnCd_ = interval * frange(0.6f, 1.4f);

        int leeches = 0, eels = 0;
        for (auto& e : enemies_) {
            if (e.type == EType::Leech) ++leeches;
            if (e.type == EType::Eel) ++eels;
        }
        struct W { EType t; float w; float unlock; };
        const W table[] = {
            {EType::Drifter, 10, 0},  {EType::Hunter, 8, 4},     {EType::Weaver, 5, 20},
            {EType::Splitter, 4, 35}, {EType::Kite, 3.5f, 50}, {EType::Leech, 1.2f, 65},
            {EType::Moth, 2.0f, 30}, {EType::Warden, 2.5f, 75},
            {EType::Eel, 1.0f, 90},
        };
        float total = 0;
        for (auto& w : table) {
            if (t < w.unlock) continue;
            if (w.t == EType::Leech && leeches >= 3) continue;
            if (w.t == EType::Eel && eels >= 3) continue;
            total += w.w;
        }
        float pick = frand() * total;
        EType ty = EType::Drifter;
        for (auto& w : table) {
            if (t < w.unlock) continue;
            if (w.t == EType::Leech && leeches >= 3) continue;
            if (w.t == EType::Eel && eels >= 3) continue;
            if (pick < w.w) { ty = w.t; break; }
            pick -= w.w;
        }
        int count = 1;
        if (ty == EType::Drifter || ty == EType::Hunter || ty == EType::Weaver)
            count = irand(1, 2 + int(t / 30));
        if (ty == EType::Moth) count = irand(6, 10);
        Vec2 c = randomSpawnPos(ty == EType::Leech || ty == EType::Eel ? 380.f : 280.f);
        for (int i = 0; i < count; ++i) spawnEnemy(ty, c + (count > 1 ? randDir() * frange(0, 45) : Vec2{0, 0}));
    }
    patternCd_ -= dt;
    if (patternCd_ <= 0) {
        spawnPattern();
        patternCd_ = frange(10, 16) - std::min(5.f, t / 60.f);
    }
}

void Game::updateEnemy(Enemy& e, float dt) {
    e.t += dt;
    e.hitFlash = std::max(0.f, e.hitFlash - dt * 6);
    if (e.spawn > 0) {
        e.spawn -= dt;
        e.ang += dt * 4;
        return;
    }
    float diff = 1.f + std::min(0.45f, gameTime_ / 500.f);
    Vec2 toP = pp_ - e.p;
    float dP = len(toP);
    Vec2 dirP = dP > 0.01f ? toP / dP : Vec2{1, 0};
    bool chase = alive_ || state_ == State::Title;

    switch (e.type) {
        case EType::Drifter: {
            e.aux += frange(-1.f, 1.f) * dt * 3.f;
            Vec2 want = fromAngle(e.aux) * 85.f * diff;
            e.v += (want - e.v) * std::min(1.f, 3.f * dt);
            e.ang += e.spin * dt;
            break;
        }
        case EType::Hunter: {
            Vec2 want = (chase ? dirP : fromAngle(e.ang)) * 235.f * diff;
            e.v += (want - e.v) * std::min(1.f, 2.8f * dt);
            if (len2(e.v) > 1) e.ang = angleOf(e.v);
            break;
        }
        case EType::Weaver: {
            Vec2 want = (chase ? dirP : Vec2{0, 0}) * 190.f * diff;
            e.v += (want - e.v) * std::min(1.f, 2.5f * dt);
            for (auto& b : bullets_) {
                Vec2 rel = e.p - b.p;
                float d2 = len2(rel);
                if (d2 > 130.f * 130.f || dot(b.v, rel) <= 0) continue;
                Vec2 bd = norm(b.v);
                float cr = bd.x * rel.y - bd.y * rel.x;
                if (std::fabs(cr) > 60.f) continue;
                e.v += perp(bd) * ((cr >= 0 ? 1.f : -1.f) * 2400.f * dt);
            }
            e.v = clampLen(e.v, 360.f);
            e.ang += dt * 2.f;
            break;
        }
        case EType::Splitter: {
            e.aux += frange(-1.f, 1.f) * dt * 2.f;
            Vec2 want = (fromAngle(e.aux) * 0.6f + (chase ? dirP * 0.6f : Vec2{0, 0})) * 120.f * diff;
            e.v += (want - e.v) * std::min(1.f, 2.f * dt);
            e.ang += e.spin * dt;
            break;
        }
        case EType::Shard: {
            Vec2 tangent = perp(dirP) * e.aux;
            Vec2 want = (dirP * 0.85f + tangent * 0.7f) * 270.f * diff;
            e.v += (want - e.v) * std::min(1.f, 4.f * dt);
            e.ang = angleOf(e.v);
            break;
        }
        case EType::Spark: {
            e.v += (dirP * 950.f + randDir() * 600.f) * dt;
            e.v = clampLen(e.v, 330.f * diff);
            e.ang += dt * 8;
            break;
        }
        case EType::Kite: {
            // interceptor: steers for where the player is going to be
            float lead = std::min(1.1f, dP / 380.f);
            Vec2 aimAt = (chase ? pp_ + pv_ * lead : e.p + fromAngle(e.ang) * 100.f);
            Vec2 want = norm(aimAt - e.p) * 320.f * diff;
            e.v += (want - e.v) * std::min(1.f, 3.2f * dt);
            if (len2(e.v) > 1) e.ang = angleOf(e.v);
            break;
        }
        case EType::Warden: {
            e.timer -= dt;
            if (e.mode == 0) {  // orbit the player at range
                Vec2 want = perp(dirP) * (e.aux * 230.f) + dirP * ((dP - 250.f) * 1.6f);
                want = clampLen(want, 280.f) * diff;
                e.v += (want - e.v) * std::min(1.f, 3.f * dt);
                e.ang += dt * 2.f * e.aux;
                if (e.timer <= 0 && chase) { e.mode = 1; e.timer = 0.45f; }
            } else if (e.mode == 1) {  // wind-up: brake and lock on
                e.v *= std::exp(-6.f * dt);
                e.ang += wrapAngle(angleOf(toP) - e.ang) * std::min(1.f, 12.f * dt);
                if (e.timer <= 0) {
                    e.mode = 2; e.timer = 0.5f;
                    e.v = fromAngle(e.ang) * 680.f * diff;
                    grid_.impulse(e.p, 90, 300);
                }
            } else {  // dash
                if (e.timer <= 0) { e.mode = 0; e.timer = frange(2.2f, 3.4f); e.aux = -e.aux; }
            }
            break;
        }
        case EType::Moth: {
            // erratic flutter toward the player
            Vec2 side = perp(dirP) * std::sin(e.t * 5.f + e.aux) * 260.f;
            Vec2 want = (chase ? dirP * 170.f : Vec2{0, 0}) + side + randDir() * 120.f;
            e.v += (want - e.v) * std::min(1.f, 5.f * dt);
            e.v = clampLen(e.v, 300.f * diff);
            e.ang = angleOf(e.v);
            break;
        }
        case EType::Leech: {
            e.ang += dt * (e.active ? 1.5f : 0.3f);
            if (!e.active) {  // dormant: drifts slowly and does nothing until shot
                e.v *= std::exp(-0.3f * dt);
                break;
            }
            e.v *= std::exp(-1.5f * dt);
            e.aux2 -= dt;
            if (e.aux2 <= 0) {
                e.aux2 = 0.06f;
                grid_.impulse(e.p, 150 + e.r * 3, -140 - e.aux * 20);
            }
            float reach = 280.f + e.aux * 12.f;
            // pull in enemies; swallow the ones that reach the core
            for (auto& o : enemies_) {
                if (&o == &e || o.dead || o.spawn > 0 || o.type == EType::Leech) continue;
                Vec2 d = e.p - o.p;
                float dist = len(d);
                if (dist > reach || dist < 0.01f) continue;
                o.v += d / dist * ((1.f - dist / reach) * 1200.f * dt);
                if (e.mode == 0 && dist < e.r + o.r * 0.4f && o.type != EType::Eel) {
                    o.dead = true;
                    e.aux += o.type == EType::Spark || o.type == EType::Moth ? 0.5f : 1.f;
                    e.r = std::min(42.f, e.r + 1.3f);
                    e.score += 25;
                    A.play(Sfx::Absorb, 0.8f, 1.f + e.aux * 0.05f);
                    explode(o.p, o.col, 12, 150, 0.5f);
                }
            }
            if (alive_ && dP < reach + 40.f) pv_ += -dirP * ((1.f - dP / (reach + 40.f)) * 900.f * dt);
            if (e.mode == 0 && e.aux >= 12) {  // critical density: start collapsing
                e.mode = 1;
                e.timer = 1.1f;
                A.play(Sfx::Burst);
            }
            if (e.mode == 1) {
                e.timer -= dt;
                if (e.timer <= 0) {
                    e.dead = true;
                    A.play(Sfx::ExplodeBig, 1.f, 1.3f);
                    explode(e.p, C_LEECH, 160, 700, 1.3f);
                    explode(e.p, C_SPARK, 80, 500, 1.0f);
                    grid_.impulse(e.p, 420, 1800);
                    int n = 18 + int(e.aux);
                    for (int i = 0; i < n; ++i) {
                        Enemy& sp = spawnEnemy(EType::Spark, e.p + randDir() * 16.f);
                        sp.v = fromAngle(TAU * i / n) * frange(380, 560);
                        sp.spawn = 0.12f;
                    }
                }
            }
            break;
        }
        case EType::Eel: {
            float target = chase ? angleOf(toP) : e.ang;
            target += std::sin(e.t * 3.2f) * 0.9f;
            float da = wrapAngle(target - e.ang);
            e.ang += clampf(da, -2.6f * dt, 2.6f * dt);
            e.v = fromAngle(e.ang) * 175.f * diff;
            break;
        }
        default: break;
    }

    e.p += e.v * dt;
    // walls
    bool hit = false;
    if (e.p.x < e.r) { e.p.x = e.r; e.v.x = std::fabs(e.v.x); hit = true; }
    if (e.p.x > ARENA_W - e.r) { e.p.x = ARENA_W - e.r; e.v.x = -std::fabs(e.v.x); hit = true; }
    if (e.p.y < e.r) { e.p.y = e.r; e.v.y = std::fabs(e.v.y); hit = true; }
    if (e.p.y > ARENA_H - e.r) { e.p.y = ARENA_H - e.r; e.v.y = -std::fabs(e.v.y); hit = true; }
    if (hit) {
        if (e.type == EType::Drifter || e.type == EType::Splitter) e.aux = angleOf(e.v);
        if (e.type == EType::Eel) e.ang = angleOf(e.v);
        if (e.type == EType::Warden && e.mode == 2) grid_.impulse(e.p, 70, 250);
    }

    if (e.type == EType::Eel) {
        const float sp = 12.f;
        Vec2 prev = e.p - fromAngle(e.ang) * 8.f;
        for (auto& s : e.segs) {
            Vec2 d = s - prev;
            float l = len(d);
            if (l > sp) s = prev + d * (sp / l);
            prev = s;
        }
    }
}

void Game::updateEnemies(float dt) {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        if (!enemies_[i].dead) updateEnemy(enemies_[i], dt);
    }
    separate();
    enemies_.erase(std::remove_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.dead; }),
                   enemies_.end());
    for (auto& p : pending_) enemies_.push_back(std::move(p));
    pending_.clear();
}

void Game::separate() {
    // spatial hash so crowds stay spread out
    const float cell = 48.f;
    const int gw = int(ARENA_W / cell) + 1, gh = int(ARENA_H / cell) + 1;
    static std::vector<int> head, next;
    head.assign(size_t(gw * gh), -1);
    next.assign(enemies_.size(), -1);
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& e = enemies_[i];
        if (e.dead || e.type == EType::Leech || e.type == EType::Eel) continue;
        int cx = clampf(e.p.x / cell, 0, gw - 1), cy = clampf(e.p.y / cell, 0, gh - 1);
        int c = cy * gw + cx;
        next[i] = head[size_t(c)];
        head[size_t(c)] = int(i);
    }
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& a = enemies_[i];
        if (a.dead || a.type == EType::Leech || a.type == EType::Eel) continue;
        int cx = int(clampf(a.p.x / cell, 0, gw - 1)), cy = int(clampf(a.p.y / cell, 0, gh - 1));
        for (int y = std::max(0, cy - 1); y <= std::min(gh - 1, cy + 1); ++y)
            for (int x = std::max(0, cx - 1); x <= std::min(gw - 1, cx + 1); ++x)
                for (int j = head[size_t(y * gw + x)]; j >= 0; j = next[size_t(j)]) {
                    if (size_t(j) <= i) continue;
                    Enemy& b = enemies_[size_t(j)];
                    Vec2 d = a.p - b.p;
                    float minD = (a.r + b.r) * 0.85f;
                    float d2 = len2(d);
                    if (d2 >= minD * minD) continue;
                    float dist = std::sqrt(d2);
                    Vec2 n = dist > 0.01f ? d / dist : randDir();
                    float push = (minD - dist) * 0.25f;
                    a.p += n * push;
                    b.p -= n * push;
                }
    }
}

void Game::collide() {
    // bullets vs enemies
    for (auto& b : bullets_) {
        if (b.dead) continue;
        for (auto& e : enemies_) {
            if (e.dead || e.spawn > 0) continue;
            if (e.type == EType::Eel) {
                bool tailHit = false;
                for (auto& s : e.segs)
                    if (len2(b.p - s) < 11.f * 11.f) { tailHit = true; break; }
                if (tailHit && len2(b.p - e.p) > (e.r + 5) * (e.r + 5)) {
                    b.dead = true;
                    sparkBurst(b.p, b.v * -1.f, C_EEL, 4, 200);
                    A.play(Sfx::TailHit, 0.6f, frange(0.9f, 1.1f));
                    break;
                }
            }
            float rr = e.r + 5.f;
            if (len2(b.p - e.p) > rr * rr) continue;
            --e.hp;
            e.hitFlash = 1.f;
            if (e.type == EType::Leech) {
                if (!e.active) {
                    e.active = true;
                    A.play(Sfx::Absorb, 1.2f, 0.5f);
                    grid_.impulse(e.p, 260, -600);
                    addRing(e.p, 120.f, C_LEECH, 0.5f, 3.f);
                }
                e.v += norm(b.v) * 25.f;
                sparkBurst(b.p, b.v * -1.f, C_LEECH, 5, 220);
            }
            if (e.hp <= 0) killEnemy(e, true);
            if (b.pierce > 0) {
                --b.pierce;
                sparkBurst(e.p, b.v, PU_COL[PU_SUPER], 10, 520);
                addRing(e.p, e.r * 2.2f, PU_COL[PU_SUPER], 0.2f, 2.5f);
            }
            else { b.dead = true; break; }
        }
    }

    if (!alive_) return;
    bool shield = puTime_[PU_SHIELD] > 0;
    for (auto& e : enemies_) {
        if (e.dead || e.spawn > 0) continue;
        float rr = e.r * 0.75f + (shield ? 32.f : 10.f);
        bool touch = len2(e.p - pp_) < rr * rr;
        if (!touch && e.type == EType::Eel)
            for (auto& s : e.segs)
                if (len2(s - pp_) < 16.f * 16.f) { touch = true; break; }
        if (!touch) continue;
        if (shield) {
            if (e.type != EType::Eel || len2(e.p - pp_) < (rr + 30) * (rr + 30)) {
                killEnemy(e, true);
                addRing(e.p, 60.f, PU_COL[PU_SHIELD], 0.3f, 3.f);
            }
            continue;
        }
        if (invuln_ > 0) continue;
#ifdef PRISM_TESTS
        if (god_) continue;
#endif
        killPlayer();
        return;
    }
}

void Game::updatePowerups(float dt) {
    for (auto& p : powerups_) {
        p.life -= dt;
        p.ang += dt * 2;
        p.p += p.v * dt;
        p.v *= std::exp(-2.f * dt);
        p.p.x = clampf(p.p.x, 20, ARENA_W - 20);
        p.p.y = clampf(p.p.y, 20, ARENA_H - 20);
        if (alive_ && len2(p.p - pp_) < 30.f * 30.f) {
            p.life = -1;
            A.play(Sfx::PowerUp);
            Popup pop{p.p, PU_NAME[p.type], 1.5f, PU_COL[p.type]};
            popups_.push_back(pop);
            explode(p.p, PU_COL[p.type], 40, 300, 0.6f);
            addRing(p.p, 140.f, PU_COL[p.type], 0.5f, 4.f);
            addRing(pp_, 70.f, PU_COL[p.type], 0.7f, 2.f);
            grid_.impulse(p.p, 220, 700);
            switch (p.type) {
                case PU_LIFE: lives_++; A.play(Sfx::ExtraLife); break;
                case PU_BOMB: bombs_++; break;
                case PU_POINTS: addScore(5000, p.p, false); break;
                case PU_CANNON: cannonLvl_ = std::min(3, cannonLvl_ + 1); break;
                case PU_VELOCITY: velocityLvl_ = std::min(3, velocityLvl_ + 1); break;
                default: puTime_[p.type] = puDuration(p.type); break;
            }
        }
    }
    powerups_.erase(std::remove_if(powerups_.begin(), powerups_.end(), [](const PowerUp& p) { return p.life <= 0; }),
                    powerups_.end());
}

void Game::updateParticles(float dt) {
    const float drag = std::pow(0.955f, dt * 60.f);
    // collect leeches for particle pull
    Vec2 lp[8];
    int nl = 0;
    for (auto& e : enemies_)
        if (e.type == EType::Leech && e.active && e.spawn <= 0 && !e.dead && nl < 8) lp[nl++] = e.p;
    size_t w = 0;
    for (size_t i = 0; i < particles_.size(); ++i) {
        Particle p = particles_[i];
        p.life -= dt;
        if (p.life <= 0) continue;
        for (int k = 0; k < nl; ++k) {
            Vec2 d = lp[k] - p.p;
            float d2 = len2(d);
            if (d2 < 250.f * 250.f && d2 > 4.f) p.v += d * (1.f / std::sqrt(d2)) * (1500.f * dt);
        }
        p.v *= drag;
        p.p += p.v * dt;
        if (p.p.x < 0) { p.p.x = 0; p.v.x = -p.v.x * 0.6f; }
        if (p.p.x > ARENA_W) { p.p.x = ARENA_W; p.v.x = -p.v.x * 0.6f; }
        if (p.p.y < 0) { p.p.y = 0; p.v.y = -p.v.y * 0.6f; }
        if (p.p.y > ARENA_H) { p.p.y = ARENA_H; p.v.y = -p.v.y * 0.6f; }
        particles_[w++] = p;
    }
    particles_.resize(w);
}

void Game::explode(Vec2 p, Color c, int count, float speed, float life) {
    for (int i = 0; i < count; ++i) {
        if (particles_.size() >= 6000) {
            // overwrite a random old one
            size_t k = size_t(irand(0, int(particles_.size()) - 1));
            particles_[k].life = 0;
            particles_.erase(particles_.begin() + long(k));
        }
        Particle q;
        q.p = p;
        float s = speed * (0.15f + 0.85f * std::sqrt(frand()));
        q.v = randDir() * s;
        float m = frand();
        q.c = m < 0.15f ? lerp(c, Color{1, 1, 1}, 0.7f) : (m < 0.3f ? hsv(frand(), 0.5f, 1.f) : c);
        q.life = q.maxLife = life * frange(0.5f, 1.2f);
        q.w = frange(1.4f, 2.4f);
        q.len = 0.025f;
        particles_.push_back(q);
    }
}

void Game::addRing(Vec2 p, float maxR, Color c, float life, float w) {
    if (rings_.size() < 200) rings_.push_back({p, 0.f, maxR, life, life, w, c});
}

void Game::sparkBurst(Vec2 p, Vec2 dir, Color c, int count, float speed) {
    Vec2 d = norm(dir);
    for (int i = 0; i < count && particles_.size() < 6000; ++i) {
        Particle q;
        q.p = p;
        q.v = rotate(d, frange(-0.9f, 0.9f)) * speed * frange(0.4f, 1.f);
        q.c = c;
        q.life = q.maxLife = frange(0.15f, 0.4f);
        q.w = 1.4f;
        q.len = 0.02f;
        particles_.push_back(q);
    }
}

void Game::addScore(long long pts, Vec2 at, bool popup) {
    score_ += pts;
    if (popup) popups_.push_back({at, fmtNum(pts), 1.0f, Color{1, 1, 1}});
    while (score_ >= nextPowerUp_) {
        nextPowerUp_ += 10000 + 5000LL * (powerUpCount_ + 1);
        awardPowerUp();
    }
    if (score_ >= nextLife_) {
        nextLife_ += 75000 + nextLife_ / 4;
        lives_++;
        A.play(Sfx::ExtraLife);
        popups_.push_back({pp_ + Vec2{0, -40}, "EXTRA LIFE", 2.f, PU_COL[PU_LIFE]});
    }
    if (score_ >= nextBomb_) {
        nextBomb_ += 100000 + nextBomb_ / 4;
        bombs_++;
        A.play(Sfx::PowerUp);
        popups_.push_back({pp_ + Vec2{0, -60}, "EXTRA BOMB", 2.f, PU_COL[PU_BOMB]});
    }
}

void Game::bumpKills() {
    ++kills_;
    static const int thresholds[] = {25, 50, 100, 200, 350, 550, 800, 1100, 1500};
    int m = 1;
    for (int t : thresholds)
        if (kills_ >= t) ++m;
    if (m != mult_) {
        mult_ = m;
        A.play(Sfx::Multiplier, 1.f, 1.f + m * 0.05f);
        popups_.push_back({pp_ + Vec2{0, -34}, "X" + std::to_string(m), 1.2f, Color{0.6f, 1, 0.6f}});
    }
}

void Game::killEnemy(Enemy& e, bool scored, bool spawnChildren) {
    if (e.dead) return;
    e.dead = true;
    bool big = e.type == EType::Leech || e.type == EType::Eel;
    int count = big ? 140 : (e.type == EType::Spark ? 14 : 45);
    explode(e.p, e.col, count, big ? 650.f : 420.f, big ? 1.3f : 0.9f);
    grid_.impulse(e.p, big ? 260.f : 130.f, big ? 1300.f : 520.f);
    if (e.type == EType::Eel)
        for (size_t i = 0; i < e.segs.size(); i += 2) explode(e.segs[i], e.col, 10, 250, 0.6f);
    static float lastSfx = -1;
    if (time_ - lastSfx > 0.025f || big) {
        lastSfx = time_;
        A.play(big ? Sfx::ExplodeBig : Sfx::Explode, 0.8f, frange(0.8f, 1.25f));
    }
    if (scored && state_ == State::Playing) {
        long long pts = (long long)e.score * mult_;
        addScore(pts, e.p, big);
        bumpKills();
    }
    if (spawnChildren && e.type == EType::Splitter) {
        for (int i = 0; i < 3; ++i) {
            Enemy& s = spawnEnemy(EType::Shard, e.p + fromAngle(e.ang + TAU * i / 3) * 10.f);
            s.v = fromAngle(e.ang + TAU * i / 3) * 280.f;
            s.spawn = 0.12f;
        }
    }
}

void Game::killPlayer() {
    alive_ = false;
    respawn_ = 2.4f;
    if (lives_ == 0) lives_ = -1;
    else --lives_;
    kills_ = 0;
    mult_ = 1;
    for (float& t : puTime_) t = 0;
    cannonLvl_ = velocityLvl_ = 0;
    A.play(Sfx::PlayerDie);
    in.rumble(1.f, 1.f, 600);
    deathFlash_ = 1.f;
    shake_ = 1.f;
    explode(pp_, C_PLAYER, 400, 900, 2.0f);
    explode(pp_, Color{1, 0.5f, 0.2f}, 200, 600, 1.6f);
    grid_.impulse(pp_, 600, 2200);
    for (auto& e : enemies_) killEnemy(e, false, false);
    for (auto& p : pending_) p.dead = true;
    bullets_.clear();
    powerups_.clear();
}

void Game::useBomb() {
    if (!alive_ || bombs_ <= 0 || bombFlash_ > 0.3f) return;
    --bombs_;
    bombFlash_ = 1.f;
    bombCenter_ = pp_;
    invuln_ = std::max(invuln_, 1.2f);
    spawnCd_ = 1.5f;
    shake_ = 0.6f;
    A.play(Sfx::Bomb);
    in.rumble(0.8f, 0.5f, 450);
    grid_.impulse(pp_, 900, 2400);
    for (int i = 0; i < 300; ++i) {
        Particle q;
        q.p = pp_;
        q.v = randDir() * frange(900, 1500);
        q.c = hsv(frand(), 0.4f, 1.f);
        q.life = q.maxLife = frange(0.6f, 1.2f);
        q.w = 2.f;
        q.len = 0.03f;
        if (particles_.size() < 6000) particles_.push_back(q);
    }
}

// ---------------------------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------------------------
void Game::render(float frameDt) {
    (void)frameDt;
    R.beginFrame(Color{0.005f, 0.005f, 0.02f});
    renderWorld();
    R.setScreenView();
    switch (state_) {
        case State::Title: renderTitle(); break;
        case State::Playing: renderHUD(); break;
        case State::Paused: renderHUD(); renderPause(); break;
        case State::GameOver: renderHUD(); renderGameOver(); break;
    }
    renderCursor();
    R.endFrame();
}

float Game::viewScale() const { return std::min(R.height() / VIEW_H, R.width() / VIEW_MIN_W); }

void Game::renderWorld() {
    float scale = viewScale();
    Vec2 shake{0, 0};
    if (shake_ > 0) shake = randDir() * (shake_ * shake_ * 14.f);
    R.setWorldView(cam_ + shake, scale);

    // parallax stars
    const float TW = 2600.f, TH = 2000.f;
    for (auto& s : stars_) {
        Vec2 rel = s.p - cam_ * s.depth;
        rel.x = std::fmod(rel.x, TW); if (rel.x < 0) rel.x += TW;
        rel.y = std::fmod(rel.y, TH); if (rel.y < 0) rel.y += TH;
        rel -= Vec2{TW / 2, TH / 2};
        Vec2 p = cam_ + rel;
        float a = 0.25f + 0.35f * s.depth * (0.6f + 0.4f * std::sin(time_ * 2.f + s.tw));
        R.softLine(p, p + Vec2{0.5f, 0.5f}, Color{0.7f, 0.8f, 1.f, a}, 2.2f * s.depth + 0.8f);
    }

    grid_.render(R, Color{0.28f, 0.12f, 0.62f, 0.42f}, time_);

    // arena border
    Color bc = hsv(0.62f + 0.06f * std::sin(time_ * 0.5f), 0.55f, 1.f, 0.9f);
    Vec2 corners[4] = {{0, 0}, {ARENA_W, 0}, {ARENA_W, ARENA_H}, {0, ARENA_H}};
    R.polyline(corners, 4, true, bc, 3.f, 10.f);

    // powerups
    for (auto& p : powerups_) {
        if (p.life < 3.f && std::fmod(p.life, 0.25f) < 0.1f) continue;
        Color c = PU_COL[p.type];
        float pulse = 1.f + 0.12f * std::sin(time_ * 8);
        R.shape(SH_HEX, 6, p.p, p.ang, 19.f * pulse, c, 2.f, 6.f);
        R.circle(p.p, 24.f * pulse, c.mulAlpha(0.35f), 1.f, 4.f, 24);
        drawText(R, PU_GLYPH[p.type], p.p.x, p.p.y - 8, 16, Color{1, 1, 1}, Align::Center, 1.2f, 0.8f);
    }

    for (auto& e : enemies_) renderEnemy(e);

    for (auto& b : bullets_) {
        Vec2 d = norm(b.v);
        Vec2 tail = b.p - d * b.len;
        if (b.pierce > 0) {
            // heavy bolt with a hot core and an arrow tip
            R.line(tail, b.p, b.c, b.w, 9.f);
            R.line(b.p - d * 8.f + perp(d) * 5.f, b.p + d * 4.f, b.c, 2.f, 3.f);
            R.line(b.p - d * 8.f - perp(d) * 5.f, b.p + d * 4.f, b.c, 2.f, 3.f);
        } else if (b.bounces > 0) {
            // energy ball: spinning ring + short tail
            R.circle(b.p, 5.f, b.c, 2.f, 6.f, 8);
            R.line(tail, b.p - d * 5.f, b.c.mulAlpha(0.6f), 2.f, 3.f);
        } else if (b.c.b > 0.8f && b.c.r < 0.5f) {
            // rapid: thin shimmering needle
            float sh = std::sin(time_ * 60.f + b.wob) * 2.f;
            R.line(tail + perp(d) * sh, b.p, b.c, b.w, 5.f);
        } else {
            R.line(tail, b.p, b.c, b.w, 5.f);
        }
    }
    for (auto& g : rings_) {
        float k = g.life / g.maxLife;
        R.circle(g.p, std::max(1.f, g.r), g.c.mulAlpha(k), g.w, 6.f, 28);
    }

    if (alive_ && state_ != State::Title) renderPlayer();

    for (auto& p : particles_) {
        float k = p.life / p.maxLife;
        Color c = p.c.mulAlpha(std::min(1.f, k * 1.6f));
        Vec2 tail = p.p - p.v * p.len;
        if (len2(p.v) < 400.f) tail = p.p - norm(p.v) * 1.5f;
        R.softLine(tail, p.p, c, p.w);
    }

    // bomb shockwave ring
    if (bombFlash_ > 0) {
        float rr = (1.f - bombFlash_) * 2600.f;
        R.circle(bombCenter_, rr, Color{0.8f, 0.9f, 1.f, bombFlash_}, 6.f, 30.f, 64);
        R.circle(bombCenter_, rr * 0.92f, Color{0.6f, 0.4f, 1.f, bombFlash_ * 0.6f}, 3.f, 20.f, 64);
    }

    for (auto& p : popups_) {
        float a = std::min(1.f, p.life * 2.f);
        drawText(R, p.text, p.p.x, p.p.y, 13, p.c.mulAlpha(a), Align::Center, 1.f, 0.6f);
    }
}

void Game::renderEnemy(const Enemy& e) {
    float s = 1.f;
    Color c = e.col;
    if (e.spawn > 0) {
        // spawn-in: shrink from large, flickering
        float k = e.spawn / 0.6f;
        s = 1.f + k * 1.5f;
        c.a = 0.25f + 0.5f * (std::sin(e.spawn * 60.f) * 0.5f + 0.5f);
    }
    if (e.hitFlash > 0) c = lerp(c, Color{1, 1, 1}, e.hitFlash * 0.8f);
    float r = e.r * s;
    switch (e.type) {
        case EType::Drifter:
            R.shape(SH_HEX, 6, e.p, e.ang, r, c, 2.2f, 7.f);
            R.shape(SH_TRI_IN, 3, e.p, -e.ang * 1.5f, r, c.mulAlpha(0.8f), 1.6f, 4.f);
            break;
        case EType::Hunter:
            R.shape(SH_ARROW, 4, e.p, e.ang, r, c, 2.2f, 7.f);
            break;
        case EType::Weaver: {
            R.circle(e.p, r, c, 2.2f, 7.f, 18);
            R.circle(e.p, r * 0.38f, c, 1.8f, 4.f, 10);
            for (int i = 0; i < 3; ++i) {
                Vec2 d = fromAngle(e.ang + TAU * i / 3);
                R.line(e.p + d * (r * 0.38f), e.p + d * r, c.mulAlpha(0.7f), 1.4f, 3.f);
            }
            break;
        }
        case EType::Splitter:
            R.shape(SH_STAR, 8, e.p, e.ang, r, c, 2.2f, 7.f);
            R.circle(e.p, r * 0.25f, c, 1.5f, 3.f, 8);
            break;
        case EType::Shard:
            R.shape(SH_SHARD, 3, e.p, e.ang, r, c, 2.f, 5.f);
            break;
        case EType::Spark:
            R.circle(e.p, r, c, 1.8f, 5.f, 10);
            R.circle(e.p, r * 0.3f, c, 1.4f, 3.f, 6);
            break;
        case EType::Kite:
            R.shape(SH_KITE, 4, e.p, e.ang, r, c, 2.2f, 7.f);
            R.line(e.p - fromAngle(e.ang) * (r * 0.75f), e.p + fromAngle(e.ang) * (r * 1.35f), c.mulAlpha(0.6f), 1.4f, 3.f);
            break;
        case EType::Warden: {
            Color wc = c;
            if (e.mode == 1) wc = lerp(c, Color{1, 1, 1}, 0.5f + 0.5f * std::sin(e.t * 50.f));
            R.shape(SH_TRI, 3, e.p, e.ang, r, wc, 2.4f, e.mode == 2 ? 12.f : 7.f);
            R.shape(SH_TRI, 3, e.p, e.ang, r * 0.45f, wc.mulAlpha(0.7f), 1.6f, 4.f);
            if (e.mode == 2) R.line(e.p - fromAngle(e.ang) * (r * 3.f), e.p - fromAngle(e.ang) * r, wc.mulAlpha(0.5f), 3.f, 8.f);
            break;
        }
        case EType::Moth: {
            float flap = 0.35f + 0.65f * std::fabs(std::sin(e.t * 14.f + e.aux));
            Vec2 f = fromAngle(e.ang), sd = perp(f);
            Vec2 wl[3] = {e.p, e.p + (sd * flap - f * 0.4f) * r, e.p + (sd * flap + f * 0.5f) * r};
            Vec2 wr[3] = {e.p, e.p + (-sd * flap - f * 0.4f) * r, e.p + (-sd * flap + f * 0.5f) * r};
            R.polyline(wl, 3, true, c, 1.6f, 4.f);
            R.polyline(wr, 3, true, c, 1.6f, 4.f);
            break;
        }
        case EType::Leech: {
            if (!e.active) {  // dormant: dim and still
                R.circle(e.p, r, c.mulAlpha(0.55f), 2.f, 5.f, 28);
                R.circle(e.p, r * 0.5f, c.mulAlpha(0.35f), 1.5f, 3.f, 18);
                break;
            }
            float pulse = 0.5f + 0.5f * std::sin(e.t * 6.f);
            Vec2 at = e.p;
            Color lc = c;
            if (e.mode == 1) {  // collapsing: shudder and flash
                at += randDir() * (4.f + 6.f * (1.1f - e.timer));
                lc = lerp(c, Color{1, 1, 1}, 0.5f + 0.5f * std::sin(e.t * 40.f));
            }
            R.circle(at, r, lc, 2.6f, 10.f, 28);
            R.circle(at, r * (0.55f + 0.1f * pulse), lc.mulAlpha(0.8f), 2.f, 6.f, 20);
            R.circle(at, r * 0.22f, lerp(lc, Color{1, 1, 1}, 0.5f), 2.f, 5.f, 10);
            for (int i = 0; i < 6; ++i) {
                Vec2 d = fromAngle(e.ang + TAU * i / 6);
                R.line(at + d * (r * 1.15f), at + d * (r * 1.45f), lc.mulAlpha(0.6f), 1.5f, 3.f);
            }
            if (e.spawn <= 0) R.circle(e.p, (280.f + e.aux * 12.f) * (0.9f + 0.1f * pulse), c.mulAlpha(0.07f), 1.f, 8.f, 48);
            break;
        }
        case EType::Eel: {
            if (e.spawn <= 0) {
                Vec2 prev = e.p;
                for (size_t i = 0; i < e.segs.size(); ++i) {
                    Vec2 sp = e.segs[i];
                    float k = 1.f - float(i) / e.segs.size() * 0.55f;
                    float ang = angleOf(prev - sp);
                    R.shape(SH_CHEV, 3, sp, ang, 9.f * k, Color{1.f, 0.65f, 0.15f, 0.85f}, 1.8f, 4.f, false);
                    prev = sp;
                }
            }
            R.shape(SH_PENT, 5, e.p, e.ang, r, c, 2.4f, 8.f);
            R.circle(e.p + fromAngle(e.ang) * (r * 0.35f), 3.f, Color{1, 1, 1}, 1.5f, 3.f, 6);
            break;
        }
        default: break;
    }
}

void Game::renderPlayer() {
    bool blink = invuln_ > 0 && std::fmod(invuln_, 0.2f) < 0.08f;
    Color c = C_PLAYER;
    if (!blink) R.shape(SH_PLAYER, 7, pp_, pAng_, 13.f, c, 2.4f, 8.f, false);
    // orbiting motes, one per active weapon power
    int n = 0;
    for (int t = PU_SUPER; t < PU_SHIELD; ++t) if (puTime_[t] > 0) ++n;
    int k = 0;
    for (int t = PU_SUPER; t < PU_SHIELD; ++t) {
        if (puTime_[t] <= 0) continue;
        float fade = puTime_[t] < 2.f && std::fmod(puTime_[t], 0.25f) < 0.1f ? 0.25f : 1.f;
        float a = time_ * 4.f + TAU * k / std::max(1, n);
        Vec2 p = pp_ + fromAngle(a) * 24.f;
        Vec2 p2 = pp_ + fromAngle(a - 0.5f) * 24.f;
        R.line(p2, p, PU_COL[t].mulAlpha(0.5f * fade), 2.f, 4.f);
        R.circle(p, 2.5f, PU_COL[t].mulAlpha(fade), 2.f, 5.f, 6);
        ++k;
    }
    if (puTime_[PU_SHIELD] > 0) {
        float a = puTime_[PU_SHIELD] < 2.f && std::fmod(puTime_[PU_SHIELD], 0.25f) < 0.1f ? 0.2f : 0.85f;
        Color c = PU_COL[PU_SHIELD].mulAlpha(a);
        R.shape(SH_HEX, 6, pp_, time_ * 1.5f, 34.f, c, 2.4f, 10.f);
        R.shape(SH_HEX, 6, pp_, -time_ * 2.2f, 28.f, c.mulAlpha(0.6f), 1.6f, 5.f);
        R.circle(pp_, 40.f + 3.f * std::sin(time_ * 9), c.mulAlpha(0.3f), 1.f, 12.f, 32);
    }
}

void Game::renderCursor() {
    if (in.aimMode != AimMode::Mouse) return;
    if (state_ == State::Title || state_ == State::Paused || state_ == State::GameOver) {
        // small pointer in menus
    }
    R.setScreenView();
    float k = R.uiScale();
    Vec2 m = in.mousePx / k;
    Color c{0.6f, 0.9f, 1.f, 0.9f};
    float r = 9.f;
    R.circle(m, r, c, 1.5f, 3.f, 16);
    for (int i = 0; i < 4; ++i) {
        Vec2 d = fromAngle(TAU * i / 4 + PI / 4);
        R.line(m + d * (r + 3), m + d * (r + 9), c, 1.5f, 3.f);
    }
}

void Game::renderHUD() {
    float W = R.uiWidth();
    const Color label{0.5f, 0.8f, 1.f};
    const Color val{0.9f, 1.f, 0.9f};
    drawText(R, "SCORE", 24, 16, 12, label);
    drawText(R, fmtNum(score_), 24, 34, 24, val, Align::Left, 1.1f);
    float sw = textWidth(fmtNum(score_), 24);
    drawText(R, "X" + std::to_string(mult_), 24 + sw + 18, 40, 18, Color{0.5f, 1.f, 0.4f});

    drawText(R, "HI SCORE", W - 24, 16, 12, label, Align::Right);
    drawText(R, fmtNum(std::max(hiScore_, score_)), W - 24, 34, 24, val, Align::Right, 1.1f);
    if (state_ != State::Title)
        drawText(R, "NEXT POWER UP  " + fmtNum(nextPowerUp_), W - 24, R.uiHeight() - 30, 11, Color{0.6f, 0.8f, 1.f, 0.8f}, Align::Right);

    // lives & bombs, top centre
    float cx = W * 0.5f;
    int nl = std::max(0, lives_);
    for (int i = 0; i < std::min(nl, 8); ++i)
        R.shape(SH_PLAYER, 7, {cx - 20.f - i * 26.f, 34}, -PI / 2, 9.f, C_PLAYER, 1.8f, 4.f, false);
    if (nl > 8) drawText(R, "+" + std::to_string(nl - 8), cx - 20 - 8 * 26 - 10, 28, 12, C_PLAYER, Align::Right);
    for (int i = 0; i < std::min(bombs_, 8); ++i) {
        Vec2 p{cx + 20.f + i * 26.f, 34};
        R.circle(p, 8, PU_COL[PU_BOMB], 1.8f, 4.f, 12);
        R.circle(p, 3, PU_COL[PU_BOMB], 1.5f, 3.f, 6);
    }
    if (bombs_ > 8) drawText(R, "+" + std::to_string(bombs_ - 8), cx + 20 + 8 * 26, 28, 12, PU_COL[PU_BOMB]);

    // active weapon timers
    const float H = R.uiHeight();
    float y = H - 30;
    if (cannonLvl_ || velocityLvl_) {
        std::string g = "CANNON " + std::to_string(cannonLvl_ + 1) + "   VELOCITY " + std::to_string(velocityLvl_ + 1);
        drawText(R, g, 24, y - 6, 11, PU_COL[PU_CANNON]);
        y -= 22;
    }
    // bars start just past the longest timed-power name so labels never overlap them
    float barX = 0;
    for (int t = PU_SUPER; t < PU_COUNT; ++t) barX = std::max(barX, textWidth(PU_NAME[t], 11));
    barX += 24 + 16;
    for (int t = PU_SUPER; t < PU_COUNT; ++t) {
        if (puTime_[t] <= 0) continue;
        float maxT = puDuration(t);
        drawText(R, PU_NAME[t], 24, y - 6, 11, PU_COL[t]);
        float bw = 120.f * puTime_[t] / maxT;
        R.line({barX, y - 0.5f}, {barX + 120.f, y - 0.5f}, PU_COL[t].mulAlpha(0.18f), 4.f, 0.f);  // empty track
        R.line({barX, y - 0.5f}, {barX + bw, y - 0.5f}, PU_COL[t], 4.f, 4.f);
        y -= 22;
    }

    if (!alive_ && state_ == State::Playing && lives_ >= 0 && respawn_ < 1.6f)
        drawText(R, "GET READY", W / 2, R.uiHeight() / 2 - 30, 30, Color{1, 1, 1, std::fmod(time_, 0.5f) < 0.3f ? 1.f : 0.3f}, Align::Center);

    if (deathFlash_ > 0) R.fillRect(0, 0, W, H, Color{1.f, 0.3f, 0.2f, deathFlash_ * deathFlash_ * 0.35f});
    if (bombFlash_ > 0.7f) R.fillRect(0, 0, W, H, Color{0.7f, 0.8f, 1.f, (bombFlash_ - 0.7f) * 1.2f});
}

void Game::renderTitle() {
    float W = R.uiWidth();
    float oy = (R.uiHeight() - 720.f) * 0.5f;
    R.setScreenView(oy);
    const char* title = "PRISM STORM";
    float size = 84;
    float tw = textWidth(title, size);
    float x = W / 2 - tw / 2;
    for (int i = 0; title[i]; ++i) {
        Color c = hsv(time_ * 0.08f + i * 0.06f, 0.75f, 1.f);
        char s[2] = {title[i], 0};
        float bob = std::sin(time_ * 2.f + i * 0.5f) * 4.f;
        drawText(R, s, x + i * size / 6.f * 5.6f, 150 + bob, size, c, Align::Left, 1.3f, 1.6f);
    }
    drawText(R, "A NEON ARENA SHOOTER", W / 2, 258, 16, Color{0.6f, 0.75f, 1.f}, Align::Center);

    bool blink = std::fmod(time_, 1.0f) < 0.65f;
    if (blink)
        drawText(R, in.padActive() ? "PRESS START" : "PRESS ENTER, SPACE OR CLICK", W / 2, 330, 20, Color{1, 1, 1},
                 Align::Center, 1.1f);

    // show the bindings for whichever device is in use
    const Color k{0.55f, 0.85f, 1.f};
    static const char* padLines[] = {
        "MOVE    LEFT STICK / D-PAD",
        "AIM     RIGHT STICK / FACE BUTTONS",
        "FIRE    WHILE AIMING",
        "BOMB    L / R",
        "PAUSE   START",
        "MENUS   A CONFIRM   B BACK",
    };
    static const char* kbmLines[] = {
        "MOVE    WASD",
        "AIM     ARROWS / MOUSE",
        "FIRE    WHILE AIMING - MOUSE: HOLD LEFT CLICK",
        "BOMB    SPACE / RIGHT CLICK",
        "PAUSE   ESC / P      F  MOUSE AUTOFIRE",
        "M MUSIC   N SOUND   F11 FULLSCREEN",
    };
    const char** lines = in.padActive() ? padLines : kbmLines;
    float y = 420;
    for (int i = 0; i < 6; ++i, y += 26) drawText(R, lines[i], W / 2 - 230, y, 13, k);

    drawText(R, "HI SCORE  " + fmtNum(hiScore_), W / 2, 640, 18, Color{1.f, 0.85f, 0.4f}, Align::Center);
    if (in.padConnected())
        drawText(R, in.padActive() ? "CONTROLLER" : "CONTROLLER CONNECTED - PRESS A BUTTON TO USE IT", W - 20, 690, 11,
                 Color{0.5f, 1.f, 0.5f}, Align::Right);
}

void Game::renderPause() {
    float W = R.uiWidth();
    float oy = (R.uiHeight() - 720.f) * 0.5f;
    R.setScreenView(oy);
    R.setAdditive(false);
    R.fillRect(0, -oy, W, R.uiHeight(), Color{0, 0, 0.02f, 0.6f});
    R.setAdditive(true);
    drawText(R, "PAUSED", W / 2, 200, 48, Color{1.f, 0.4f, 0.8f}, Align::Center, 1.2f, 1.4f);
    std::string items[6] = {
        "RESUME",
        std::string("MUSIC  ") + (A.musicOn() ? "ON" : "OFF"),
        std::string("SOUND  ") + (A.sfxOn() ? "ON" : "OFF"),
        "TOGGLE FULLSCREEN",
        "QUIT TO TITLE",
        "EXIT GAME",
    };
    int n = canQuit ? 6 : 5;
    for (int i = 0; i < n; ++i) {
        bool sel = i == menuSel_;
        Color c = sel ? Color{1, 1, 1} : Color{0.45f, 0.75f, 1.f, 0.8f};
        float y = 310 + i * 44.f;
        drawText(R, items[i], W / 2, y, 22, c, Align::Center, sel ? 1.2f : 1.f);
        if (sel) {
            float tw = textWidth(items[i], 22);
            float pulse = 4 * std::sin(time_ * 8);
            R.shape(SH_ARROW, 4, {W / 2 - tw / 2 - 30 + pulse, y + 11}, 0, 9, Color{1, 0.4f, 0.8f}, 2.f, 4.f);
        }
    }
}

void Game::renderGameOver() {
    float W = R.uiWidth();
    float oy = (R.uiHeight() - 720.f) * 0.5f;
    R.setScreenView(oy);
    R.setAdditive(false);
    R.fillRect(0, -oy, W, R.uiHeight(), Color{0, 0, 0.02f, std::min(0.55f, gameOverT_ * 0.5f)});
    R.setAdditive(true);
    drawText(R, "GAME OVER", W / 2, 220, 64, Color{1.f, 0.3f, 0.35f}, Align::Center, 1.3f, 1.5f);
    drawText(R, "FINAL SCORE", W / 2, 330, 16, Color{0.6f, 0.8f, 1.f}, Align::Center);
    drawText(R, fmtNum(score_), W / 2, 356, 36, Color{1, 1, 1}, Align::Center, 1.2f);
    if (newHi_ && std::fmod(time_, 0.6f) < 0.4f)
        drawText(R, "NEW HIGH SCORE!", W / 2, 420, 24, Color{1.f, 0.85f, 0.3f}, Align::Center, 1.1f);
    if (gameOverT_ > 1.5f) drawText(R, in.padActive() ? "PRESS START" : "PRESS ENTER OR CLICK", W / 2, 520, 16, Color{0.8f, 0.9f, 1.f}, Align::Center);
}
