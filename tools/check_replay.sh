#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
# The replay files' check (port/main.cpp's ReplayRun): a replay recorded and played again from a new run ends on the
# state the recording ended on. Each game is played to frame SET (as tools/check_tools.sh plays it), then recorded for
# LENGTH frames with the stick moving, and the file played from frame 10 of a run of its own:
#   plain     nothing else on
#   rewind    rewind held for 60 frames in the middle (the recording taken back with the game)
#   ahead     run-ahead 2 (its kept frames not used while recording)
#   seek      plain's, played with right (10 s on), left (10 s back) twice and right again: back through rewind's
#             moments and from its start
#   power-on  recorded from the game's first frame (the board as it is made: a small file)
# Each must end "exactly as recorded", and none be found not as recorded on the way (the check of RAM every second).
#   tools/check_replay.sh ROMS [GAME...]   (BUILDS=build: the folder of each game's build, BUILDS/<id>/<id>)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/check_replay.sh ROMS [GAME...]}
shift
GAMES=${*:-$(for cfg in games/*/game.cfg; do basename "$(dirname "$cfg")"; done)}
SET=${SET:-5000}
LENGTH=${LENGTH:-1000}
BUILDS=${BUILDS:-./build}
STICK=$(awk -v from=$SET -v n=$LENGTH 'BEGIN { f = from; for (i = 0; f < from + n; i++) { k = 1 + (i * 7) % 9; printf " --press %d:%d:%d", f, k, 2 ^ (i % 4); f += k + i % 3 } }')
PLAY="--system 4100:5:0x10 --press 4300:5:0x10 --press 4400:5:0x10 --press 4500:5:0x10 --press 4600:5:0x10 --press 4700:5:0x10 --press 4800:5:0x10 --press 4900:99999:0x11"
fail=0
for g in $GAMES; do
    [ -x $BUILDS/$g/$g ] || { echo "$g: not built"; continue; }
    out=work/$g/replay
    rm -rf $out
    mkdir -p $out
    game() { # log [more...]
        log=$1; shift
        SPELUNK_HIDDEN_WINDOW=1 SPELUNK_REPORT_STATE=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out --mute "$@" > $out/$log.log 2>&1 || true
    }
    played() { # name log [more...]
        name=$1 log=$2; shift 2
        game $log --frames $((10 + frames * 3)) --play-replay 10:$out/$name.bin "$@"
        if grep -q '^replay: ended at frame [0-9]*, exactly as recorded' $out/$log.log && ! grep -q '^replay: not as recorded from' $out/$log.log; then
            echo "$g: $log: ok ($frames frames, $(wc -c < $out/$name.bin | tr -d ' ') bytes)"
        else
            echo "$g: $log: FAIL: $(grep '^replay:' $out/$log.log | tr '\n' ' ') ($out/$log.log)"; fail=1
        fi
    }
    check() { # name from [more...]
        name=$1 from=$2; shift 2
        game $name.record --frames $((from + LENGTH)) $PLAY $STICK --record-replay $from:$out/$name.bin "$@"
        frames=$(sed -n 's/^replay: \([0-9]*\) frames written.*/\1/p' $out/$name.record.log)
        if [ -z "$frames" ]; then
            echo "$g: $name: FAIL: not written ($out/$name.record.log)"; fail=1; return
        fi
        played $name $name
    }
    check plain $SET --features -rewind &
    check rewind $SET --features rewind --press $((SET + LENGTH / 2)):60:0x400 &
    wait
    check ahead $SET --features -rewind,run_ahead=2 &
    check power-on 1 --features -rewind &
    wait
    frames=$(sed -n 's/^replay: \([0-9]*\) frames written.*/\1/p' $out/plain.record.log)
    # (on 10 s, done by 700; back through the moments kept since and the jump's; back past its start; on again)
    played plain seek --press 60:2:0x08 --press 700:2:0x04 --press 800:2:0x04 --press 900:2:0x08
done
exit $fail
