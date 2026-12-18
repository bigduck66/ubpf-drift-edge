#!/usr/bin/env python3
import csv, os, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))
from board_compare import Board, ROOT
from board_ota import deliver

RUN = [("bad_helper", "text"), ("bad_helper", "jit"), ("bad_oob", "text"), ("bad_loop", "text")]
rows = []
for name, mode in RUN:
    subprocess.run([f"{ROOT}/scripts/board_run.py", "--reset", "--timeout", "0.5"], capture_output=True)
    b = Board()
    st, *_ = deliver(b, 0, f"{ROOT}/build/bpf/{name}.o")
    if st != "STORED":
        sys.exit(f"{name}: {st}")
    b.cmd("act 0", ["ACTIVE", "ERR"], 3)
    r = b.cmd(f"exec {mode} 1", ["ROW", "PANIC", "ERR"], 10) or "нет ответа за 10 с"
    b.s.close()
    rows.append(dict(program=name, mode=mode, response=r))
    print(f"{name:11s} {mode:5s} {r}")
subprocess.run([f"{ROOT}/scripts/board_run.py", "--reset", "--timeout", "0.5"])
alive = Board().cmd("list", ["INFO"], 3)
print("после перезапуска:", alive)
with open(f"{ROOT}/results/board_negative.csv", "w", newline="") as f:
    w = csv.DictWriter(f, rows[0].keys()); w.writeheader(); w.writerows(rows)
