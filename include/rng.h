/*
 * Детерминированный генератор псевдослучайных чисел (xorshift64*)
 * и приближённо нормальный шум (сумма 4 равномерных, Ирвин–Холл).
 * Один и тот же seed даёт один и тот же поток и в eBPF, и на хосте —
 * это позволяет сверять результаты VM с нативной сборкой.
 */
#ifndef RNG_H
#define RNG_H

#include "fixed.h"

typedef struct {
    u64 s;
} rng_t;

INLINE void rng_seed(rng_t *r, u64 seed)
{
    r->s = seed ? seed * 0x9E3779B97F4A7C15ULL : 0x9E3779B97F4A7C15ULL;
}

INLINE u64 rng_next(rng_t *r)
{
    u64 x = r->s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    r->s = x;
    return x * 0x2545F4914F6CDD1DULL;
}

/* равномерное целое 0..65535 */
INLINE i64 rng_u16(rng_t *r) { return (i64)(rng_next(r) >> 48); }

/*
 * Шум с СКО sigma (Q16). Сумма 4 равномерных U[0,65535] имеет
 * среднее 131070 и СКО 65536/sqrt(3); умножение на sqrt(3) (Q16: 113512)
 * даёт СКО 1.0 в Q16.
 */
INLINE i64 rng_gauss(rng_t *r, i64 sigma)
{
    i64 s = rng_u16(r) + rng_u16(r) + rng_u16(r) + rng_u16(r) - 131070;
    i64 z = (s * 113512) >> 16;
    return fx_mul(z, sigma);
}

#endif
