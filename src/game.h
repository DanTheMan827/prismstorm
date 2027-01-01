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

// Prism Storm - game state & simulation
#pragma once
#include <string>
#include <vector>
#include "audio.h"
#include "common.h"
#include "input.h"
#include "render.h"

constexpr float ARENA_W = 1600.f;
constexpr float ARENA_H = 1100.f;
constexpr float VIEW_H = 860.f;      // world units visible vertically (wide screens)
constexpr float VIEW_MIN_W = 760.f;  // ...but always at least this many units across (tall screens)

struct Grid {
    int cols = 0, rows = 0;
    float spacing = 32.f;
    std::vector<Vec2> pos, vel, rest, acc;
    void init(float w, float h, float spacing);
    void update(float dt);
    // strength > 0 pushes away from c, < 0 pulls toward c (velocity impulse in units/s)
    void impulse(Vec2 c, float radius, float strength);
    void render(Renderer& r, Color base, float time);
};

struct Particle {
    Vec2 p, v;
    Color c;
    float life, maxLife, w, len;
};

struct Bullet {
    Vec2 p, v;
    float life;
    int bounces;
    int pierce;
    bool dead = false;
    Color c{1.f, 0.88f, 0.45f};
    float len = 16.f, w = 3.f;
    float wob = 0;  // phase for rapid-fire shimmer
};

struct Ring {  // expanding shock ring used for hit/bounce/pickup effects
    Vec2 p;
    float r, maxR, life, maxLife, w;
    Color c;
};

enum class EType { Drifter, Hunter, Weaver, Splitter, Shard, Leech, Spark, Eel, Kite, Warden, Moth, COUNT };

struct Enemy {
    EType type;
    Vec2 p, v;
    float r = 14;
    float t = 0;          // age
    float spawn = 0.6f;   // remaining spawn-in time (harmless while > 0)
    float ang = 0, spin = 0;
    int hp = 1;
    float aux = 0, aux2 = 0;
    int score = 50;
    Color col;
    bool dead = false;
    float hitFlash = 0;
    bool active = false;  // Leech: dormant until shot
    int mode = 0;         // Warden: 0 orbit 1 wind-up 2 dash; Leech: 1 = collapsing
    float timer = 0;
    std::vector<Vec2> segs;  // eel body
};

struct PowerUp {
    Vec2 p, v;
    int type;  // see PU_*
    float life;
    float ang;
};

// Pickups. CANNON and VELOCITY are permanent upgrades (lost on death); SUPER..SHIELD are timed.
enum { PU_LIFE, PU_BOMB, PU_POINTS, PU_CANNON, PU_VELOCITY, PU_SUPER, PU_BOUNCE, PU_SIDE, PU_BACK, PU_SHIELD, PU_COUNT };
inline bool puTimed(int t) { return t >= PU_SUPER; }

struct Popup {
    Vec2 p;
    std::string text;
    float life;
    Color c;
};

enum class State { Title, Playing, Paused, GameOver };

