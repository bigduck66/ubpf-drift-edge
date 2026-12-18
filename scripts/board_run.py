#!/usr/bin/env python3
import argparse, glob, os, subprocess, sys, time
import serial

DFU = "0483:df11"


def wait(cond, t, what):
    end = time.time() + t
    while time.time() < end:
        r = cond()
        if r:
            return r
        time.sleep(0.02)
    sys.exit(f"не дождались: {what}")


def port():
    for p in glob.glob("/dev/ttyACM*"):
        if os.access(p, os.R_OK | os.W_OK):
            return p
    return None


def in_dfu():
    return subprocess.run(["lsusb", "-d", DFU], capture_output=True).returncode == 0


def touch(p, baud):
    try:
        s = serial.Serial(p, 115200)
        s.baudrate = baud
        s.close()
    except (serial.SerialException, OSError):
        pass


a = argparse.ArgumentParser()
a.add_argument("bin", nargs="?")
a.add_argument("--reset", action="store_true")
a.add_argument("--until")
a.add_argument("--send", help="строка, которую отправить после открытия порта")
a.add_argument("--timeout", type=float, default=10)
a.add_argument("--out")
a = a.parse_args()

if a.bin:
    if not in_dfu():
        touch(wait(port, 5, "порт платы (нет ни DFU, ни ttyACM)"), 1200)
        wait(in_dfu, 10, "режим DFU")
        time.sleep(0.5)
    r = subprocess.run(["dfu-util", "-d", DFU, "-a", "0", "-s", "0x08000000:leave",
                        "-D", a.bin], capture_output=True, text=True)
    if "File downloaded successfully" not in r.stdout:
        sys.exit(r.stdout[-1500:] + r.stderr)
    print(f"# прошито: {a.bin}, {os.path.getsize(a.bin)} Б", file=sys.stderr)
elif a.reset:
    touch(wait(port, 5, "порт платы"), 600)
    time.sleep(0.3)

s = serial.Serial(wait(port, 15, "порт после старта"), 115200, timeout=0.1)
if a.send:
    time.sleep(0.5)
    s.write(a.send.encode())
buf, end = b"", time.time() + a.timeout
while time.time() < end:
    d = s.read(4096)
    buf += d
    sys.stdout.write(d.decode(errors="replace"))
    sys.stdout.flush()
    if a.until and a.until.encode() in buf:
        break
if a.out:
    open(a.out, "wb").write(buf.replace(b"\r", b""))
