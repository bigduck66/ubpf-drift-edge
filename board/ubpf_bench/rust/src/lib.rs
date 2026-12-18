#![no_std]
extern crate alloc;

use alloc::collections::BTreeMap;
use alloc::string::String;
use core::alloc::{GlobalAlloc, Layout};
use core::ffi::c_void;
use core::fmt::Write;
use core::sync::atomic::{AtomicUsize, Ordering::Relaxed};
use rbpf::{EbpfVmMbuff, InterpreterVariant, JitMemory};

extern "C" {
    fn malloc(n: usize) -> *mut c_void;
    fn free(p: *mut c_void);
    fn bench_now_us() -> u32;
    fn bench_panic(msg: *const u8, len: usize) -> !;
}

struct Counting;
static CUR: AtomicUsize = AtomicUsize::new(0);
static PEAK: AtomicUsize = AtomicUsize::new(0);

unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 {
        let p = malloc(l.size()) as *mut u8;
        if !p.is_null() {
            let c = CUR.load(Relaxed) + l.size();
            CUR.store(c, Relaxed);
            if c > PEAK.load(Relaxed) { PEAK.store(c, Relaxed); }
        }
        p
    }
    unsafe fn dealloc(&self, p: *mut u8, l: Layout) {
        free(p as *mut c_void);
        CUR.store(CUR.load(Relaxed) - l.size(), Relaxed);
    }
}

#[global_allocator]
static A: Counting = Counting;

#[panic_handler]
fn panic(i: &core::panic::PanicInfo) -> ! {
    struct Buf([u8; 120], usize);
    impl Write for Buf {
        fn write_str(&mut self, s: &str) -> core::fmt::Result {
            for b in s.bytes() { if self.1 < self.0.len() { self.0[self.1] = b; self.1 += 1; } }
            Ok(())
        }
    }
    let mut b = Buf([0; 120], 0);
    let _ = write!(b, "{}", i);
    unsafe { bench_panic(b.0.as_ptr(), b.1) }
}

#[repr(C)]
pub struct Out {
    result: u64,
    load_us: u32,
    min_us: u32,
    sum_us: u32,
    heap_peak: u32,
    code_bytes: u32,
    err: [u8; 96],
}

fn fail(o: &mut Out, s: &str) -> i32 {
    let n = s.len().min(o.err.len() - 1);
    o.err[..n].copy_from_slice(&s.as_bytes()[..n]);
    o.err[n] = 0;
    -1
}

fn timed(o: &mut Out, repeat: u32, mut f: impl FnMut() -> Result<u64, String>) -> Result<(), String> {
    o.min_us = u32::MAX;
    o.sum_us = 0;
    for _ in 0..repeat {
        let t0 = unsafe { bench_now_us() };
        let r = f()?;
        let dt = unsafe { bench_now_us() }.wrapping_sub(t0);
        o.result = r;
        o.min_us = o.min_us.min(dt);
        o.sum_us += dt;
    }
    Ok(())
}

#[no_mangle]
pub unsafe extern "C" fn ub_interp(p: *const u8, len: usize, raw_elf: i32, repeat: u32, o: &mut Out) -> i32 {
    PEAK.store(CUR.load(Relaxed), Relaxed);
    let base = CUR.load(Relaxed);
    let prog = core::slice::from_raw_parts(p, len);
    let v = if raw_elf != 0 { InterpreterVariant::RawObjectFile } else { InterpreterVariant::Default };
    let t0 = bench_now_us();
    let vm = match EbpfVmMbuff::new(Some(prog), v) {
        Ok(vm) => vm,
        Err(e) => return fail(o, &e.error),
    };
    if let Err(e) = vm.verify_loaded_program() { return fail(o, &e.error); }
    o.load_us = bench_now_us().wrapping_sub(t0);
    let r = timed(o, repeat, || vm.execute_program(&[], &[], alloc::vec![]).map_err(|e| e.error));
    o.heap_peak = (PEAK.load(Relaxed) - base) as u32;
    match r { Ok(()) => 0, Err(e) => fail(o, &e) }
}

#[no_mangle]
pub unsafe extern "C" fn ub_jit(elf: *mut u8, len: usize, buf: *mut u8, cap: usize, repeat: u32, o: &mut Out) -> i32 {
    PEAK.store(CUR.load(Relaxed), Relaxed);
    let base = CUR.load(Relaxed);
    let prog = core::slice::from_raw_parts_mut(elf, len);
    let code = core::slice::from_raw_parts_mut(buf, cap);
    let helpers = BTreeMap::new();
    let t0 = bench_now_us();
    if let Err(e) = EbpfVmMbuff::verify_program(InterpreterVariant::RawObjectFile, prog) { return fail(o, &e.error); }
    let f = match JitMemory::new(prog, code, &helpers, true, false, InterpreterVariant::RawObjectFile) {
        Ok(m) => { o.code_bytes = m.offset as u32; m.get_prog() }
        Err(e) => return fail(o, &e.error),
    };
    core::arch::asm!("dsb", "isb");
    o.load_us = bench_now_us().wrapping_sub(t0);
    let r = timed(o, repeat, || Ok(f(core::ptr::null_mut(), 0, core::ptr::null_mut(), 0) as u64));
    o.heap_peak = (PEAK.load(Relaxed) - base) as u32;
    match r { Ok(()) => 0, Err(e) => fail(o, &e) }
}
