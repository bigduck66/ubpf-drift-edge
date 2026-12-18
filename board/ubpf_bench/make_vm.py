#!/usr/bin/env python3
import pathlib, shutil, sys

src, dst, variant = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3]
here = pathlib.Path(__file__).parent
shutil.rmtree(dst, ignore_errors=True)
shutil.copytree(src, dst, ignore=shutil.ignore_patterns(".git", "target", "examples", "tests"))

toml = (dst / "Cargo.toml").read_text()
(dst / "Cargo.toml").write_text(toml.split("# Examples that depend on")[0])

if variant == "fixed":
    p = dst / "src/jit_thumbv7em.rs"
    s = p.read_text()

    def sub(old, new):
        global s
        if s.count(old) != 1:
            sys.exit(f"jit_thumbv7em.rs изменился, не найдено место для правки: {old!r}")
        s = s.replace(old, new)

    sub("    jumps: Vec<Jump>,\n}",
        "    jumps: Vec<Jump>,\n"
        "    fixed_jumps: Vec<(usize, usize, Option<Condition>)>,\n}")
    sub("            jumps: vec![],\n", "            jumps: vec![],\n            fixed_jumps: vec![],\n")
    sub("            match insn.opc {\n                // BPF_LD class",
        "            if self.emit_fixed(mem, &insn, insn_ptr, text.len() / ebpf::INSN_SIZE - 1) {\n"
        "                insn_ptr += 1;\n                continue;\n            }\n\n"
        "            match insn.opc {\n                // BPF_LD class")
    sub("                    I::MoveImmediate { rd: dst, imm: insn.imm as i32}.emit_into(mem)?;",
        "                    f_mov_imm(mem, dst, insn.imm as u32);")
    sub("        // Move register 0 into R0\n",
        "        self.pc_locations[insn_ptr] = mem.offset;\n\n"
        "        // Move register 0 into R0\n")
    sub("        jit.resolve_jumps(&mut mem)?;\n",
        "        jit.resolve_jumps(&mut mem)?;\n        jit.resolve_fixed_jumps(&mut mem);\n")
    sub("        Self::log_program_contents(&mem.contents, mem.offset, mem.text_offset);\n", "")
    p.write_text(s + (here / "jit_fixed.rs").read_text())
elif variant != "upstream":
    sys.exit("variant: upstream | fixed")
