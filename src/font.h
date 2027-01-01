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

// Prism Storm - tiny stroke (vector) font so the game needs no font files.
#pragma once
#include <string>
#include "render.h"

enum class Align { Left, Center, Right };

// Draws text with its top edge at y. `size` is the cap height in current-space units.
void drawText(Renderer& r, const std::string& s, float x, float y, float size, Color c, Align al = Align::Left,
              float weight = 1.f, float glow = 1.f);
float textWidth(const std::string& s, float size);
