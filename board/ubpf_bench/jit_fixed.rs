const S1: u8 = 12;
const S2: u8 = 10;

fn h(m: &mut JitMemory, v: u32) { emit::<u16>(m, v as u16); }
fn w(m: &mut JitMemory, a: u32, b: u32) { h(m, a); h(m, b); }

fn f_mov_imm(m: &mut JitMemory, rd: u8, v: u32) {
    let r = rd as u32;
    if rd < 8 && v < 256 { return h(m, 0x2000 | r << 8 | v); }
    if !v < 256 { return w(m, 0xF06F, r << 8 | !v); }
    let wide = |op: u32, x: u32| (op | (x >> 11 & 1) << 10 | x >> 12,
                                  (x >> 8 & 7) << 12 | r << 8 | x & 0xFF);
    let (a, b) = wide(0xF240, v & 0xFFFF);
    w(m, a, b);
    if v >> 16 != 0 { let (a, b) = wide(0xF2C0, v >> 16); w(m, a, b); }
}

fn f_mov_reg(m: &mut JitMemory, rd: u8, rm: u8) {
    let (d, s) = (rd as u32, rm as u32);
    h(m, 0x4600 | (d & 8) << 4 | s << 3 | d & 7);
}

fn f_alu(m: &mut JitMemory, op16: u32, op32: u32, hw2: u32, rd: u8, rm: u8) {
    let (d, s) = (rd as u32, rm as u32);
    if rd < 8 && rm < 8 { h(m, op16 | s << 3 | d) }
    else { w(m, op32 | d, hw2 | d << 8 | s) }
}

fn f_add(m: &mut JitMemory, rd: u8, rm: u8) {
    let (d, s) = (rd as u32, rm as u32);
    h(m, 0x4400 | (d & 8) << 4 | s << 3 | d & 7);
}
fn f_sub(m: &mut JitMemory, rd: u8, rm: u8) {
    let (d, s) = (rd as u32, rm as u32);
    if rd < 8 && rm < 8 { h(m, 0x1A00 | s << 6 | d << 3 | d) }
    else { w(m, 0xEBA0 | d, d << 8 | s) }
}
fn f_addsub_imm(m: &mut JitMemory, rd: u8, rn: u8, v: i32) {
    let (d, n, a) = (rd as u32, rn as u32, v.unsigned_abs());
    if v == 0 && rd == rn { return; }
    if rd == rn && rd < 8 && a < 256 {
        return h(m, (if v < 0 { 0x3800 } else { 0x3000 }) | d << 8 | a);
    }
    if a < 4096 {
        return w(m, (if v < 0 { 0xF2A0 } else { 0xF200 }) | (a >> 11) << 10 | n,
                 (a >> 8 & 7) << 12 | d << 8 | a & 0xFF);
    }
    f_mov_imm(m, S1, v as u32);
    w(m, 0xEB00 | n, d << 8 | S1 as u32);
}

fn f_shift_imm(m: &mut JitMemory, kind: u32, rd: u8, imm: i32) {
    let (d, k) = (rd as u32, imm as u32 % 32);
    if k == 0 { return; }
    if rd < 8 { h(m, kind << 11 | k << 6 | d << 3 | d) }
    else { w(m, 0xEA4F, (k >> 2) << 12 | d << 8 | (k & 3) << 6 | kind << 4 | d) }
}

fn f_cmp(m: &mut JitMemory, rn: u8, rm: u8) {
    let (n, s) = (rn as u32, rm as u32);
    if rn < 8 && rm < 8 { h(m, 0x4280 | s << 3 | n) }
    else { h(m, 0x4500 | (n & 8) << 4 | s << 3 | n & 7) }
}
fn f_cmp_imm(m: &mut JitMemory, rn: u8, v: i32) {
    if rn < 8 && (0..256).contains(&v) { return h(m, 0x2800 | (rn as u32) << 8 | v as u32); }
    f_mov_imm(m, S1, v as u32);
    f_cmp(m, rn, S1);
}

fn f_mem(m: &mut JitMemory, op: u32, rt: u8, rn: u8, off: i16) {
    let (t, n, o) = (rt as u32, rn as u32, off as i32);
    if o >= 0 && o < 4096 { w(m, op | n, t << 12 | o as u32) }
    else if o < 0 && o > -256 { w(m, op - 0x80 | n, t << 12 | 0xC00 | (-o) as u32) }
    else {
        f_addsub_imm(m, S1, rn, o);
        w(m, op | S1 as u32, t << 12);
    }
}

impl JitCompiler {
    fn f_branch(&mut self, m: &mut JitMemory, at: usize, off: isize, cond: Option<Condition>) {
        self.fixed_jumps.push((m.offset, (at as isize + off + 1) as usize, cond));
        w(m, 0, 0);
    }

