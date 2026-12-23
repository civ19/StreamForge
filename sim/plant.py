

class BufferPlant:

    def __init__(self, C=16, N0=8, T_d = 2, d = 1.0, u0 = 0.0):
        self.C = C 
        self.N = float(N0) 
        self.T_d = T_d
        self.dead_buf = [float(u0)]*T_d #pre filling the buf
        self.d = float(d) 
        self.underruns = 0
        self.overruns = 0

    def step(self, u):
        #append the u. queue it
        self.dead_buf.append(u)
        
        #find the most recent arrival before delay
        if(len(self.dead_buf) > self.T_d):
            a_k = self.dead_buf.pop(0)
        else: 
            a_k = 0.0
        
        #get new N. integrate
        N_k = self.N + (a_k - self.d)

        #checking for overruns and clamping if necessary
        if(N_k > self.C):
            self.overruns +=1
            N_k = self.C 
        
        elif(N_k < 0):
            self.underruns += 1
            N_k = 0

        self.N = N_k 
        return self.N
        