#!/usr/bin/env python3
"""
Эталонный eBPF-интерпретатор для проверки программ ДО загрузки в µBPF.

Это не замена µBPF, а инструмент разработчика:
  * разбирает ELF, достаёт .text, проверяет, что нет .data/.rodata/.bss
    и релокаций (иначе формат «только .text» не подойдёт);
  * статическая проверка в духе rbpf-верификатора: известные опкоды,
    корректные цели переходов, последняя инструкция — exit/ja,
    вызываются только разрешённые хелперы;
  * выполнение с проверкой адресов (стек 512 Б) и лимитом инструкций;
  * считает число выполненных инструкций — прокси для стоимости
    интерпретации, который можно сравнивать с замерами на µBPF.

Использование:
  ebpf_ref_vm.py prog.o              # verify + run, печатает результат
  ebpf_ref_vm.py --json a.o b.o ...  # машиночитаемый отчёт
  ebpf_ref_vm.py --verify-only x.o
"""
import argparse
import json
import struct
import sys

MASK64 = (1 << 64) - 1
STACK_SIZE = 512
STACK_BASE = 0x1000_0000          # условный адрес начала стека
CTX_BASE = 0x2000_0000            # условный адрес контекста
CTX_SIZE = 64

# Хелперы, которые разрешено вызывать (номер -> имя). Программы этого
# проекта хелперов не используют; список оставлен для расширения.
ALLOWED_HELPERS = {}


class VerifyError(Exception):
    pass


class RuntimeFault(Exception):
    pass


# ---------------------------------------------------------------- ELF
def load_elf(path):
    data = open(path, "rb").read()
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        raise VerifyError("ожидается ELF64 little-endian")
    (e_shoff,) = struct.unpack_from("<Q", data, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x3A)
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        name, typ, flags, _addr, soff, size = struct.unpack_from("<IIQQQQ", data, off)
        secs.append(dict(name_off=name, type=typ, flags=flags, off=soff, size=size))
    strtab = secs[e_shstrndx]
    for s in secs:
        start = strtab["off"] + s["name_off"]
        s["name"] = data[start:data.index(b"\0", start)].decode()
    text = next((s for s in secs if s["name"] == ".text"), None)
    if text is None or text["size"] == 0:
        raise VerifyError("нет секции .text")
    problems = []
    for s in secs:
        if s["name"].startswith((".data", ".rodata", ".bss")) and s["size"]:
            problems.append(f"секция {s['name']} ({s['size']} Б): нужны глобальные данные")
        if s["type"] in (4, 9) and s["size"]:  # SHT_RELA / SHT_REL
            problems.append(f"релокации {s['name']}")
    code = data[text["off"]:text["off"] + text["size"]]
    return code, problems


# ---------------------------------------------------------------- decode
def decode(code):
    if len(code) % 8:
        raise VerifyError("длина .text не кратна 8")
    insns = []
    for i in range(0, len(code), 8):
        op, regs, off, imm = struct.unpack_from("<BBhi", code, i)
        insns.append((op, regs & 0xF, regs >> 4, off, imm))
    return insns


ALU_OPS = {0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xA0, 0xB0, 0xC0}
JMP_OPS = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0xA0, 0xB0, 0xC0, 0xD0}


def verify(insns):
    n = len(insns)
    i = 0
    while i < n:
        op, dst, src, off, imm = insns[i]
        cls = op & 7
        if dst > 10 or src > 10:
            raise VerifyError(f"insn {i}: неверный регистр")
        if op == 0x18:                         # lddw занимает 2 слота
            if i + 1 >= n:
                raise VerifyError(f"insn {i}: обрезанный lddw")
            if src != 0:
                raise VerifyError(f"insn {i}: lddw с псевдо-источником {src} (map/глобальные данные)")
            i += 2
            continue
        if cls in (4, 7):                      # ALU / ALU64
            code = op & 0xF0
            if code == 0xD0:                   # END (bswap)
                pass
            elif code not in ALU_OPS:
                raise VerifyError(f"insn {i}: неизвестная ALU-операция {op:#x}")
            if dst == 10:
                raise VerifyError(f"insn {i}: запись в r10 (frame pointer)")
        elif cls == 5:                         # JMP
            code = op & 0xF0
            if code == 0x80:                   # call
                if src != 0:
                    raise VerifyError(f"insn {i}: bpf-to-bpf вызов (src={src}) не поддерживается")
                if imm not in ALLOWED_HELPERS:
                    raise VerifyError(f"insn {i}: вызов неразрешённого хелпера #{imm}")
            elif code == 0x90:                 # exit
                pass
            elif code == 0x00 or code in JMP_OPS:
                t = i + 1 + off
                if not 0 <= t < n:
                    raise VerifyError(f"insn {i}: переход за пределы программы ({t})")
            else:
                raise VerifyError(f"insn {i}: неизвестный переход {op:#x}")
        elif cls == 6:
            raise VerifyError(f"insn {i}: класс JMP32 не поддерживается (соберите с -mcpu=v2)")
        elif cls in (1, 2, 3):                 # LDX / ST / STX
            mode = op & 0xE0
            if mode != 0x60:
                raise VerifyError(f"insn {i}: режим памяти {mode:#x} (атомики/abs/ind) не поддерживается")
        else:
            raise VerifyError(f"insn {i}: неизвестный класс {cls}")
        i += 1
    last = insns[-1][0]
    if last not in (0x95, 0x05):
        raise VerifyError("последняя инструкция не exit/ja")


# ---------------------------------------------------------------- run
def s64(x):
    x &= MASK64
    return x - (1 << 64) if x >> 63 else x


