#!/usr/bin/env python3
import csv
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

D = sys.argv[1] if len(sys.argv) > 1 else "results"
INK, INK2, GRID = "#191919", "#666666", "#e6e6e6"
C = {"PH": "#257de0", "CUSUM": "#f47230", "ERR": "#00b894",
     "v1_static": "#257de0", "v2_recal": "#f47230"}
T0 = 2048
plt.rcParams.update({
    "font.size": 10, "axes.edgecolor": INK2, "axes.labelcolor": INK2,
    "xtick.color": INK2, "ytick.color": INK2, "axes.spines.top": False,
    "axes.spines.right": False, "axes.grid": True, "grid.color": GRID,
    "grid.linewidth": 0.6, "axes.axisbelow": True, "figure.dpi": 130,
    "legend.frameon": False, "axes.titlecolor": INK, "axes.titlesize": 11,
})


def rd(name):
    with open(os.path.join(D, name)) as f:
        return list(csv.DictReader(f))


def save(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(D, name))
    plt.close(fig)
    print("  ", os.path.join(D, name))


SCN_RU = {"abrupt": "внезапный (b += 2)", "gradual": "постепенный (a: 0.8→1.0)",
          "variance": "рост шума (σ ×3)", "virtual": "виртуальный (сдвиг x)", "none": "без изменений"}

fig, axes = plt.subplots(4, 1, figsize=(9, 9), sharex=True)
for ax, scn in zip(axes, ["abrupt", "gradual", "variance", "virtual"]):
    tr = rd(f"trace_{scn}.csv")
    t = [int(r["t"]) for r in tr]
    res = [float(r["residual"]) for r in tr]
    ax.plot(t, res, color="#9c9c9c", lw=0.6)
    ax.axvline(T0, color=INK, lw=1, ls="--")
    ax.text(T0 + 15, ax.get_ylim()[1] * 0.85 if scn != "virtual" else 1.6, "t0", color=INK, fontsize=9)
    al = {r["detector"]: int(r["first_alarm"]) for r in rd(f"trace_{scn}_alarms.csv")}
    for i, det in enumerate(["PH", "CUSUM", "ERR"]):
        if al[det] >= 0:
            ax.axvline(al[det], color=C[det], lw=2, label=f"{det}: t={al[det]}")
    ax.set_title(f"Остаток модели, сценарий «{SCN_RU[scn]}»", loc="left")
    ax.set_ylabel("y − ŷ, °C")
    if any(al[d] >= 0 for d in ["PH", "CUSUM", "ERR"]):
        ax.legend(loc="upper left", fontsize=8, ncol=3)
    else:
        ax.text(0.01, 0.85, "тревог нет — модель остаётся верной (так и должно быть)",
                transform=ax.transAxes, color=INK2, fontsize=9)
axes[-1].set_xlabel("номер отсчёта t")
save(fig, "fig_traces.png")

det = [r for r in rd("detectors.csv") if r["detector"] != "PH_raw"]
scns = ["abrupt", "gradual", "variance"]
fig, ax = plt.subplots(figsize=(9, 4))
w = 0.26
for i, d in enumerate(["PH", "CUSUM", "ERR"]):
    for j, s in enumerate(scns):
        r = next(x for x in det if x["scenario"] == s and x["detector"] == d)
        md, dr = float(r["mean_delay"]), float(r["detection_rate"])
        x = j + (i - 1) * (w + 0.02)
        h = md if md > 0 else 0
        ax.bar(x, h, w, color=C[d], label=d if j == 0 else None)
        lab = f"{md:.0f}" if dr >= 0.999 else (f"{md:.0f}\n({dr:.0%} обн.)" if dr > 0 else "нет")
        ax.text(x, max(h, 1) * 1.12, lab, ha="center", va="bottom", fontsize=8, color=INK)
