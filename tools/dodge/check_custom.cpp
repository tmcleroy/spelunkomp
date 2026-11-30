// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
// tools/dodge/check_custom.sh's game side: runtime/dodge_custom.cpp run on a pattern file for FRAMES frames, the ship
// on a set path and the emitter shot on set frames, printing every bullet fired (check_custom.js prints the editor's).
//   check_custom PATTERN.json FRAMES
#include "../../runtime/dodge_custom.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace spelunk::dodge::custom;

namespace {
uint8_t g_memory[100][30];
int g_frame = 0;

// The game's aims (engine.js aimCoarse / aimFine; the game's own are called in play)
int AimCoarse(int x, int y, int tx, int ty) {
    static const int rows[8][2] = {{16, 1}, {32, -1}, {16, -1}, {0, 1}, {48, -1}, {32, 1}, {48, 1}, {64, -1}};
    int d0 = (x + 0x1800) & 0xFFFF, d1 = (y + 0x1800) & 0xFFFF, d2 = (tx + 0x1800) & 0xFFFF, d3 = (ty + 0x1800) & 0xFFFF, d4 = 0x10;
    if (d1 < d3) { d1 = d3 - d1; d4 = 0; } else d1 -= d3;
    if (d0 < d2) { d0 = d2 - d0; d4 += 8; } else d0 -= d2;
    if (d1 < d0) { d4 += 4; std::swap(d0, d1); }
    if (d1 == 0) return 0;
    const int ratio = std::min(15, (16 * d0 / d1 + 1) >> 1);
    return ((rows[d4 >> 2][0] + rows[d4 >> 2][1] * ratio) & 63) * 4;
}
int AimFine(int x, int y, int tx, int ty) {
    static const int base[8] = {64, 128, 64, 0, 192, 128, 192, 0};
    int d0 = (x + 0x1800) & 0xFFFF, d1 = (y + 0x1800) & 0xFFFF, d2 = (tx + 0x1800) & 0xFFFF, d3 = (ty + 0x1800) & 0xFFFF, d4 = 8;
    if (d1 < d3) { d1 = d3 - d1; d4 = 0; } else d1 -= d3;
    if (d0 < d2) { d0 = d2 - d0; d4 += 4; } else d0 -= d2;
    if (d1 < d0) { d4 += 2; std::swap(d0, d1); }
    if (d1 == 0) return 0;
    int q = (d0 << 5) / d1;
    const int rem = (d0 << 5) - q * d1, half = d1 >> 1;
    if (half < rem) q += 2; else if ((half >> 1) < rem) q += 1;
    const int b = base[d4 >> 1];
    return (d4 == 0 || d4 == 6 || d4 == 10 || d4 == 12 ? b + q : b - q) & 0xFF;
}
// (the same path as check_custom.js)
void Ship(int t, int &x, int &y) {
    x = 1500 + (t * 37) % 7000;
    y = 1000 + (t * 53) % 13000;
}
} // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: check_custom PATTERN.json FRAMES\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    std::string why;
    auto p = Read(text.str(), why);
    if (!p) {
        printf("unreadable: %s\n", why.c_str());
        return 1;
    }
    Memory m;
    m.read = [](void *, uint32_t place, uint32_t at) { return g_memory[place][at]; };
    m.write = [](void *, uint32_t place, uint32_t at, uint8_t v) { g_memory[place][at] = v; };
    m.count = 100;
    m.bytes = 30;
    World w;
    w.fire = [](void *, int x, int y, int kind, int speed, int angle) { printf("%d fire %d %d %d %d %d\n", g_frame, x, y, kind, speed, angle); };
    w.aim = [](void *, int x, int y, bool fine) {
        int sx = 0, sy = 0;
        Ship(g_frame, sx, sy);
        return fine ? AimFine(x, y, sx, sy) : AimCoarse(x, y, sx, sy);
    };
    Begin(*p, m);
    const int frames = atoi(argv[2]);
    for (g_frame = 0; g_frame < frames; g_frame++) {
        Step(*p, m, w, g_frame % 7 == 0 ? 260 : 0);
        int ex = 0, ey = 0;
        EmitterAt(*p, m, ex, ey);
        printf("%d state phase %d life %d beaten %d emitter %d %d\n", g_frame, PhaseOf(*p, m), LifeLeft(*p, m), Beaten(*p, m), ex, ey);
    }
    return 0;
}
