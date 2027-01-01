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

#include "input.h"
#include <string>

#ifndef PRISM_WASM
// Load SDL game-controller mappings (SDL_GameControllerDB format). Search order:
//   $PRISM_CONTROLLERDB, <exe dir>/controllerdb.txt, ./controllerdb.txt, then the same for gamecontrollerdb.txt
static void loadControllerMappings() {
    std::string base;
    if (char* b = SDL_GetBasePath()) {
        base = b;
        SDL_free(b);
    }
    std::string candidates[5];
    int n = 0;
    if (const char* env = SDL_getenv("PRISM_CONTROLLERDB")) candidates[n++] = env;
    const char* names[2] = {"controllerdb.txt", "gamecontrollerdb.txt"};
    for (const char* name : names) {
        if (!base.empty()) candidates[n++] = base + name;
        candidates[n++] = name;
    }
    for (int i = 0; i < n; ++i) {
        SDL_RWops* rw = SDL_RWFromFile(candidates[i].c_str(), "rb");
        if (!rw) continue;
        int added = SDL_GameControllerAddMappingsFromRW(rw, 1);
        if (added >= 0) {
            SDL_Log("Loaded %d controller mappings from %s", added, candidates[i].c_str());
            return;
        }
        SDL_Log("Could not parse %s: %s", candidates[i].c_str(), SDL_GetError());
    }
}
#endif

void InputManager::init() {
#ifndef PRISM_WASM
    loadControllerMappings();
#endif
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) openPad(i);
    usingPad_ = !pads_.empty();
}

void InputManager::shutdown() {
    for (auto& p : pads_) SDL_GameControllerClose(p.gc);
    pads_.clear();
}

void InputManager::openPad(int deviceIndex) {
    SDL_GameController* gc = SDL_GameControllerOpen(deviceIndex);
    if (!gc) return;
    SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
    for (auto& p : pads_)
        if (p.id == id) { SDL_GameControllerClose(gc); return; }
    Pad p;
    p.gc = gc;
    p.id = id;
    pads_.push_back(p);
}

void InputManager::beginFrame() {
    bomb = pause = confirm = back = false;
    up = down = left = right = false;
    toggleFullscreen = toggleMusic = toggleSfx = false;
    anyPress = false;
}

void InputManager::rumble(float lo, float hi, int ms) {
#if SDL_VERSION_ATLEAST(2, 0, 9)
    for (auto& p : pads_)
        SDL_GameControllerRumble(p.gc, Uint16(clampf(lo, 0, 1) * 65535), Uint16(clampf(hi, 0, 1) * 65535), Uint32(ms));
#else
    (void)lo; (void)hi; (void)ms;
#endif
}

void InputManager::handleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_KEYDOWN: {
            if (e.key.repeat) {
                // allow menu navigation to repeat
                SDL_Scancode sc = e.key.keysym.scancode;
                if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) up = true;
                if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) down = true;
                break;
            }
            anyPress = true;
            usingPad_ = false;
            SDL_Scancode sc = e.key.keysym.scancode;
            bool alt = (e.key.keysym.mod & KMOD_ALT) != 0;
            switch (sc) {
                case SDL_SCANCODE_SPACE: bomb = true; confirm = true; break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_KP_ENTER:
                    if (alt) toggleFullscreen = true; else confirm = true;
                    break;
                case SDL_SCANCODE_ESCAPE: pause = true; back = true; break;
                case SDL_SCANCODE_P: pause = true; break;
                case SDL_SCANCODE_UP: case SDL_SCANCODE_W: up = true; break;
                case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: down = true; break;
                case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: left = true; break;
                case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: right = true; break;
                case SDL_SCANCODE_F11: toggleFullscreen = true; break;
                case SDL_SCANCODE_M: toggleMusic = true; break;
                case SDL_SCANCODE_N: toggleSfx = true; break;
                case SDL_SCANCODE_F: mouseAutofire = !mouseAutofire; break;
                default: break;
            }
            if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_LEFT ||
                sc == SDL_SCANCODE_RIGHT)
                aimMode = AimMode::Keys;
            break;
        }
        case SDL_MOUSEMOTION:
            mousePx = {e.motion.x * pixelScaleX, e.motion.y * pixelScaleY};
            if (std::abs(e.motion.xrel) + std::abs(e.motion.yrel) > 1) { aimMode = AimMode::Mouse; usingPad_ = false; }
            break;
        case SDL_MOUSEBUTTONDOWN:
            mousePx = {e.button.x * pixelScaleX, e.button.y * pixelScaleY};
            aimMode = AimMode::Mouse;
            anyPress = true;
            usingPad_ = false;
            if (e.button.button == SDL_BUTTON_LEFT) { mouseLeft = true; confirm = true; }
            if (e.button.button == SDL_BUTTON_RIGHT) { mouseRight = true; bomb = true; }
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) mouseLeft = false;
            if (e.button.button == SDL_BUTTON_RIGHT) mouseRight = false;
            break;
        case SDL_CONTROLLERDEVICEADDED:
            openPad(e.cdevice.which);
            if (!pads_.empty()) usingPad_ = true;
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (size_t i = 0; i < pads_.size(); ++i)
                if (pads_[i].id == e.cdevice.which) {
                    SDL_GameControllerClose(pads_[i].gc);
                    pads_.erase(pads_.begin() + long(i));
                    break;
                }
            break;
        case SDL_CONTROLLERBUTTONDOWN: {
            anyPress = true;
            usingPad_ = true;
            aimMode = AimMode::Pad;
            switch (e.cbutton.button) {
                // Face buttons: confirm/back in menus; in gameplay they aim (see poll()).
                case SDL_CONTROLLER_BUTTON_A: confirm = true; break;
                case SDL_CONTROLLER_BUTTON_B: back = true; break;
                // L / R: bomb
                case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: bomb = true; break;
                // Start: pause / resume (also starts a game from the title and game-over screens)
                case SDL_CONTROLLER_BUTTON_START: pause = true; confirm = true; break;
                case SDL_CONTROLLER_BUTTON_BACK: pause = true; break;
                case SDL_CONTROLLER_BUTTON_DPAD_UP: up = true; break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN: down = true; break;
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT: left = true; break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: right = true; break;
                default: break;
            }
            break;
        }
        default: break;
    }
}

