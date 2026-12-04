#!/usr/bin/env python3
"""Copy evaluation recordings off the device's microSD card over the USB serial console (no card removal).

  fetch.py PORT [NAME ...] [--out DIR]     NAME defaults to every file in /sdcard/VOICE

The firmware answers "ls" with FILE | name | size lines and "get NAME" with base64 between FILE_BEGIN and
FILE_END | checksum. Files land in --out (default ../recordings, git-ignored).
"""
import argparse, base64, os, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("names", nargs="*")
ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "recordings"))
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.2
s.dtr = s.rts = False
s.open()


def lines_until(marker, timeout):
    buf, end = b"", time.time() + timeout
    while time.time() < end:
        buf += s.read(65536)
        if marker in buf:
            break
    return buf.decode("utf-8", "replace").splitlines()


def boot_wait():
    t0, buf = time.time(), b""
    while time.time() - t0 < 2:  # opening the port can reset the chip: wait for READY if it does
        buf += s.read(4096)
    if b"rst:" in buf or b"ESP-ROM" in buf:
        lines_until(b"READY |", 40)


def cmd(c):
    s.reset_input_buffer()
    s.write((c + "\r").encode())
    s.flush()


boot_wait()
names = a.names
if not names:
    cmd("ls")
    names = [l.split("|")[1].strip() for l in lines_until(b"LS_END", 10) if l.startswith("FILE |")]
os.makedirs(a.out, exist_ok=True)
def get(n):
    cmd("get " + n)
    ls = lines_until(b"FILE_END", 120)
    try:
        i = next(k for k, l in enumerate(ls) if l.startswith("FILE_BEGIN"))
        j = next(k for k, l in enumerate(ls) if l.startswith("FILE_END"))
    except StopIteration:
        return None
    size = int(ls[i].split("|")[2])
    data = b"".join(base64.b64decode(l.strip()) for l in ls[i + 1:j] if l.strip() and not l.startswith(("I (", "W (", "E (")))
    want = int(ls[j].split("|")[1], 16)
    got = 0
    for b in data:
        got = (got * 31 + b) & 0xFFFFFFFF
    return data if len(data) == size and got == want else None


for n in names:
    for attempt in range(3):
        data = get(n)
        if data is not None:
            break
    if data is None:
        print(f"{n}: FAILED after 3 attempts", file=sys.stderr)
        continue
    open(os.path.join(a.out, n), "wb").write(data)
    print(f"{n}: {len(data)} bytes ok")
