#proportional controller

#u[k] = K_p(r - N[k]) or K_p*e[k]

class PidController:

    def __init__(self, r, K_p, K_i, T_s = 1.0):
        self.K_p = float(K_p)
        self.K_i = float(K_i)
        self.T_s = T_s
        self.r = r
        self.integral = 0.0

    #update integral
    def update(self, N):
        e = self.r - N 
        self.integral+=e * self.T_s #reimann sum/accumulator
        u = get_integrated(self, e)

        #clamping u
        return max(u, 0.0)
    
def get_proportional(plant, r, K_p):
    #find u
    u_k = K_p * (r - plant.N)

    #clamping u 
    return max(0.0, u_k)

#u[k] = K_p(r - N[k]) + K_i(r-N[k]) or K_pe + K_i (integral)e dt
def get_integrated(self, e):
    #find u
    u = self.K_p*e + self.K_i * self.integral 
    
    #clamping u
    return max(u, 0.0)
   