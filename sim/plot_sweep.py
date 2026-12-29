#!/usr/bin/env python3
"""Hardware gain sweep across the predicted stability ceiling.

Prints a per-trace summary (did the flash take? is there a ring? what period?)
and writes docs/kmax_boundary_sweep.png.
"""
from collections import Counter
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

from plot_hw_trace import parse

DOCS = Path(__file__).resolve().parent.parent / "docs"

FILES = [
    ("K_p = 0.04   (32% of K_max) — holds",        "trace_kp004.txt"),
    ("K_p = 0.10   (80%) — sustained limit cycle", "trace_kp010.txt"),
    ("K_p = 0.1256 (= K_max) — limit cycle",       "trace_kp0125.txt"),
    ("K_p = 0.15   (120%) — limit cycle + clipping", "trace_kp0150.txt"),
]

R        = 4
TS_MS    = 10
POOL     = 8
PRIME    = 2
U_MIN    = 0.125      # arrivals/tick at PACE_SLOWEST_MS = 80
U_MAX    = 2.0


def ring_period(rows, max_lag=150):
    """Autocorrelation of the occupancy error. Returns the top peaks as
    (lag_ticks, lag_ms, correlation). Robust for a quantised signal where
    individual peaks are indistinguishable from the 34 ms transaction dither.
    """
    x = np.array([r["N"] for r in rows], float) - R
    if x.std() < 1e-9:
        return []
    x -= x.mean()
    ac = np.correlate(x, x, "full")[len(x) - 1:]
    ac /= ac[0]

    cand = [i for i in range(5, min(len(ac) - 1, max_lag))
            if ac[i] > ac[i - 1] and ac[i] > ac[i + 1]]
    top = sorted(cand, key=lambda i: -ac[i])[:3]
    return [(p, p * TS_MS, float(ac[p])) for p in top]


def main():
    fig, axes = plt.subplots(len(FILES), 1, figsize=(10, 9))

    for ax, (label, name) in zip(axes, FILES):
        path = DOCS / name
        if not path.exists():
            ax.set_title(f"{label}  —  MISSING {name}", fontsize=9)
            print(f"{name:16} MISSING")
            continue

        rows = parse(str(path))
        if not rows:
            ax.set_title(f"{label}  —  no rows", fontsize=9)
            print(f"{name:16} no rows")
            continue

        t0 = rows[0]["t"]
        t  = [(r["t"] - t0) / 1000.0 for r in rows]
        N  = [r["N"]   for r in rows]
        u  = [r["u"]   for r in rows]
        cm = [r["cmd"] for r in rows]

        off  = 100.0 * sum(1 for n in N if n != R) / len(N)
        clip = sum(1 for c in cm if c in (5, 80))
        pk   = ring_period(rows)

        # ---- console summary -------------------------------------------
        print(f"{name:16} {len(rows):5} rows {(rows[-1]['t']-t0)/1000:5.1f}s  "
              f"u[{min(u):.3f},{max(u):.3f}]  pace[{min(cm)},{max(cm)}]  "
              f"off-setpoint {off:4.1f}%  clip={clip}")
        print(f"{'':16} N={dict(sorted(Counter(N).items()))}")
        if pk:
            print(f"{'':16} autocorr peaks: "
                  + ", ".join(f"{ms} ms (ac={a:.2f})" for _, ms, a in pk))
            p_ms = pk[0][1]
            print(f"{'':16} -> P = {p_ms/TS_MS:.0f} ticks, "
                  f"d = (P+2)/4 = {(p_ms/TS_MS + 2)/4:.1f}")

        # ---- panel ------------------------------------------------------
        ax.plot(t, N, lw=0.8)
        ax.axhline(R,     color="k",    ls="--", lw=0.7)   # setpoint
        ax.axhline(PRIME, color="grey", ls=":",  lw=0.7)   # floor
        ax.axhline(POOL,  color="grey", ls=":",  lw=0.7)   # ceiling
        ax.set_ylim(-0.5, 9)
        ax.set_ylabel("N")
        ax.set_title(label, fontsize=9)
        ax.grid(alpha=0.3)

    axes[-1].set_xlabel("time (s)")
    plt.tight_layout()
    out = DOCS / "kmax_boundary_sweep.png"
    plt.savefig(out, dpi=120)
    print(f"\nwrote {out}")


if __name__ == "__main__":
    main()