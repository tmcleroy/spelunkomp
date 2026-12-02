#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
"""The input overlay of pdp80's board videos read frame by frame (docs/BOARD-VIDEO.md, "pdp80's boards").

pdp80's 720p60 videos show his JAMMA input capture beside the game, at the bottom left: a stick (a green ball that
sits in one of 3 places on each axis) and four buttons that turn yellow while held. This reads both in each video
frame, and measures how far the overlay runs behind the ship that route.py track found.

    overlay.py read VIDEO OUT.npz [--layout stick|pad] [--box X,Y,W,H] [--from S] [--to S]
        each frame: the ball's centre (cx, cy; NaN when not found; with --layout pad, the cross's -1/0/1 across and
        down) and the four buttons (btn, True = held)
    overlay.py show OUT.npz [--from S] [--to S]
        the stick's three places per axis and each button's share of frames held
    overlay.py lag OUT.npz TRACK.npz [--max K]
        the overlay's stick against the ship's movement: the cross-correlation of the two (per axis) at each shift
        (overlay frame - ship frame; positive = the overlay shows it later), and each stick change against the
        nearest change in the ship's direction (negative = the ship changed first)

Buttons on pdp80's Mushihimesama: 0 = A (shot, the laser while held: the ship flies 2 board pixels a frame, 3
without), 1 = B (bomb), 2 = C (full auto), 3 = never pressed. Needs numpy and ffmpeg.
"""
import argparse
import subprocess
import sys

import numpy as np

# Button centres and the stick's search area, in the overlay box (pdp80's 1280x720 layout).
BUTTONS = [(180, 47), (220, 29), (265, 31), (170, 96)]
STICK_W = 150
# The other layout (his Muchi Muchi Pork video): a cross of four direction cells and four buttons, each lit red while
# held, in the box 0,490,370,180.
PAD_DIRS = [(85, 30), (38, 88), (133, 88), (85, 145)]  # up, left, right, down
PAD_BUTTONS = [(226, 88), (273, 88), (320, 88), (226, 145)]


def read(a):
    if a.box is None:
        a.box = [0, 575, 300, 140] if a.layout == 'stick' else [0, 490, 370, 180]
    x0, y0, w, h = a.box
    cmd = ['ffmpeg', '-v', 'error']
    if a.start is not None:
        cmd += ['-ss', str(a.start)]
    cmd += ['-i', a.video]
    if a.end is not None:
        cmd += ['-t', str(a.end - (a.start or 0))]
    cmd += ['-vf', 'crop=%d:%d:%d:%d' % (w, h, x0, y0), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-']
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE)
    yy, xx = np.mgrid[0:h, 0:STICK_W]
    cx, cy, btn = [], [], []
    size = w * h * 3
    while True:
        b = p.stdout.read(size)
        if len(b) < size:
            break
        f = np.frombuffer(b, np.uint8).reshape(h, w, 3).astype(np.int16)
        if a.layout == 'pad':
            lit = [bool((lambda c: c[:, :, 0].mean() > 180 and c[:, :, 1].mean() < 90)(f[y - 6:y + 6, x - 6:x + 6]))
                   for x, y in PAD_DIRS + PAD_BUTTONS]
            up, left, right, down = lit[:4]
            cx.append(float(right) - float(left))
            cy.append(float(down) - float(up))
            btn.append(lit[4:])
            continue
        s = f[:, :STICK_W]
        ball = (s[:, :, 1] > 150) & (s[:, :, 0] < 170) & (s[:, :, 2] < 170)
        if ball.sum() > 50:
            cx.append(xx[ball].mean())
            cy.append(yy[ball].mean())
        else:
            cx.append(np.nan)
            cy.append(np.nan)
        # A held button is yellow: high red where a free one is grey-blue.
        btn.append([f[y - 5:y + 5, x - 5:x + 5, 0].mean() > 140 for x, y in BUTTONS])
    p.wait()
    t = (a.start or 0) + np.arange(len(cx)) / 60.0
    np.savez_compressed(a.out, t=t, cx=np.array(cx), cy=np.array(cy), btn=np.array(btn, bool))
    print('%d frames' % len(cx))


