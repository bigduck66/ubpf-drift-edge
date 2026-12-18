#ifndef FIXED_H
#define FIXED_H

#include "ubpf_types.h"

#define FX_SHIFT 16
#define FX_ONE   ((i64)1 << FX_SHIFT)

#define FX(x) ((i64)((x) * 65536.0 + ((x) >= 0 ? 0.5 : -0.5)))

INLINE i64 fx_mul(i64 a, i64 b) { return (a * b) >> FX_SHIFT; }
INLINE i64 fx_abs(i64 a)        { return a < 0 ? -a : a; }
INLINE i64 fx_max(i64 a, i64 b) { return a > b ? a : b; }
INLINE i64 fx_min(i64 a, i64 b) { return a < b ? a : b; }

INLINE i64 fx_ewma(i64 m, i64 v, int k) { return m + ((v - m) >> k); }

#endif
