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

# Cross-compiles Prism Storm for armhf with the Buildroot 2015.11.1 toolchain (GCC 4.9.3, SDL 2.0.14, Mali GLES2)
# and packages the binary with every shared library it uses from the sysroot.
#
#   tools/armhf/build.sh <path/to/buildroot-2015.11.1> [output-dir]
#
# Output: <output-dir>/prismstorm-armhf/ (binary, lib/, run.sh) and <output-dir>/PrismStorm-armhf.tar.gz
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BR="$(cd "$1" && pwd)"
OUT="${2:-$ROOT/dist-armhf}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
TC="$BR/output/host"
SYS="$TC/usr/arm-buildroot-linux-gnueabihf/sysroot"
TRIPLE=arm-buildroot-linux-gnueabihf
WORK="$ROOT/build-armhf"
mkdir -p "$WORK/wrap"

# The relocated toolchain's compiler needs its bundled host libraries (cloog, isl, gmp, mpfr, mpc) on the library
# path. Give them to the compiler only, so host tools such as cmake keep using the system's own versions.
for t in gcc g++; do
  cat > "$WORK/wrap/arm-$t" <<W
#!/bin/sh
LD_LIBRARY_PATH="$TC/usr/lib" exec "$TC/usr/bin/$TRIPLE-$t" "\$@"
W
  chmod +x "$WORK/wrap/arm-$t"
done

cat > "$WORK/toolchain.cmake" <<T
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER "$WORK/wrap/arm-gcc")
set(CMAKE_CXX_COMPILER "$WORK/wrap/arm-g++")
set(CMAKE_SYSROOT "$SYS")
set(CMAKE_FIND_ROOT_PATH "$SYS")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(PKG_CONFIG_EXECUTABLE "$TC/usr/bin/pkgconf")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "$SYS")
set(ENV{PKG_CONFIG_LIBDIR} "$SYS/usr/lib/pkgconfig:$SYS/usr/share/pkgconfig")
T

# The sysroot's SDL2 CMake package has absolute paths from the machine it was built on; use pkg-config instead.
cmake -S "$ROOT" -B "$WORK/build" -DCMAKE_TOOLCHAIN_FILE="$WORK/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_DISABLE_FIND_PACKAGE_SDL2=ON
cmake --build "$WORK/build" -j "$(nproc 2>/dev/null || echo 4)"

PKG="$OUT/prismstorm-armhf"
rm -rf "$PKG"
mkdir -p "$PKG"
cp "$WORK/build/prismstorm" "$PKG/"
"$TC/usr/bin/$TRIPLE-strip" "$PKG/prismstorm"
# libraries SDL 2.0.14 dlopen()s at runtime (audio, hot-plug, resampling, EGL/GLES) are added explicitly
python3 -I "$ROOT/tools/armhf/collect_libs.py" "$TC/usr/bin/$TRIPLE-readelf" "$SYS" "$PKG/prismstorm" "$PKG" \
  libasound.so.2 libudev.so.1 libsamplerate.so.0 libEGL.so.1 libGLESv2.so.2
cp "$ROOT/tools/armhf/run.sh" "$ROOT/tools/armhf/README.txt" "$PKG/"
chmod +x "$PKG/run.sh"
tar -czf "$OUT/PrismStorm-armhf.tar.gz" --owner=0 --group=0 -C "$OUT" prismstorm-armhf
echo "Built $OUT/PrismStorm-armhf.tar.gz"
