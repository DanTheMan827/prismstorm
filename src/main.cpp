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

// Prism Storm - entry point / platform loop (native + Emscripten)
#include <SDL.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "audio.h"
#include "game.h"
#include "input.h"
#include "render.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

struct App {
    SDL_Window* win = nullptr;
    Renderer rend;
    Audio audio;
    InputManager input;
    Game* game = nullptr;
    Uint64 last = 0;
    double acc = 0;
    // simulation rate: 120 Hz, raised to match displays that refresh faster (144, 165, 240 Hz...)
    double stepHz = 120.0;
    double dtAvg = 0;
    int dtSamples = 0;
    bool running = true;
};

static const double MIN_HZ = 120.0, MAX_HZ = 360.0;

// Pick the simulation rate: max(120, display refresh). Uses the display mode where SDL reports it, otherwise
// the measured vsync'd frame rate (e.g. in browsers). Re-checked every second so moving the window to another
// monitor is picked up.
static void updateStepRate(App& app, double rawDt) {
    if (rawDt > 0.0005 && rawDt < 0.05) {
        app.dtAvg = app.dtSamples ? app.dtAvg * 0.95 + rawDt * 0.05 : rawDt;
        ++app.dtSamples;
    }
    if (app.dtSamples < 60 || app.dtSamples % 60 != 0) return;
    double hz = 0;
#ifndef PRISM_WASM
    SDL_DisplayMode mode;
    if (SDL_GetWindowDisplayMode(app.win, &mode) == 0 && mode.refresh_rate > 0) hz = mode.refresh_rate;
#endif
    if (hz <= 0 && app.dtAvg > 0) hz = 1.0 / app.dtAvg;
    double target = hz > MIN_HZ + 4 ? std::min(MAX_HZ, std::floor(hz + 0.5)) : MIN_HZ;
    if (std::fabs(target - app.stepHz) > 2.0) {
        app.stepHz = target;
        SDL_Log("Simulation rate: %d Hz", int(target));
    }
}

static void toggleFullscreen(App& app) {
    Uint32 f = SDL_GetWindowFlags(app.win);
    bool fs = (f & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_SetWindowFullscreen(app.win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

static void updatePixelScale(App& app) {
    int ww = 0, wh = 0;
    SDL_GetWindowSize(app.win, &ww, &wh);
    app.rend.refreshSize();
    if (ww > 0 && wh > 0) {
        app.input.pixelScaleX = float(app.rend.width()) / ww;
        app.input.pixelScaleY = float(app.rend.height()) / wh;
    }
}

static void frame(void* arg) {
    App& app = *static_cast<App*>(arg);

#if defined(__EMSCRIPTEN__)
    // keep the SDL window matched to the browser viewport
    int bw = EM_ASM_INT({ return window.innerWidth; });
    int bh = EM_ASM_INT({ return window.innerHeight; });
    int ww = 0, wh = 0;
    SDL_GetWindowSize(app.win, &ww, &wh);
    if (bw > 0 && bh > 0 && (bw != ww || bh != wh)) SDL_SetWindowSize(app.win, bw, bh);
#endif
    updatePixelScale(app);

    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) app.running = false;
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST &&
            app.game->state() == State::Playing) {
            app.input.pause = true;  // auto-pause when the window loses focus
        }
        app.input.handleEvent(e);
    }
    if (app.input.toggleFullscreen) {
        toggleFullscreen(app);
        app.input.toggleFullscreen = false;
    }
    app.input.poll();

    Uint64 now = SDL_GetPerformanceCounter();
    double dt = double(now - app.last) / double(SDL_GetPerformanceFrequency());
    app.last = now;
    updateStepRate(app, dt);
    if (dt > 0.1) dt = 0.1;
    const double step = 1.0 / app.stepHz;
    app.acc += dt;
    int steps = 0;
    while (app.acc >= step && steps < 24) {
        app.game->update(float(step));
        app.acc -= step;
        ++steps;
    }
    if (app.game->fullscreenRequested) {
        app.game->fullscreenRequested = false;
        toggleFullscreen(app);
    }
    app.game->render(float(dt));

    if (app.game->quitRequested) app.running = false;
}

static App app;

static int appInit(int argc, char** argv) {
    bool software = false;
#ifdef PRISM_DEFAULT_FULLSCREEN
    bool fullscreen = true;
#else
    bool fullscreen = false;
#endif
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--software")) software = true;
        if (!std::strcmp(argv[i], "--fullscreen")) fullscreen = true;
        if (!std::strcmp(argv[i], "--windowed")) fullscreen = false;
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        // try again without controller/audio support
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            SDL_Log("SDL_Init failed: %s", SDL_GetError());
            return 1;
        }
    }

    Uint32 wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | Renderer::windowFlags();
    if (fullscreen) wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    app.win = SDL_CreateWindow("Prism Storm", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 800, wflags);
    if (!app.win) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    if (!app.rend.init(app.win, software)) return 1;
    app.audio.init();
    app.input.init();
    SDL_ShowCursor(SDL_DISABLE);

    app.game = new Game(app.rend, app.audio, app.input);
    app.last = SDL_GetPerformanceCounter();
    return 0;
}

#if defined(PRISM_WASM)
// Stand-alone wasm32 build (web/wasm): the page drives the loop with requestAnimationFrame.
extern "C" __attribute__((export_name("prism_start"))) int prism_start() { return appInit(0, nullptr); }
extern "C" __attribute__((export_name("prism_frame"))) void prism_frame() { frame(&app); }
#else
int main(int argc, char** argv) {
    if (appInit(argc, argv) != 0) return 1;
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(frame, &app, 0, 1);
#else
    while (app.running) frame(&app);
    delete app.game;
    app.input.shutdown();
    app.audio.shutdown();
    app.rend.shutdown();
    SDL_DestroyWindow(app.win);
    SDL_Quit();
#endif
    return 0;
}
#endif
