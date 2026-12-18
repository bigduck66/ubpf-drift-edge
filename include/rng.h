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

INLINE i64 rng_u16(rng_t *r) { return (i64)(rng_next(r) >> 48); }

INLINE i64 rng_gauss(rng_t *r, i64 sigma)
{
    i64 s = rng_u16(r) + rng_u16(r) + rng_u16(r) + rng_u16(r) - 131070;
    i64 z = (s * 113512) >> 16;
    return fx_mul(z, sigma);
}

#endif
