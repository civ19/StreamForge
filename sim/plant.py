

class BufferPlant:

    def __init__(self, C=16, N0=8, Td=2, d=1.0):
        self.C = C
        self.N = float(N0)
        self.Td = Td #clean drain rate
        self.d = d,
        self.dead_buf = []
        self.underruns = 0
        self.overruns = 0

    def step(self, u): #u = rate: pkts per T_d

        #pushing u to the back
        self.dead_buf.append(u);
        #finding u_k. if dead buf.size < Td then keep going 
        if(len(self.dead_buf) > self.T_d):
            a_k = self.dead_buf.pop(0) #first elt were taking out 
        else :
            a_k = 0.0 #0 cause theres no new arrival, still in delay
        
        #get N_k-1 then clamp it
        N_k = self.N + (a_k - d)
        if(N_k > C):
            overruns += 1
            self.N = C
        else if(N_k < 0):
            underruns += 1
            self.N = 0
        #no error case. just update it
        else self.N = N_k

        return self.N

            