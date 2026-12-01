// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
//
// Side art from VRAM (CV1000): a picture the game shows whole (a stage's card, a character's portrait) is a bitmap in
// VRAM that the blitter copies to the screen, drawn in one piece or in several (pages of 256 x 256, strips). Two parts:
//
// - VramArt: parts of VRAM as one picture, each part put at its place in it, stood up as the player sees it: what a
//   side-art moment written `vram X Y W H [DX DY] [+ X Y W H DX DY]...` keeps (port/side_art.h), clean of the HUD and
//   the sprites drawn over it (DX DY: where the part goes in the picture, as the board's screen has it, unturned).
// - ArtFinder (the headless runner's --find-art FOLDER): each frame's draws (Blitter::record), the pieces whose
//   source and destination keep the same offset joined into one bitmap, and bitmaps drawn edge to edge on the screen
//   sharing a whole edge (pages of 256) joined into one picture, and runs of tiles of one kind drawn edge to edge
//   (each its own source) one picture too; each a quarter of the screen or larger, drawn on the
//   screen, written to FOLDER as a PNG the first time its pixels are seen (a place seen with new pixels at most
//   kMostPerPlace times, a run at most kMostFiles), with index.txt: a line each, the file, the frames it was drawn in
//   (first, last, how many) and the moment to put in game.cfg. What it finds is the game's large bitmaps, art and
//   stage backgrounds alike: the pictures are looked at to choose.
#pragma once

#include "../machine/blitter.h"
#include "png_write.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace port {

// A part of VRAM (x, y, w x h) and where it goes in the picture (dx, dy)
struct VramPart {
    int x = 0, y = 0, w = 0, h = 0, dx = 0, dy = 0;
};

// "X Y W H [DX DY] [+ X Y W H DX DY]..." (what follows `vram` in a side-art moment); none read: empty
inline std::vector<VramPart> ReadVramParts(const std::string &text) {
    std::vector<VramPart> parts;
    std::stringstream in(text);
    for (std::string one; std::getline(in, one, '+');) {
        VramPart p;
        const int got = sscanf(one.c_str(), "%d %d %d %d %d %d", &p.x, &p.y, &p.w, &p.h, &p.dx, &p.dy);
        if (got >= 4 && p.w > 0 && p.h > 0) {
            if (got < 6) {
                p.dx = p.dy = 0;
            }
            parts.push_back(p);
        }
    }
    return parts;
}
inline std::string WriteVramParts(const std::vector<VramPart> &parts) {
    std::string out;
    for (const VramPart &p : parts) {
        out += (out.empty() ? "" : " + ") + std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.w) + " " + std::to_string(p.h);
        if (parts.size() > 1 || p.dx || p.dy) {
            out += " " + std::to_string(p.dx) + " " + std::to_string(p.dy);
        }
    }
    return out;
}