def window(z, start, end):
    t = z['t'] if 't' in z else np.arange(len(z['cx'])) / 60.0
    m = np.ones(len(t), bool)
    if start is not None:
        m &= t >= start
    if end is not None:
        m &= t < end
    return m


def places(v):
    """The stick's place on one axis: -1, 0, 1 by the ball's centre (three clusters)."""
    ok = ~np.isnan(v)
    if np.isin(v[ok], (-1, 0, 1)).all():  # the pad layout: already places
        return np.where(ok, v, 0).astype(int)
    lo, hi = np.nanpercentile(v, [2, 98])
    mid = (lo + hi) / 2
    third = (hi - lo) / 3
    out = np.zeros(len(v), int)
    out[ok & (v < mid - third / 2)] = -1
    out[ok & (v > mid + third / 2)] = 1
    return out


def show(a):
    z = np.load(a.npz)
    m = window(z, a.start, a.end)
    for name, v in (('across', z['cx'][m]), ('up/down', z['cy'][m])):
        p = places(v)
        print('%-8s %s' % (name, '  '.join('%+d: %4.1f%%' % (k, 100 * np.mean(p == k)) for k in (-1, 0, 1))))
    b = z['btn'][m]
    print('buttons held: ' + '  '.join('%d: %4.1f%%' % (i, 100 * b[:, i].mean()) for i in range(b.shape[1])))


def lag(a):
    z = np.load(a.npz)
    tr = np.load(a.track)
    t0 = tr['t'][0]
    zt = z['t'] if 't' in z else np.arange(len(z['cx'])) / 60.0
    i0 = int(round((t0 - zt[0]) * 60))
    n = len(tr['t'])
    if i0 < 0 or i0 + n > len(zt):
        sys.exit('the track is not inside the overlay read')
    ok = tr['score'] > 0
    for axis, sv, pv in (('across', z['cx'], tr['x']), ('up/down', z['cy'], tr['y'])):
        stick = places(sv[i0:i0 + n]).astype(float)
        move = np.sign(np.diff(pv.astype(float), prepend=pv[0]))
        move[~ok] = 0
        sm = stick - stick.mean()
        best = None
        rows = []
        for k in range(-a.max, a.max + 1):
            # overlay frame i + k against ship frame i
            if k >= 0:
                x, y = sm[k:], move[:n - k]
            else:
                x, y = sm[:n + k], move[-k:]
            c = np.corrcoef(x, y)[0, 1]
            rows.append((k, c))
            if best is None or abs(c) > abs(best[1]):
                best = (k, c)
        print('%s: correlation by shift (overlay frame - ship frame): %s' %
              (axis, ' '.join('%+d:%.2f' % r for r in rows)))
        print('  best %+d (%.2f)' % best)
        # stick onsets against the nearest change in the ship's direction
        on = np.nonzero(np.diff(stick) != 0)[0] + 1
        mv = np.nonzero(np.diff(move) != 0)[0] + 1
        if len(mv):
            d = [int(mv[np.argmin(abs(mv - i))] - i) for i in on]
            d = [v for v in d if abs(v) <= a.max]
            vals, cnt = np.unique(d, return_counts=True)
            print('  %d stick changes; ship changes at: %s' %
                  (len(on), ' '.join('%+d:%d' % vc for vc in zip(vals, cnt))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    r = sub.add_parser('read')
    r.add_argument('video')
    r.add_argument('out')
    r.add_argument('--layout', choices=['stick', 'pad'], default='stick',
                   help='stick: the green ball and yellow buttons (Mushihimesama); pad: the red cross (Muchi Muchi Pork)')
    r.add_argument('--box', type=lambda v: [int(x) for x in v.split(',')],
                   help='x,y,w,h of the overlay (default: the layout\'s place in pdp80\'s 1280x720 videos)')
    r.add_argument('--from', dest='start', type=float)
    r.add_argument('--to', dest='end', type=float)
    s = sub.add_parser('show')
    s.add_argument('npz')
    s.add_argument('--from', dest='start', type=float)
    s.add_argument('--to', dest='end', type=float)
    g = sub.add_parser('lag')
    g.add_argument('npz')
    g.add_argument('track')
    g.add_argument('--max', type=int, default=6)
    a = ap.parse_args()
    {'read': read, 'show': show, 'lag': lag}[a.cmd](a)


if __name__ == '__main__':
    main()
