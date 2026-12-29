#!/usr/bin/env python3
"""Raw serial capture. Usage: python capture.py COM5 115200 trace.txt"""
import sys, serial

port, baud, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
s = serial.Serial(port, baud, timeout=0.5)
s.dtr = False                      # ← see note below
s.rts = False
with open(out, "wb") as f:
    print(f"capturing {port} @ {baud} -> {out}  (Ctrl+C to stop)")
    try:
        while True:
            f.write(s.read(4096))
            f.flush()
    except KeyboardInterrupt:
        pass
print("done")