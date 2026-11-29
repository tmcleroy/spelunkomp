# Run-ahead: Auto (issue #105)

Run-ahead costs processor time, and a machine that can't keep up drops frames. A dropped frame is worse than a
frame of lag. Auto chooses 0, 1 or 2 frames ahead depending on how this machine is keeping up. It goes down a level
as soon as frames start coming in late, and goes back up slowly once the next level fits. PR #106, branch
`auto-run-ahead`.

## Design

- **The row.** Game > Run-ahead offers Off, Auto, then 1 to 4 frames. It is kept by name: ids `off`, `auto`, `1` to
  `4`, with the old numbers `off`, `1` to `4` (runtime/features.cpp).
  - A saved number keeps its meaning: an old `run_ahead = 2` is 2 frames.
  - Auto is written `run_ahead_id = auto` with `run_ahead =` empty, which an older build reads as its default, Off.
  - Internally the value is the choice's place. `spelunk::kRunAheadAuto` (1) and `spelunk::RunAheadFrames()` in
    `port/auto_ahead.h` turn it into frames.
  - `--features run_ahead=N` still means N frames (N is matched as an id first); `run_ahead=auto` is Auto.
  - Online, the row is Share::Off and set to 0 (Off) for a match, whatever it is.
  - The default is still Off.
- **Where the level is chosen.** `port/main.cpp` chooses the level once per frame, at the frame's end, after
  `EndAhead`. It applies from the next frame on.
  - Every reader of the setting reads the level in use instead, through `aheadSet()`. These are `aheadKeepable`,
    `waitAhead`, the run-ahead part of the frame, and the lag readout.
  - A change of level is handled the way a change of the setting in the menu already is. At the next frame the kept
    frames are taken or put back, depending on the controls and the level. Run-ahead only changes what is shown.
- **The measure.**
  - The port's own time per frame, `hostMs`. These are the numbers in game.log's host lines (`port/host_time.h`).
  - It is compared with the board's frame: 16.7 ms on the CV1000, 16.9 on the PGM, 17.4 on Cave's 68000 board.
  - The board's frames are timed separately (`boardTime`): the game's own frame, each `aheadRun`, each
    `AheadFrame`, and the early runs in the wait.
  - That gives two numbers per frame:
    - `boardMs`: the time per board frame, averaged over the board frames run since the last frame's end.
    - `otherMs`: the frame's other work, which is `hostMs` minus the board frames run inside the frame.
  - Frames are counted only while run-ahead may run: not paused, menu closed, full speed, not fast forward, not
    booting, offline.
- **Down at once.** 3 frames over the board's frame within the last 30 frames (half a second) take one level off.
- **Up slowly.** A step up needs all of the following:
  - at least 3 s (180 frames) at the current level;
  - at most 1 frame over in that window;
  - the next level's cost fits within 85% of the board's frame.
- **How the next level's cost is counted.** The cost is counted for a change of the controls, the worst case. On a
  change the board is put back, then the game's frame and every frame ahead are run again: 2 board frames for level 1,
  3 for level 2. The formula is `P95(otherMs) + (level + 2) × P95(boardMs)`, with both 95th percentiles taken over the
  current level's window.
- **Hysteresis and cooldown.**
  - The windows are emptied at every change, so each level is judged only on its own frames.
  - A step up that is taken back within 10 s doubles the wait before the next step up: 3 s, then 6, 12, up to 30 s.
  - A minute at one level with no step down sets the wait back to 3 s.
