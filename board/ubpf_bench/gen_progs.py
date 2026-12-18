#!/usr/bin/env python3
import pathlib, struct, sys


def repack(d):
    shoff, = struct.unpack_from("<Q", d, 0x28)
    num, strx = struct.unpack_from("<HH", d, 0x3C)
    secs = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * 64) for i in range(num)]
    name = lambda s: d[secs[strx][4] + s[0]:].split(b"\0")[0].decode()
    extra = [name(s) for s in secs if s[2] & 2 and s[5] and name(s) != ".text"]
    if extra:
        sys.exit(f"поддерживается только .text, а в файле есть {extra}")
    t = next(s for s in secs if name(s) == ".text")
    text, strtab = d[t[4]:t[4] + t[5]], b"\0.text\0.shstrtab\0"
    body = text + strtab + b"\0" * (-len(strtab) % 8)
    hdr = bytearray(d[:64])
    struct.pack_into("<Q", hdr, 0x28, 64 + len(body))
    struct.pack_into("<HHH", hdr, 0x3A, 64, 3, 2)
    sh = lambda *v: struct.pack("<IIQQQQIIQQ", *v)
    return bytes(hdr) + body + sh(*[0] * 10) \
        + sh(1, 1, 6, 0, 64, len(text), 0, 0, 8, 0) \
        + sh(7, 3, 0, 0, 64 + len(text), len(strtab), 0, 0, 1, 0), 64, len(text)


def main():
    out, objs = pathlib.Path(sys.argv[1]), [pathlib.Path(p) for p in sys.argv[2:]]

    L = ['#include "progs.h"']
    rows = []
    for p in objs:
        n = p.stem
        d, off, size = repack(p.read_bytes())
        L.append(f"static const uint8_t elf_{n}[] __attribute__((aligned(8))) = {{{','.join(map(str, d))}}};")
        L.append(f"extern uint64_t nat_{n}(void *);")
        rows.append(f'    {{ "{n}", elf_{n}, {len(d)}, {off}, {size}, nat_{n} }},')
    L += ["const prog_t progs[] = {", *rows, "};", f"const unsigned progs_num = {len(rows)};", ""]
    out.write_text("\n".join(L))

    root = pathlib.Path(__file__).resolve().parents[2]
    N = ['#include "prog.h"', "#undef PROG_ENTRY"]
    for p in objs:
        src = next(s for s in (root / "bpf" / f"{p.stem}.c", root / "bpf32" / f"{p.stem}.c") if s.exists())
        N += [f"#define PROG_ENTRY u64 nat_{p.stem}(void *ctx)", f'#include "{src}"', "#undef PROG_ENTRY"]
    (out.parent / "native_gen.inc").write_text("\n".join(N) + "\n")


if __name__ == "__main__":
    main()
