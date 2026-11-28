#!/usr/bin/env python3
"""Расшифровка значения r0 программы:  decode_result.py <program> <ответ CLI>.
Берёт последнее целое число из ответа устройства."""
import re
import sys

prog, text = sys.argv[1], " ".join(sys.argv[2:])
nums = re.findall(r"-?\d+", text)
if not nums:
    print("число в ответе не найдено")
    sys.exit(0)
r0 = int(nums[-1]) & ((1 << 64) - 1)
if prog.startswith("proc_"):
    print(f"аномалий до t0 = {r0 & 0xFFFFFFFF}, после t0 = {r0 >> 32}")
elif prog.startswith("drift_"):
    print("тревоги нет" if r0 == 0 else f"дрейф обнаружен на отсчёте t = {r0 - 1}")
else:
    print(r0)
