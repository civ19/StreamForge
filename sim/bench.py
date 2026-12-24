from plant import BufferPlant
from pid import PidController

import matplotlib.pyplot as plt


def run_closed(p, ctrl, ticks):
    trace = []

    for k in range(ticks):
        e = ctrl.r - p.N 
        u = ctrl.update(p.N) #getting the integrated term
        N_k = p.step(u)
        trace.append((k, round(N_k, 3), round(e,3), round(u,3), round(ctrl.integral,2))) #record trace 
    return trace



if __name__ == "__main__":
    
    fig, ax = plt.subplots(figsize=(10, 4))
    traces = {}  #saving every run
    for K_i in [0.0, 0.02, 0.05, 0.1, 0.2]:
        p = BufferPlant(C=8, N0=4, T_d=2, d=1.0, u0=1.0)
        ctrl = PidController(r=4.0, K_p=0.3, K_i=K_i, u_max=4.0)
        traces[K_i] = run_closed(p, ctrl, 100)
        
        ax.plot([t[1] for t in traces[K_i]], label=f"Ki={K_i}")

    ax.axhline(4.0, color="k", ls="--", lw=0.8, label="setpoint")
    ax.axhline(0.667, color="gray", ls=":", lw=0.8, label="N_ss (P only)")
    ax.set_xlabel("tick"); ax.set_ylabel("N")
    ax.legend(); ax.grid(alpha=0.3)
    plt.tight_layout(); plt.savefig("sweep_ki.png", dpi=120)

    #picking what k_i we want to see on intenrals.png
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
    for a in (a1, a2, a3): a.grid(alpha=0.3)
    plt.tight_layout(); plt.savefig("internals.png", dpi=120)
