#!/bin/sh
# Prism Storm
# Copyright (C) 2026 Daniel Radtke
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

# Builds Prism Storm to WebAssembly with plain clang + wasm-ld (no Emscripten needed).
# Output: web/wasm/dist/{index.html, platform.js, prismstorm.wasm}
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../../src"
OUT="$HERE/dist"
CXX="${CXX:-clang++}"
mkdir -p "$OUT"
RES="$($CXX -print-resource-dir)/include"
$CXX --target=wasm32 -std=c++17 -O2 -DPRISM_WASM -DNDEBUG \
  -nostdlib -nostdinc -nostdinc++ -isystem "$RES" -isystem "$HERE/include" -I"$SRC" \
  -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility=hidden \
  -Wall -Wno-unused-parameter \
  -Wl,--no-entry -Wl,--export=__wasm_call_ctors -Wl,--export=memory \
  -Wl,--initial-memory=33554432 -Wl,--max-memory=268435456 -Wl,-z,stack-size=1048576 \
  -Wl,--allow-undefined -Wl,--strip-all -Wl,--lto-O2 \
  -o "$OUT/prismstorm.wasm" \
  "$SRC/main.cpp" "$SRC/game.cpp" "$SRC/render.cpp" "$SRC/font.cpp" "$SRC/audio.cpp" "$SRC/input.cpp" \
  "$HERE/runtime.cpp" "$HERE/sdl_shim.cpp"
cp "$HERE/index.html" "$HERE/platform.js" "$OUT/"
echo "built $OUT ($(wc -c < "$OUT/prismstorm.wasm") bytes wasm)"