- **Where the thresholds came from** (the private research notes, spelunkomp-data `research/`):
  - `deck-perf3/FINDINGS.md` §1: Akai Katana's slow frames on a Steam Deck come in long runs. The runs of busy time are
    up to 2.7 s, and the stretches are 64 to 96 frames over in a row. ddpsdoj never runs more than about 40 ms (two
    frames) over. So 3 late frames within 30 means a stretch has begun, not a stray frame.
  - The stray rate:
    - `deck-pace/deck-pace-printed.txt`: ddpsdoj RA0 Full has 10 of 1,497 frames over, about 0.7%. That makes the
      chance of 3 strays in 30 small, about one false step down every 2 minutes or less.
    - Light: 4 to 5% of frames over.
    - A step up allows 1 frame over in its 3 s.
  - The margin: within a minute of play a frame's time spreads 1.6 to 2x between the median and the 95th percentile.
    Examples: akatana RA0 Full is 11.3 ms median and 18.7 p95; ddpsdoj RA0 Full is 7.8 and 12.8. Heavy stretches come on
    within a frame or two. Hence the 95th percentile of 3 s, with 15% of the frame kept spare.
- **Light's clock.**
  - `deck-perf3/FINDINGS.md` §2: with Light, a Deck's amd-pstate-epp drops to 2.4 GHz on any real idle. Full holds
    3.5 GHz.
  - So under Light the measured ms overstate the work by up to about 45%, and Auto would stay low for no reason.
  - With Auto, Light acts as Full. Run-ahead 2 and above already do this.
  - Off is respected: the times read long, and Auto chooses lower levels.
  - The Light/Full default is unchanged.
- **Online.**
  - `port/netplay.cpp` `Shared()`: `run_ahead` is `Share::Off`, so it is set to 0 for the match (`SetFeatureForNow`).
    Auto is set to 0 the same way, and the player's setting comes back after the match.
  - The controller runs only with no net session (`!net`).
  - Rollback does the work online, so there is no desync path.
- **What it says.**
  - The input lag readout shows `RUN-AHEAD AUTO -N`.
  - `SPELUNK_AHEAD_LOG=1` logs each change with its reason.
  - At the end, the program prints one line: frames at each level, how many of those were over the board's frame, and
    the number of changes.
- **Hooks for tests.**
  - `SPELUNK_AHEAD_FORCE_CYCLE=N` steps the level through 0, 2, 1, 0, 1, 2, changing every N frames. That sequence
    covers every possible change.
  - `--state-log FILE` writes each game frame's board frame and state hash. A frame that was run ahead and then taken
    logs the hash it had when it was run.

## Checklist

- [x] `port/auto_ahead.h` controller; `main.cpp` wiring; Light acts as Full with Auto; the lag readout; logging.
- [x] Menu row, its description, the Processor between frames description; es and pt-BR translations.
- [x] Auto moved to right after Off, kept by name (decision 1).
  - `tests/run_ahead_settings_test.cpp` (`run-ahead-settings-test`, in CI) checks it:
    - old files' numbers 0 to 4 read as those frames;
    - every choice written and read back is itself;
    - an older build reads each as it meant, and Auto as Off;
    - `--features run_ahead=0/1/2/auto` give Off, 1 frame, 2 frames, Auto.
  - The forced-cycle check_tools case was re-run with `run_ahead=auto`.
- [x] docs/LAG.md section, docs/FEATURES.md row, CHANGELOG Unreleased. The README's run-ahead line still holds, so it
      is unchanged.
- [x] `tests/auto_ahead_test.cpp` (`auto-ahead-test`), added to CI on Linux, macOS and Windows.
- [x] `tools/check_tools.sh` auto case: forced cycle 7 and 1, the stick moving, compared with RA0 and RA2.
  - Compared: per-frame state hash, sound, end state.
  - Passes on akatana (CV1000), ket (PGM) and ddonpach (68000), each also with REALTIME=1.
- [x] Audio across switches in real time on the Mac (akatana, `SPELUNK_AUDIO_LOG`).
  - Ran dry: none in RA0, RA2, forced Auto or Auto as it runs.
  - Left out: 1, in the first second, in both RA2 and forced Auto.
  - The sound and state logs were identical to RA0.
- [x] check_online on akatana and ddonpach, with the hashes alike:
  - both sides on Auto with faked lag 40:10:2;
  - hosting from the menu with Auto on the host.
