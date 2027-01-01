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

#include "render.h"
#ifdef PRISM_GLES2
#include <SDL_opengles2.h>
#endif

static inline Uint8 to8(float v) {
    v = v < 0 ? 0 : (v > 1 ? 1 : v);
    return Uint8(v * 255.f + 0.5f);
}

SDL_Color toSDL(Color c, float extraAlpha) {
    SDL_Color s;
    s.r = to8(c.r);
    s.g = to8(c.g);
    s.b = to8(c.b);
    s.a = to8(c.a * extraAlpha);
    return s;
}

#ifndef PRISM_GLES2
// ---------------------------------------------------------------- SDL_RenderGeometry back end
static_assert(sizeof(PVertex) == sizeof(SDL_Vertex), "PVertex must match SDL_Vertex");

Uint32 Renderer::windowFlags() { return 0; }

bool Renderer::init(SDL_Window* win, bool forceSoftware) {
    win_ = win;
    if (!forceSoftware)
        r_ = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!r_) r_ = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!r_) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        return false;
    }
    verts_.reserve(1 << 16);
    idx_.reserve(1 << 17);
    refreshSize();
    additive_ = false;
    setAdditive(true);
    return true;
}

void Renderer::shutdown() {
    if (r_) SDL_DestroyRenderer(r_);
    r_ = nullptr;
}

void Renderer::refreshSize() {
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(r_, &w, &h) == 0 && w > 0 && h > 0) {
        w_ = w;
        h_ = h;
    }
}

void Renderer::beginFrame(Color clear) {
    refreshSize();
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r_, to8(clear.r), to8(clear.g), to8(clear.b), 255);
    SDL_RenderClear(r_);
    additive_ = !additive_;  // force re-apply
    setAdditive(true);
}

void Renderer::endFrame() {
    flush();
    SDL_RenderPresent(r_);
}

void Renderer::flush() {
    if (!idx_.empty())
        SDL_RenderGeometry(r_, nullptr, reinterpret_cast<const SDL_Vertex*>(verts_.data()), int(verts_.size()),
                           idx_.data(), int(idx_.size()));
    verts_.clear();
    idx_.clear();
}

void Renderer::setAdditive(bool add) {
    if (add == additive_) return;
    flush();
    additive_ = add;
    SDL_SetRenderDrawBlendMode(r_, add ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
}

#else
// ---------------------------------------------------------------- OpenGL ES 2 back end
static GLuint compileShader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof log, nullptr, log);
        SDL_Log("shader error: %s", log);
    }
    return sh;
}

Uint32 Renderer::windowFlags() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    return SDL_WINDOW_OPENGL;
}

bool Renderer::init(SDL_Window* win, bool) {
    win_ = win;
    ctx_ = SDL_GL_CreateContext(win);
    if (!ctx_) {
        SDL_Log("SDL_GL_CreateContext (GLES2) failed: %s", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(win, static_cast<SDL_GLContext>(ctx_));
    SDL_GL_SetSwapInterval(1);
    static const char* vs =
        "attribute vec2 a_pos;\n"
        "attribute vec4 a_col;\n"
        "uniform vec2 u_size;\n"
        "varying lowp vec4 v_col;\n"
        "void main() {\n"
        "  vec2 c = a_pos / u_size * 2.0 - 1.0;\n"
        "  gl_Position = vec4(c.x, -c.y, 0.0, 1.0);\n"
        "  v_col = a_col;\n"
        "}\n";
    static const char* fs =
        "varying lowp vec4 v_col;\n"
        "void main() { gl_FragColor = v_col; }\n";
    prog_ = glCreateProgram();
    glAttachShader(prog_, compileShader(GL_VERTEX_SHADER, vs));
    glAttachShader(prog_, compileShader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(prog_, 0, "a_pos");
    glBindAttribLocation(prog_, 1, "a_col");
    glLinkProgram(prog_);
    GLint ok = 0;
    glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
    if (!ok) {
        SDL_Log("GLES2 program link failed");
        return false;
    }
    glUseProgram(prog_);
    uSize_ = glGetUniformLocation(prog_, "u_size");
    GLuint bufs[2];
    glGenBuffers(2, bufs);
    vbo_ = bufs[0];
    ibo_ = bufs[1];
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(PVertex), reinterpret_cast<void*>(0));
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PVertex), reinterpret_cast<void*>(8));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    verts_.reserve(1 << 16);
    idx_.reserve(1 << 17);
    idx16_.reserve(1 << 17);
    refreshSize();
    additive_ = false;
    setAdditive(true);
    return true;
}