    fn emit_fixed(&mut self, m: &mut JitMemory, insn: &ebpf::Insn, at: usize, last: usize) -> bool {
        let (d, s, imm) = (map_register(insn.dst), map_register(insn.src), insn.imm);
        let class = insn.opc & 7;
        let is_reg = insn.opc & 8 != 0;
        match class {
            1 => {
                let op = match insn.opc & 0x18 { 0x10 => 0xF890, 0x08 => 0xF8B0, _ => 0xF8D0 };
                f_mem(m, op, d, s, insn.off);
                true
            }
            2 | 3 => {
                if insn.opc & 0xE0 != 0x60 { return false; }
                let op = match insn.opc & 0x18 { 0x10 => 0xF880, 0x08 => 0xF8A0, _ => 0xF8C0 };
                let rt = if class == 2 { f_mov_imm(m, S2, imm as u32); S2 } else { s };
                f_mem(m, op, rt, d, insn.off);
                true
            }
            4 | 7 => {

                let mut rm = |m: &mut JitMemory| if is_reg { s } else { f_mov_imm(m, S1, imm as u32); S1 };
                let (dd, s1) = (d as u32, S1 as u32);
                match insn.opc >> 4 {
                    0x0 => if is_reg { f_add(m, d, s) } else { f_addsub_imm(m, d, d, imm) },
                    0x1 => if is_reg { f_sub(m, d, s) } else { f_addsub_imm(m, d, d, imm.wrapping_neg()) },
                    0x2 => { let r = rm(m); f_alu(m, 0x4340, 0xFB00, 0xF000, d, r) }
                    0x3 => { let r = rm(m) as u32; w(m, 0xFBB0 | dd, 0xF0F0 | dd << 8 | r) }
                    0x4 => { let r = rm(m); f_alu(m, 0x4300, 0xEA40, 0, d, r) }
                    0x5 => { let r = rm(m); f_alu(m, 0x4000, 0xEA00, 0, d, r) }
                    0x6 => if is_reg { w(m, 0xFA00 | dd, 0xF000 | dd << 8 | s as u32) } else { f_shift_imm(m, 0, d, imm) },
                    0x7 => if is_reg { w(m, 0xFA20 | dd, 0xF000 | dd << 8 | s as u32) } else { f_shift_imm(m, 1, d, imm) },
                    0x8 => w(m, 0xF1C0 | dd, dd << 8),
                    0x9 => {
                        let r = if is_reg { s } else { f_mov_imm(m, S2, imm as u32); S2 } as u32;
                        w(m, 0xFBB0 | dd, 0xF0F0 | s1 << 8 | r);
                        w(m, 0xFB00 | s1, dd << 12 | dd << 8 | 0x10 | r);
                    }
                    0xA => { let r = rm(m); f_alu(m, 0x4040, 0xEA80, 0, d, r) }
                    0xB => if is_reg { f_mov_reg(m, d, s) } else { f_mov_imm(m, d, imm as u32) },
                    0xC => if is_reg { w(m, 0xFA40 | dd, 0xF000 | dd << 8 | s as u32) } else { f_shift_imm(m, 2, d, imm) },
                    _ => return false,
                }
                true
            }
            5 | 6 => {
                let cond = match insn.opc >> 4 {
                    0x0 => { self.f_branch(m, at, insn.off as isize, None); return true; }
                    0x1 => Condition::EQ,
                    0x2 => Condition::HI,
                    0x3 => Condition::CS,
                    0x4 => {
                        let r = if is_reg { s } else { f_mov_imm(m, S1, imm as u32); S1 };
                        w(m, 0xEA10 | d as u32, 0x0F00 | r as u32);
                        self.f_branch(m, at, insn.off as isize, Some(Condition::NE));
                        return true;
                    }
                    0x5 => Condition::NE,
                    0x6 => Condition::GT,
                    0x7 => Condition::GE,
                    0x9 => {
                        if at != last { self.f_branch(m, at, (last - at) as isize, None); }
                        return true;
                    }
                    0xA => Condition::CC,
                    0xB => Condition::LS,
                    0xC => Condition::LT,
                    0xD => Condition::LE,
                    _ => return false,
                };
                if is_reg { f_cmp(m, d, s) } else { f_cmp_imm(m, d, imm) }
                self.f_branch(m, at, insn.off as isize, Some(cond));
                true
            }
            _ => false,
        }
    }

    fn resolve_fixed_jumps(&self, m: &mut JitMemory) {
        for (at, target, cond) in &self.fixed_jumps {
            let o = (self.pc_locations[*target] as i32 - *at as i32 - 4) as u32;
            let s = o >> 31;
            let (a, b) = match cond {
                Some(c) => (0xF000 | s << 10 | (*c as u32) << 6 | o >> 12 & 0x3F,
                            0x8000 | (o >> 18 & 1) << 13 | (o >> 19 & 1) << 11 | o >> 1 & 0x7FF),
                None => {
                    let j = |bit: u32| (!(o >> bit) ^ s) & 1;
                    (0xF000 | s << 10 | o >> 12 & 0x3FF,
                     0x9000 | j(23) << 13 | j(22) << 11 | o >> 1 & 0x7FF)
                }
            };
            let mut p = JitMemory { contents: &mut *m.contents, offset: *at, text_offset: 0 };
            w(&mut p, a, b);
        }
    }
}
