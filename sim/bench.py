#!/usr/bin/env python3
from plant import BufferPlant
from pid import PidController
from pid import VelocityPidController

import matplotlib.pyplot as plt
from matplotlib.ticker import MultipleLocator


def dump_trace(path="../test_app/main/trace_pid.h",
               K_p=0.3, K_i=0.05, u_prev=1.0, u_max=4.0, r=4.0, ticks=60):
    p = BufferPlant(C=8, N0=4, T_d=2, d=1.0, u0=1.0)
    c = VelocityPidController(r=r, K_p=K_p, K_i=K_i, u_prev=u_prev, T_s=1.0, u_max=u_max)

    ns, us = [], []
    for _ in range(ticks):
        n = p.N    # what the controller reads
        u = c.update(n)
        ns.append(n); us.append(u)
        p.step(u)

    with open(path, "w") as f:
        f.write("#pragma once\n\n")
        f.write(f"#define TRACE_LEN {ticks}\n")
        f.write(f"#define TRACE_KP {K_p}f\n#define TRACE_KI_TS {K_i*1.0}f\n")
        f.write(f"#define TRACE_U_PREV {u_prev}f\n#define TRACE_U_MAX {u_max}f\n")
        f.write(f"#define TRACE_R {r}f\n\n")
        f.write("static const float trace_n[] = {"
                + ", ".join(f"{v:.6f}f" for v in ns) + "};\n")
        f.write("static const float trace_u[] = {"
                + ", ".join(f"{v:.6f}f" for v in us) + "};\n")
    print(f"wrote {path}: {ticks} samples")

    
def run_closed(p, ctrl, ticks):
    trace = []
    for k in range(ticks):
        e = ctrl.r - p.N
        u = ctrl.update(p.N)
        N_k = p.step(u)
    
        #handling vel vs pos ctrl
        attr = getattr(ctrl, "integral", None)
        if attr is None:
            attr = getattr(ctrl, "u_prev", 0.0)
        trace.append((k, round(N_k, 3), round(e, 3), round(u, 3), round(attr, 2)))
    return trace


def test_ki_sweep():
    fig, ax = plt.subplots(figsize=(10, 4))
    traces = {}

    for K_i in [0.0, 0.02, 0.05, 0.1, 0.2]:
        p = BufferPlant(C=8, N0=4, T_d=2, d=1.0, u0=1.0)
        ctrl = PidController(r=4.0, K_p=0.3, K_i=K_i, u_max=4.0)
        traces[K_i] = run_closed(p, ctrl, 100)
        ax.plot([t[1] for t in traces[K_i]], label=f"Ki={K_i}")

    ax.axhline(4.0, color="k", ls="--", lw=0.8, label="setpoint")
    ax.axhline(0.667, color="gray", ls=":", lw=0.8, label="N_ss (P only)")
    ax.xaxis.set_major_locator(MultipleLocator(10))  # Tick marks every 10 ticks
    ax.set_xlabel("tick"); ax.set_ylabel("N")
    ax.set_title("PI Gain Sweep (Kp = 0.3, d = 1.0)")
    ax.legend(); ax.grid(alpha=0.3)
    plt.tight_layout(); plt.savefig("sweep_ki.png", dpi=120)

    # Inspect internals for a specific Ki
    target_ki = 0.05
    tr = traces[target_ki]

    fig, (a1, a2, a3) = plt.subplots(3, 1, sharex=True, figsize=(10, 7))
    k = [t[0] for t in tr]
    a1.plot(k, [t[1] for t in tr]); a1.axhline(4.0, color="k", ls="--", lw=0.8)
    a1.set_ylabel("N"); a1.set_title(f"Internals for Ki = {target_ki}")
    a2.plot(k, [t[3] for t in tr]); a2.axhline(1.0, color="k", ls="--", lw=0.8)
    a2.set_ylabel("u")
    a3.plot(k, [t[4] for t in tr])
    a3.set_ylabel("integral"); a3.set_xlabel("tick")
    a3.xaxis.set_major_locator(MultipleLocator(10))
    for a in (a1, a2, a3): a.grid(alpha=0.3)
    plt.tight_layout(); plt.savefig("internals.png", dpi=120)


def test_windup():
    # Naive baseline without anti-windup to contrast against PidController
    class UnclampedPI(PidController):
        def update(self, N):
            e = self.r - N
            self.integral += e * self.T_s
            u = self.K_p * e + self.K_i * self.integral
            return max(0.0, min(self.u_max, u))

    traces = {}
    for label, cls in [("No Anti-Windup", UnclampedPI), ("With Anti-Windup", PidController)]:
        p = BufferPlant(C=8, N0=4, T_d=2, d=5.0, u0=1.0)
        ctrl = cls(r=4.0, K_p=0.3, K_i=0.05, u_max=4.0)

        tr_overload = run_closed(p, ctrl, 60)  # d = 5.0 > u_max -> drains to 0
        p.d = 1.0                              # release overload
        tr_recovery = run_closed(p, ctrl, 80)  # watch recovery overshoot
        traces[label] = tr_overload + tr_recovery

    fig, ax = plt.subplots(figsize=(10, 4))
    for label, tr in traces.items():
        ax.plot([t[1] for t in tr], label=label)

    ax.axvline(60, color="red", ls="--", lw=1.0, label="Load released (d: 5.0 -> 1.0)")
    ax.axhline(4.0, color="k", ls="--", lw=0.8, label="Setpoint")
    ax.xaxis.set_major_locator(MultipleLocator(10))
    ax.set_xlabel("tick"); ax.set_ylabel("N")
    ax.set_title("Overload Recovery Test (d = 5.0 -> 1.0 at tick 60)")
    ax.legend(); ax.grid(alpha=0.3)
    plt.tight_layout(); plt.savefig("windup_test.png", dpi=120)

def test_velocity_sweep():
    #testing velocity controller
    fig, ax = plt.subplots(figsize=(10,4))
    
    traces = {}

    for K_i in [0.0, 0.02, 0.05, 0.1, 0.2]:
        p = BufferPlant(C=8, N0=4, T_d=2, d=1.0, u0=1.0)
        r = 4.0
        e0 = r - p.N 
        v_ctrl = VelocityPidController(r=r, K_p=0.3, K_i=K_i, T_s=1.0, u_prev=0.0, e_prev=e0, u_max = 4.0)
        traces[K_i] = run_closed(p, v_ctrl, 100)
        ax.plot([t[1] for t in traces[K_i]], label=f"Ki={K_i}")

    ax.axhline(4.0, color="k", ls="--", lw=0.8, label="setpoint")
    ax.xaxis.set_major_locator(MultipleLocator(10))
    ax.set_xlabel("tick")
    ax.set_ylabel("N")
    ax.set_title("Velocity PI Gain Sweep (Kp = 0.3, d = 1.0)")
    ax.legend()
    ax.grid(alpha=0.3)
    plt.tight_layout()
    plt.savefig("velocity_sweep.png", dpi=120)



if __name__ == "__main__":
    test_ki_sweep()
    test_velocity_sweep()
    dump_trace()