void Renderer::shutdown() {
    if (!ctx_) return;
    GLuint bufs[2] = {vbo_, ibo_};
    glDeleteBuffers(2, bufs);
    glDeleteProgram(prog_);
    SDL_GL_DeleteContext(static_cast<SDL_GLContext>(ctx_));
    ctx_ = nullptr;
}

void Renderer::refreshSize() {
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win_, &w, &h);
    if (w > 0 && h > 0) {
        w_ = w;
        h_ = h;
    }
}

void Renderer::beginFrame(Color clear) {
    refreshSize();
    glViewport(0, 0, w_, h_);
    glUniform2f(uSize_, float(w_), float(h_));
    glDisable(GL_BLEND);
    glClearColor(clear.r, clear.g, clear.b, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    additive_ = !additive_;  // force re-apply
    setAdditive(true);
}

void Renderer::endFrame() {
    flush();
    SDL_GL_SwapWindow(win_);
}

void Renderer::flush() {
    if (!idx_.empty()) {
        // GLES2 only guarantees 16-bit indices; ensure() keeps each batch under 65536 vertices.
        idx16_.resize(idx_.size());
        for (size_t i = 0; i < idx_.size(); ++i) idx16_[i] = Uint16(idx_[i]);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts_.size() * sizeof(PVertex)), verts_.data(), GL_STREAM_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx16_.size() * sizeof(Uint16)), idx16_.data(), GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, GLsizei(idx16_.size()), GL_UNSIGNED_SHORT, nullptr);
    }
    verts_.clear();
    idx_.clear();
}