ax.set_yscale("log")
ax.set_ylim(1, 5000)
ax.set_xticks(range(len(scns)), [SCN_RU[s] for s in scns])
ax.set_ylabel("средняя задержка, отсчётов (лог.)")
ax.set_title("Задержка обнаружения дрейфа (200 прогонов; ложных тревог — 0 у всех трёх)", loc="left")
ax.legend(loc="upper left", ncol=3)
save(fig, "fig_detection_delay.png")

pr = rd("processing.csv")
scns = ["none", "abrupt", "gradual", "variance", "virtual"]
fig, ax = plt.subplots(figsize=(9, 4))
w = 0.38
for i, v in enumerate(["v1_static", "v2_recal"]):
    for j, s in enumerate(scns):
        r = next(x for x in pr if x["scenario"] == s and x["logic"] == v)
        val = float(r["anomaly_rate_after"]) * 100
        x = j + (i - 0.5) * (w + 0.03)
        ax.bar(x, val, w, color=C[v], label=("v1 static" if i == 0 else "v2 recal") if j == 0 else None)
        ax.text(x, val * 1.15, f"{val:.2f}%" if val < 1 else f"{val:.0f}%", ha="center", fontsize=8, color=INK)
ax.set_yscale("log")
ax.set_ylim(0.01, 300)
ax.axhline(0.27, color=INK2, lw=1, ls=":")
ax.text(4.6, 0.32, "норма 3σ ≈ 0.27%", color=INK2, fontsize=8, ha="right")
ax.set_xticks(range(len(scns)), [SCN_RU[s] for s in scns], fontsize=8)
ax.set_ylabel("доля «аномалий» после t0, % (лог.)")
ax.set_title("Ложные аномалии после изменения: статическая логика vs перекалибруемая", loc="left")
ax.legend(loc="upper right")
save(fig, "fig_processing.png")

sw = rd("cusum_sweep.csv")
h = [float(r["h_sigma"]) for r in sw]
fig, (a1, a2) = plt.subplots(1, 2, figsize=(9, 3.5))
a1.plot(h, [float(r["false_alarm_rate"]) * 100 for r in sw], color=C["CUSUM"], lw=2, marker="o", ms=5)
a1.set_xlabel("порог h, в единицах σ"); a1.set_ylabel("ложные тревоги, % прогонов")
a1.set_title("Ложные тревоги", loc="left")
ok = [(x, float(r["gradual_mean_delay"])) for x, r in zip(h, sw) if float(r["gradual_mean_delay"]) > 0]
a2.plot([p[0] for p in ok], [p[1] for p in ok], color=C["CUSUM"], lw=2, marker="o", ms=5)
a2.set_xlabel("порог h, в единицах σ"); a2.set_ylabel("задержка, отсчётов")
a2.set_title("Задержка (постепенный дрейф)", loc="left")
for a in (a1, a2):
    a.axvline(10, color=INK2, lw=1, ls=":")
a2.set_xlim(2.5, 10.5); a1.set_xlim(0, 10.5)
a1.text(9.7, 50, "по умолч.\nh = 10σ", ha="right", fontsize=8, color=INK2)
save(fig, "fig_cusum_sweep.png")

p = os.path.join(D, "bpf_programs.csv")
if os.path.exists(p):
    bp = [r for r in rd("bpf_programs.csv") if not r["result"].startswith("rejected") and r["program"] != "hello"]
    bp.sort(key=lambda r: int(r["text_bytes"]))
    fig, ax = plt.subplots(figsize=(8, 3.6))
    names = [r["program"] for r in bp]
    vals = [int(r["text_bytes"]) for r in bp]
    ax.barh(names, vals, color="#257de0", height=0.6)
    for i, v in enumerate(vals):
        ax.text(v + 15, i, f"{v} Б", va="center", fontsize=8, color=INK)
    ax.set_xlabel("размер .text, байт (= объём OTA-обновления логики без подписи/манифеста)")
    ax.set_title("Размер eBPF-программ", loc="left")
    ax.grid(axis="y", visible=False)
    ax.set_xlim(0, max(vals) * 1.15)
    save(fig, "fig_bpf_sizes.png")

