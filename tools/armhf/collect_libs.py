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

# Resolve the full shared-library closure of a binary inside a sysroot and copy it into a bundle.
import os, re, shutil, subprocess, sys
readelf, sysroot, binary, out = sys.argv[1:5]
extra = sys.argv[5:]                      # sonames SDL dlopen()s at runtime
dirs = [os.path.join(sysroot, d) for d in ("lib", "usr/lib")]
GLIBC = re.compile(r"^(ld-linux.*|libc\.so.*|libm\.so.*|libpthread\.so.*|libdl\.so.*|librt\.so.*)$")
def find(name):
    for d in dirs:
        p = os.path.join(d, name)
        if os.path.exists(p): return p
    return None
def needed(path):
    o = subprocess.run([readelf, "-d", path], capture_output=True, text=True).stdout
    return re.findall(r"\(NEEDED\).*\[(.+?)\]", o)
def interp(path):
    o = subprocess.run([readelf, "-l", path], capture_output=True, text=True).stdout
    m = re.search(r"interpreter: (.+?)\]", o)
    return os.path.basename(m.group(1)) if m else None
queue = needed(binary) + extra + [interp(binary)]
seen, missing = {}, []
while queue:
    n = queue.pop(0)
    if not n or n in seen: continue
    p = find(n)
    if not p: missing.append(n); seen[n] = None; continue
    seen[n] = p
    queue += needed(os.path.realpath(p))
os.makedirs(os.path.join(out, "lib", "glibc"), exist_ok=True)
for n, p in sorted(seen.items()):
    if not p: continue
    dst = os.path.join(out, "lib", "glibc" if GLIBC.match(n) else "", n)
    shutil.copy2(os.path.realpath(p), dst)   # copy the real file under the soname the loader asks for
    print(f"{'glibc/' if GLIBC.match(n) else '':6}{n:28} <- {os.path.relpath(os.path.realpath(p), sysroot)}")
if missing: print("NOT FOUND in sysroot:", ", ".join(missing))
