#!/usr/bin/env python3
"""Closed-form stability ceiling vs measured boundary.

K_max(d) = 2 sin(pi / (2(2d-1))),   P(d) = 4d - 2
"""
import csv
from pathlib import Path

import numpy as np
import matplotlib.pyplot as plt

HERE = Path(__file__).resolve().parent
DOCS = HERE.parent / "docs"


def kmax(d):   return 2.0 * np.sin(np.pi / (2.0 * (2.0 * d - 1.0)))
def period(d): return 4.0 * d - 2.0


def d_from_kmax(K):
    """Invert the closed form: a measured gain limit implies a loop delay."""
    return (np.pi / (2.0 * np.arcsin(K / 2.0)) + 1.0) / 2.0


def main():
    d = np.arange(2, 31)

    with open(DOCS / "kmax_theory.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["d_ticks", "kmax", "period_ticks", "period_ms"])
        for dd in d:
            w.writerow([dd, f"{kmax(dd):.4f}", f"{period(dd):.0f}", f"{period(dd)*10:.0f}"])

    # measured points
    sim = [(3, 0.60, "sim T_d=3 boundary"), (5, None, "sim T_d=5 unstable at 0.5")]
    hw  = [(13, 0.04, "hw operating point")]

    print("inversion check (measured K -> implied d):")
    for K in (0.60, 0.50):
        print(f"  K={K:.2f} -> d = {d_from_kmax(K):.2f}")

    fig, (a1, a2) = plt.subplots(1, 2, figsize=(11, 4))
    a1.plot(d, kmax(d), "C0-", label=r"$K_{max}=2\sin(\pi/(2(2d-1)))$")
    a1.plot([p[0] for p in sim if p[1]], [p[1] for p in sim if p[1]],
            "C3o", label="sim boundary (measured)")
    a1.plot([p[0] for p in hw], [p[1] for p in hw], "C2s", label="hw operating point")
    a1.axvline(13, color="grey", ls=":", lw=0.8)
    a1.set_xlabel("loop delay d (ticks)"); a1.set_ylabel("K_p at boundary")
    a1.legend(); a1.grid(alpha=0.3); a1.set_title("Gain ceiling vs loop delay")

    a2.plot(d, period(d), "C0-", label="P = 4d - 2")
    a2.set_xlabel("loop delay d (ticks)"); a2.set_ylabel("ring period (ticks)")
    a2.legend(); a2.grid(alpha=0.3); a2.set_title("Period at the boundary")

    plt.tight_layout()
    plt.savefig(DOCS / "kmax_theory_vs_empirical.png", dpi=120)
    print(f"wrote {DOCS / 'kmax_theory.csv'} and {DOCS / 'kmax_theory_vs_empirical.png'}")


if __name__ == "__main__":
    main()