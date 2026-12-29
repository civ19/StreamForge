#!/usr/bin/env python3
"""Compute the closed-loop benchmark table from a UART capture.

Usage:  python benchmark.py trace.txt
Writes benchmarks.csv and prints the markdown for the README.

Trace format (from pid_control_task):
    t_ms,N,u,pace_cmd,pace_seen,delta_d      <- CSV rows, 6 fields
    #stats,rec,valid,seq,magic,crc,timeout   <- every 10 s
    #heap,<bytes>                            <- every 10 s
    #hwm,<bytes>                             <- every 10 s (older builds: 1 s)
"""
import sys, csv
from collections import Counter
from plot_hw_trace import parse

R           = 4      # setpoint (buffers)
TS_MS       = 10     # control period
PKT_SIZE    = 256    # keep in sync with shared/pid/pid_defs.h
STACK_ALLOC = 6144
BOOT_WIN_MS = 5000   # settling window; must exclude the 10 s log burst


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


def stats_windows(path):
    """Count CSV rows between consecutive #stats lines.

    Each #stats line is emitted every 1000 ticks, so the counts should all be
    1000. A 999 means the control task lost a tick in that window — a far more
    robust integrity check than looking for a timestamp gap, because vTaskDelayUntil
    catches up so a dropped tick shows as an 11 ms step, not a 20 ms hole.
    """
    counts, n = [], 0
    with open(path, errors="ignore") as f:
        for line in f:
            if line.startswith("#stats"):
                counts.append(n)
                n = 0
            elif line[:1].isdigit() and line.count(",") == 5:
                n += 1
    return counts


def metrics(rows):
    n = len(rows)
    dur_s = (rows[-1]["t"] - rows[0]["t"]) / 1000.0
    N   = [r["N"]   for r in rows]
    u   = [r["u"]   for r in rows]
    cmd = [r["cmd"] for r in rows]

    # steady state: last 20 s
    tail = [r for r in rows if r["t"] > rows[-1]["t"] - 20000]
    sse  = sum(r["N"] for r in tail) / len(tail) - R

    # settling: from boot only, to exactly r.
    # A +-1 band is trivially satisfied by the quantisation floor, so use exact
    # equality; the boot window keeps post-boot disturbances out of the number.
    last_off = -1
    for i, r in enumerate(rows):
        if r["t"] - rows[0]["t"] >= BOOT_WIN_MS:
            break
        if N[i] != R:
            last_off = i

    if last_off < 0:
        settle_s = 0.0
    elif last_off + 1 >= len(rows) or rows[last_off + 1]["t"] - rows[0]["t"] >= BOOT_WIN_MS - 100:
        settle_s = float("nan")  # ring outran the window, maybe raise BOOT_WIN_MS
    else:
        settle_s = (rows[last_off + 1]["t"] - rows[0]["t"]) / 1000.0

    # overshoot during the boot transient
    head = [r["N"] for r in rows if r["t"] - rows[0]["t"] < BOOT_WIN_MS]
    overshoot_pct = 100.0 * (max(head) - R) / R

    # disturbances after boot: bursts of N != r
    bursts, run = [], []
    for r in rows:
        if r["t"] - rows[0]["t"] < 10000:
            continue
        if abs(r["N"] - R) > 0:
            run.append(r)
        elif run:
            bursts.append(run); run = []
    if run:
        bursts.append(run)
    rec = [dict(t_ms=len(b) * TS_MS,
                amp=max(abs(x["N"] - R) for x in b)) for b in bursts]

    # actuator saturation: u or the pace byte at a rail
    sat = sum(1 for x in u if x <= 0.125 or x >= 2.0) + \
          sum(1 for c in cmd if c <= 5 or c >= 80)

    # command path latency: echo lag fit around cmd transitions
    lag, scores = echo_lag(rows)

    pkts = sum(r["dk"] for r in rows)

    return {
        "samples": n,
        "duration_s": round(dur_s, 1),
        "sample_rate_hz": round(n / dur_s, 2),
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
    m["stat_windows"] = stats_windows(path)   # [1000, 1000, ...]; a 999 = lost tick

    with open("benchmarks.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["metric", "value"])
        w.writerows(m.items())

    print(f"{m['samples']} samples, {m['duration_s']} s, {m['packets']} packets\n")
    for k, v in m.items():
        print(f"| {k} | {v} |")