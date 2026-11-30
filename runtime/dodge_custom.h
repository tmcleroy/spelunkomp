// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
// Dodge training's own patterns: the files players make in the pattern editor (tools/dodge/editor) and share, read
// from the `dodge` folder beside the game's settings (docs/DODGE_PATTERNS.md). A pattern is rules, not recorded
// bullets: phases of attacks, each firing volleys of the game's own bullets (fans, rings, layers of speeds) at a base
// angle (fixed, the game's aim, spinning, sweeping, followed, random). tools/dodge/editor/engine.js is the same rules
// for the editor's preview; tools/dodge/check_custom.sh checks that both fire the same.
//
// Nothing here knows the board: what changes from frame to frame is in a Memory (the game's own, so the practice point,
// rewind and run-ahead put it back), the bullets are made and aimed through a World.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace spelunk::dodge::custom {

constexpr const char *kFormat = "spelunkomp-dodge-1";
// The board: 64ths of a pixel, x up the screen (0..0x5000), y across it (0..0x3C00); the emitter at rest
constexpr int kEmitterX = 256 * 64, kEmitterY = 120 * 64;
constexpr int kMostPhases = 8, kMostAttacks = 8, kMostMuzzles = 8, kMostVolley = 256;

struct Pattern; // (made by Read: opaque)

// A pattern from a file's text; null and `why` when it can't be read
std::shared_ptr<const Pattern> Read(const std::string &text, std::string &why);
// Every pattern file in a folder (*.json, in the order of their names); `problems` gets a line for each that could not be read
std::vector<std::shared_ptr<const Pattern>> ReadFolder(const std::string &folder, std::vector<std::string> &problems);
std::string NameOf(const Pattern &p);
int LifeOf(const Pattern &p); // (0: it can't be shot)
int SizeOf(const Pattern &p); // its look's size, pixels

// Where the state is: `count` places of `bytes` each (the game's: free records of its objects, past their first word)
struct Memory {
    void *context = nullptr;
    uint8_t (*read)(void *context, uint32_t place, uint32_t at) = nullptr;
    void (*write)(void *context, uint32_t place, uint32_t at, uint8_t value) = nullptr;
    uint32_t count = 0, bytes = 0;
};
struct World {
    void *context = nullptr;
    // A bullet of the game's: its place, kind, speed (the final 1..63, eighths of a pixel a frame), angle of 256
    void (*fire)(void *context, int x, int y, int kind, int speed, int angle) = nullptr;
    // The game's aim (of 256) from a place at the ship: of 64 directions, or of 256
    int (*aim)(void *context, int x, int y, bool fine) = nullptr;
};
// A kind's own speed (what the game adds a call's speed to), and whether it moves itself (made by the game's routine of
// 64 directions, not 256)
int BaseSpeed(int kind);
bool SelfMoving(int kind);
// Whether a pattern's state fits
bool Fits(const Pattern &p, const Memory &memory);
// The pattern made new (begun, or chosen anew)
void Begin(const Pattern &p, const Memory &memory);
// One frame: `damage` the emitter has taken since the last
void Step(const Pattern &p, const Memory &memory, const World &world, int damage);
// The emitter's place now (it may sway), and its life left (0..100) and how often it was beaten
void EmitterAt(const Pattern &p, const Memory &memory, int &x, int &y);
int LifeLeft(const Pattern &p, const Memory &memory);
int Beaten(const Pattern &p, const Memory &memory);
int PhaseOf(const Pattern &p, const Memory &memory);

// The folder the files are read from (the game's: beside its settings), and the patterns read from it now (again on
// each call: a file saved from the editor is there at the next Begin)
void SetFolder(const std::string &folder);
const std::string &Folder();

} // namespace spelunk::dodge::custom
