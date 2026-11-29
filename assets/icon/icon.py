#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
#
# The Spelunkomp icon, written as icon.svg: a bare circuit board (green, no shell), seen from above at an isometric
# angle, its chips standing on it, gold edge-connector fingers along its front, and a blank label carrying a C in the
# in-game menu's own 5x7 dot font. Drawn from scratch: no maker's logo, lettering or label art.
#
#   python3 assets/icon/icon.py && recomp-common/tools/make_icons.sh assets/icon/icon.svg assets/icon android/app/src/main/res
#
# The design language every port's icon follows: recomp-common/docs/ICONS.md (cps2recomp's assets/icon/icon.py is the
# first). The SVG has only plain shapes (each detail put on its face here, through the face's affine map), as
# make_icons.sh's renderer needs.
import os

DOWN = 90  # (the art a little low of centre)


def face(a, b, c, d, e, f):
    """The affine map of a face: (x, y) in 0..1000 on it to the tile's points."""
    return lambda x, y: (a * x + c * y + e, b * x + d * y + f + DOWN)


def quad(on, x, y, w, h, fill, extra=''):
    pts = [on(x, y), on(x + w, y), on(x + w, y + h), on(x, y + h)]
    return '<polygon points="%s" fill="%s"%s/>' % (' '.join('%.1f,%.1f' % p for p in pts), fill, extra)


def poly(pts, fill):
    return '<polygon points="%s" fill="%s"/>' % (' '.join('%d,%d' % (x, y + DOWN) for x, y in pts), fill)


def lift(on, h):
    """The same face, h higher up the tile."""
    return lambda x, y: (on(x, y)[0], on(x, y)[1] - h)


def chip(on, x, y, w, d, h, top, left, right):
    """A box standing on a top face: its two front faces, then its top."""
    up = lift(on, h)
    p, q, r = on(x, y), on(x + w, y), on(x + w, y + d)
    pu, qu, ru = up(x, y), up(x + w, y), up(x + w, y + d)
    shape = lambda pts, fill: '<polygon points="%s" fill="%s"/>' % (' '.join('%.1f,%.1f' % t for t in pts), fill)
    return [shape([p, q, qu, pu], left), shape([q, r, ru, qu], right), quad(up, x, y, w, d, top)]


out = ['<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">',
       '<!-- Made by icon.py: edit that, not this. -->',
       '<rect width="1024" height="1024" rx="224" fill="#0d1016"/>']
# The board: its top, its left and right edges (a board, not a shell: 60 deep), the fingers along its left edge
out.append(poly([(512, 220), (832, 380), (512, 540), (192, 380)], '#4cb26e'))
out.append(poly([(192, 380), (512, 540), (512, 600), (192, 440)], '#2e8a50'))
out.append(poly([(512, 540), (832, 380), (832, 440), (512, 600)], '#236b3e'))
top = face(0.32, 0.16, 0.32, -0.16, 192, 380)
left = face(0.32, 0.16, 0, 0.06, 192, 380)
out += [quad(left, 90 + 64 * i, 220, 36, 560, '#d9b45a') for i in range(13)]
# The chips: black, a big one at the back left and two small ones at the back right
for x, y, w, d in ((70, 560, 260, 340), (420, 760, 130, 150), (600, 760, 130, 150)):
    out += chip(top, x, y, w, d, 60, '#3a3f4b', '#23262e', '#191b21')
# The label at the front, and on it the dot font's C as text lies on a box's top: its columns along the edge running
# up to the right, its rows down the one running down to the right; dots 60 on a 70 grid
out.append(quad(top, 380, 60, 560, 560, '#e8ecf2'))
C = [0x3E, 0x41, 0x41, 0x41, 0x22]  # (src/text.h's kFont['C']: a column a byte, bit 0 on top)
for col, bits in enumerate(C):
    for row in range(7):
        if bits >> row & 1:
            out.append(quad(top, 380 + 35 + 70 * row, 60 + 105 + 70 * col, 60, 60, '#0d1016'))
out.append('</svg>')

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icon.svg'), 'w', newline='\n') as f:
    f.write('\n'.join(out) + '\n')
