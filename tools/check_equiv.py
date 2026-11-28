#!/usr/bin/env python3
"""
Сверка: результат байткода (эталонная VM) == результат нативной сборки
той же программы, и негативные тесты падают ровно там, где должны.

  python3 tools/check_equiv.py                 # проверка
  python3 tools/check_equiv.py --csv out.csv   # + таблица размеров/инструкций
"""
import argparse
import csv
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(__file__))
import ebpf_ref_vm as vm  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BPF = os.path.join(ROOT, "build", "bpf")
HOST = os.path.join(ROOT, "build", "host")

# негативный тест -> (ожидаемый этап, фрагмент сообщения)
NEGATIVE = {
    "bad_helper": ("verify", "хелпера"),
    "bad_oob": ("run", "вне разрешённых регионов"),
    "bad_loop": ("run", "лимит"),
}


def decode_result(name, r0):
    if name.startswith("proc_"):
        return f"аномалий до t0={r0 & 0xFFFFFFFF}, после={r0 >> 32}"
    if name.startswith("drift_"):
        return "тревоги нет" if r0 == 0 else f"тревога на t={r0 - 1}"
    return str(r0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv")
    a = ap.parse_args()

    rows, ok = [], True
    for fn in sorted(os.listdir(BPF)):
        if not fn.endswith(".o"):
            continue
        name = fn[:-2]
        path = os.path.join(BPF, fn)
        if name in NEGATIVE:
            stage, frag = NEGATIVE[name]
            rep = vm.process(path, max_insns=2_000_000)
            got = "verify" if rep["verify"] != "ok" else ("run" if rep.get("run") == "fault" else "none")
            good = got == stage and frag in rep.get("error", "")
            ok &= good
            print(f"[{'OK' if good else 'FAIL'}] {name:18s} отклонён на этапе {got}: {rep.get('error', '-')}")
            rows.append(dict(program=name, text_bytes=rep.get("text_bytes"), insns=rep.get("insns"),
                             executed_insns="", result=f"rejected@{got}"))
            continue

        rep = vm.process(path)
        if rep["verify"] != "ok" or rep.get("run") != "ok":
            ok = False
            print(f"[FAIL] {name}: {rep.get('error')}")
            continue
        host_bin = os.path.join(HOST, name)
        if os.path.exists(host_bin):
            host_r = int(subprocess.check_output([host_bin]).decode().strip())
            good = host_r == rep["result"]
            ok &= good
            mark = "OK" if good else "FAIL"
            cmp = f"VM == native ({decode_result(name, host_r)})" if good else f"VM={rep['result']} native={host_r}"
        else:
            mark, cmp = "OK", f"(варианта нет на хосте) {decode_result(name, rep['result'])}"
        print(f"[{mark}] {name:18s} {rep['text_bytes']:5d} Б {rep['insns']:4d} инстр. "
              f"выполнено {rep['executed_insns']:7d}  {cmp}")
        rows.append(dict(program=name, text_bytes=rep["text_bytes"], insns=rep["insns"],
                         executed_insns=rep["executed_insns"], result=rep["result"]))

    if a.csv:
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=["program", "text_bytes", "insns", "executed_insns", "result"])
            w.writeheader()
            w.writerows(rows)
        print(f"таблица записана: {a.csv}")
    if not ok:
        print("ЕСТЬ РАСХОЖДЕНИЯ")
        sys.exit(1)
    print("байткод совпадает с нативной сборкой, негативные тесты отклоняются как ожидалось")


if __name__ == "__main__":
    main()
