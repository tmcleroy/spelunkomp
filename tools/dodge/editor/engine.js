// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
// Dodge training's patterns (docs/DODGE_PATTERNS.md): the rules that say what is fired when, and DoDonPachi's bullets'
// motion and aims, for the editor's preview. runtime/dodge_custom.cpp is the same rules in the game: what one fires
// the other fires (tools/dodge/check_custom.sh compares them). Integer arithmetic only, as the game's.
"use strict";

const Dodge = (() => {
  const FORMAT = "spelunkomp-dodge-1";
  // The board: 320 pixels up the screen ("across", x) by 240 across it ("down", y), in 64ths of a pixel. On the
  // screen (portrait) a point is at (y / 64, 320 - x / 64).
  const BOARD_X = 0x5000, BOARD_Y = 0x3C00;
  // Where the emitter is, at rest: 64 pixels down from the top of the screen, in the middle
  const EMITTER_X = 256 * 64, EMITTER_Y = 120 * 64;

  // ---- The bullets (docs/plans/dodge-boss/bullets.md) ----
  // Each kind's own speed (what the game adds the call's speed to), its size in pixels, colour, and how it moves
  const KINDS = [];
  for (let k = 0; k < 40; k++) KINDS.push({ base: 22, size: 16, colour: "#ff5ab4", motion: "straight" });
  const set = (ks, v) => ks.forEach(k => Object.assign(KINDS[k], v));
  set([10], { base: 16, motion: "homing" });
  set([11, 12], { base: 24 });
  set([13], { base: 0, motion: "orb" });
  set([14], { base: 32, motion: "dip" });
  set([15], { base: 16, size: 32, motion: "curve" });
  set([16], { base: 16, size: 32, motion: "drop" });
  set([17, 18, 28, 37, 38, 39], { size: 32 });
  set([19, 20], { base: 1, size: 32, motion: "speeding" });
  set([23], { base: 1, motion: "homing-speeding" });
  set([24, 25, 26, 27], { motion: "held" });
  set([34, 39], { base: 18 });
  set([1, 6], { colour: "#7fd0ff" });
  set([24, 25, 33, 35, 37, 38, 39], { colour: "#ffd34a" });
  set([19, 20], { colour: "#9dff7a" });
  set([9], { colour: "#c8a0ff" });
  // The kinds that move themselves each frame read their angle as one of 64: they are made by the game's 64-direction
  // routine (the rest by its 256-direction one)
  const SELF_MOVING = new Set([10, 14, 15, 16, 19, 20, 23]);
  // The kinds a pattern may use (13, the orb that bursts, needs a parent of its own: not yet)
  const USABLE = KINDS.map((_, k) => k).filter(k => k !== 13);

  // The game's table: for i of 0..32 (eighths of a quarter turn of 256), 128 x cos and 128 x sin, truncated
  const TABLE = [];
  for (let i = 0; i <= 32; i++) {
    TABLE.push([Math.trunc(128 * Math.cos(2 * Math.PI * i / 256) + 1e-9), Math.trunc(128 * Math.sin(2 * Math.PI * i / 256) + 1e-9)]);
  }
  // A step at speed s (0..63, eighths of a pixel a frame) and angle a (of 256; 0 up the screen, growing clockwise)
  function velocity(s, a) {
    a &= 0xFF;
    let i = a & 63;
    if (i > 32) i = 64 - i;
    const x = (s * TABLE[i][0]) >> 4, y = (s * TABLE[i][1]) >> 4;
    switch (a >> 5) {
      case 0: return [x, y];
      case 1: return [y, x];
      case 2: return [-y, x];
      case 3: return [-x, y];
      case 4: return [-x, -y];
      case 5: return [-y, -x];
      case 6: return [y, -x];
      default: return [x, -y];
    }
  }

  // The game's two aims from (x, y) at (tx, ty): one of 64 directions (as of 256) and one of 256 (059A6A, 059C8C:
  // straight lines between the eight directions, no arctangent)
  const COARSE_ROWS = [[16, 1], [32, -1], [16, -1], [0, 1], [48, -1], [32, 1], [48, 1], [64, -1]];
  function aimCoarse(x, y, tx, ty) {
    let d0 = (x + 0x1800) & 0xFFFF, d1 = (y + 0x1800) & 0xFFFF;
    const d2 = (tx + 0x1800) & 0xFFFF, d3 = (ty + 0x1800) & 0xFFFF;
    let d4 = 0x10;
    if (d1 < d3) { d1 = d3 - d1; d4 = 0; } else d1 -= d3;
    if (d0 < d2) { d0 = d2 - d0; d4 += 8; } else d0 -= d2;
    if (d1 < d0) { d4 += 4; [d0, d1] = [d1, d0]; }
    if (d1 === 0) return 0;
    const ratio = Math.min(15, (Math.floor(16 * d0 / d1) + 1) >> 1);
    const [base, sign] = COARSE_ROWS[d4 >> 2];
    return ((base + sign * ratio) & 63) * 4;
  }
  const FINE_BASE = [64, 128, 64, 0, 192, 128, 192, 0];
  function aimFine(x, y, tx, ty) {
    let d0 = (x + 0x1800) & 0xFFFF, d1 = (y + 0x1800) & 0xFFFF;
    const d2 = (tx + 0x1800) & 0xFFFF, d3 = (ty + 0x1800) & 0xFFFF;
    let d4 = 8;
    if (d1 < d3) { d1 = d3 - d1; d4 = 0; } else d1 -= d3;
    if (d0 < d2) { d0 = d2 - d0; d4 += 4; } else d0 -= d2;
    if (d1 < d0) { d4 += 2; [d0, d1] = [d1, d0]; }
    if (d1 === 0) return 0;
    let q = Math.floor((d0 << 5) / d1);
    const rem = (d0 << 5) - q * d1, half = d1 >> 1;
    if (half < rem) q += 2; else if ((half >> 1) < rem) q += 1;
    const base = FINE_BASE[d4 >> 1];
    return ([0, 6, 10, 12].includes(d4) ? base + q : base - q) & 0xFF;
  }

  // ---- Numbers: a number, or an expression of the volley (n), the round of volleys (c), the frames since the phase
  // began (t) and the emitter's life left (life, 0..100) ----
  function compile(source) {
    if (typeof source === "number") { const v = Math.trunc(source); return () => v; }
    const text = String(source ?? "0");
    const tokens = text.match(/\s*(\d+|[A-Za-z_]\w*|[-+*/%(),])\s*/g);
    if (!tokens || tokens.join("").replace(/\s/g, "") !== text.replace(/\s/g, "")) throw new Error("can't read: " + text);
    const t = tokens.map(s => s.trim());
    let at = 0;
    const FUNCS = { min: 2, max: 2, abs: 1, rnd: 2, tri: 2 };
    const VARS = ["n", "c", "t", "life"];
    function primary() {
      const tok = t[at++];
      if (tok === undefined) throw new Error("ends too soon: " + text);
      if (/^\d+$/.test(tok)) { const v = parseInt(tok, 10); return () => v; }
      if (tok === "(") { const e = sum(); if (t[at++] !== ")") throw new Error("a ( without its ): " + text); return e; }
      if (tok === "-") { const e = primary(); return v => -e(v); }
      if (FUNCS[tok] !== undefined) {
        if (t[at++] !== "(") throw new Error(tok + " needs (: " + text);
        const args = [sum()];
        while (t[at] === ",") { at++; args.push(sum()); }
        if (t[at++] !== ")") throw new Error(tok + " needs ): " + text);
        if (args.length !== FUNCS[tok]) throw new Error(tok + " takes " + FUNCS[tok] + ": " + text);
        const [a, b] = args;
        switch (tok) {
          case "min": return v => Math.min(a(v), b(v));
          case "max": return v => Math.max(a(v), b(v));
          case "abs": return v => Math.abs(a(v));
          case "rnd": return v => { const lo = a(v), hi = b(v); return hi < lo ? lo : lo + (v.random() % (hi - lo + 1)); };
          // tri(x, w): a triangle wave from -w to w and back, a step a unit of x
          default: return v => tri(a(v), b(v));
        }
      }
      if (VARS.includes(tok)) return v => v[tok];
      throw new Error("unknown word " + tok + ": " + text);
    }
    function product() {
      let e = primary();
      while (["*", "/", "%"].includes(t[at])) {
        const op = t[at++], l = e, r = primary();
        e = op === "*" ? v => Math.imul(l(v), r(v)) : op === "/" ? v => { const d = r(v); return d ? Math.trunc(l(v) / d) : 0; }
                       : v => { const d = r(v); return d ? l(v) % d : 0; };
      }
      return e;
    }
    function sum() {
      let e = product();
      while (t[at] === "+" || t[at] === "-") {
        const op = t[at++], l = e, r = product();
        e = op === "+" ? v => (l(v) + r(v)) | 0 : v => (l(v) - r(v)) | 0;
      }
      return e;
    }
    const e = sum();
    if (at !== t.length) throw new Error("left over: " + text);
    return e;
  }
  function tri(x, w) {
    if (w <= 0) return 0;
    const p = ((x % (4 * w)) + 4 * w) % (4 * w);
    return p <= 2 * w ? p - w : 3 * w - p;
  }
  // (the same numbers every time for the same frame, attack and call: a rewind, a replay and the game agree)
  function mix(n) {
    n = (n ^ 61) ^ (n >>> 16);
    n = Math.imul(n, 9);
    n ^= n >>> 4;
    n = Math.imul(n, 0x27D4EB2D);
    return (n ^ (n >>> 15)) >>> 0;
  }

  // ---- A pattern, checked and made ready ----
  const ATTACK_DEFAULTS = {
    muzzles: [0], start: 0, every: 8, times: 0, rest: 0,
    aim: "none", aimFrom: "muzzle", aimWhen: "volley", angle: 128, spin: 0, sweep: 0, sweepStep: 1, track: 0,
    random: 0, randomStep: 1, ways: 1, spread: 8, arms: 1, layers: 1, speedStep: 4,
    kind: 0, speed: 16, twins: "none",
  };
  const NUMBERS = ["start", "every", "times", "rest", "angle", "spin", "sweep", "sweepStep", "track", "random",
                   "randomStep", "ways", "spread", "arms", "layers", "speedStep", "speed"];
  const LIMITS = { phases: 8, attacks: 8, muzzles: 8, volley: 256 };
  function prepare(pattern) {
    if (!pattern || pattern.format !== FORMAT) throw new Error("not a " + FORMAT + " pattern");
    const p = {
      name: String(pattern.name || "Untitled").slice(0, 40), author: String(pattern.author || "").slice(0, 40),
      life: Math.max(0, Math.min(1000000, pattern.life | 0)),
      look: Object.assign({ shape: "circle", size: 32, colour: "#e04040" }, pattern.look || {}),
      move: Object.assign({ x: 0, xPeriod: 240, y: 0, yPeriod: 180 }, pattern.move || {}),
      muzzles: (pattern.muzzles && pattern.muzzles.length ? pattern.muzzles : [{ x: 0, y: 0 }]).slice(0, LIMITS.muzzles)
        .map(m => ({ name: String(m.name || ""), x: m.x | 0, y: m.y | 0, radius: m.radius | 0, turn: m.turn | 0, phase: m.phase | 0 })),
      phases: [],
    };
    for (const k of ["x", "xPeriod", "y", "yPeriod"]) p.move[k] = p.move[k] | 0;
    p.look.size = Math.max(8, Math.min(96, p.look.size | 0));
    const phases = (pattern.phases || []).slice(0, LIMITS.phases);
    if (!phases.length) throw new Error("a pattern needs a phase");
    let attackNumber = 0;
    for (const ph of phases) {
      const phase = { name: String(ph.name || "").slice(0, 24), frames: Math.max(0, ph.frames | 0),
                      lifeBelow: Math.max(0, Math.min(100, ph.lifeBelow | 0)), attacks: [] };
      for (const at of (ph.attacks || []).slice(0, LIMITS.attacks)) {
        const a = Object.assign({}, ATTACK_DEFAULTS, at);
        const ready = { number: attackNumber++, source: a,
                        muzzles: (Array.isArray(a.muzzles) ? a.muzzles : [a.muzzles]).map(m => m | 0).filter(m => m >= 0 && m < p.muzzles.length),
                        aim: ["none", "coarse", "fine"].includes(a.aim) ? a.aim : "none",
                        aimFrom: a.aimFrom === "emitter" ? "emitter" : "muzzle", aimWhen: a.aimWhen === "round" ? "round" : "volley",
                        kind: USABLE.includes(a.kind | 0) ? a.kind | 0 : 0,
                        twins: ["none", "speed", "three", "pair"].includes(a.twins) ? a.twins : "none" };
        if (!ready.muzzles.length) ready.muzzles = [0];
        for (const k of NUMBERS) ready[k] = compile(a[k]);
        phase.attacks.push(ready);
      }
      p.phases.push(phase);
    }
    return p;
  }

  // ---- What is fired: the rules, a frame at a time. `world` gives the emitter's state a home and answers the aims;
  // the game keeps the same numbers in its memory (runtime/dodge_custom.cpp) ----
  function newState(p) {
    return { t: 0, phase: 0, damage: 0, beaten: 0, attacks: p.phases.flatMap(ph => ph.attacks).map(() => ({ next: 0, n: 0, c: 0, track: 0, roundAim: 0 })) };
  }
  function lifeLeft(p, s) {
    return p.life ? Math.max(0, Math.trunc((p.life - Math.min(p.life, s.damage)) * 100 / p.life)) : 100;
  }
  // The emitter's place at frame t of the phase (it sways), and a muzzle's (pixels on the screen from the emitter:
  // right and down; a muzzle may go round the emitter)
  function emitterAt(p, t) {
    const dx = p.move.x && p.move.xPeriod > 0 ? (p.move.x * sin256(Math.trunc(t * 256 / p.move.xPeriod))) >> 7 : 0;
    const dy = p.move.y && p.move.yPeriod > 0 ? (p.move.y * sin256(Math.trunc(t * 256 / p.move.yPeriod))) >> 7 : 0;
    return [EMITTER_X - dy * 64, EMITTER_Y + dx * 64];
  }
  function sin256(a) { // 128 x sin, of 256 (from the bullets' table: a step at speed 16 is 128 x cos up, 128 x sin across)
    return velocity(16, a)[1];
  }
  function muzzleAt(p, m, t, ex, ey) {
    const mz = p.muzzles[m];
    let dx = mz.x, dy = mz.y;
    if (mz.radius) {
      const a = (mz.phase + ((Math.imul(mz.turn, t) / 16) | 0)) | 0; // (turn: 16ths of a 256th a frame)
      const [vx, vy] = velocity(16, a); // (16 x 128 / 16 = 128 x cos, 128 x sin)
      dx += (mz.radius * vy) >> 7;
      dy -= (mz.radius * vx) >> 7;
    }
    return [ex - dy * 64, ey + dx * 64];
  }

  // One frame: the phase goes on, each of its attacks fires what is due through world.fire(x, y, kind, speed, angle)
  // (speed the final 1..63, angle of 256); world.aim(x, y, fine) is the game's aim at the ship
  function step(p, s, world, damage = 0) {
    if (p.life) s.damage = Math.min(p.life, s.damage + Math.max(0, damage | 0));
    const life = lifeLeft(p, s);
    let phase = p.phases[s.phase];
    // (a phase ends when its time is up, or the emitter's life has fallen below its share)
    const timeUp = phase.frames > 0 && s.t >= phase.frames;
    const hurt = phase.lifeBelow > 0 && life < phase.lifeBelow;
    if (timeUp || hurt) {
      s.phase = (s.phase + 1) % p.phases.length;
      s.t = 0;
      for (const a of p.phases[s.phase].attacks) Object.assign(s.attacks[a.number], { next: 0, n: 0, c: 0 });
      phase = p.phases[s.phase];
    }
    if (p.life && s.damage >= p.life) {
      // (beaten: it is whole again, from its first phase)
      s.beaten = Math.min(0xFFFF, s.beaten + 1);
      s.damage = 0;
      s.phase = 0;
      s.t = 0;
      for (const a of s.attacks) Object.assign(a, { next: 0, n: 0, c: 0 });
      phase = p.phases[0];
    }
    const [ex, ey] = emitterAt(p, s.t);
    for (const a of phase.attacks) {
      const st = s.attacks[a.number];
      let calls = 0;
      const v = { n: st.n, c: st.c, t: s.t, life, random: () => mix((s.t * 0x9E3779B1) ^ (a.number << 24) ^ Math.imul(++calls, 0x85EBCA6B)) };
      if (s.t < a.start(v)) continue;
      if (st.next > 0) { st.next--; if (st.next > 0) continue; }
      volley(p, a, st, v, s.t, ex, ey, world);
      const times = a.times(v);
      st.n = (st.n + 1) & 0xFFFF;
      if (times > 0 && st.n >= times) { st.n = 0; st.c = (st.c + 1) & 0xFFFF; st.next = Math.max(1, Math.min(0xFFFF, a.rest(v))); }
      else { v.n = st.n; st.next = Math.max(1, Math.min(0xFFFF, a.every(v))); }
    }
    s.t++;
  }
  function volley(p, a, st, v, t, ex, ey, world) {
    const ways = Math.max(1, Math.min(64, a.ways(v))), arms = Math.max(1, Math.min(32, a.arms(v))), layers = Math.max(1, Math.min(16, a.layers(v)));
    const spread = a.spread(v), speedStep = a.speedStep(v), speed = a.speed(v);
    const randomRange = Math.max(0, a.random(v)), randomStep = Math.max(1, a.randomStep(v));
    let fired = 0;
    for (const m of a.muzzles) {
      const [mx, my] = muzzleAt(p, m, t, ex, ey);
      const [ax, ay] = a.aimFrom === "emitter" ? [ex, ey] : [mx, my];
      // The base angle: the aim (now, or as the round of volleys began; or followed at so much a volley), then the
      // angle, the spin a volley, the sweep, a random turn
      let base = 0;
      if (a.aim !== "none") {
        const now = world.aim(ax, ay, a.aim === "fine");
        const track = a.track(v);
        if (track > 0) {
          if (v.n === 0 && v.c === 0) st.track = now;
          const d = (((now - st.track) & 0xFF) ^ 0x80) - 0x80;
          st.track = (st.track + Math.max(-track, Math.min(track, d))) & 0xFF;
          base = st.track;
        } else if (a.aimWhen === "round") {
          if (v.n === 0) st.roundAim = now;
          base = st.roundAim;
        } else base = now;
      }
      base += a.angle(v) + Math.imul(a.spin(v), v.n) + tri(Math.imul(a.sweepStep(v), v.n), a.sweep(v));
      if (randomRange) {
        const choices = Math.trunc(2 * randomRange / randomStep) + 1;
        base += (v.random() % choices) * randomStep - randomRange;
      }
      for (let arm = 0; arm < arms; arm++) {
        for (let way = 0; way < ways; way++) {
          const off = Math.floor(arm * 256 / arms) + (((2 * way - (ways - 1)) * spread) >> 1);
          for (let layer = 0; layer < layers; layer++) {
            if (fired >= LIMITS.volley) return;
            const sp = Math.max(1, Math.min(63, speed + layer * speedStep));
            const angle = (base + off) & 0xFF;
            const shots = a.twins === "speed" ? [[sp, angle], [sp + 6, angle]]
                        : a.twins === "three" ? [[sp, angle], [sp + 5, angle], [sp + 10, angle]]
                        : a.twins === "pair" ? [[sp, (angle - 8) & 0xFF], [sp, (angle + 8) & 0xFF]] : [[sp, angle]];
            for (const [s2, a2] of shots) { world.fire(mx, my, a.kind, Math.min(63, s2), a2); fired++; }
          }
        }
      }
    }
  }

  // ---- The preview's bullets: as the game moves them (straight kinds exactly; the kinds that move themselves as
  // bullets.md reads their code) ----
  function moveBullet(b, ship) {
    if (b.age++ === 0) return true; // (its first frame: the spawn flash, no move, no hit)
    const k = KINDS[b.kind];
    const toward = () => {
      const want = aimCoarse(b.x, b.y, ship.x, ship.y) >> 2, have = (b.angle >> 2) & 63;
      const d = (((want - have) & 63) ^ 32) - 32;
      if (d) b.angle = (((have + Math.sign(d)) & 63) * 4);
    };
    switch (k.motion) {
      case "homing": if ((b.age & 3) === 0) toward(); break;
      case "homing-speeding": if ((b.age & 3) === 0) toward(); if ((b.age & 7) === 0) b.s += 2; break;
      case "dip": if (b.dipped) b.s++; else if (--b.s <= 2) b.dipped = true; if ((b.age & 1) === 0) toward(); break;
      case "curve": if (b.turned === undefined) b.turned = 0; if ((b.age & 3) === 0 && b.turned < 20) { b.angle = (b.angle + 4) & 0xFF; b.turned++; } break;
      case "speeding": if ((b.age & 3) === 0) b.s++; if (b.age < (b.kind === 19 ? 32 : 64)) b.y -= 0x40; break;
      case "drop":
        if (!b.state) { if (b.s > 4) b.s--; else if (++b.spin > 64) { b.state = 1; b.angle = 128; } }
        else if ((b.age & 1) === 0 && b.s < 32) b.s++;
        break;
      case "held": if (b.age < 10) return true; break;
      default: break;
    }
    const self = SELF_MOVING.has(b.kind);
    const [dx, dy] = self ? velocity(Math.min(63, b.s), (b.angle >> 2) * 4) : b.v;
    b.x += dx;
    b.y += dy;
    return b.x >= 0 && b.x <= BOARD_X && b.y >= 0 && b.y <= BOARD_Y;
  }
  function newBullet(x, y, kind, s, angle) {
    const self = SELF_MOVING.has(kind);
    const a = self ? ((angle >> 2) & 63) * 4 : angle & 0xFF;
    return { x, y, kind, s, angle: a, v: velocity(s, a), age: 0, spin: 0 };
  }
  // The ship's box (in play): 3 pixels below it to 4 above (up the screen), 1 to its left to 3 to its right
  function hits(b, ship) {
    return b.age > 0 && b.x >= ship.x - 0xC0 && b.x <= ship.x + 0x100 && b.y >= ship.y - 0x40 && b.y <= ship.y + 0xC0;
  }

  function blank() {
    return {
      format: FORMAT, name: "New pattern", author: "", life: 0,
      look: { shape: "circle", size: 32, colour: "#e04040" }, move: { x: 0, xPeriod: 240, y: 0, yPeriod: 180 },
      muzzles: [{ name: "middle", x: 0, y: 0 }],
      phases: [{ name: "", frames: 0, lifeBelow: 0, attacks: [Object.assign({}, ATTACK_DEFAULTS, { aim: "fine", angle: 0, ways: 5, spread: 12 })] }],
    };
  }

  return { FORMAT, BOARD_X, BOARD_Y, EMITTER_X, EMITTER_Y, KINDS, USABLE, SELF_MOVING, LIMITS, ATTACK_DEFAULTS, TABLE,
           velocity, aimCoarse, aimFine, compile, tri, mix, prepare, newState, step, lifeLeft, emitterAt, muzzleAt,
           moveBullet, newBullet, hits, blank };
})();

if (typeof module !== "undefined") module.exports = Dodge;
