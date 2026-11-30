# Dodge training: your own patterns

Dodge training (DoDonPachi, Alternative modes) can fire patterns you make yourself or get from other players, as
well as the game's own. A pattern is a small file of rules: what fires, from where, how often, at what angle and how
fast. The game makes every bullet with its own routines, so they look, move and hit exactly as the game's do.

## Making one

Open the pattern editor, `tools/dodge/editor/index.html`, in a browser (or the one-file copy that
`tools/dodge/editor/build.py OUT.html` makes, which works on its own anywhere). Start from an example or New, move the
sliders and watch the playfield: the preview uses the game's own aims, the game's bullet speeds and angle table and
its hit box, so the bullets go where the game will put them (the same rules as the game's code: see Checks below).
Steer the ship with the mouse or a finger. **Save file** writes the pattern as a `.json` file (or **Copy** it and paste
it into one).

Every change can be undone: **Undo** and **Redo** (⌘Z and ⇧⌘Z, or Ctrl+Z and Ctrl+Y, in any field too) name the change
they take back. Each number's ↺ puts it back to what a new one starts with; a muzzle's and an attack's **Reset** do the
same for all of theirs, and **Duplicate** copies one. An attack's **Save** keeps it in **My attacks**, to add to any phase
of any pattern later; they stay in the browser, and **Save as file** writes them to a file to keep or give away
(**Open attacks file** reads one back).

## Playing it

Put the file in the **dodge** folder beside the game's settings:

| System | Folder |
| --- | --- |
| macOS | `~/Library/Application Support/Spelunkomp/ddonpach/dodge` |
| Linux, Steam Deck | `~/.local/share/Spelunkomp/ddonpach/dodge` |
| Windows | `%APPDATA%\Spelunkomp\ddonpach\dodge` |

(With portable mode on, it is in `user/` beside the download instead.) The folder is made, with the examples in it,
the first time Dodge training begins. In the game: **Alternative modes > Dodge training**, set **Fires** to **My
patterns** and **My pattern** to one of them (in the order of the files' names) or All in turn, then **Begin Dodge
training**. The files are read each time the mode begins, so a pattern saved from the editor is there the next time.
A file that can't be read is left out (the game says why in its log).

A pattern with a **life** can be shot: the game's shot and laser hit the emitter as they hit an enemy (a shot does
about 7 a frame, the laser about 38), and the readout shows the life left. Its phases can end below a share of its
life; when the life runs out, it is beaten, counted, and starts again whole.

## The file

```json
{
  "format": "spelunkomp-dodge-1",
  "name": "Sweeping walls", "author": "you",
  "life": 40000,
  "look": {"shape": "square", "size": 48, "colour": "#ffd34a"},
  "move": {"x": 0, "xPeriod": 240, "y": 0, "yPeriod": 180},
  "muzzles": [{"name": "left", "x": -40, "y": 8}, {"name": "orbit", "radius": 24, "turn": 48}],
  "phases": [
    {"name": "walls", "frames": 600, "lifeBelow": 0, "attacks": [
      {"muzzles": [0], "angle": 128, "sweep": 40, "sweepStep": 3, "every": 3, "layers": 2, "speedStep": 6, "kind": 4, "speed": 16}
    ]}
  ]
}
```

Places are in pixels of the game's 240 by 320 picture; the emitter rests 64 pixels down from the top, in the middle.
Angles are of 256: 0 is up the screen, 64 right, 128 down, 192 left. Speeds are the game's: eighths of a pixel a
frame, 1 to 63. A frame is the board's, 57.44 a second.

**The pattern**: `name`, `author`; `life` (0: it can't be shot; up to 1,000,000); `look` (in the editor: a shape, its
size in pixels and colour; in the game the emitter is drawn as the ship carrier for now, and `size` is the box shots
hit); `move`: the emitter sways `x` pixels each side every `xPeriod` frames, and `y` up and down every `yPeriod`.

**Muzzles** (up to 8): where bullets come from, `x` right and `y` down from the emitter's middle; one may circle its
place, `radius` pixels round, `turn` sixteenths of a 256th a frame, from `phase`.

**Phases** (up to 8, in turn, the last followed by the first): `frames` how long it lasts (0: until its life share or
for good), `lifeBelow` it ends when the life left falls below this many percent.

**Attacks** (up to 8 a phase, all of a phase's at once):

| Field | What it does |
| --- | --- |
| `muzzles` | which muzzles fire it (each fires the whole volley) |
| `start`, `every`, `times`, `rest` | first volley at frame `start` of the phase, then one every `every` frames; after `times` volleys (0: no end) a rest of `rest` frames, and a new round |
| `aim` | `none` (the angle as it is), `fine` (the game's aim at the ship, 256 ways) or `coarse` (its 64 ways) |
| `aimFrom`, `aimWhen` | aim from the `muzzle` or the `emitter`'s middle; each `volley`, or once a `round` (the first volley's aim kept) |
| `track` | (aimed) the angle follows the ship, turning at most this much a volley |
| `angle` | added to the aim, or the angle itself when not aimed |
| `spin` | added each volley (`spin` x the volley's number in the round) |
| `sweep`, `sweepStep` | the angle swings `sweep` each side and back, `sweepStep` a volley |
| `random`, `randomStep` | a random turn up to `random` each side, in steps of `randomStep` |
| `ways`, `spread` | a fan of `ways` bullets, `spread` apart |
| `arms` | the fan copied round the circle this many times |
| `layers`, `speedStep` | each bullet fired again at speeds `speedStep` apart |
| `kind`, `speed` | the game's bullet kind (0 to 39 but 13) and its speed |
| `twins` | `none`, `speed` (a second bullet 6 faster), `three` (+5, +10), `pair` (8 each side): the second loop's doubling, as the game's enemies have it |

Kinds 10, 14, 15, 16, 19, 20 and 23 move themselves as the game's do (home in, curve, slow and speed up, stop and
drop) and take an angle of 64; 24 to 27 wait on the emitter for a moment first. A volley fires 256 bullets at most,
and the game holds about 200 at once.

**Expressions.** Any number may instead be a formula, as text: `"12 + n % 3 * 4"`. It may use `n` (the volley in the
round, from 0), `c` (the round), `t` (frames since the phase began), `life` (0 to 100), whole numbers, `+ - * / %`,
brackets, and `min(a, b)`, `max(a, b)`, `abs(a)`, `rnd(a, b)` (a random whole number from a to b) and `tri(x, w)` (a
triangle wave from -w to w and back). Arithmetic is in whole numbers, as the game's. The same pattern fires the same
every time, random numbers too (they come from the frame), so a rewind or a replay sees the same bullets.

## Checks

`tools/dodge/check_custom.sh` runs every example (and any file given) through the game's rules
(runtime/dodge_custom.cpp) and the editor's (tools/dodge/editor/engine.js) for 3000 frames, the same ship path and
shots, and compares every bullet and every frame's phase, life and emitter place: they must be the same.
`SPELUNK_DODGE_DAMAGE_LOG=1` makes the game print the damage the emitter takes each frame.

Patterns made with the editor are their makers' own and can be shared freely; nothing in the editor or the files is
taken from the game.
