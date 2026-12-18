#!/usr/bin/env python3
import argparse, csv, os, subprocess, sys, tempfile, time
import serial

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFS = ["-DN_SAMPLES=4096", "-DT0=2048", "-DSEED=1", "-DSCENARIO=1"]
COLS = ["program", "mode", "status", "result", "load_us", "min_us", "avg_us",
        "heap_peak", "stack_used", "code_bytes", "error"]


class Board:
    def __init__(self, port="/dev/ttyACM0"):
        end = time.time() + 15
        while True:
            try:
                self.s = serial.Serial(port, 115200, timeout=0.1)
                break
            except (serial.SerialException, OSError):
                if time.time() > end:
                    raise
                time.sleep(0.05)
        time.sleep(0.3)
        self.s.write(b"\n")
        time.sleep(0.2)
        self.s.reset_input_buffer()
        self.buf = b""

    def line(self, timeout):
        end = time.time() + timeout
        while b"\n" not in self.buf:
            if time.time() > end:
                return None
            self.buf += self.s.read(max(1, self.s.in_waiting))
        l, self.buf = self.buf.split(b"\n", 1)
        return l.decode(errors="replace").replace("\r", "").lstrip("> ").strip()

    def cmd(self, text, prefixes, timeout=30):
        self.s.write(text.encode() + b"\n")
        end = time.time() + timeout
        while time.time() < end:
            l = self.line(end - time.time())
            if l is None:
                break
            if l.startswith(tuple(prefixes)):
                return l
        return None


def host_result(name, tmp):
    src = next(p for p in (f"{ROOT}/bpf/{name}.c", f"{ROOT}/bpf32/{name}.c") if os.path.exists(p))
    exe = os.path.join(tmp, name)
    subprocess.check_call(["gcc", "-O2", f"-I{ROOT}/include", *DEFS, "-DHOST_RUN", src, "-o", exe])
    return int(subprocess.check_output([exe]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv", required=True)
    ap.add_argument("--modes", default="native,text,elf,jit")
    ap.add_argument("--repeat", type=int, default=10)
    ap.add_argument("--timeout", type=float, default=60)
    ap.add_argument("--only", help="программы через запятую")
    a = ap.parse_args()

    b = Board()
    info = b.cmd("list", ["INFO"])
    if not info:
        sys.exit("плата не отвечает")
    print("#", info)
    progs = []
    while (l := b.line(3)) and l != "END":
        if l.startswith("PROG "):
            n, text, elf = l[5:].split(",")
            progs.append((n, int(text), int(elf)))
    if a.only:
        progs = [p for p in progs if p[0] in a.only.split(",")]

    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, text, elf in progs:
            want = host_result(name, tmp)
            for mode in a.modes.split(","):
                l = b.cmd(f"run {name} {mode} {a.repeat}", ["ROW", "PANIC", "ERR"], a.timeout)
                if l and l.startswith("ROW "):
                    r = dict(zip(COLS, l[4:].split(",", len(COLS) - 1)))
                else:
                    r = dict(program=name, mode=mode, status="hang" if l is None else "panic", error=l or "нет ответа")
                r.update(expected=want, text_bytes=text, elf_bytes=elf)
                r["correct"] = int(r["status"] == "ok" and int(r["result"]) == want)
                rows.append(r)
                print(f"{name:15s} {mode:6s} {'OK ' if r['correct'] else 'BAD'} {r['status']:5s} "
                      f"res={r.get('result','')} load={r.get('load_us','')} min={r.get('min_us','')} "
                      f"avg={r.get('avg_us','')} heap={r.get('heap_peak','')} stack={r.get('stack_used','')} "
                      f"code={r.get('code_bytes','')} {r.get('error','')}", flush=True)
                if r["status"] in ("hang", "panic"):
                    print("# плата остановилась, нужен перезапуск: остальные замеры пропущены")
                    a.modes = ""
                    break
            if not a.modes:
                break
    with open(a.csv, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=COLS[:3] + ["correct", "expected"] + COLS[3:] + ["text_bytes", "elf_bytes"])
        w.writeheader()
        w.writerows(rows)


if __name__ == "__main__":
    main()
