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

// Prism Storm - browser platform layer for the stand-alone wasm32 build.
// Implements the JS side of sdl_shim.cpp: WebGL2 drawing, Web Audio output, keyboard/mouse/gamepad input.
(function () {
  'use strict';
  const canvas = document.getElementById('canvas');
  const statusEl = document.getElementById('status');
  const setStatus = (t) => { statusEl.textContent = t || ''; statusEl.style.display = t ? 'flex' : 'none'; };

  let wasm = null, mem = null, u8 = null;
  const views = () => { if (!u8 || u8.buffer !== mem.buffer) u8 = new Uint8Array(mem.buffer); return u8; };
  const cstr = (p) => { const b = views(); let e = p; while (b[e]) e++; return new TextDecoder().decode(b.subarray(p, e)); };

  // ------------------------------------------------------------------ WebGL
  const gl = canvas.getContext('webgl2', { alpha: false, antialias: true, premultipliedAlpha: false, preserveDrawingBuffer: false });
  if (!gl) { setStatus('THIS BROWSER DOES NOT SUPPORT WEBGL2'); return; }
  const vs = `#version 300 es
    in vec2 a_pos; in vec4 a_col; uniform vec2 u_size; out vec4 v_col;
    void main() { vec2 c = a_pos / u_size * 2.0 - 1.0; gl_Position = vec4(c.x, -c.y, 0.0, 1.0); v_col = a_col; }`;
  const fs = `#version 300 es
    precision mediump float; in vec4 v_col; out vec4 o;
    void main() { o = v_col; }`;
  const sh = (type, src) => { const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s)); return s; };
  const prog = gl.createProgram();
  gl.attachShader(prog, sh(gl.VERTEX_SHADER, vs));
  gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, fs));
  gl.bindAttribLocation(prog, 0, 'a_pos');
  gl.bindAttribLocation(prog, 1, 'a_col');
  gl.linkProgram(prog);
  gl.useProgram(prog);
  const uSize = gl.getUniformLocation(prog, 'u_size');
  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);
  const vbo = gl.createBuffer(), ibo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 20, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 20, 8);
  gl.disable(gl.DEPTH_TEST);

  let cssW = 1280, cssH = 720;
  function resize() {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    cssW = Math.max(1, window.innerWidth); cssH = Math.max(1, window.innerHeight);
    const w = Math.round(cssW * dpr), h = Math.round(cssH * dpr);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    gl.viewport(0, 0, canvas.width, canvas.height);
    gl.uniform2f(uSize, canvas.width, canvas.height);
  }

  // ------------------------------------------------------------------ audio
  const AC = window.AudioContext || window.webkitAudioContext;
  let actx = null, node = null;
  try { actx = new AC({ latencyHint: 'interactive' }); } catch (e) { actx = null; }
  function startAudio() {
    if (!actx || !wasm) return;
    if (!node) {
      node = actx.createScriptProcessor(2048, 0, 2);
      node.onaudioprocess = (ev) => {
        const L = ev.outputBuffer.getChannelData(0), R = ev.outputBuffer.getChannelData(1);
        const n = L.length;
        const p = wasm.prism_audio_fill(n);
        const f = new Float32Array(mem.buffer, p, n * 2);
        for (let i = 0; i < n; i++) { L[i] = f[i * 2]; R[i] = f[i * 2 + 1]; }
      };
      node.connect(actx.destination);
    }
    if (actx.state !== 'running') { const r = actx.resume(); if (r && r.catch) r.catch(() => {}); }
  }

  // ------------------------------------------------------------------ input
  const SC = { Space: 44, Enter: 40, NumpadEnter: 88, Escape: 41, ArrowRight: 79, ArrowLeft: 80, ArrowDown: 81, ArrowUp: 82,
    F11: 68, Tab: 43, Backspace: 42 };
  for (let i = 0; i < 26; i++) SC['Key' + String.fromCharCode(65 + i)] = 4 + i;
  for (let i = 1; i <= 9; i++) SC['Digit' + i] = 29 + i;
  SC.Digit0 = 39;
  const mods = (e) => (e.altKey ? 0x0100 : 0) | (e.ctrlKey ? 0x0040 : 0) | (e.shiftKey ? 0x0001 : 0);
  function toggleFullscreen() {
    try {
      const r = document.fullscreenElement ? document.exitFullscreen()
        : (document.documentElement.requestFullscreen || document.documentElement.webkitRequestFullscreen).call(document.documentElement);
      if (r && r.catch) r.catch(() => {});
    } catch (e) { /* fullscreen not allowed in this frame */ }
  }
  window.addEventListener('keydown', (e) => {
    startAudio();
    if (e.code === 'F11') { e.preventDefault(); toggleFullscreen(); return; }
    const sc = SC[e.code];
    if (sc === undefined || !wasm) return;
    if (e.code === 'Enter' && e.altKey) { e.preventDefault(); toggleFullscreen(); return; }
    e.preventDefault();
    wasm.prism_key(sc, 1, e.repeat ? 1 : 0, mods(e));
  });
  window.addEventListener('keyup', (e) => {
    const sc = SC[e.code];
    if (sc === undefined || !wasm) return;
    e.preventDefault();
    wasm.prism_key(sc, 0, 0, mods(e));
  });
  canvas.addEventListener('mousemove', (e) => { if (wasm) wasm.prism_mouse_move(e.offsetX | 0, e.offsetY | 0, e.movementX | 0, e.movementY | 0); });
  canvas.addEventListener('mousedown', (e) => {
    startAudio(); canvas.focus();
    if (wasm) wasm.prism_mouse_button(e.button === 2 ? 3 : (e.button === 1 ? 2 : 1), 1, e.offsetX | 0, e.offsetY | 0);
    e.preventDefault();
  });
  window.addEventListener('mouseup', (e) => {
    if (wasm) wasm.prism_mouse_button(e.button === 2 ? 3 : (e.button === 1 ? 2 : 1), 0, e.offsetX | 0, e.offsetY | 0);
  });
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());
  window.addEventListener('blur', () => { if (wasm) wasm.prism_focus_lost(); });

  // standard-mapping button index for each SDL_GameControllerButton
  const PADMAP = [0, 1, 2, 3, 8, 16, 9, 10, 11, 4, 5, 12, 13, 14, 15];
  const padsSeen = [];
  function pollPads() {
    const list = navigator.getGamepads ? navigator.getGamepads() : [];
    for (let slot = 0; slot < 4; slot++) {
      const p = list[slot];
      if (!p || !p.connected) {
        if (padsSeen[slot]) { wasm.prism_pad(slot, 0, 0, 0, 0, 0, 0, 0, 0); padsSeen[slot] = false; }
        continue;
      }
      padsSeen[slot] = true;
      const b = p.buttons;
      let mask = 0;
      for (let i = 0; i < PADMAP.length; i++) { const bt = b[PADMAP[i]]; if (bt && bt.pressed) mask |= 1 << i; }
      if (mask) startAudio();
      const ax = p.axes;
      const lt = b[6] ? b[6].value : 0, rt = b[7] ? b[7].value : 0;
      wasm.prism_pad(slot, 1, ax[0] || 0, ax[1] || 0, ax[2] || 0, ax[3] || 0, lt, rt, mask >>> 0);
    }
  }

  // ------------------------------------------------------------------ wasm imports
  const env = {
    js_now: () => performance.now(),
    js_log: (p) => console.log('[prism]', cstr(p)),
    js_canvas_w: () => canvas.width,
    js_canvas_h: () => canvas.height,
    js_css_w: () => cssW,
    js_css_h: () => cssH,
    js_clear: (r, g, b) => { gl.disable(gl.BLEND); gl.clearColor(r / 255, g / 255, b / 255, 1); gl.clear(gl.COLOR_BUFFER_BIT); },
    js_blend: (m) => {
      if (m === 0) { gl.disable(gl.BLEND); return; }
      gl.enable(gl.BLEND);
      if (m === 2) gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE, gl.ZERO, gl.ONE);
      else gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    },
    js_geometry: (vp, nv, ip, ni) => {
      gl.bufferData(gl.ARRAY_BUFFER, new Uint8Array(mem.buffer, vp, nv * 20), gl.STREAM_DRAW);
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array(mem.buffer, ip, ni), gl.STREAM_DRAW);
      gl.drawElements(gl.TRIANGLES, ni, gl.UNSIGNED_INT, 0);
    },
    js_fullscreen: (on) => { if (!!on !== !!document.fullscreenElement) toggleFullscreen(); },
    js_is_fullscreen: () => (document.fullscreenElement ? 1 : 0),
    js_audio_rate: () => (actx ? actx.sampleRate : 44100),
    js_rumble: (pad, lo, hi, ms) => {
      const p = navigator.getGamepads && navigator.getGamepads()[pad];
      if (p && p.vibrationActuator && p.vibrationActuator.playEffect)
        p.vibrationActuator.playEffect('dual-rumble', { duration: ms, strongMagnitude: lo, weakMagnitude: hi }).catch(() => {});
    },
    js_load_hiscore: () => { try { return parseFloat(localStorage.getItem('prismstorm_hiscore')) || 0; } catch (e) { return 0; } },
    js_save_hiscore: (v) => { try { localStorage.setItem('prismstorm_hiscore', String(v)); } catch (e) {} },
  };

  // ------------------------------------------------------------------ boot
  async function boot() {
    setStatus('LOADING…');
    const resp = await fetch('prismstorm.wasm');
    if (!resp.ok) throw new Error('could not load prismstorm.wasm (' + resp.status + ')');
    const bytes = await resp.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(bytes, { env });
    wasm = instance.exports;
    mem = wasm.memory;
    resize();
    if (wasm.__wasm_call_ctors) wasm.__wasm_call_ctors();
    wasm.prism_start();
    setStatus('');
    canvas.focus();
    const loop = () => {
      resize();
      pollPads();
      wasm.prism_frame();
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  }
  boot().catch((e) => { console.error(e); setStatus('FAILED TO START: ' + e.message); });
})();
