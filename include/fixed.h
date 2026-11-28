/*
 * Арифметика с фиксированной точкой Q16.16 в 64-битных регистрах.
 *
 * Почему не float: в наборе инструкций eBPF нет операций с плавающей точкой.
 * Почему не деление: знакового деления нет в eBPF до cpu=v4, а µBPF/rbpf
 * ориентирован на более ранний набор. Поэтому все «средние» — это EWMA
 * с коэффициентом 2^-k (сдвиг), а константы считаются на этапе компиляции.
 */
#ifndef FIXED_H
#define FIXED_H

#include "ubpf_types.h"

#define FX_SHIFT 16
#define FX_ONE   ((i64)1 << FX_SHIFT)

/* Константа из литерала: FX(0.8). Сворачивается компилятором, float в
 * байткод не попадает. */
#define FX(x) ((i64)((x) * 65536.0 + ((x) >= 0 ? 0.5 : -0.5)))

INLINE i64 fx_mul(i64 a, i64 b) { return (a * b) >> FX_SHIFT; }
INLINE i64 fx_abs(i64 a)        { return a < 0 ? -a : a; }
INLINE i64 fx_max(i64 a, i64 b) { return a > b ? a : b; }
INLINE i64 fx_min(i64 a, i64 b) { return a < b ? a : b; }

/* EWMA: m <- m + (v - m) / 2^k  (арифметический сдвиг) */
INLINE i64 fx_ewma(i64 m, i64 v, int k) { return m + ((v - m) >> k); }

#endif
