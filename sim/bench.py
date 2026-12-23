from plant import BufferPlant

def run(plant, u, ticks):
    #getting the trace for the N
    trace = []
    for k in range(ticks):
        trace.append(plant.step(u)) #enqeue
    return trace 


if __name__ == "__main__":
    for label, u in [("up:", 2.0), ("flat:", 1.0), ("down:", 0.5)]:
        p = BufferPlant(C=8, N0=4, T_d = 2, d = 1.0, u0 = 1.0) #new bufferplant everytime. to avoid leftover values
        tr = run(p, u, 20) #trace if the N values
        print(label, tr)
        print(" overruns", p.overruns, "underruns", p.underruns)

    #K_max is pi/2T_d so... pick something below it. were doing T_d = 2 as usual so its 0.785 approx
    tick = 0
    for K_p in [0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 1.0, 1.1, 1.5, 3.0]:
        p = BufferPlant(C=8, N0 =4, T_d = 2, d = 1.0, u0 = 1.0)
        tr = run(p, u, 20)
        print(f"run {tick}: {tr}")
        tick+=1

