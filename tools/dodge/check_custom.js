// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
// tools/dodge/check_custom.sh's editor side: engine.js run as check_custom.cpp runs the game's (the same ship path,
// the same shots), printing the same lines.   node check_custom.js PATTERN.json FRAMES
"use strict";
const D = require("./editor/engine.js");
const p = D.prepare(JSON.parse(require("fs").readFileSync(process.argv[2], "utf8")));
const frames = parseInt(process.argv[3], 10);
const s = D.newState(p);
let frame = 0;
const ship = t => [1500 + (t * 37) % 7000, 1000 + (t * 53) % 13000];
const out = [];
const world = {
  fire: (x, y, kind, speed, angle) => out.push(`${frame} fire ${x} ${y} ${kind} ${speed} ${angle}`),
  aim: (x, y, fine) => { const [sx, sy] = ship(frame); return fine ? D.aimFine(x, y, sx, sy) : D.aimCoarse(x, y, sx, sy); },
};
for (frame = 0; frame < frames; frame++) {
  D.step(p, s, world, frame % 7 === 0 ? 260 : 0);
  const [ex, ey] = D.emitterAt(p, s.t);
  out.push(`${frame} state phase ${s.phase} life ${D.lifeLeft(p, s)} beaten ${s.beaten} emitter ${ex} ${ey}`);
}
process.stdout.write(out.join("\n") + "\n");
