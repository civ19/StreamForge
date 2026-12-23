from plant import BufferPlant

def run(plant, u, ticks):
    #getting the trace for the N
    trace = []
    for k in range(ticks):
        trace.append(plant.step(u)) #enqeue
    return trace 


if __name__ == "__main__":
    for label, u in [("up:", 2.0), ("flat:", 1.0), ("down:", 0.5)]:
        p = BufferPlant(C=8, N0=0, T_d = 2, d = 1.0) #new bufferplant everytime. to avoid leftover values
        tr = run(p, u, 20) #trace if the N values
        print(label, tr)
        print(" overruns", p.overruns, "underruns", p.underruns)

