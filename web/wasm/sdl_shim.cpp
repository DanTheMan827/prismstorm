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

// Prism Storm - SDL2 subset implemented on top of browser APIs (see platform.js) for the wasm32 build.
#include <SDL.h>
#include <cstring>

#define IMPORT(name) __attribute__((import_module("env"), import_name(#name)))
#define EXPORT(name) __attribute__((export_name(#name)))

extern "C" {
IMPORT(js_now) double js_now();
IMPORT(js_log) void js_log(const char* s);
IMPORT(js_canvas_w) int js_canvas_w();
IMPORT(js_canvas_h) int js_canvas_h();
IMPORT(js_css_w) int js_css_w();
IMPORT(js_css_h) int js_css_h();
IMPORT(js_clear) void js_clear(int r, int g, int b);
IMPORT(js_blend) void js_blend(int mode);
IMPORT(js_geometry) void js_geometry(const void* verts, int nv, const int* idx, int ni);
IMPORT(js_fullscreen) void js_fullscreen(int on);
IMPORT(js_is_fullscreen) int js_is_fullscreen();
IMPORT(js_audio_rate) int js_audio_rate();
IMPORT(js_rumble) void js_rumble(int pad, float lo, float hi, int ms);
}

struct SDL_Window { int dummy; };
struct SDL_Renderer { int r, g, b; };
struct _SDL_Joystick { int slot; };
struct _SDL_GameController {
    _SDL_Joystick joy;
    bool connected, open;
    Sint16 axes[6];
    Uint32 buttons;
};

static SDL_Window g_window;
static SDL_Renderer g_renderer;
static Uint8 g_keys[SDL_NUM_SCANCODES];
static const int MAXPADS = 4;
static _SDL_GameController g_pads[MAXPADS];

// --- event queue (filled from JS through exported functions) -----------------------------------
static SDL_Event g_q[256];
static int g_qh = 0, g_qt = 0;
static void pushEvent(const SDL_Event& e) {
    int n = (g_qt + 1) & 255;
    if (n == g_qh) return;  // full: drop
    g_q[g_qt] = e;
    g_qt = n;
}

// --- audio ---------------------------------------------------------------------------------------
static SDL_AudioCallback g_acb = nullptr;
static void* g_aud = nullptr;
static int g_apaused = 1;
static float g_abuf[8192 * 2];

