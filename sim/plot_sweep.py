#!/usr/bin/env python3
"""Hardware gain sweep across the predicted stability ceiling.

Prints a per-trace summary (sanity checks: did the flash take? is the ring
period 500 ms?) and writes docs/kmax_boundary_sweep.png.
"""
from collections import Counter
from pathlib import Path

import matplotlib.pyplot as plt

from plot_hw_trace import parse

DOCS = Path(__file__).resolve().parent.parent / "docs"

FILES = [
    ("K_p = 0.04   (32% of K_max) — holds",       "trace_kp004.txt"),
    ("K_p = 0.10   (80%) — holds",                "trace_kp010.txt"),
    ("K_p = 0.1256 (= K_max) — boundary",         "trace_kp0125.txt"),
    ("K_p = 0.15   (120%) — unstable",            "trace_kp0150.txt"),
]


def peaks(rows, above=4):
    """Midpoint of each excursion above `above`, in ms."""
    out, run = [], []
    for r in rows:
        if r["N"] > above:
            run.append(r["t"])
        elif run:
            out.append(run[len(run) // 2]); run = []
    if run:
        out.append(run[len(run) // 2])
    return out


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
        u  = [r["u"] for r in rows]
        cm = [r["cmd"] for r in rows]
        pk = peaks(rows)
        gaps = [pk[i + 1] - pk[i] for i in range(len(pk) - 1)]

        # ---- summary (the "verify" part) --------------------------------
        print(f"{name:16} {len(rows):5} rows {(rows[-1]['t']-t0)/1000:5.1f}s  "
              f"u[{min(u):.3f},{max(u):.3f}]  pace[{min(cm)},{max(cm)}]  "
              f"N={dict(sorted(Counter(r['N'] for r in rows).items()))}")
        print(f"{'':16} excursions={len(pk):3}  "
              f"gaps(ms)={[round(g) for g in gaps[:10]]}")
        if gaps:
            print(f"{'':16} mean gap = {sum(gaps)/len(gaps):.0f} ms "
                  f"-> d = {(sum(gaps)/len(gaps)/10 + 2)/4:.1f}")

        # ---- panel -------------------------------------------------------
        ax.plot(t, [r["N"] for r in rows], lw=0.8)
        ax.axhline(4, color="k", ls="--", lw=0.7)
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