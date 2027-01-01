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

// Prism Storm - glowing vector renderer.
// Two back ends draw the same batched, vertex-coloured triangles:
//  * SDL_RenderGeometry (SDL >= 2.0.18): the default; SDL picks D3D / Metal / GL / GLES2 / software.
//  * OpenGL ES 2 direct (PRISM_GLES2): used automatically with older SDL (e.g. 2.0.14 on Mali/embedded boards),
//    or forced with -DPRISM_GLES2.
#pragma once
#include <SDL.h>
#include <vector>
#include "common.h"

#if !defined(PRISM_GLES2) && !SDL_VERSION_ATLEAST(2, 0, 18)
#define PRISM_GLES2 1
#endif

// Same 20-byte layout as SDL_Vertex, so the SDL back end can pass the batch straight through.
struct PVertex {
    float x, y;
    SDL_Color color;
    float u, v;
};

class Renderer {
public:
    // Call before SDL_CreateWindow: sets GL attributes for the GLES2 back end. Returns extra window flags.
    static Uint32 windowFlags();
    bool init(SDL_Window* win, bool forceSoftware = false);
    void shutdown();

    void beginFrame(Color clear);
    void endFrame();  // flush + present
    void flush();

    // Coordinate transforms. World view: screen = (world - center) * scale + screenCenter.
    void setWorldView(Vec2 center, float scale);
    void setScreenView(float offsetY = 0.f);  // UI space; offsetY shifts content down (for centring)
    Vec2 toScreen(Vec2 p) const { return {p.x * scale_ + off_.x, p.y * scale_ + off_.y}; }
    Vec2 toWorld(Vec2 s) const { return {(s.x - off_.x) / scale_, (s.y - off_.y) / scale_}; }
    float scale() const { return scale_; }

    int width() const { return w_; }
    int height() const { return h_; }
    // UI space is at least 1000 x 720 units, scaled to fit whichever window dimension is tighter.
    float uiScale() const { return std::min(h_ / 720.f, w_ / 1000.f); }
    float uiWidth() const { return w_ / uiScale(); }   // UI-space width  (>= 1000)
    float uiHeight() const { return h_ / uiScale(); }  // UI-space height (>= 720)
    void refreshSize();

    void setAdditive(bool add);

    // Glowing line: core width w, soft halo of extra width `glow` (both in current-space units).
    void line(Vec2 a, Vec2 b, Color c, float w = 2.f, float glow = 4.f);
    // Cheap soft line, no separate halo (used for the grid and particles).
    void softLine(Vec2 a, Vec2 b, Color c, float w);
    void polyline(const Vec2* pts, int n, bool closed, Color c, float w, float glow);
    // Draw a local-space outline transformed by position/rotation/scale.
    void shape(const Vec2* local, int n, Vec2 pos, float ang, float scl, Color c, float w, float glow,
               bool closed = true);
    void circle(Vec2 c, float r, Color col, float w, float glow, int segs = 24);
    void fillRect(float x, float y, float w, float h, Color c);
    void fillCircle(Vec2 c, float r, Color inner, Color outer, int segs = 24);

#ifndef PRISM_GLES2
    SDL_Renderer* sdl() { return r_; }
#endif

private:
    void ensure(int verts);
    void pushV(Vec2 p, SDL_Color c);
    bool offscreen(Vec2 a, Vec2 b, float pad) const;

    SDL_Window* win_ = nullptr;
#ifdef PRISM_GLES2
    void* ctx_ = nullptr;  // SDL_GLContext
    unsigned prog_ = 0, vbo_ = 0, ibo_ = 0;
    int uSize_ = -1;
    std::vector<Uint16> idx16_;
#else
    SDL_Renderer* r_ = nullptr;
#endif
    std::vector<PVertex> verts_;
    std::vector<int> idx_;
    float scale_ = 1.f;
    Vec2 off_{0, 0};
    int w_ = 1280, h_ = 720;
    bool additive_ = true;
};

SDL_Color toSDL(Color c, float extraAlpha = 1.f);
