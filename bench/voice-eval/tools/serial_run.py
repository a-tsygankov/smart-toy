#!/usr/bin/env python3
"""Talk to the voice-eval firmware over the native USB port.

  serial_run.py PORT [--reset] [--wait SECONDS] [--log FILE] [CMD ...]

Opens the port with DTR/RTS low (so the USB bridge does not reset the chip into download mode), optionally
resets it through RTS, sends each CMD as a line once the firmware prints READY (or right away without --reset),
and prints everything for --wait seconds. A CMD of the form "@N" sleeps N seconds before the next command.
"""
import argparse, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("cmds", nargs="*")
ap.add_argument("--reset", action="store_true")
ap.add_argument("--wait", type=float, default=10)
ap.add_argument("--log", default="")
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.1
s.dtr = s.rts = False
s.open()
if a.reset:
    s.rts = True; time.sleep(0.1); s.rts = False
log = open(a.log, "ab") if a.log else None
buf = b""

def pump(seconds):
    global buf
    end = time.time() + seconds
    while time.time() < end:
        d = s.read(4096)
        if d:
            buf += d
            sys.stdout.write(d.decode("utf-8", "replace")); sys.stdout.flush()
            if log: log.write(d); log.flush()

if a.reset:
    t0 = time.time()
    while b"READY |" not in buf and time.time() - t0 < 40:
        pump(0.2)
for c in a.cmds:
    if c.startswith("@"):
        pump(float(c[1:])); continue
    s.write((c + "\r").encode()); s.flush()
    pump(0.3)
pump(a.wait)
