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

// Prism Storm - input: keyboard (WASD + arrows + space), mouse aim/fire, and dual-stick game controllers.
#pragma once
#include <SDL.h>
#include <vector>
#include "common.h"

enum class AimMode { Keys, Mouse, Pad };

class InputManager {
public:
    void init();
    void shutdown();
    void beginFrame();  // clears one-shot (edge) flags; call once per rendered frame BEFORE polling events
    void handleEvent(const SDL_Event& e);
    void poll();  // sample continuous state after events

    // Continuous state
    Vec2 move;          // -1..1 each axis (length <= 1)
    Vec2 aimDir;        // normalized aim direction for keys/pad (zero if none)
    bool fireHeld = false;  // keys/pad/mouse fire
    AimMode aimMode = AimMode::Mouse;
    Vec2 mousePx;       // mouse in renderer-output pixels
    bool mouseLeft = false, mouseRight = false;
    bool mouseAutofire = false;
    bool padConnected() const { return !pads_.empty(); }
    // true while a controller is connected and was the last device used (drives which bindings are shown)
    bool padActive() const { return !pads_.empty() && usingPad_; }

    // One-shot events (this frame)
    bool bomb = false, pause = false, confirm = false, back = false;
    bool up = false, down = false, left = false, right = false;
    bool toggleFullscreen = false, toggleMusic = false, toggleSfx = false;
    bool anyPress = false;

    // Pixel scale between window coords and renderer output (HiDPI)
    float pixelScaleX = 1.f, pixelScaleY = 1.f;

    void rumble(float lo, float hi, int ms);

private:
    struct Pad {
        SDL_GameController* gc;
        SDL_JoystickID id;
        bool ltWas = false, rtWas = false;
        Vec2 lsPrev;
    };
    std::vector<Pad> pads_;
    void openPad(int deviceIndex);
    Vec2 stick(SDL_GameController* gc, SDL_GameControllerAxis ax, SDL_GameControllerAxis ay, float dead) const;
    Vec2 lastPadAim_{1, 0};
    bool usingPad_ = false;
};
