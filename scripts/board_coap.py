#!/usr/bin/env python3
import argparse, asyncio, csv, ipaddress, os, pathlib, subprocess, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "board", "ubpf_bench"))
from gen_progs import repack
import aiocoap
from aiocoap import resource

ap = argparse.ArgumentParser()
ap.add_argument("--iface", required=True)
ap.add_argument("--board-ip", required=True)
ap.add_argument("--host-ip", required=True)
ap.add_argument("--netif", default="6", help="номер интерфейса внутри RIOT")
ap.add_argument("--key", required=True)
ap.add_argument("--riot", required=True, help="каталог RIOT (инструменты SUIT)")
ap.add_argument("--objs", required=True)
ap.add_argument("--plan", required=True, help="шаг:программа:слот:text|jit через запятую")
ap.add_argument("--rounds", type=int, default=1)
ap.add_argument("--csv")
ap.add_argument("--verbose", action="store_true")
ap.add_argument("--timeout", type=float, default=60)
ap.add_argument("--work", default="/tmp/coaproot")
ap.add_argument("--bad", choices=["sig", "payload"], help="испортить подпись или содержимое")
a = ap.parse_args()
W = pathlib.Path(a.work); W.mkdir(exist_ok=True)
files = {}
seq = int(time.time())
SUIT = f"{a.riot}/dist/tools/suit"


class Files(resource.Resource):
    def __init__(self, name): super().__init__(); self.name = name
    async def render_get(self, req):
        if a.verbose and not (req.opt.block2 and req.opt.block2.block_number):
            print('  плата запросила', self.name, flush=True)
        return aiocoap.Message(payload=files[self.name])


def prepare(prog, slot, mode):
    global seq
    seq += 1
    elf, off, n = repack((pathlib.Path(a.objs) / f"{prog}.o").read_bytes())
    data = elf if mode == "jit" else elf[off:off + n]
    (W / f"p{slot}.bin").write_bytes(data)
    run = lambda *c: subprocess.run(c, check=True, capture_output=True, cwd=W)
    run("python3", f"{SUIT}/gen_manifest.py", "--urlroot", f"coap://[{a.host_ip}]/", "--seqnr", str(seq),
        "-o", "suit.tmp", f"{W}/p{slot}.bin:0:ram:{slot}", "-C", "weact-f411ce")
    tool = f"{SUIT}/suit-manifest-generator/bin/suit-tool"
    run("python3", tool, "create", "-f", "suit", "-i", "suit.tmp", "-o", f"m{slot}")
    run("python3", tool, "sign", "-k", a.key, "-m", f"m{slot}", "-o", f"m{slot}.signed")
    man = bytearray((W / f"m{slot}.signed").read_bytes())
    if a.bad == "sig":
        i = man.find(b"\x58\x40")
        man[i + 10] ^= 1
    files[f"p{slot}.bin"] = bytes([data[0] ^ 1]) + data[1:] if a.bad == "payload" else data
    files[f"m{slot}"] = bytes(man)
    return len(data), len(man)


async def post(ctx, path, payload, timeout):
    req = aiocoap.Message(code=aiocoap.POST, payload=payload.encode(),
                          uri=f"coap://[{a.board_ip}%{a.iface}]/{path}")
    t = time.perf_counter()
    try:
        r = await asyncio.wait_for(ctx.request(req).response, timeout)
        return str(r.code), r.payload.decode(errors="replace"), (time.perf_counter() - t) * 1e3
    except Exception as e:
        return "нет ответа", repr(e), (time.perf_counter() - t) * 1e3


async def main():
    site = resource.Site()
    for s in range(2):
        for n in (f"p{s}.bin", f"m{s}"):
            site.add_resource([n], Files(n))
    ctx = await aiocoap.Context.create_server_context(site, bind=("::", None))
    ip = "".join(g for g in ipaddress.ip_address(a.host_ip).exploded.split(":") if g != "0000")
    rows = []
    for rnd in range(a.rounds):
        for item in a.plan.split(","):
            step, prog, slot, mode = item.split(":")
            slot = int(slot); jit = mode == "jit"
            cfg = slot << 1 | (3 if jit else 0) << 5 | 3 << 7 | jit << 10
            row = dict(round=rnd, step=step, program=prog, slot=slot, mode=mode, bytes="", manifest_bytes="", deploy_ms="")
            if not step.startswith("rollback"):
                row["bytes"], row["manifest_bytes"] = prepare(prog, slot, mode)
                c, p, ms = await post(ctx, "suit/pull", f"{ip}|m{slot}|{a.netif}|{cfg:x}||1", a.timeout)
                row["deploy_ms"] = f"{ms:.1f}"
                if not c.startswith("2."):
                    print(f"{step} {prog}: отказ {c} {p} ({ms:.0f} мс)")
                    rows.append({**row, "exec_ms": "", "response": f"{c} {p}"})
                    continue
            c, p, ms = await post(ctx, "short-execution", f"{cfg | jit << 11:04x}", a.timeout)
            rows.append({**row, "exec_ms": f"{ms:.1f}", "response": f"{c} {p}"})
            print(rows[-1], flush=True)
    if a.csv and rows:
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, rows[0].keys()); w.writeheader(); w.writerows(rows)
    await ctx.shutdown()

asyncio.run(main())
