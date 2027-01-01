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

// Prism Storm - minimal freestanding C/C++ runtime for the wasm32 build (no libc available).
// Provides: size-class allocator, operator new/delete, mem*/str*, float math, snprintf, C++ ABI stubs.
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

extern "C" {
extern unsigned char __heap_base;

// ---------------------------------------------------------------- allocator
// Power-of-two size classes (16 B .. 256 MB) with per-class free lists. Each block has an 8-byte header.
static uintptr_t g_brk = 0;
static void* g_free[32];

static void* sbrk_(size_t n) {
    if (!g_brk) g_brk = (reinterpret_cast<uintptr_t>(&__heap_base) + 15) & ~uintptr_t(15);
    uintptr_t start = g_brk, end = start + n;
    uintptr_t have = uintptr_t(__builtin_wasm_memory_size(0)) * 65536u;
    if (end > have) {
        size_t pages = (end - have + 65535) / 65536;
        if (__builtin_wasm_memory_grow(0, pages) == size_t(-1)) return nullptr;
    }
    g_brk = end;
    return reinterpret_cast<void*>(start);
}

static int classOf(size_t n) {
    size_t need = n + 8;
    int c = 4;
    while ((size_t(1) << c) < need) ++c;
    return c;
}

void* malloc(size_t n) {
    if (n == 0) n = 1;
    int c = classOf(n);
    if (c >= 32) return nullptr;
    void* b = g_free[c];
    if (b) {
        g_free[c] = *reinterpret_cast<void**>(b);
    } else {
        b = sbrk_(size_t(1) << c);
        if (!b) return nullptr;
    }
    *reinterpret_cast<uint32_t*>(b) = uint32_t(c);
    return static_cast<unsigned char*>(b) + 8;
}

void free(void* p) {
    if (!p) return;
    void* b = static_cast<unsigned char*>(p) - 8;
    int c = int(*reinterpret_cast<uint32_t*>(b));
    *reinterpret_cast<void**>(b) = g_free[c];
    g_free[c] = b;
}

void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* dd = static_cast<unsigned char*>(d);
    const unsigned char* ss = static_cast<const unsigned char*>(s);
    while (n--) *dd++ = *ss++;
    return d;
}
void* memmove(void* d, const void* s, size_t n) {
    unsigned char* dd = static_cast<unsigned char*>(d);
    const unsigned char* ss = static_cast<const unsigned char*>(s);
    if (dd < ss) while (n--) *dd++ = *ss++;
    else { dd += n; ss += n; while (n--) *--dd = *--ss; }
    return d;
}
void* memset(void* d, int c, size_t n) {
    unsigned char* dd = static_cast<unsigned char*>(d);
    while (n--) *dd++ = (unsigned char)c;
    return d;
}
int memcmp(const void* a, const void* b, size_t n) {
    const unsigned char *x = static_cast<const unsigned char*>(a), *y = static_cast<const unsigned char*>(b);
    for (; n; --n, ++x, ++y) if (*x != *y) return *x - *y;
    return 0;
}

void* realloc(void* p, size_t n) {
    if (!p) return malloc(n);
    void* b = static_cast<unsigned char*>(p) - 8;
    size_t cap = (size_t(1) << *reinterpret_cast<uint32_t*>(b)) - 8;
    if (n <= cap) return p;
    void* q = malloc(n);
    if (q) { memcpy(q, p, cap); free(p); }
    return q;
}
size_t strlen(const char* s) { size_t n = 0; while (s[n]) ++n; return n; }
int strcmp(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

// ---------------------------------------------------------------- math (float, ~1e-6 relative)
static inline float bitsToF(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }
static inline uint32_t fToBits(float f) { uint32_t u; __builtin_memcpy(&u, &f, 4); return u; }

float prism_sinf(float x) {
    const float PI_ = 3.14159265358979f, TWO_PI = 6.28318530717959f;
    x = x - TWO_PI * __builtin_floorf(x / TWO_PI + 0.5f);  // [-pi, pi]
    if (x > PI_ * 0.5f) x = PI_ - x;
    else if (x < -PI_ * 0.5f) x = -PI_ - x;
    float x2 = x * x;
    return x * (1.f + x2 * (-1.6666667e-1f + x2 * (8.3333331e-3f + x2 * (-1.9841270e-4f + x2 * (2.7557314e-6f - x2 * 2.5052108e-8f)))));
}
float prism_cosf(float x) { return prism_sinf(x + 1.57079632679490f); }

float prism_expf(float x) {
    if (x > 88.f) return bitsToF(0x7f800000u);
    if (x < -87.f) return 0.f;
    float t = x * 1.44269504089f;  // log2(e)
    float fi = __builtin_floorf(t);
    float f = t - fi;  // [0,1)
    // 2^f polynomial (minimax-ish)
    float p = 1.f + f * (0.69314718f + f * (0.24022650f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.000154035f)))));
    int e = int(fi);
    return p * bitsToF(uint32_t(e + 127) << 23);
}

