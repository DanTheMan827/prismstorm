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

#include "font.h"
#include <cctype>

// Glyphs on a 5 x 7 grid (x 0..4, y 0..6, y down). Each glyph is a set of polylines separated by spaces;
// a polyline is a run of 2-digit points "xy".
static const char* glyph(char ch) {
    switch (std::toupper((unsigned char)ch)) {
        case 'A': return "060110304146 0343";
        case 'B': return "003041423303 334445360600";
        case 'C': return "4130100105163645";
        case 'D': return "00304145360600";
        case 'E': return "40000646 0333";
        case 'F': return "400006 0333";
        case 'G': return "41301001051636454323";
        case 'H': return "0006 4046 0343";
        case 'I': return "1030 2026 1636";
        case 'J': return "4045361605";
        case 'K': return "0006 400346";
        case 'L': return "000646";
        case 'M': return "0600234046";
        case 'N': return "06004640";
        case 'O': return "103041453616050110";
        case 'P': return "06003041423303";
        case 'Q': return "103041453616050110 2446";
        case 'R': return "06003041423303 3346";
        case 'S': return "413010010213334445361605";
        case 'T': return "0040 2026";
        case 'U': return "000516364540";
        case 'V': return "002640";
        case 'W': return "0016233640";
        case 'X': return "0046 4006";
        case 'Y': return "002340 2326";
        case 'Z': return "00400646";
        case '0': return "103041453616050110 4105";
        case '1': return "112026 1636";
        case '2': return "01103041420646";
        case '3': return "01103041423323 334445361605";
        case '4': return "300444 3036";
        case '5': return "4000033344453606";
        case '6': return "4130100105163645443303";
        case '7': return "00404126";
        case '8': return "103041423313020110 1304051636454433";
        case '9': return "423313020110304145361605";
        case ':': return "2122 2425";
        case '.': return "2526";
        case ',': return "2526 2617";
        case '-': return "1333";
        case '+': return "1333 2224";
        case '!': return "2023 2526";
        case '/': return "4006";
        case '>': return "103316";
        case '<': return "301336";
        case '=': return "1232 1434";
        case '?': return "01103041422324 2526";
        case '(': return "30120434";  // approx
        case ')': return "10322414";
        case '\'': return "2021";
        case '*': return "1234 3214 2024";
        case '$': return "4130100102133344453616 05 2026";
        default: return "";
    }
}

static const float ADV = 5.6f;  // advance in grid units (glyph is 4 wide)

float textWidth(const std::string& s, float size) {
    if (s.empty()) return 0;
    float k = size / 6.f;
    return (s.size() * ADV - (ADV - 4.f)) * k;
}

void drawText(Renderer& r, const std::string& s, float x, float y, float size, Color c, Align al, float weight,
              float glow) {
    float k = size / 6.f;
    float w = textWidth(s, size);
    if (al == Align::Center) x -= w * 0.5f;
    else if (al == Align::Right) x -= w;
    float lw = std::max(1.f, size * 0.11f) * weight;
    float gw = (2.5f + size * 0.07f) * glow;
    for (size_t i = 0; i < s.size(); ++i) {
        const char* g = glyph(s[i]);
        float ox = x + i * ADV * k;
        Vec2 prev;
        bool have = false;
        for (const char* p = g;; ++p) {
            if (*p == 0) break;
            if (*p == ' ') { have = false; continue; }
            if (!p[1]) break;
            Vec2 pt{ox + (p[0] - '0') * k, y + (p[1] - '0') * k};
            ++p;
            if (have) {
                if (len2(pt - prev) < 1e-6f) r.line(pt - Vec2{0, k * 0.3f}, pt, c, lw, gw);
                else r.line(prev, pt, c, lw, gw);
            }
            prev = pt;
            have = true;
        }
    }
}