- [x] `tools/audit.sh` and `sync-common --check`: ok.
- [x] CI green on PR #106 at 2bf94da (all 4 checks).
- [x] The keep cost at level 0: measured, and no change is needed. The step-up estimate holds.
  - The setup: akatana stage 1 (frame 12000, a headless state as the Deck's), the game program on the M4, the stick
    moving, unpaced (so no early runs: every change is paid at the frame). 1,741 frames at each of run-ahead 0, 1 and 2.
    The script and the debug patch are in spelunkomp-data `research/auto-ra/` (`keepcost.sh`, `dbg.patch`).
  - `hw.NetKeep` costs 0.05 ms at run-ahead 1 and 0.06 at 2, against a 3.6 to 4.0 ms board frame (1 to 2%).
  - The frame's other work is 0.02 to 0.15 ms at its 95th percentile: the picture's encoding is inside the board frame
    (`AfterFrame`).
  - The estimate against what came:
    - 0 → 1: predicted from run-ahead 0, 0.03 + 2 × 5.89 = 11.8 ms. Run-ahead 1's change frames came at 12.1 ms (p95),
      about 3% low, within the 15% margin.
    - 1 → 2: predicted from run-ahead 1, 0.14 + 3 × 6.08 = 18.4 ms. Run-ahead 2's change frames came at 17.6 ms, so the
      estimate is high.
  - The earlier 2.1 against 4.4 ms was different content (the title against play), not the keep.
  - A trap for whoever repeats it: in zsh an unquoted `$STICK` is one word, so `--press` lists must be run from sh, as
    the checks are.
- [x] The Mac memcheck, with Auto on in every run, passes.
  - The command: `MEMCHECK_FEATURES=run_ahead=auto tools/release/memcheck.sh mac`. `MEMCHECK_FEATURES` is new: more
    features for every run.
  - The programs: Release builds of mmpork, ddpsdoj, ddonpach and ket (ddonpach and ket interpreted), in an app
    folder.
  - Peak memory: mmpork 155 MB, ddpsdoj 169, ddonpach 85, ket 153, ddpsdoj with rewind 153.
  - Auto in those runs: at 2 for 93 to 95% of each 2-minute run.
- [x] Deck build: `auto-a71cde9.tar.gz` (commit a71cde9, the code before this doc) and `run-auto.sh`.
  - Tested in an amd64 Ubuntu container: with no steam it exits 2; ONLY_STATES=1 made both states, akatana at frame
    12000 and ddpsdoj at 10601.
- [x] Deck package finished: `STEPS.txt`, `SHA256SUMS` and `README.md` written.
  - The programs are unchanged since a71cde9, so the tarball was not rebuilt.
  - About 17 minutes on the Deck: 4 for the states, then 8 runs of about 95 s.
- [ ] If the Deck package is rebuilt from a commit after the ids came in, change run-auto.sh's `rv=5` to `rv=auto`.
      (5 is a71cde9's Auto; with the ids, 5 is 4 frames.)
- [x] Run on the Deck (the table below). The thresholds were checked against it and kept; the row's Deck advice is
      updated.
- [x] After the reorder: the forced-cycle check_tools case re-run on akatana and ket, with REALTIME=1. It now also
      checks that Auto's runs were Auto (ket: 627 and 4,380 changes). `run-ahead-settings-test` passes.
- [x] CI green at d6a2ac5 (all 4 checks); #106 marked ready (not merged).
- [ ] To resume: the PR body for when it goes ready is spelunkomp-data `research/auto-ra/PR-READY-BODY.md`. The
      temporary debug print for the keep-cost question (per-frame host, in-frame board time, per-board-frame time) is
      `research/auto-ra/dbg.patch`; apply it with `git apply`, and never commit it.
- [ ] Clean up: `build/auto-ra-*` and `build/deps` in the worktree; the scratchpad's `deck/` folder (with its ROM copies)
      is already deleted.
- [ ] After the Deck numbers: revisit the thresholds and the Deck advice in the row's description ("on a Steam Deck
      keep it Off").

## Gate commands

From the worktree, with `work/<id>/gen` copied from spelunkomp-pub for the CV1000 games:

```sh
ROMS=<your ROM folder>
cmake -S . -B build/akatana -G Ninja -DGAME=akatana -DCMAKE_BUILD_TYPE=Release && ninja -j4 -C build/akatana game auto-ahead-test
build/akatana/auto-ahead-test
# the forced level cycle and the hash-log test (per-frame --state-log, --sound-log, end state vs RA0 and fixed RA2)
REALTIME=1 tools/check_tools.sh $ROMS akatana ket ddonpach
# the audio across switches: real time, sound to the device at gain 0
for r in "ra0 0" "ra2 2" "auto7 5 7" "autoreal 5"; do set -- $r
  env ${3:+SPELUNK_AHEAD_FORCE_CYCLE=$3} SPELUNK_AHEAD_LOG=1 SPELUNK_AUDIO_LOG=1 SPELUNK_HIDDEN_WINDOW=1 \
    build/akatana/akatana --roms $ROMS --real-time --frames 5700 <check_tools.sh's PLAY and STICK> \
    --features -practice_point,-rewind,run_ahead=$2 --state-log $1.states --sound-log $1.sound > $1.log 2>&1
done   # then: sum "left out"/"ran dry" in the audio: lines; cmp the .states and .sound files with ra0's
EXTRA="--features run_ahead=auto" FAKE=40:10:2 tools/check_online.sh $ROMS akatana ddonpach
HOSTMENU=1 HOSTEXTRA="--features run_ahead=auto" tools/check_online.sh $ROMS akatana ddonpach
tools/audit.sh && make check
MEMCHECK_FEATURES=run_ahead=auto MEMCHECK_MAC_APP=<an app folder with Contents/MacOS/<id>> MEMCHECK_MAC_ROMS=$ROMS tools/release/memcheck.sh mac
```

## Deck package (spelunkomp-data `research/auto-ra/`)

- **Contents:**
  - `auto-<commit>.tar.gz`: `Spelunkomp/` with akatana and ddpsdoj (the game programs and headless runners), their
    cfgs, `BUILD.txt` and `BUILD.sha256`.
    - Built in `spelunkomp-build-x86_64` with linux.sh's flags, no PGO, unstripped.
    - No ROMs.
  - `run-auto.sh`, `STEPS.txt` and `SHA256SUMS`.
- **What it measures.**
  - Games:
    - akatana from stage 1, frame 12000, where fixed run-ahead drops frames.
    - ddpsdoj from its boss, as the control.
  - Each game gets four runs:
    - run-ahead 0, Light;
    - run-ahead 2, Light (which acts as Full);
    - Auto, Light (which acts as Full);
    - run-ahead 0, Full.
  - Each run is 85 s in real time, windowed, on Vulkan. The shot is held and the stick moves (a direction every 2 to 9
    frames); `INPUT=held` holds the shot alone.
  - Per run it reports:
    - frames over 16.7 ms;
    - the median and p95 from the two host lines (the first minute and the rest);
    - the audio's left out and ran dry counts;
    - the main core's clock;
    - for Auto, its frames at each level (with over 16.7 ms at each) and its changes, each logged with its reason.
  - The output is `out/auto-summary.txt`, plus one log per run.
- **How it runs.**
  - Under its own folder on the Deck (`$T/auto-ra`, run-auto.sh's T), with its own HOME, settings and saves.
  - ROMS defaults to the earlier Deck rounds' ROM folder (run-auto.sh says which).
  - It runs as `systemd-run --user`.
  - The display comes from steam's `/proc/<pid>/environ`. With no display it exits 2 and runs nothing.
  - It holds a background `systemd-inhibit` lock. `SPELUNK_INHIBITED=1` means the caller holds one instead.
  - One windowed copy at a time. Every run must report "gpu: vulkan".
  - The states are made headless on the Deck.
  - About 15 minutes in all.

## Deck results (2026-11-29, a71cde9; spelunkomp-data `research/auto-ra/`: deck-auto-printed.txt, auto-ra-out.tar.gz)

Steam Deck, Game Mode, windowed Vulkan. Each run is 5,100 frames (85 s) from the state, with the shot held and the
stick moved every 2 to 9 frames. Light acts as Full at run-ahead 2 and with Auto. The median and p95 are the first
minute's host line.

| run | frames over 16.7 ms | median / p95 ms | sound left out | Auto |
| --- | --- | --- | --- | --- |
| akatana stage 1, RA0 Light | 586 (11.5%) | 12.5 / 20.1 | 2 | |
| akatana stage 1, RA2 | 1,309 (25.7%) | 12.2 / 38.3 (most 80) | 32 | |
| akatana stage 1, Auto | 274 (5.4%) | 10.7 / 17.9 | 0 | at 0 for all 5,100 frames, 0 changes |
| akatana stage 1, RA0 Full | 278 (5.5%) | 10.7 / 17.8 | 0 | |
| ddpsdoj boss, RA0 Light | 242 (4.7%) | 11.0 / 16.6 | 0 | |
| ddpsdoj boss, RA2 | 1,053 (20.6%) | 8.6 / 28.0 (most 61) | 14 | |
| ddpsdoj boss, Auto | 137 (2.7%) | 8.1 / 13.1 | 0 | 90.1% at 0, 9.9% at 1 (503 frames, 8.4 s), never 2; 4 changes |
| ddpsdoj boss, RA0 Full | 126 (2.5%) | 8.1 / 12.8 | 0 | |

Reading it:
- **Auto matches RA0 Full.** It runs at Full's clock, and on the Deck it seldom has room for a frame ahead. Fixed RA2
  drops a fifth to a quarter of the frames, and its sound with them.
- **akatana:** a board frame's 95th percentile is over 7.1 ms (half of 85% of the frame), so Auto never steps up.
  This is right: the run's p95 is 17.9 ms at 0.
- **ddpsdoj, the four changes:**
  - Frame 2866: 0 → 1, predicted 0.1 + 2 × 7.0 = 14.1 ms against a limit of 14.2 (at the margin's edge). Taken back
    63 frames later on 3 late frames. As a step up taken back within 10 s, it doubled the wait to 6 s.
  - Frame 3767: 0 → 1 again, predicted 13.7 ms. Held 440 frames (7.3 s), then taken back. The wait doubled again, to
    12 s.
  - At 1, frames came in late at the same rate as at 0: 14 of 503 (2.8%) against 123 of 4,597 (2.7%). No cluster of
    late frames beyond the 3 that each step down needs. No flapping: 4 changes in 85 s, with the waits doubling.
  - Decision: the thresholds stay. The data does not clearly call for a change. The marginal first step was taken back
    within a second at a cost of 3 late frames, which is the design.
- The row's Deck advice now says so.

## Decided (the user, 2026-11-29)

1. Auto goes right after Off on the Run-ahead row, kept by name so saved settings, older builds and online read it
   right. Done; `tests/run_ahead_settings_test.cpp` checks it.
2. With Auto, Light acts as Full: keep it. Another PR changes Processor between frames' default to Full; #106 leaves
   keep_awake's default alone.
3. The row's Deck advice is updated from the Deck numbers: "on a Steam Deck 2 frames drops frames and sound, and Auto
   mostly stays at 0" (es, pt-BR too). Done.
4. Auto stays capped at 2 on every board.

## Known gap

- Issue #108: in the game program, akatana's scripted Start never gets into play from the title (on main too). So
  check_tools' akatana runs stay at the title, and its auto case is exercised in play only on ket and ddonpach. The
  akatana gameplay measurements used a headless state (frame 12000) instead.
