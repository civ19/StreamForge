#!/usr/bin/env python3
"""Parse an ESP-IDF monitor capture and plot the closed-loop trace.

Usage:  python plot_hw_trace.py trace.txt
"""
import sys

try:
    import matplotlib.pyplot as plt
except ImportError:
    sys.exit(f"matplotlib not installed for {sys.executable}\n"
             f"  run:  {sys.executable} -m pip install matplotlib")

def parse(path):
    rows = []
    for line in open(path, errors="ignore"):
        parts = line.strip().split(",")
        if len(parts) != 6:
            continue
        try:
            rows.append({
                "t":    int(parts[0]),
                "N":    int(parts[1]),
                "u":    float(parts[2]),
                "cmd":  int(parts[3]),
                "seen": int(parts[4]),
                "dk":   int(parts[5]),
            })
        except ValueError:
            continue          # header, boot logs, spliced lines
    return rows

def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "trace.txt"
    rows = parse(path)
    if not rows:
        print(f"no rows parsed from {path}")
        return

    t0 = rows[0]["t"]
    t  = [(r["t"] - t0) / 1000.0 for r in rows]     # seconds

    fig, (a1, a2, a3) = plt.subplots(3, 1, sharex=True, figsize=(10, 7))

    a1.plot(t, [r["N"] for r in rows])
    a1.axhline(4.0, color="k", ls="--", lw=0.8, label="setpoint r=4")
    a1.set_ylim(0, 8)
    a1.set_yticks(range(0, 9))
    a1.set_ylabel("N (buffers)")
    a1.legend(); a1.grid(alpha=0.3)

    a2.plot(t, [r["cmd"] for r in rows], label="pace_cmd")
    a2.plot(t, [r["seen"] for r in rows], label="pace_seen", alpha=0.7)
    a2.set_ylabel("pace (ms)"); a2.legend(); a2.grid(alpha=0.3)

    a3.plot(t, [r["u"] for r in rows])
    a3.axhline(0.286, color="k", ls="--", lw=0.8, label="d = 28.6 pkt/s")
    a3.set_ylabel("u (arrivals/tick)"); a3.set_xlabel("time (s)")
    a3.legend(); a3.grid(alpha=0.3)

    plt.tight_layout()
    plt.savefig("hw_trace.png", dpi=120)
    print(f"{len(rows)} rows -> hw_trace.png")


if __name__ == "__main__":
    main()