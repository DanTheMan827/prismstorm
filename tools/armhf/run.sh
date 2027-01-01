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

# Prism Storm launcher (ARM / Mali GLES2 build, SDL 2.0.14). Starts fullscreen; pass --windowed to override.
#
#   ./run.sh                  fully self-contained: bundled glibc loader + every bundled library (default)
#   PRISM_SYSTEM_LIBC=1 ./run.sh   use the device's own glibc, bundled everything else
#   PRISM_SYSTEM_GPU=1  ./run.sh   also use the device's own Mali/EGL/GLES driver instead of the bundled one
HERE="$(cd "$(dirname "$0")" && pwd)"
LIBS="$HERE/lib"
if [ -n "$PRISM_SYSTEM_GPU" ]; then
  # hide the bundled GPU driver so the device's libMali (matching its kernel driver) is used
  mkdir -p "$HERE/lib-nogpu"
  for f in "$LIBS"/*; do
    case "$(basename "$f")" in libEGL*|libGLESv2*|libUMP*|glibc) ;; *) ln -sf "$f" "$HERE/lib-nogpu/" ;; esac
  done
  LIBS="$HERE/lib-nogpu"
fi
cd "$HERE"
if [ -n "$PRISM_SYSTEM_LIBC" ]; then
  LD_LIBRARY_PATH="$LIBS${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" exec "$HERE/prismstorm" "$@"
else
  exec "$HERE/lib/glibc/ld-linux-armhf.so.3" --library-path "$LIBS:$HERE/lib/glibc" "$HERE/prismstorm" "$@"
fi
