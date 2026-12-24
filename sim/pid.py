#proportional controller

#u[k] = K_p(r - N[k]) or K_p*e[k]

class PidController:

    def __init__(self, r, K_p, K_i, T_s = 1.0, u_max = 4.0, I_max = None):
        self.K_p = float(K_p)
        self.K_i = float(K_i)
        self.T_s = float(T_s)
        self.r = float(r)
        self.u_max = float(u_max)
        self.integral = 0.0
     
        if I_max is not None: #if we pass in our own, skip the rest
            self.I_max = float(I_max)
        elif K_i > 0.0:
            self.I_max = u_max/K_i #if its none, find it
        else:
            self.I_max = 0.0 #if Ki is 0 then theres no integral term. P only

    #update integral
    def update(self, N):
        e = self.r - N 
        self.integral+=e * self.T_s #reimann sum/accumulator

        #clamping I_max
        if(self.integral > self.I_max):
            self.integral = self.I_max
        elif(self.integral < 0.0):
            self.integral = 0.0

        #u[k] = K_p(r - N[k]) + K_i(r-N[k]) or K_pe + K_i (integral)e dt
        u = self.K_p*e + self.K_i * self.integral

        #clamping u
        if u < 0.0:
            u = 0
        elif u > self.u_max:
            u = self.u_max

        return u
    