float prism_logf(float x) {
    if (x <= 0.f) return -bitsToF(0x7f800000u);
    uint32_t u = fToBits(x);
    int e = int((u >> 23) & 0xff) - 127;
    float m = bitsToF((u & 0x007fffffu) | 0x3f800000u);  // [1,2)
    if (m > 1.41421356f) { m *= 0.5f; ++e; }
    float s = (m - 1.f) / (m + 1.f), s2 = s * s;
    float lnm = 2.f * s * (1.f + s2 * (0.33333333f + s2 * (0.2f + s2 * (0.14285714f + s2 * 0.11111111f))));
    return lnm + float(e) * 0.69314718056f;
}

float prism_powf(float a, float b) {
    if (b == 0.f) return 1.f;
    if (a == 0.f) return 0.f;
    if (a < 0.f) {
        float ib = __builtin_truncf(b);
        float r = prism_expf(b * prism_logf(-a));
        return (int(ib) & 1) ? -r : r;
    }
    return prism_expf(b * prism_logf(a));
}

float prism_tanhf(float x) {
    if (x > 9.f) return 1.f;
    if (x < -9.f) return -1.f;
    if (__builtin_fabsf(x) < 0.0005f) return x;
    float e = prism_expf(2.f * x);
    return (e - 1.f) / (e + 1.f);
}

float prism_atanf(float x) {
    bool inv = __builtin_fabsf(x) > 1.f;
    float z = inv ? 1.f / x : x;
    float z2 = z * z;
    float r = z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f + z2 * (-0.11643287f + z2 * (0.05265332f - z2 * 0.01172120f)))));
    if (inv) r = (x > 0 ? 1.57079632679f : -1.57079632679f) - r;
    return r;
}

float prism_atan2f(float y, float x) {
    if (x > 0.f) return prism_atanf(y / x);
    if (x < 0.f) return prism_atanf(y / x) + (y >= 0.f ? 3.14159265359f : -3.14159265359f);
    if (y > 0.f) return 1.57079632679f;
    if (y < 0.f) return -1.57079632679f;
    return 0.f;
}

// ---------------------------------------------------------------- snprintf (%d %u %lld %s %c %%)
int snprintf(char* buf, size_t n, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    size_t o = 0;
    auto put = [&](char c) { if (o + 1 < n) buf[o] = c; ++o; };
    for (const char* p = fmt; *p; ++p) {
        if (*p != '%') { put(*p); continue; }
        ++p;
        int longs = 0;
        while (*p == 'l') { ++longs; ++p; }
        if (*p == 'd' || *p == 'i' || *p == 'u') {
            long long v = longs >= 2 ? va_arg(ap, long long) : (longs == 1 ? va_arg(ap, long) : va_arg(ap, int));
            if (*p == 'u' && longs < 2) v = (long long)(unsigned)v;
            char tmp[24];
            int k = 0;
            bool neg = v < 0;
            unsigned long long uv = neg ? (unsigned long long)(-v) : (unsigned long long)v;
            do { tmp[k++] = char('0' + uv % 10); uv /= 10; } while (uv);
            if (neg) put('-');
            while (k) put(tmp[--k]);
        } else if (*p == 's') {
            const char* s = va_arg(ap, const char*);
            while (s && *s) put(*s++);
        } else if (*p == 'c') {
            put(char(va_arg(ap, int)));
        } else if (*p == '%') {
            put('%');
        } else if (!*p) {
            break;
        }
    }
    if (n) buf[o < n ? o : n - 1] = 0;
    va_end(ap);
    return int(o);
}

// ---------------------------------------------------------------- C++ ABI
int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }
void* __dso_handle = nullptr;
void __cxa_pure_virtual() { __builtin_trap(); }
}  // extern "C"

void* operator new(size_t n) { return malloc(n); }
void* operator new[](size_t n) { return malloc(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }
