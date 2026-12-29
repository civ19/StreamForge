#!/usr/bin/env python3
"""Compute the closed-loop benchmark table from a UART capture.

Usage:  python benchmark.py trace.txt
Writes benchmarks.csv and prints the markdown for the README.
"""
import sys, csv
from collections import Counter
from plot_hw_trace import parse

R          = 4   # setpoint (bufs)
TS_MS      = 10       # control period
BAND       = 1   # tolerance = 1 buffer (quantisation floor)
STACK_ALLOC = 6144
PKT_SIZE = 256

BOOT_WIN_MS = 10000

def echo_lag(rows, max_lag=16, half_win_ms=600):
    """Best-fit lag (samples) between cmd and seen, using only windows
    around cmd transitions — elsewhere cmd is constant and the fit is flat."""
    trans = [rows[k]["t"] for k in range(1, len(rows))
             if rows[k]["cmd"] != rows[k - 1]["cmd"]]
    if not trans:
        return 0, {}
    seg = [r for r in rows
           if any(t - half_win_ms <= r["t"] <= t + half_win_ms for t in trans)]
    if len(seg) < max_lag * 2:
        return 0, {}

    scores = {}
    for L in range(max_lag):
        m = sum(1 for k in range(L, len(seg)) if seg[k]["seen"] == seg[k - L]["cmd"])
        scores[L] = 100.0 * m / (len(seg) - L)

    lag = max(scores, key=scores.get)
    return lag, scores

def metrics(rows):
    n = len(rows)
    if n > 100 and PKT_SIZE != 256:
        print(f"note: PKT_SIZE={PKT_SIZE}. Did pid_defs.h change?")
    dur_s = (rows[-1]["t"] - rows[0]["t"]) / 1000.0
    N = [r["N"] for r in rows]
    u = [r["u"] for r in rows]
    cmd = [r["cmd"] for r in rows]

    #steady state: last 20 s
    tail = [r for r in rows if r["t"] > rows[-1]["t"] - 20000]
    sse = sum(r["N"] for r in tail) / len(tail) - R

    # settling: from boot only (exclude the disturbance window), and to
    # exactly r — with an integer measurement a ±1 band is trivially met.
    
    last_off = -1
    for i, r in enumerate(rows):
        if r["t"] - rows[0]["t"] >= BOOT_WIN_MS:
            break
        if N[i] != R:
            last_off = i
    settle_s = ((rows[last_off + 1]["t"] - rows[0]["t"]) / 1000.0) if last_off >= 0 else 0.0

    # overshoot during the first 5 s
    head = [r["N"] for r in rows if r["t"] - rows[0]["t"] < 5000]
    overshoot_pct = 100.0 * (max(head) - R) / R

    # disturbance: bursts of |N-R| after the first 10 s
    bursts, run = [], []
    for r in rows:
        if r["t"] - rows[0]["t"] < 10000:
            continue
        if abs(r["N"] - R) > 0:
            run.append(r)
        elif run:
            bursts.append(run); run = []
    if run: bursts.append(run)
    rec = [dict(t_ms=len(b) * TS_MS,
                amp=max(abs(x["N"] - R) for x in b)) for b in bursts]

    #actuator saturation
    sat = sum(1 for x in u if x <= 0.125 or x >= 2.0) + \
          sum(1 for c in cmd if c <= 5 or c >= 80)

    #echo lag: at which L does seen[k] best match cmd[k-L]?
    lag, scores = echo_lag(rows)

    pkts = sum(r["dk"] for r in rows)
    
    return {
        "samples": n,
        "duration_s": round(dur_s, 1),
        "packets": pkts,
        "throughput_pps": round(pkts / dur_s, 1),
        "throughput_Bps": round(pkts / dur_s * PKT_SIZE, 1),
        "N_distribution": dict(sorted(Counter(N).items())),
        "steady_state_error_buf": round(sse, 2),
        "settling_s": round(settle_s, 1),
        "overshoot_pct": round(overshoot_pct, 1),
        "n_disturbances": len(rec),
        "disturbance_recovery_ms": [b["t_ms"] for b in rec],
        "disturbance_amp_buf": [b["amp"] for b in rec],
        "u_min": round(min(u), 3), "u_max": round(max(u), 3),
        "cmd_min": min(cmd), "cmd_max": max(cmd),
        "saturation_samples": sat,
        "echo_lag_samples": lag,
        "echo_lag_ms": lag * TS_MS,
        "echo_match_pct": round(scores.get(lag, 0.0), 1),
        "echo_scores": {k: round(v, 1) for k, v in scores.items()},
    }

if __name__ == "__main__":
    path = sys.argv[1] if len(sys.argv) > 1 else "trace.txt"
    rows = parse(path)
    if not rows:
        sys.exit(f"no rows parsed from {path}")
    m = metrics(rows)

    with open("benchmarks.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["metric", "value"])
        w.writerows(m.items())

    print(f"{m['samples']} samples, {m['duration_s']} s, {m['packets']} packets\n")
    for k, v in m.items():
        print(f"| {k} | {v} |")