Vec2 InputManager::stick(SDL_GameController* gc, SDL_GameControllerAxis ax, SDL_GameControllerAxis ay,
                         float dead) const {
    Vec2 v{SDL_GameControllerGetAxis(gc, ax) / 32767.f, SDL_GameControllerGetAxis(gc, ay) / 32767.f};
    float l = len(v);
    if (l < dead) return {0, 0};
    // radial dead zone rescale
    float k = std::min(1.f, (l - dead) / (1.f - dead));
    return v / l * k;
}

void InputManager::poll() {
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    Vec2 km{0, 0};
    if (ks[SDL_SCANCODE_A]) km.x -= 1;
    if (ks[SDL_SCANCODE_D]) km.x += 1;
    if (ks[SDL_SCANCODE_W]) km.y -= 1;
    if (ks[SDL_SCANCODE_S]) km.y += 1;
    km = norm(km);

    Vec2 ka{0, 0};
    if (ks[SDL_SCANCODE_LEFT]) ka.x -= 1;
    if (ks[SDL_SCANCODE_RIGHT]) ka.x += 1;
    if (ks[SDL_SCANCODE_UP]) ka.y -= 1;
    if (ks[SDL_SCANCODE_DOWN]) ka.y += 1;
    ka = norm(ka);

    Vec2 pm{0, 0}, pa{0, 0};
    for (auto& p : pads_) {
        Vec2 l = stick(p.gc, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, 0.18f);
        Vec2 r = stick(p.gc, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, 0.25f);
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) l.x = -1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) l.x = 1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_UP)) l.y = -1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) l.y = 1;
        l = clampLen(l, 1.f);
        if (len2(l) > len2(pm)) pm = l;
        if (len2(r) > len2(pa)) pa = r;
        float lt = SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.f;
        float rtv = SDL_GameControllerGetAxis(p.gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.f;
        bool ltNow = lt > 0.5f, rtNow = rtv > 0.5f;  // analog triggers count as L / R (bomb)
        if ((ltNow && !p.ltWas) || (rtNow && !p.rtWas)) { bomb = true; aimMode = AimMode::Pad; }
        p.ltWas = ltNow;
        p.rtWas = rtNow;
        // face buttons as an aiming pad: Y up, A down, X left, B right (pairs give diagonals)
        Vec2 fb{0, 0};
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_Y)) fb.y -= 1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_A)) fb.y += 1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_X)) fb.x -= 1;
        if (SDL_GameControllerGetButton(p.gc, SDL_CONTROLLER_BUTTON_B)) fb.x += 1;
        if (len2(pa) < 0.01f && len2(fb) > 0) pa = norm(fb);
        // stick menu navigation edges
        if (l.y < -0.6f && p.lsPrev.y >= -0.6f) up = true;
        if (l.y > 0.6f && p.lsPrev.y <= 0.6f) down = true;
        if (l.x < -0.6f && p.lsPrev.x >= -0.6f) left = true;
        if (l.x > 0.6f && p.lsPrev.x <= 0.6f) right = true;
        p.lsPrev = l;
    }
    if (len2(pa) > 0.01f) aimMode = AimMode::Pad;
    if (len2(pm) > 0.04f || len2(pa) > 0.01f) usingPad_ = true;

    move = len2(km) > 0 ? km : pm;

    fireHeld = false;
    aimDir = {0, 0};
    if (len2(ka) > 0) {
        aimMode = AimMode::Keys;
        aimDir = ka;
        fireHeld = true;
    } else if (aimMode == AimMode::Pad) {
        if (len2(pa) > 0) {
            aimDir = norm(pa);
            lastPadAim_ = aimDir;
            fireHeld = true;
        }
    } else if (aimMode == AimMode::Mouse) {
        fireHeld = mouseLeft || mouseAutofire;
    }
}
