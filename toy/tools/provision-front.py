#!/usr/bin/env python3
"""Give the ESP32 front end its Wi-Fi network (and, optionally, the laptop
address and pairing token) over the USB cable.

Speaks Improv Wi-Fi serial (https://www.improv-wifi.com/serial/) for the
network, then the firmware's "front ..." text commands for the rest.

    pip install pyserial
    python toy/tools/provision-front.py --port COM5 --ssid "Home" --password "secret"
    python toy/tools/provision-front.py --port /dev/ttyACM0 --ssid Home --password secret \\
        --host 192.168.1.20 --token 00112233445566778899aabbccddeeff
    python toy/tools/provision-front.py --port COM5 --info

Leave --host out to let the device find the laptop by its UDP beacon.
"""
import argparse
import sys
import time

MAGIC = b"IMPROV"
VERSION = 1
TYPE_STATE, TYPE_ERROR, TYPE_RPC, TYPE_RESULT = 1, 2, 3, 4
CMD_WIFI, CMD_STATE, CMD_INFO = 1, 2, 3
STATES = {2: "ready", 3: "provisioning", 4: "provisioned"}
ERRORS = {0: "none", 1: "invalid RPC", 2: "unknown RPC", 3: "unable to connect", 0xFF: "unknown"}


def frame(kind: int, data: bytes) -> bytes:
    body = MAGIC + bytes([VERSION, kind, len(data)]) + data
    return body + bytes([sum(body) & 0xFF])


def rpc(command: int, *strings: str) -> bytes:
    payload = b"".join(bytes([len(s.encode())]) + s.encode() for s in strings)
    return frame(TYPE_RPC, bytes([command, len(payload)]) + payload)


def read_frames(port, seconds: float):
    """Yields (type, data) for each Improv frame seen within the time; skips log text."""
    buf = b""
    end = time.time() + seconds
    while time.time() < end:
        buf += port.read(256)
        while True:
            i = buf.find(MAGIC)
            if i < 0:
                buf = buf[-5:]
                break
            if len(buf) < i + 9:
                buf = buf[i:]
                break
            n = buf[i + 8]
            if len(buf) < i + 10 + n:
                buf = buf[i:]
                break
            f = buf[i:i + 10 + n]
            buf = buf[i + 10 + n:]
            if sum(f[:-1]) & 0xFF != f[-1] or f[6] != VERSION:
                continue
            yield f[7], f[9:9 + n]


def strings(data: bytes):
    out, p = [], 2
    while p < len(data):
        n = data[p]
        out.append(data[p + 1:p + 1 + n].decode(errors="replace"))
        p += 1 + n
    return out


def command(port, line: str) -> str:
    port.reset_input_buffer()
    port.write((line + "\n").encode())
    time.sleep(0.4)
    text = port.read(4096).decode(errors="replace")
    replies = [l for l in text.splitlines() if l and not l.startswith(("I (", "W (", "E (", "D ("))]
    return replies[-1] if replies else "(no reply)"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True, help="serial port, e.g. COM5 or /dev/ttyACM0")
    ap.add_argument("--ssid")
    ap.add_argument("--password", default="")
    ap.add_argument("--host", help="fixed laptop address, ip[:port]; '-' clears it")
    ap.add_argument("--token", help="pairing token from toy-sim's device panel; '-' clears it")
    ap.add_argument("--name", help="device name shown to the laptop")
    ap.add_argument("--info", action="store_true", help="print what the device reports")
    a = ap.parse_args()
    try:
        import serial  # pyserial
    except ImportError:
        print("needs pyserial: pip install pyserial", file=sys.stderr)
        return 2

    with serial.Serial(a.port, 115200, timeout=0.1) as port:
        port.write(rpc(CMD_INFO))
        for kind, data in read_frames(port, 2.0):
            if kind == TYPE_RESULT and data[0] == CMD_INFO:
                print("device:", " / ".join(strings(data)))
                break
        else:
            print("no Improv answer: is the front-end firmware running on that port?", file=sys.stderr)
            return 1

        if a.ssid:
            print(f"joining {a.ssid!r} ...")
            port.write(rpc(CMD_WIFI, a.ssid, a.password))
            ok = None
            for kind, data in read_frames(port, 30.0):
                if kind == TYPE_STATE:
                    print("state:", STATES.get(data[0], data[0]))
                    if data[0] == 4:
                        ok = True
                elif kind == TYPE_ERROR and data[0]:
                    print("error:", ERRORS.get(data[0], data[0]))
                    ok = False
                if kind == TYPE_RESULT and data[0] == CMD_WIFI or ok is False:
                    break
            if not ok:
                return 1

        for key in ("host", "token", "name"):
            value = getattr(a, key)
            if value:
                print(command(port, f"front {key} {value}"))
        if a.info or a.host or a.token or a.name:
            print(command(port, "front info"))
        if a.host or a.token or a.name:
            print("restart the device (unplug it or press RESET) to use the new settings")
    return 0


if __name__ == "__main__":
    sys.exit(main())