// The parts as one picture (each part's see-through pixels leave what is under them; none: black), 32-bit pixels
// with red in the low byte, turned `degrees` clockwise as the picture is for the player; out's shape in outW x outH.
// False: nothing to make
inline bool VramArt(const std::vector<uint16_t> &vram, const std::vector<VramPart> &parts, int degrees, std::vector<uint32_t> &out, int &outW,
                    int &outH) {
    using spelunk::Blitter;
    if (parts.empty() || vram.size() < static_cast<size_t>(Blitter::kVramWidth) * Blitter::kVramHeight) {
        return false;
    }
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    for (const VramPart &p : parts) {
        x0 = std::min(x0, p.dx);
        y0 = std::min(y0, p.dy);
        x1 = std::max(x1, p.dx + p.w);
        y1 = std::max(y1, p.dy + p.h);
    }
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || static_cast<long long>(w) * h > 4096LL * 4096) {
        return false;
    }
    std::vector<uint32_t> flat(static_cast<size_t>(w) * h, 0xFF000000u);
    for (const VramPart &p : parts) {
        for (int iy = 0; iy < p.h; iy++) {
            const uint16_t *row = &vram[static_cast<size_t>((p.y + iy) & (Blitter::kVramHeight - 1)) * Blitter::kVramWidth];
            uint32_t *to = &flat[static_cast<size_t>(p.dy - y0 + iy) * w + (p.dx - x0)];
            for (int ix = 0; ix < p.w; ix++) {
                const uint16_t c = row[(p.x + ix) & (Blitter::kVramWidth - 1)];
                if (!(c & 0x8000) && parts.size() > 1) {
                    continue;
                }
                const uint32_t r = (c >> 10) & 0x1F, g = (c >> 5) & 0x1F, b = c & 0x1F;
                to[ix] = 0xFF000000u | ((b << 3 | b >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (r << 3 | r >> 2);
            }
        }
    }
    degrees = ((degrees % 360) + 360) % 360;
    outW = degrees % 180 ? h : w;
    outH = degrees % 180 ? w : h;
    out.assign(static_cast<size_t>(outW) * outH, 0);
    for (int iy = 0; iy < h; iy++) {
        for (int ix = 0; ix < w; ix++) {
            int ox = ix, oy = iy; // (as headless.cpp's Turned and main.cpp's TurnTo turn the screen)
            switch (degrees) {
            case 90: ox = h - 1 - iy; oy = ix; break;
            case 180: ox = w - 1 - ix; oy = h - 1 - iy; break;
            case 270: ox = iy; oy = w - 1 - ix; break;
            default: break;
            }
            out[static_cast<size_t>(oy) * outW + ox] = flat[static_cast<size_t>(iy) * w + ix];
        }
    }
    return true;
}

class ArtFinder {
public:
    static constexpr int kLeast = spelunk::Blitter::kScreenWidth * spelunk::Blitter::kScreenHeight / 4; // (pixels)
    static constexpr int kMostPerPlace = 6;
    static constexpr size_t kMostFiles = 150; // (a run's: more are counted, not written)

    std::string folder;
    int rotate = 0;
    uint64_t logFrame = ~0ull; // (--find-art-log: that frame's draws, each a line, to stderr)

    // After a frame the board ran with blitter.record on (and its draws then cleared here)
    void Frame(spelunk::Blitter &blitter, uint64_t frame) {
        using spelunk::Blitter;
        struct Piece {
            int sx, sy, w, h, dx, dy; // (source, size, destination)
        };
        std::vector<Piece> pieces;
        std::vector<std::tuple<int, int, int, int>> targets; // (each draw's destination: VRAM drawn into is no bitmap)
        for (const Blitter::Draw &d : blitter.draws) {
            const int w = (d.width & 0x1FFF) + 1, h = (d.height & 0x0FFF) + 1;
            if (frame == logFrame) {
                fprintf(stderr, "draw: source %d %d, %d x %d, to %d %d, attr %04X\n", d.srcX & 0x1FFF, d.srcY & 0x0FFF, w, h, d.dstX, d.dstY, d.attr);
            }
            targets.emplace_back(d.dstX, d.dstY, w, h);
            if (w * h >= 16 * 16 && !(d.attr & 0xC00)) { // (flipped pieces are not laid out as a bitmap is)
                pieces.push_back({d.srcX & 0x1FFF, d.srcY & 0x0FFF, w, h, d.dstX, d.dstY});
            }
        }
        // (0: a picture drawn as tiles, each its own part of VRAM: a run of draws one after another of one kind, none
        // over another, joined where they touch edge to edge, nearly every source a different one. Deathsmiles'
        // portraits, in tiles of 32 x 32 and strips)
        std::vector<std::vector<VramPart>> tiled;
        auto closeRun = [&](std::vector<VramPart> &cells) {
            if (cells.size() < 12) {
                cells.clear();
                return;
            }
            std::vector<int> joined(cells.size());
            for (size_t k = 0; k < joined.size(); k++) {
                joined[k] = static_cast<int>(k);
            }
            auto top = [&](int k) {
                while (joined[k] != k) {
                    k = joined[k] = joined[joined[k]];
                }
                return k;
            };
            for (size_t k = 0; k < cells.size(); k++) {
                for (size_t m = k + 1; m < cells.size(); m++) {
                    const VramPart &p = cells[k], &q = cells[m];
                    const int ox = std::min(p.dx + p.w, q.dx + q.w) - std::max(p.dx, q.dx);
                    const int oy = std::min(p.dy + p.h, q.dy + q.h) - std::max(p.dy, q.dy);
                    if ((ox == 0 && oy > 0) || (oy == 0 && ox > 0)) {
                        joined[top(static_cast<int>(k))] = top(static_cast<int>(m));
                    }
                }
            }
            std::map<int, std::vector<VramPart>> groups;
            for (size_t k = 0; k < cells.size(); k++) {
                groups[top(static_cast<int>(k))].push_back(cells[k]);
            }
            for (auto &[g, parts] : groups) {
                std::map<std::tuple<int, int, int, int>, int> sources;
                int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
                long long area = 0;
                for (const VramPart &p : parts) {
                    sources[{p.x, p.y, p.w, p.h}]++;
                    x0 = std::min(x0, p.dx);
                    y0 = std::min(y0, p.dy);
                    x1 = std::max(x1, p.dx + p.w);
                    y1 = std::max(y1, p.dy + p.h);
                    area += static_cast<long long>(p.w) * p.h;
                }
                // (a few sources twice: blank tiles; a pattern of one tile is no picture)
                if (parts.size() >= 12 && sources.size() * 10 >= parts.size() * 8 && area >= kLeast &&
                    area * 2 >= static_cast<long long>(x1 - x0) * (y1 - y0)) {
                    tiled.push_back(parts);
                }
            }
            cells.clear();
        };
        std::vector<VramPart> run;
        uint16_t runAttr = 0;
        for (const Blitter::Draw &d : blitter.draws) {
            const int w = (d.width & 0x1FFF) + 1, h = (d.height & 0x0FFF) + 1;
            const bool tile = w >= 8 && h >= 8 && w <= 64 && h <= 64 && !(d.attr & 0xC00);
            const VramPart cell{d.srcX & 0x1FFF, d.srcY & 0x0FFF, w, h, d.dstX, d.dstY};
            const bool over = std::any_of(run.begin(), run.end(), [&](const VramPart &p) {
                return p.dx < cell.dx + w && cell.dx < p.dx + p.w && p.dy < cell.dy + h && cell.dy < p.dy + p.h;
            });
            if (!tile || d.attr != runAttr || over) {
                closeRun(run);
            }
            if (tile) {
                run.push_back(cell);
                runAttr = d.attr;
            }
        }
        closeRun(run);
        blitter.ClearRecord();
        std::vector<int> group(pieces.size());
        for (size_t i = 0; i < group.size(); i++) {
            group[i] = static_cast<int>(i);
        }
        auto root = [&](int i) {
            while (group[i] != i) {
                i = group[i] = group[group[i]];
            }
            return i;
        };
        auto join = [&](int a, int b) { group[root(a)] = root(b); };
        // (1: the pieces of one bitmap: the same offset from source to destination, the sources touching)
        std::map<std::pair<int, int>, std::vector<int>> byOffset;
        for (size_t i = 0; i < pieces.size(); i++) {
            byOffset[{pieces[i].dx - pieces[i].sx, pieces[i].dy - pieces[i].sy}].push_back(static_cast<int>(i));
        }
        for (auto &[offset, list] : byOffset) {
            for (size_t a = 0; a < list.size(); a++) {
                for (size_t b = a + 1; b < list.size() && b < a + 400; b++) {
                    const Piece &p = pieces[list[a]], &q = pieces[list[b]];
                    if (p.sx <= q.sx + q.w + 1 && q.sx <= p.sx + p.w + 1 && p.sy <= q.sy + q.h + 1 && q.sy <= p.sy + p.h + 1) {
                        join(list[a], list[b]);
                    }
                }
            }
        }
        struct Bitmap {
            VramPart part; // (dx, dy: where on the screen, in VRAM's coordinates)
            long long area = 0;
            int picture = 0;
        };
        std::map<int, Bitmap> byRoot;
        for (size_t i = 0; i < pieces.size(); i++) {
            const Piece &p = pieces[i];
            auto [it, fresh] = byRoot.try_emplace(root(static_cast<int>(i)));
            VramPart &b = it->second.part;
            if (fresh) {
                b = {p.sx, p.sy, p.w, p.h, p.dx, p.dy};
            } else {
                const int x1 = std::max(b.x + b.w, p.sx + p.w), y1 = std::max(b.y + b.h, p.sy + p.h);
                b.x = std::min(b.x, p.sx);
                b.y = std::min(b.y, p.sy);
                b.w = x1 - b.x;
                b.h = y1 - b.y;
                b.dx = b.x + (p.dx - p.sx);
                b.dy = b.y + (p.dy - p.sy);
            }
            it->second.area += static_cast<long long>(p.w) * p.h;
        }
        std::map<std::tuple<int, int, int, int>, int> times; // (a source drawn more than once a frame: a tile)
        for (const auto &[r, b] : byRoot) {
            times[{b.part.x, b.part.y, b.part.w, b.part.h}]++;
        }
        std::vector<Bitmap> bitmaps;
        for (auto &[r, b] : byRoot) {
            // (mostly filled by its pieces, larger than a sprite, drawn once, not drawn into this frame: the frame
            // being made, or one before)
            const VramPart &p = b.part;
            if (b.area * 2 < static_cast<long long>(p.w) * p.h || p.w * p.h < 96 * 96 || std::min(p.w, p.h) < 48 ||
                times[{p.x, p.y, p.w, p.h}] > 1) {
                continue;
            }
            const bool target = std::any_of(targets.begin(), targets.end(), [&](const auto &t) {
                const auto [tx, ty, tw, th] = t;
                return tw * th >= 64 * 64 && tx < p.x + p.w && p.x < tx + tw && ty < p.y + p.h && p.y < ty + th;
            });
            if (!target) {
                bitmaps.push_back(b);
            }
        }
        // (2: bitmaps drawn edge to edge on the screen, not over one another: one picture, as pages of 256 are)
        for (size_t i = 0; i < bitmaps.size(); i++) {
            bitmaps[i].picture = static_cast<int>(i);
        }
        std::vector<int> pic(bitmaps.size());
        for (size_t i = 0; i < pic.size(); i++) {
            pic[i] = static_cast<int>(i);
        }
        auto proot = [&](int i) {
            while (pic[i] != i) {
                i = pic[i] = pic[pic[i]];
            }
            return i;
        };
        for (size_t a = 0; a < bitmaps.size(); a++) {
            for (size_t b = a + 1; b < bitmaps.size(); b++) {
                const VramPart &p = bitmaps[a].part, &q = bitmaps[b].part;
                const int ox = std::min(p.dx + p.w, q.dx + q.w) - std::max(p.dx, q.dx);
                const int oy = std::min(p.dy + p.h, q.dy + q.h) - std::max(p.dy, q.dy);
                // (a whole edge shared: the pages of one picture, not two pictures that happen to touch)
                const bool sideBySide = (ox == 0 && p.dy == q.dy && p.h == q.h) || (oy == 0 && p.dx == q.dx && p.w == q.w);
                if (sideBySide) {
                    pic[proot(static_cast<int>(a))] = proot(static_cast<int>(b));
                }
            }
        }
        std::map<int, std::vector<VramPart>> pictures;
        for (size_t i = 0; i < bitmaps.size(); i++) {
            pictures[proot(static_cast<int>(i))].push_back(bitmaps[i].part);
        }
        const int cx = static_cast<int>(blitter.clipX), cy = static_cast<int>(blitter.clipY);
        for (size_t t = 0; t < tiled.size(); t++) {
            pictures[-1 - static_cast<int>(t)] = tiled[t];
        }
        for (auto &[r, parts] : pictures) {
            int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
            long long area = 0;
            for (const VramPart &p : parts) {
                x0 = std::min(x0, p.dx);
                y0 = std::min(y0, p.dy);
                x1 = std::max(x1, p.dx + p.w);
                y1 = std::max(y1, p.dy + p.h);
                area += static_cast<long long>(p.w) * p.h;
            }
            if (area < kLeast || area * 2 < static_cast<long long>(x1 - x0) * (y1 - y0)) {
                continue;
            }
            // (drawn on the screen: some of it inside the window drawn into)
            if (x0 >= cx + Blitter::kScreenWidth || x1 <= cx || y0 >= cy + Blitter::kScreenHeight || y1 <= cy) {
                continue;
            }
            // (the parts in the picture's own places, the first at the top left: by place, VRAM's order)
            std::sort(parts.begin(), parts.end(), [](const VramPart &a, const VramPart &b) { return std::tie(a.dy, a.dx) < std::tie(b.dy, b.dx); });
            for (VramPart &p : parts) {
                p.dx -= x0;
                p.dy -= y0;
            }
            Note(blitter.vram, frame, parts);
        }
    }

    // index.txt, by the frame each was first seen in
    void Finish() const {
        FILE *f = fopen((folder + "/index.txt").c_str(), "w");
        if (!f) {
            return;
        }
        fprintf(f, "# file | first frame | last frame | frames drawn | the side-art moment (frame: the first)\n");
        for (const Seen &s : m_seen) {
            fprintf(f, "%s | %llu | %llu | %d | NAME | %llu | vram %s\n", s.file.c_str(), static_cast<unsigned long long>(s.first),
                    static_cast<unsigned long long>(s.last), s.frames, static_cast<unsigned long long>(s.first), s.where.c_str());
        }
        fclose(f);
        fprintf(stderr, "find-art: %zu pictures in %s%s\n", m_seen.size(), folder.c_str(),
                m_over ? (" (" + std::to_string(m_over) + " more not written: the most a run writes)").c_str() : "");
    }

private:
    struct Seen {
        std::string where;
        uint64_t hash, first, last;
        int frames;
        std::string file;
    };
    std::vector<Seen> m_seen;
    std::map<std::string, int> m_perPlace;
    size_t m_over = 0;

    void Note(const std::vector<uint16_t> &vram, uint64_t frame, const std::vector<VramPart> &parts) {
        using spelunk::Blitter;
        uint64_t hash = 0xcbf29ce484222325ull;
        long long opaque = 0, all = 0;
        for (const VramPart &p : parts) {
            for (int iy = 0; iy < p.h; iy++) {
                const uint16_t *row = &vram[static_cast<size_t>((p.y + iy) & (Blitter::kVramHeight - 1)) * Blitter::kVramWidth];
                for (int ix = 0; ix < p.w; ix++) {
                    const uint16_t c = row[(p.x + ix) & (Blitter::kVramWidth - 1)];
                    hash = (hash ^ c) * 0x100000001b3ull;
                    opaque += c >> 15;
                }
            }
            all += static_cast<long long>(p.w) * p.h;
        }
        if (opaque * 4 < all) { // (mostly see-through: not a picture)
            return;
        }
        for (Seen &s : m_seen) {
            if (s.hash == hash) {
                s.frames += s.last != frame;
                s.last = frame;
                return;
            }
        }
        const std::string where = WriteVramParts(parts);
        int &n = m_perPlace[where];
        if (n >= kMostPerPlace) {
            return;
        }
        if (m_seen.size() >= kMostFiles) {
            m_over++;
            return;
        }
        n++;
        char name[128];
        snprintf(name, sizeof name, "f%06llu_vram_%d_%d_%dx%d%s.png", static_cast<unsigned long long>(frame), parts[0].x, parts[0].y, parts[0].w,
                 parts[0].h, parts.size() > 1 ? ("_and_" + std::to_string(parts.size() - 1)).c_str() : "");
        std::vector<uint32_t> out;
        int ow = 0, oh = 0;
        if (VramArt(vram, parts, rotate, out, ow, oh)) {
            WritePng((folder + "/" + name).c_str(), out.data(), static_cast<uint32_t>(ow), static_cast<uint32_t>(oh));
        }
        m_seen.push_back({where, hash, frame, frame, 1, name});
    }
};

} // namespace port
