#!/usr/bin/env python3
import argparse, csv, hashlib, os, pathlib, re, sys, tempfile, time
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "board", "ubpf_bench"))
from board_compare import Board, host_result, ROOT
from gen_progs import repack

CHUNK = 48


def deliver(b, slot, obj, corrupt=False):
    elf, toff, tlen = repack(pathlib.Path(obj).read_bytes())
    sha = hashlib.sha256(elf).hexdigest()
    if corrupt:
        elf = bytes([elf[0] ^ 1]) + elf[1:]
    t0 = time.perf_counter()
    r = b.cmd(f"put {slot} {len(elf)} {toff} {tlen} {sha}", ["+", "ERR"], 3)
    for i in range(0, len(elf), CHUNK):
        if r != "+":
            break
        r = b.cmd("d " + elf[i:i + CHUNK].hex(), ["+", "ERR", "STORED"], 3)
    return r, (time.perf_counter() - t0) * 1e3, len(elf), tlen


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv", required=True)
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--objs", default=f"{ROOT}/build/board-fixed")
    a = ap.parse_args()
    b, rows, uptimes = Board(), [], []
    with tempfile.TemporaryDirectory() as tmp:
        for v1, v2, mode in (("proc_static", "proc_recal", "text"),
                             ("proc_static_32", "proc_recal_32", "jit")):
            want = {p: host_result(p, tmp) for p in (v1, v2)}
            for rnd in range(a.rounds):
                for step, prog, slot in (("deploy_v1", v1, 0), ("update_v2", v2, 1), ("rollback_v1", v1, 0)):
                    ms = elf = text = ""
                    if step != "rollback_v1":
                        if step == "deploy_v1":
                            b.cmd("act 1", ["ACTIVE", "ERR"], 3)
                        st, ms, elf, text = deliver(b, slot, f"{a.objs}/{prog}.o")
                        if st != "STORED":
                            sys.exit(f"{step}: {st}")
                    t0 = time.perf_counter()
                    r = b.cmd(f"act {slot}", ["ACTIVE", "ERR"], 3)
                    act_ms = (time.perf_counter() - t0) * 1e3
                    m = re.match(r"ACTIVE \d switch_us=(\d+) uptime_us=(\d+)", r or "")
                    if not m:
                        sys.exit(f"{step}: {r}")
                    uptimes.append(int(m[2]))
                    f = (b.cmd(f"exec {mode} 1", ["ROW", "ERR", "PANIC"], 30) or "").split(",")
                    if len(f) < 6 or int(f[3]) != want[prog]:
                        sys.exit(f"{step}: неверный ответ {f}")
                    rows.append(dict(round=rnd, mode=mode, step=step, program=prog, elf_bytes=elf, text_bytes=text,
                                     deliver_ms=f"{ms:.2f}" if ms != "" else "", activate_roundtrip_ms=f"{act_ms:.2f}",
                                     switch_us=m[1], load_us=f[4], exec_us=f[5], result=f[3]))
        st, *_ = deliver(b, 1, f"{a.objs}/{v2}.o", corrupt=True)
        print("повреждённый образ:", st)
        f = b.cmd("exec jit 1", ["ROW", "ERR"], 30).split(",")
        print("активная версия после отказа:", "v1 работает" if int(f[3]) == want[v1] else f)
    print("перезапусков не было:", all(x < y for x, y in zip(uptimes, uptimes[1:])))
    with open(a.csv, "w", newline="") as fh:
        w = csv.DictWriter(fh, rows[0].keys())
        w.writeheader()
        w.writerows(rows)
    for r in rows[:6] + rows[-3:]:
        print(r)


if __name__ == "__main__":
    main()