def run(insns, max_insns=50_000_000):
    stack = bytearray(STACK_SIZE)
    ctx = bytearray(CTX_SIZE)
    reg = [0] * 11
    reg[1] = CTX_BASE
    reg[10] = STACK_BASE + STACK_SIZE

    def region(addr, size):
        if STACK_BASE <= addr and addr + size <= STACK_BASE + STACK_SIZE:
            return stack, addr - STACK_BASE
        if CTX_BASE <= addr and addr + size <= CTX_BASE + CTX_SIZE:
            return ctx, addr - CTX_BASE
        raise RuntimeFault(f"доступ к памяти вне разрешённых регионов: {addr:#x}+{size}")

    sizes = {0x10: 1, 0x08: 2, 0x00: 4, 0x18: 8}
    fmts = {1: "<B", 2: "<H", 4: "<I", 8: "<Q"}
    pc = 0
    count = 0
    n = len(insns)
    while True:
        if count >= max_insns:
            raise RuntimeFault(f"превышен лимит {max_insns} инструкций (бесконечный цикл?)")
        if not 0 <= pc < n:
            raise RuntimeFault(f"pc вне программы: {pc}")
        op, dst, src, off, imm = insns[pc]
        count += 1
        cls = op & 7
        pc += 1
        if op == 0x18:
            hi = insns[pc][4]
            reg[dst] = ((hi & 0xFFFFFFFF) << 32 | (imm & 0xFFFFFFFF)) & MASK64
            pc += 1
            continue
        if cls in (4, 7):
            code = op & 0xF0
            is64 = cls == 7
            m = MASK64 if is64 else 0xFFFFFFFF
            bits = 64 if is64 else 32
            a = reg[dst] & m
            b = (reg[src] if op & 8 else imm) & m
            if code == 0x00: r = a + b
            elif code == 0x10: r = a - b
            elif code == 0x20: r = a * b
            elif code == 0x30: r = a // b if b else 0
            elif code == 0x40: r = a | b
            elif code == 0x50: r = a & b
            elif code == 0x60: r = a << (b & (bits - 1))
            elif code == 0x70: r = a >> (b & (bits - 1))
            elif code == 0x80: r = -a
            elif code == 0x90: r = a % b if b else a
            elif code == 0xA0: r = a ^ b
            elif code == 0xB0: r = b
            elif code == 0xC0:
                sa = a - (1 << bits) if a >> (bits - 1) else a
                r = sa >> (b & (bits - 1))
            elif code == 0xD0:
                width = imm
                v = reg[dst] & ((1 << width) - 1)
                if op & 8:  # to big-endian => swap on LE host
                    v = int.from_bytes(v.to_bytes(width // 8, "little"), "big")
                reg[dst] = v
                continue
            else:
                raise RuntimeFault(f"ALU {op:#x}")
            reg[dst] = r & m
            continue
        if cls == 1:  # LDX
            size = sizes[op & 0x18]
            buf, o = region((reg[src] + off) & MASK64, size)
            reg[dst] = struct.unpack_from(fmts[size], buf, o)[0]
            continue
        if cls in (2, 3):  # ST / STX
            size = sizes[op & 0x18]
            buf, o = region((reg[dst] + off) & MASK64, size)
            val = (imm if cls == 2 else reg[src]) & ((1 << (8 * size)) - 1)
            struct.pack_into(fmts[size], buf, o, val)
            continue
        if cls == 5:
            code = op & 0xF0
            if code == 0x90:
                return reg[0], count
            if code == 0x80:
                raise RuntimeFault(f"хелпер #{imm} не реализован в эталонной VM")
            if code == 0x00:
                pc += off
                continue
            a = reg[dst]
            b = reg[src] if op & 8 else imm & MASK64
            sa, sb = s64(a), s64(b)
            take = {
                0x10: a == b, 0x20: a > b, 0x30: a >= b, 0x40: bool(a & b),
                0x50: a != b, 0x60: sa > sb, 0x70: sa >= sb,
                0xA0: a < b, 0xB0: a <= b, 0xC0: sa < sb, 0xD0: sa <= sb,
            }[code]
            if take:
                pc += off
            continue
        raise RuntimeFault(f"класс {cls}")


def process(path, verify_only=False, max_insns=50_000_000):
    rep = {"file": path}
    try:
        code, problems = load_elf(path)
        insns = decode(code)
        rep["text_bytes"] = len(code)
        rep["insns"] = len(insns)
        if problems:
            raise VerifyError("; ".join(problems))
        verify(insns)
        rep["verify"] = "ok"
    except VerifyError as e:
        rep["verify"] = "rejected"
        rep["error"] = str(e)
        return rep
    if verify_only:
        return rep
    try:
        r0, cnt = run(insns, max_insns)
        rep["result"] = r0
        rep["executed_insns"] = cnt
        rep["run"] = "ok"
    except RuntimeFault as e:
        rep["run"] = "fault"
        rep["error"] = str(e)
    return rep


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--verify-only", action="store_true")
    ap.add_argument("--max-insns", type=int, default=50_000_000)
    a = ap.parse_args()
    reps = [process(f, a.verify_only, a.max_insns) for f in a.files]
    if a.json:
        json.dump(reps, sys.stdout, ensure_ascii=False, indent=2)
        print()
    else:
        for r in reps:
            line = f"{r['file']}: {r.get('text_bytes', '?')} Б, {r.get('insns', '?')} инстр., verify={r['verify']}"
            if "run" in r:
                line += f", run={r['run']}"
            if "result" in r:
                line += f", r0={r['result']}, выполнено {r['executed_insns']} инстр."
            if "error" in r:
                line += f"\n    -> {r['error']}"
            print(line)
    bad = [r for r in reps if r["verify"] != "ok" or r.get("run") == "fault"]
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
