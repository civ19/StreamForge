from plant import step

#proportional controller

#u[k] = K_p(r - N[k]) or K_p*e[k]

def get_proportional(plant, r, K_p):
    #find u
    u_k = K_p(r - plant.N)

    #clamping u 
    return max(0.0, u_k)