void Renderer::setAdditive(bool add) {
    if (add == additive_) return;
    flush();
    additive_ = add;
    glEnable(GL_BLEND);
    if (add) glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
    else glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
#endif

void Renderer::setWorldView(Vec2 center, float scale) {
    scale_ = scale;
    off_ = Vec2{w_ * 0.5f, h_ * 0.5f} - center * scale;
}

void Renderer::setScreenView(float offsetY) {
    scale_ = uiScale();
    off_ = {0, offsetY * scale_};
}

void Renderer::ensure(int verts) {
    if (verts_.size() + size_t(verts) > 60000) flush();
}

void Renderer::pushV(Vec2 p, SDL_Color c) {
    PVertex v;
    v.x = p.x;
    v.y = p.y;
    v.color = c;
    v.u = v.v = 0;
    verts_.push_back(v);
}

bool Renderer::offscreen(Vec2 a, Vec2 b, float pad) const {
    if (a.x < -pad && b.x < -pad) return true;
    if (a.y < -pad && b.y < -pad) return true;
    if (a.x > w_ + pad && b.x > w_ + pad) return true;
    if (a.y > h_ + pad && b.y > h_ + pad) return true;
    return false;
}

void Renderer::line(Vec2 a, Vec2 b, Color c, float w, float glow) {
    Vec2 sa = toScreen(a), sb = toScreen(b);
    float hw = std::max(0.6f, w * scale_ * 0.5f);
    float gw = hw + std::max(0.f, glow * scale_);
    if (offscreen(sa, sb, gw)) return;
    Vec2 d = sb - sa;
    float L = len(d);
    Vec2 dir = L > 1e-4f ? d / L : Vec2{1, 0};
    Vec2 ext = dir * (hw * 0.8f);
    sa -= ext;
    sb += ext;
    Vec2 n = perp(dir);

    // Very thin lines get dimmer rather than thinner (anti-alias approximation)
    float thin = hw < 0.75f ? hw / 0.75f : 1.f;
    Color core{std::min(1.f, c.r * 0.45f + 0.55f), std::min(1.f, c.g * 0.45f + 0.55f),
               std::min(1.f, c.b * 0.45f + 0.55f), c.a * thin};
    SDL_Color cCore = toSDL(core);
    SDL_Color cMid = toSDL(c, thin);
    SDL_Color cHalo = toSDL(c, 0.42f);
    SDL_Color cZero = toSDL(c, 0.f);

    ensure(14);
    int base = int(verts_.size());
    const float offs[7] = {-gw, -hw, -hw, 0, hw, hw, gw};
    const SDL_Color cols[7] = {cZero, cHalo, cMid, cCore, cMid, cHalo, cZero};
    for (int i = 0; i < 7; ++i) pushV(sa + n * offs[i], cols[i]);
    for (int i = 0; i < 7; ++i) pushV(sb + n * offs[i], cols[i]);
    // lanes: (0,1) halo, (2,3) core, (3,4) core, (5,6) halo
    const int lanes[4] = {0, 2, 3, 5};
    for (int l : lanes) {
        int a0 = base + l, a1 = base + l + 1, b0 = base + 7 + l, b1 = base + 7 + l + 1;
        idx_.push_back(a0); idx_.push_back(a1); idx_.push_back(b1);
        idx_.push_back(a0); idx_.push_back(b1); idx_.push_back(b0);
    }
}

void Renderer::softLine(Vec2 a, Vec2 b, Color c, float w) {
    Vec2 sa = toScreen(a), sb = toScreen(b);
    float hw = std::max(0.8f, w * scale_ * 0.5f);
    if (offscreen(sa, sb, hw)) return;
    Vec2 d = sb - sa;
    float L = len(d);
    Vec2 dir = L > 1e-4f ? d / L : Vec2{1, 0};
    sa -= dir * (hw * 0.5f);
    sb += dir * (hw * 0.5f);
    Vec2 n = perp(dir) * hw;
    float thin = std::min(1.f, w * scale_ * 0.5f / 0.8f);
    SDL_Color cm = toSDL(c, thin), cz = toSDL(c, 0.f);
    ensure(6);
    int base = int(verts_.size());
    pushV(sa - n, cz); pushV(sa, cm); pushV(sa + n, cz);
    pushV(sb - n, cz); pushV(sb, cm); pushV(sb + n, cz);
    const int tri[12] = {0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4};
    for (int t : tri) idx_.push_back(base + t);
}

void Renderer::polyline(const Vec2* pts, int n, bool closed, Color c, float w, float glow) {
    for (int i = 0; i + 1 < n; ++i) line(pts[i], pts[i + 1], c, w, glow);
    if (closed && n > 2) line(pts[n - 1], pts[0], c, w, glow);
}

void Renderer::shape(const Vec2* local, int n, Vec2 pos, float ang, float scl, Color c, float w, float glow,
                     bool closed) {
    Vec2 tmp[64];
    n = std::min(n, 64);
    float cs = std::cos(ang) * scl, sn = std::sin(ang) * scl;
    for (int i = 0; i < n; ++i)
        tmp[i] = {pos.x + local[i].x * cs - local[i].y * sn, pos.y + local[i].x * sn + local[i].y * cs};
    polyline(tmp, n, closed, c, w, glow);
}

void Renderer::circle(Vec2 c, float r, Color col, float w, float glow, int segs) {
    Vec2 pts[64];
    segs = std::min(std::max(segs, 6), 64);
    for (int i = 0; i < segs; ++i) pts[i] = c + fromAngle(TAU * i / segs) * r;
    polyline(pts, segs, true, col, w, glow);
}

void Renderer::fillRect(float x, float y, float w, float h, Color c) {
    SDL_Color sc = toSDL(c);
    ensure(4);
    int base = int(verts_.size());
    pushV(toScreen({x, y}), sc);
    pushV(toScreen({x + w, y}), sc);
    pushV(toScreen({x + w, y + h}), sc);
    pushV(toScreen({x, y + h}), sc);
    const int tri[6] = {0, 1, 2, 0, 2, 3};
    for (int t : tri) idx_.push_back(base + t);
}

void Renderer::fillCircle(Vec2 c, float r, Color inner, Color outer, int segs) {
    segs = std::min(std::max(segs, 6), 64);
    ensure(segs + 1);
    int base = int(verts_.size());
    pushV(toScreen(c), toSDL(inner));
    SDL_Color so = toSDL(outer);
    for (int i = 0; i < segs; ++i) pushV(toScreen(c + fromAngle(TAU * i / segs) * r), so);
    for (int i = 0; i < segs; ++i) {
        idx_.push_back(base);
        idx_.push_back(base + 1 + i);
        idx_.push_back(base + 1 + (i + 1) % segs);
    }
}
