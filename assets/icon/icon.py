#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of Spelunkomp.
#
# The Spelunkomp icon, written as icon.svg: a bullet pattern, eight arms of long bullets curling out of a round one,
# pink and blue by turns. Drawn from scratch: no maker's logo or lettering, nothing from a game.
#
#   python3 assets/icon/icon.py && <recomp-common>/tools/make_icons.sh assets/icon/icon.svg assets/icon android/app/src/main/res
#
# The tile and its colours follow recomp-common's docs/ICONS.md. The SVG has only plain polygons (no transform=), as
# make_icons.sh's renderer needs; the tile, the only shape with rx="224", is what make_icons.sh leaves out of icon_png.h.
import math
import os

PINK = ('#ff3f8e', '#ffa6cb')  # (a bullet's rim, its inner colour; a round one has a white core as well)
BLUE = ('#3d8fe0', '#a9dcff')
SPAN, CY = 640, 528  # (the art's size and its centre: the middle of the tile, a little low)


def ellipse(x, y, a, b, turn, n=32):
    c, s = math.cos(turn), math.sin(turn)
    return [(x + a * math.cos(t) * c - b * math.sin(t) * s, y + a * math.cos(t) * s + b * math.sin(t) * c)
            for t in (2 * math.pi * k / n for k in range(n))]


shapes = []
# The arms: five long bullets each, all one size, pointing along their curl
for arm in range(8):
    for i in range(5):
        at = arm * 2 * math.pi / 8 + i * 0.28
        r = 90 + i * 62
        x, y, turn = r * math.cos(at), r * math.sin(at), at + math.pi / 2 * 0.55
        rim, inner = BLUE if arm % 2 else PINK
        shapes += [(ellipse(x, y, 37.4, 22, turn), rim), (ellipse(x, y, 25.3, 12.1, turn), inner)]
# The round bullet they come out of
shapes += [(ellipse(0, 0, 40, 40, 0), PINK[0]), (ellipse(0, 0, 24.8, 24.8, 0), PINK[1]),
           (ellipse(0, 0, 13.6, 13.6, 0), '#ffffff')]

xs = [x for pts, _ in shapes for x, _ in pts]
ys = [y for pts, _ in shapes for _, y in pts]
scale = SPAN / max(max(xs) - min(xs), max(ys) - min(ys))
mx, my = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
out = ['<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">',
       '<!-- Made by icon.py: edit that, not this. -->',
       '<rect width="1024" height="1024" rx="224" fill="#0d1016"/>']
for pts, fill in shapes:
    out.append('<polygon points="%s" fill="%s"/>' % (
        ' '.join('%.1f,%.1f' % (512 + (x - mx) * scale, CY + (y - my) * scale) for x, y in pts), fill))
out.append('</svg>')

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icon.svg'), 'w') as f:
    f.write('\n'.join(out) + '\n')
