from plant import BufferPlant

#proportional controller

#u[k] = K_p(r - N[k]) or K_p*e[k]

def get_proportional(plant, r, K_p):
    #find N
    N_k = plant.step()

    u_k = K_p(r - N_k)

    #clamping u 
    if(u_k < 0):
        u_k = 0

    return u_k