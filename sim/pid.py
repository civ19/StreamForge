#proportional controller

#u[k] = K_p(r - N[k]) or K_p*e[k]


#u[k] = u[k-1] + delta_u
class VelocityPidController:

    def __init__(self, r, K_p, K_i, u_prev =0.0, T_s=1.0, u_max = 4.0, e_prev = 0.0):
        self.r = float(r)
        self.K_p = float(K_p)
        self.Ki_ts = float(K_i) * float(T_s)
        self.e_prev = float(e_prev)
        self.u_prev = float(u_prev)
        self.u_max = float(u_max)

    def update(self, N):
        e_k = self.r - N

        delta_u = self.K_p * (e_k-self.e_prev) + self.Ki_ts * e_k
        u_k = self.u_prev + delta_u

        #clamping u_k so that u_prev is clamped too
        if u_k > self.u_max:
            u_k = self.u_max
        elif u_k < 0.0:
            u_k = 0.0

        #fixing prevs
        self.u_prev = u_k
        self.e_prev = e_k

        return u_k
    
        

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
        integral_next = self.integral + e*self.T_s #reimann sum/accumulator

        u_k = self.K_p*e + self.K_i*integral_next #u_k

        #anti integral windup
        saturatedHigh = u_k > self.u_max and e > 0.0 #e>0 and u_k at max => windup 
        saturatedLow = u_k < 0.0 and e < 0.0 #neg e plus lower clamped u_raw =>wind down


        #only integrate if were not saturating
        if not (saturatedHigh or saturatedLow):
            self.integral = max(0.0, min(integral_next, self.I_max)) #clamping integral next


        #u[k] = K_p(r - N[k]) + K_i(r-N[k]) or K_pe + K_i (integral)e dt
        u = self.K_p*e + self.K_i * self.integral

        #clamping u
        if u < 0.0:
            u = 0
        elif u > self.u_max:
            u = self.u_max

        return u


