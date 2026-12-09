#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
# Fits the light timing model's averages (machine/bus_timing.h, Sh3Timing::LiteRun) to the full model: reads the counts
# of SPELUNK_LITE_STATS runs (a line a kind, run length and multiplier instructions: kind n m events full light fullSq)
# and fits the cycles the full model charges beyond the light one's, an event, as a[kind] + b[kind] n + c m by least
# squares over the events. Prints the SPELUNK_LITE_FIT and SPELUNK_LITE_MUL values (256ths), the values for
# bus_timing.h, and how near the light model's total comes to the full one's.
#   tools/litefit.py STATS...
import sys

KINDS = ["access", "branch (other)", "bt/bf", "bt/s bf/s", "delayed"]
NV = 11  # a0..a4, b0..b4, c


def features(k, n, m):
    x = [0.0] * NV
    x[k] = 1.0
    x[5 + k] = float(n)
    x[10] = float(m)
    return x


def solve(A, y):
    n = len(y)
    M = [row[:] + [y[i]] for i, row in enumerate(A)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(M[r][c]))
        if abs(M[p][c]) < 1e-12:
            continue
        M[c], M[p] = M[p], M[c]
        for r in range(n):
            if r != c and M[r][c] != 0.0:
                f = M[r][c] / M[c][c]
                M[r] = [a - f * b for a, b in zip(M[r], M[c])]
    return [M[i][n] / M[i][i] if abs(M[i][i]) > 1e-12 else 0.0 for i in range(n)]


def main():
    rows = {}
    for path in sys.argv[1:]:
        for line in open(path):
            k, n, m, ev, full, light, _sq = (int(x) for x in line.split())
            r = rows.setdefault((k, n, m), [0, 0, 0])
            r[0] += ev
            r[1] += full
            r[2] += light
    A = [[0.0] * NV for _ in range(NV)]
    y = [0.0] * NV
    for (k, n, m), (ev, full, light) in rows.items():
        x = features(k, n, m)
        for i in range(NV):
            if x[i]:
                y[i] += x[i] * (full - light)
                for j in range(NV):
                    A[i][j] += ev * x[i] * x[j]
    sol = solve(A, y)
    q = [round(v * 256) for v in sol]
    tf = tl = tp = 0.0
    for k in range(5):
        keys = [key for key in rows if key[0] == k]
        if not keys:
            continue
        ev = sum(rows[key][0] for key in keys)
        f = sum(rows[key][1] for key in keys)
        l = sum(rows[key][2] for key in keys)
        p = l + sum(rows[(k, n, m)][0] * max(0.0, (q[k] + q[5 + k] * n + q[10] * m) / 256) for (_, n, m) in keys)
        tf, tl, tp = tf + f, tl + l, tp + p
        print(f"{KINDS[k]:16} events {ev:>13,}  full {f:>14,}  light {l:>14,}  a {sol[k]:6.3f} b {sol[5 + k]:6.3f}  "
              f"with fit {p:>14,.0f} ({(p - f) / max(f, 1) * 100:+.2f}%)")
    print(f"multiplier instruction: c {sol[10]:.3f}")
    print(f"{'all':16} {'':20} full {tf:>14,.0f}  light {tl:>14,.0f}  with fit {tp:>14,.0f} "
          f"({(tp - tf) / max(tf, 1) * 100:+.2f}%)")
    print("SPELUNK_LITE_FIT=" + ",".join(f"{q[k]},{q[5 + k]}" for k in range(5)) + f" SPELUNK_LITE_MUL={q[10]}")


if __name__ == "__main__":
    main()
