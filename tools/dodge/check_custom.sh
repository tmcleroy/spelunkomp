#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
# The pattern editor's preview and Dodge training fire the same: every example pattern (and any files given) run for
# 3000 frames by runtime/dodge_custom.cpp and by tools/dodge/editor/engine.js, the same ship path and shots, and
# every bullet and every frame's phase, life and emitter place compared.   tools/dodge/check_custom.sh [PATTERN.json...]
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/dodge-check.$$
mkdir -p $OUT
# (the examples a new dodge folder is given are not needed here)
echo 'static const std::pair<const char *, const char *> kExamples[] = {{"", ""}};' > $OUT/dodge_examples.inc
c++ -std=c++20 -O1 -Wall -Wextra -I$OUT -o $OUT/check tools/dodge/check_custom.cpp runtime/dodge_custom.cpp
[ $# -gt 0 ] || set -- tools/dodge/examples/*.json
failed=0
for f in "$@"; do
    $OUT/check "$f" 3000 > $OUT/game.txt
    node tools/dodge/check_custom.js "$f" 3000 > $OUT/editor.txt
    bullets=$(grep -c fire $OUT/game.txt || true)
    if cmp -s $OUT/game.txt $OUT/editor.txt; then
        echo "same: $f ($bullets bullets)"
    else
        echo "DIFFERENT: $f"; diff $OUT/game.txt $OUT/editor.txt | head -6; failed=1
    fi
done
rm -rf $OUT
exit $failed
