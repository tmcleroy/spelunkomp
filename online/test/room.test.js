// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp; from cps2recomp's online/.
// The waiting room's countries: a chosen one is passed on to the others; none, or anything not two letters, is not.

import assert from "node:assert/strict";
import test from "node:test";
import { Room } from "../src/index.js";

test("a chosen country is passed on, in capitals; none or a bad one is not", async () => {
  const room = new Room({ storage: { async get() {}, async put() {}, async setAlarm() {} } }, {});
  const here = async (secret, more) => (await room.fetch(new Request("https://room/here", { method: "POST",
    body: JSON.stringify({ secret: secret.repeat(16), name: secret, games: ["sfa3"], protocol: 10, version: "v", ...more }) }))).json();
  await here("a", { country: "fr" });
  let seen = await here("b", {});
  assert.equal(seen.players[0].country, "FR");
  seen = await here("a", {});
  assert.equal(seen.players[0].country, undefined);
  for (const country of ["FRA", "1x", "<b", 7, null]) {
    await here("b", { country });
    assert.equal((await here("a", {})).players[0].country, undefined, JSON.stringify(country));
  }
});

test("players on another version are told apart, with it; one who blocked or takes no invitations is not", async () => {
  const room = new Room({ storage: { async get() {}, async put() {}, async setAlarm() {} } }, {});
  const here = async (secret, more) => (await room.fetch(new Request("https://room/here", { method: "POST",
    body: JSON.stringify({ secret: secret.repeat(16), name: secret, games: ["sfa3"], protocol: 10, version: "2.2.0", ...more }) }))).json();
  const me = await here("a", {});
  await here("b", {});
  await here("c", { version: "2.1.0", protocol: 9 });
  await here("d", { version: "2.1.0", invitable: false });
  await here("e", { version: "2.1.0", blocked: [me.id] });
  const seen = await here("a", {});
  assert.deepEqual(seen.players.map((p) => [p.name, p.version]), [["b", "2.2.0"]]);
  assert.deepEqual(seen.others.map((p) => [p.name, p.version]), [["c", "2.1.0"]]);
});