if os.path.exists(os.path.join(D, "board_ubpf_fixed.csv")):
    bd = {(r["program"], r["mode"]): int(r["min_us"]) / 1000
          for r in rd("board_ubpf_fixed.csv") if r["correct"] == "1"}
    progs = [("drift_ph_32", "детектор PH"), ("drift_cusum_32", "детектор CUSUM"),
             ("drift_err_32", "детектор ERR"), ("proc_static_32", "логика v1"),
             ("proc_recal_32", "логика v2")]
    modes = [("native", "нативный код", "#257de0"), ("jit", "JIT", "#f47230"),
             ("text", "интерпретатор", "#00b894")]
    fig, ax = plt.subplots(figsize=(9, 3.8))
    for m, name, color in modes:
        v = [bd[p, m] for p, _ in progs]
        ax.plot(v, range(len(progs)), "o", color=color, ms=10, mec="white", mew=2, label=name, clip_on=False)
        for i, x in enumerate(v):
            ax.annotate((f"{x:.1f}" if x < 20 else f"{x:.0f}").replace(".", ","), (x, i), (0, 8),
                        textcoords="offset points", ha="center", fontsize=8, color=INK)
    ax.set_xscale("log")
    ax.set_xlim(0.7, 600)
    ax.set_xticks([1, 10, 100], ["1", "10", "100"])
    ax.set_yticks(range(len(progs)), [n for _, n in progs])
    ax.set_ylim(len(progs) - 0.5, -0.7)
    ax.grid(axis="x", which="minor", visible=False)
    ax.set_xlabel("время прогона, мс (логарифмическая шкала)")
    fig.suptitle("Время выполнения на плате STM32F411, 96 МГц (32-битные программы)",
                 x=0.01, ha="left", fontsize=11, color=INK)
    fig.legend(loc="upper left", bbox_to_anchor=(0.005, 0.94), ncol=3, fontsize=9)
    fig.tight_layout(rect=(0, 0, 1, 0.9))
    fig.savefig(os.path.join(D, "fig_board_time.png"))
    plt.close(fig)
    print("  ", os.path.join(D, "fig_board_time.png"))

if os.path.exists(os.path.join(D, "board_ota.csv")) and os.path.exists(os.path.join(D, "board_reflash.csv")):
    def median(v):
        v = sorted(v)
        return (v[len(v) // 2] + v[(len(v) - 1) // 2]) / 2

    ota = [r for r in rd("board_ota.csv") if r["deliver_ms"]]
    fw = [r for r in rd("board_reflash.csv") if "native" in r["firmware"]]
    size = [median([int(r["elf_bytes"]) for r in ota]) / 1000, median([int(r["bytes"]) for r in fw]) / 1000]
    secs = [median([float(r["deliver_ms"]) for r in ota]) / 1000, median([float(r["reflash_s"]) for r in fw])]
    fig, axes = plt.subplots(1, 2, figsize=(9, 2.5), sharey=True)
    for ax, v, title, labels in (
            (axes[0], size, "Передаётся, КБ", [f"{x:.1f}".replace(".", ",") for x in size]),
            (axes[1], secs, "Время обновления, с", [f"{x:.2f}".replace(".", ",") for x in secs])):
        ax.barh([0, 1], v, height=0.4, color="#257de0")
        for i, x in enumerate(v):
            ax.annotate(labels[i], (x, i), (5, 0), textcoords="offset points", va="center", fontsize=9, color=INK)
        ax.set_yticks([0, 1], ["программа µBPF", "перепрошивка"])
        ax.set_ylim(1.5, -0.5)
        ax.set_xlim(0, max(v) * 1.18)
        ax.grid(axis="y", visible=False)
        ax.set_title(title, loc="left")
    save(fig, "fig_board_update.png")