extern "C" {

// ================================ exports called by platform.js ================================
EXPORT(prism_key) void prism_key(int scancode, int down, int repeat, int mods) {
    if (scancode <= 0 || scancode >= SDL_NUM_SCANCODES) return;
    g_keys[scancode] = down ? 1 : 0;
    SDL_Event e;
    std::memset(&e, 0, sizeof e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? 1 : 0;
    e.key.repeat = Uint8(repeat);
    e.key.keysym.scancode = SDL_Scancode(scancode);
    e.key.keysym.mod = Uint16(mods);
    pushEvent(e);
}
EXPORT(prism_mouse_move) void prism_mouse_move(int x, int y, int dx, int dy) {
    SDL_Event e;
    std::memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x; e.motion.y = y; e.motion.xrel = dx; e.motion.yrel = dy;
    pushEvent(e);
}
EXPORT(prism_mouse_button) void prism_mouse_button(int button, int down, int x, int y) {
    SDL_Event e;
    std::memset(&e, 0, sizeof e);
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = Uint8(button);
    e.button.state = down ? 1 : 0;
    e.button.clicks = 1;
    e.button.x = x; e.button.y = y;
    pushEvent(e);
}
EXPORT(prism_focus_lost) void prism_focus_lost() {
    SDL_Event e;
    std::memset(&e, 0, sizeof e);
    e.type = SDL_WINDOWEVENT;
    e.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    pushEvent(e);
    std::memset(g_keys, 0, sizeof g_keys);
}
// Gamepad state in "standard" mapping order: axes LX LY RX RY LT RT (-1..1 / 0..1), button bitmask in SDL order.
EXPORT(prism_pad) void prism_pad(int slot, int connected, float lx, float ly, float rx, float ry, float lt, float rt,
                                 unsigned buttons) {
    if (slot < 0 || slot >= MAXPADS) return;
    _SDL_GameController& p = g_pads[slot];
    p.joy.slot = slot;
    if (connected && !p.connected) {
        p.connected = true;
        SDL_Event e;
        std::memset(&e, 0, sizeof e);
        e.type = SDL_CONTROLLERDEVICEADDED;
        e.cdevice.which = slot;
        pushEvent(e);
    } else if (!connected && p.connected) {
        p.connected = false;
        SDL_Event e;
        std::memset(&e, 0, sizeof e);
        e.type = SDL_CONTROLLERDEVICEREMOVED;
        e.cdevice.which = slot;
        pushEvent(e);
        p.buttons = 0;
        return;
    }
    if (!connected) return;
    auto ax = [](float v) { v = v < -1 ? -1 : (v > 1 ? 1 : v); return Sint16(v * 32767.f); };
    p.axes[0] = ax(lx); p.axes[1] = ax(ly); p.axes[2] = ax(rx); p.axes[3] = ax(ry);
    p.axes[4] = ax(lt); p.axes[5] = ax(rt);
    Uint32 changed = p.buttons ^ buttons;
    for (int b = 0; b < 15; ++b) {
        if (!(changed & (1u << b))) continue;
        SDL_Event e;
        std::memset(&e, 0, sizeof e);
        bool down = (buttons >> b) & 1u;
        e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
        e.cbutton.which = slot;
        e.cbutton.button = Uint8(b);
        e.cbutton.state = down ? 1 : 0;
        if (p.open) pushEvent(e);
    }
    p.buttons = buttons;
}
EXPORT(prism_audio_fill) float* prism_audio_fill(int frames) {
    if (frames > 8192) frames = 8192;
    if (g_acb && !g_apaused) g_acb(g_aud, reinterpret_cast<Uint8*>(g_abuf), frames * 2 * int(sizeof(float)));
    else std::memset(g_abuf, 0, sizeof(float) * 2 * size_t(frames));
    return g_abuf;
}

// ================================ SDL API ======================================================
int SDL_Init(Uint32) { return 0; }
void SDL_Quit(void) {}
const char* SDL_GetError(void) { return "unsupported"; }
void SDL_Log(const char* fmt, ...) { js_log(fmt); }
SDL_bool SDL_SetHint(const char*, const char*) { return SDL_TRUE; }

SDL_Window* SDL_CreateWindow(const char*, int, int, int, int, Uint32) { return &g_window; }
void SDL_DestroyWindow(SDL_Window*) {}
int SDL_SetWindowFullscreen(SDL_Window*, Uint32 flags) { js_fullscreen(flags ? 1 : 0); return 0; }
Uint32 SDL_GetWindowFlags(SDL_Window*) { return js_is_fullscreen() ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0; }
void SDL_GetWindowSize(SDL_Window*, int* w, int* h) { if (w) *w = js_css_w(); if (h) *h = js_css_h(); }
void SDL_SetWindowSize(SDL_Window*, int, int) {}

SDL_Renderer* SDL_CreateRenderer(SDL_Window*, int, Uint32) { return &g_renderer; }
void SDL_DestroyRenderer(SDL_Renderer*) {}
int SDL_GetRendererOutputSize(SDL_Renderer*, int* w, int* h) { if (w) *w = js_canvas_w(); if (h) *h = js_canvas_h(); return 0; }
int SDL_SetRenderDrawBlendMode(SDL_Renderer*, SDL_BlendMode m) { js_blend(int(m)); return 0; }
int SDL_SetRenderDrawColor(SDL_Renderer* r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8) { r->r = cr; r->g = cg; r->b = cb; return 0; }
int SDL_RenderClear(SDL_Renderer* r) { js_clear(r->r, r->g, r->b); return 0; }
void SDL_RenderPresent(SDL_Renderer*) {}
int SDL_RenderGeometry(SDL_Renderer*, SDL_Texture*, const SDL_Vertex* v, int nv, const int* idx, int ni) {
    js_geometry(v, nv, idx, ni);
    return 0;
}
int SDL_RenderReadPixels(SDL_Renderer*, const SDL_Rect*, Uint32, void*, int) { return -1; }

int SDL_PollEvent(SDL_Event* e) {
    if (g_qh == g_qt) return 0;
    *e = g_q[g_qh];
    g_qh = (g_qh + 1) & 255;
    return 1;
}
Uint64 SDL_GetPerformanceCounter(void) { return Uint64(js_now() * 1000.0); }  // microseconds
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000; }
const Uint8* SDL_GetKeyboardState(int* n) { if (n) *n = SDL_NUM_SCANCODES; return g_keys; }
int SDL_ShowCursor(int) { return 0; }
char* SDL_GetPrefPath(const char*, const char*) { return nullptr; }
void SDL_free(void*) {}

int SDL_NumJoysticks(void) { int n = 0; for (auto& p : g_pads) if (p.connected) ++n; return n; }
SDL_bool SDL_IsGameController(int) { return SDL_TRUE; }
SDL_GameController* SDL_GameControllerOpen(int idx) {
    // device index -> nth connected pad, or a slot id from a DEVICEADDED event
    if (idx >= 0 && idx < MAXPADS && g_pads[idx].connected) { g_pads[idx].open = true; return &g_pads[idx]; }
    return nullptr;
}
void SDL_GameControllerClose(SDL_GameController* p) { if (p) p->open = false; }
Sint16 SDL_GameControllerGetAxis(SDL_GameController* p, SDL_GameControllerAxis a) {
    return (p && p->connected && int(a) < 6) ? p->axes[a] : 0;
}
Uint8 SDL_GameControllerGetButton(SDL_GameController* p, SDL_GameControllerButton b) {
    return (p && p->connected) ? Uint8((p->buttons >> int(b)) & 1u) : 0;
}
SDL_Joystick* SDL_GameControllerGetJoystick(SDL_GameController* p) { return p ? &p->joy : nullptr; }
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick* j) { return j ? j->slot : -1; }
int SDL_GameControllerRumble(SDL_GameController* p, Uint16 lo, Uint16 hi, Uint32 ms) {
    if (p) js_rumble(p->joy.slot, lo / 65535.f, hi / 65535.f, int(ms));
    return 0;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char*, int, const SDL_AudioSpec* want, SDL_AudioSpec* have, int) {
    g_acb = want->callback;
    g_aud = want->userdata;
    if (have) {
        *have = *want;
        have->freq = js_audio_rate();
        have->channels = 2;
        have->format = AUDIO_F32SYS;
    }
    return 1;
}
void SDL_PauseAudioDevice(SDL_AudioDeviceID, int pause) { g_apaused = pause; }
void SDL_CloseAudioDevice(SDL_AudioDeviceID) { g_acb = nullptr; }
void SDL_LockAudioDevice(SDL_AudioDeviceID) {}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID) {}

}  // extern "C"