class Game {
public:
    Game(Renderer& r, Audio& a, InputManager& in);
    void update(float dt);   // fixed step
    void render(float frameDt);
    bool quitRequested = false;
    bool fullscreenRequested = false;
    bool canQuit = true;  // false on web
    State state() const { return state_; }
    // test hooks
    void debugStart() { startGame(); }
    float gameTime() const { return gameTime_; }
    int enemyCount() const { return int(enemies_.size()); }
    long long score() const { return score_; }
#ifdef PRISM_TESTS
    void debugShowcase() {  // spawn one of every enemy type around the player (test hook)
        for (int i = 0; i < int(EType::COUNT); ++i) {
            Enemy& e = spawnEnemy(EType(i), pp_ + fromAngle(TAU * i / int(EType::COUNT)) * 260.f);
            e.spawn = 0.f;
        }
        updateEnemies(0.f);
    }
    void debugSpawnAt(int t, Vec2 offset) { spawnEnemy(EType(t), pp_ + offset).spawn = 0.3f; }
    void debugLabel(const char* s) { popups_.push_back({pp_ + Vec2{0, -90}, s, 2.5f, Color{1, 1, 1}}); }
    Vec2 debugPlayer() const { return pp_; }
    void debugTeleport(Vec2 p) { pp_ = p; pv_ = {0, 0}; }
    void debugPauseDirector(float s) { spawnCd_ = s; patternCd_ = s; }
    void debugSetTime(float t) { gameTime_ = t; }
    void debugClear() { for (auto& e : enemies_) e.dead = true; }
    void debugDrop(int pu, bool clearTimed = true) {
        if (clearTimed) for (float& t : puTime_) t = 0;
        Vec2 at = pp_ + norm(Vec2{ARENA_W / 2, ARENA_H / 2} - pp_ + Vec2{1, 0}) * 180.f;
        powerups_.push_back({at, {0, 0}, pu, 10.f, 0});
    }
    void debugGod(bool on) { god_ = on; }
    void debugSetLives(int n) { lives_ = n; }
    bool god_ = false;
    // simple bot: flee nearby threats, aim at the nearest enemy, bomb when swamped
    void debugAutopilot() {
        Vec2 flee{0, 0}; Vec2 target{0, 0}; float best = 1e9f; int close = 0;
        for (auto& e : enemies_) {
            if (e.spawn > 0) continue;
            Vec2 d = pp_ - e.p; float l = len(d);
            if (l < best) { best = l; target = e.p; }
            if (l < 220) { flee += d / (l * l + 1) * 220.f; ++close; }
            if (e.type == EType::Leech && e.active && l < 380) flee += d / (l * l + 1) * 400.f;
        }
        Vec2 center = Vec2{ARENA_W / 2, ARENA_H / 2} - pp_;
        if (puTime_[PU_SHIELD] > 0 && best < 1e8f) flee = norm(target - pp_) * 0.9f;  // ram with the shield
        Vec2 mv = flee + norm(center) * 0.15f + fromAngle(time_ * 0.6f) * 0.25f;
        in.move = clampLen(mv * 3.f, 1.f);
        in.aimMode = AimMode::Keys;
        in.aimDir = best < 1e8f ? norm(target - pp_) : fromAngle(time_);
        in.fireHeld = true;
        for (auto& p : powerups_)
            if (len(p.p - pp_) < 600) { in.move = clampLen(norm(p.p - pp_) + flee * 2.f, 1.f); break; }
        if (close > 9 && bombs_ > 0 && invuln_ <= 0 && frand() < 0.02f) in.bomb = true;
    }
#endif

private:
    void startGame();
    void updateTitle(float dt);
    void updatePlaying(float dt);
    void updatePlayer(float dt);
    void updateBullets(float dt);
    void updateEnemies(float dt);
    void updateEnemy(Enemy& e, float dt);
    void updateDirector(float dt);
    void updateParticles(float dt);
    void updatePowerups(float dt);
    void collide();
    void separate();

    void fire();
    void killEnemy(Enemy& e, bool scored, bool spawnChildren = true);
    void killPlayer();
    void useBomb();
    void addScore(long long pts, Vec2 at, bool popup);
    void bumpKills();

    Enemy& spawnEnemy(EType t, Vec2 p);
    Vec2 randomSpawnPos(float minDist);
    void spawnPattern();

    void explode(Vec2 p, Color c, int count, float speed, float life = 1.f);
    void sparkBurst(Vec2 p, Vec2 dir, Color c, int count, float speed);

    void renderWorld();
    void renderEnemy(const Enemy& e);
    void renderPlayer();
    void renderHUD();
    void renderTitle();
    void renderPause();
    void renderGameOver();
    void renderCursor();
    float viewScale() const;

    void loadHiScore();
    void saveHiScore();

    Renderer& R;
    Audio& A;
    InputManager& in;

    State state_ = State::Title;
    Grid grid_;
    std::vector<Particle> particles_;
    std::vector<Bullet> bullets_;
    std::vector<Enemy> enemies_;
    std::vector<Enemy> pending_;  // spawned during iteration
    std::vector<PowerUp> powerups_;
    std::vector<Popup> popups_;
    std::vector<Ring> rings_;
    void addRing(Vec2 p, float maxR, Color c, float life = 0.35f, float w = 2.f);
    struct Star { Vec2 p; float depth, tw; };
    std::vector<Star> stars_;

    // player
    Vec2 pp_, pv_;
    float pAng_ = -PI / 2;
    bool alive_ = false;
    float respawn_ = 0;
    float invuln_ = 0;
    float fireCd_ = 0;
    float puTime_[PU_COUNT] = {};
    int cannonLvl_ = 0, velocityLvl_ = 0;   // permanent gun upgrades (0..3)
    long long nextPowerUp_ = 10000;          // score milestone for the next power-up
    int powerUpCount_ = 0;
    void awardPowerUp();
    int lives_ = 3, bombs_ = 3;
    long long score_ = 0, hiScore_ = 0;
    long long nextLife_ = 75000, nextBomb_ = 100000;
    int kills_ = 0, mult_ = 1;
    float gameTime_ = 0;
    float bombFlash_ = 0;
    Vec2 bombCenter_;
    float shieldPulse_ = 0;
    float deathFlash_ = 0;
    float shake_ = 0;
    float gameOverT_ = 0;
    bool newHi_ = false;
    Vec2 cam_;
    float time_ = 0;

    // director
    float spawnCd_ = 1.f;
    float patternCd_ = 8.f;
    int patternCount_ = 0;

    // menus
    int menuSel_ = 0;
    float titleT_ = 0;
    float titleDemoCd_ = 0;
};
