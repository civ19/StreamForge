from plant import BufferPlant
from pid import PidController
from pid import get_proportional

import matplotlib.pyplot as plt

def run(plant, r, K_p, ticks):
    #getting the trace for the N
    trace = []
    for k in range(ticks):
        u = get_proportional(plant, r, K_p)
        N_k = plant.step(u) #N from u we just got
        trace.append(round(N_k, 3)) #enqeue
    return trace 

def run_closed(p, ctrl, ticks):
    trace = []

    for k in range(ticks):
        u = ctrl.update(p.N) #getting the integrated term
        N_k = p.step(u)
        trace.append(round(N_k, 3)) #record trace 
    return trace



if __name__ == "__main__":
    #for label, u in [("up:", 2.0), ("flat:", 1.0), ("down:", 0.5)]:
       # p = BufferPlant(C=8, N0=4, T_d = 2, d = 1.0, u0 = 1.0) #new bufferplant everytime. to avoid leftover values
        #tr = run(p, u, 20) #trace if the N values
       # print(label, tr)
        #print(" overruns", p.overruns, "underruns", p.underruns)

    #K_max is pi/2T_d so... pick something below it. were doing T_d = 2 as usual so its 0.785 approx
    tick = 0

    '''
    for K_p in [0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 1.0, 1.1, 1.5, 3.0]:
        p = BufferPlant(C=8, N0 =4, T_d = 2, d = 1.0, u0 = 1.0)
        tr = run(p, 4.0, K_p, 50)
        print(f"K_p = {K_p:.2f}, tick {tick}: {tr}\n")
        tick+=1
'''
    fig, ax = plt.subplots(figsize=(10, 4))

    for K_i in [0.0, 0.02, 0.05, 0.1, 0.2]:
        p = BufferPlant(C=8, N0 =4, T_d = 2, d = 1.0, u0=1.0)
        ctrl = PidController(r=4.0, K_p = 0.3, K_i=K_i)
        tr = run_closed(p, ctrl, 100)
        
        print(f"K_p = {ctrl.K_p}, K_i = {K_i}, tick {tick}: {tr}\n")
        tick+=1


