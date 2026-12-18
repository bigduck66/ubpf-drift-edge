#ifndef LITE32_H
#define LITE32_H

#include "prog.h"

#define L_SHIFT 12
#define L(x) ((i32)((x) * 4096.0 + ((x) >= 0 ? 0.5 : -0.5)))

INLINE i32 l_mul(i32 a, i32 b) { return (a * b) >> L_SHIFT; }
INLINE i32 l_abs(i32 a)        { return a < 0 ? -a : a; }
INLINE i32 l_max(i32 a, i32 b) { return a > b ? a : b; }
INLINE i32 l_min(i32 a, i32 b) { return a < b ? a : b; }

INLINE u32 l_rng(u32 *s)
{
    u32 x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}

INLINE i32 l_gauss(u32 *s, i32 sigma)
{
    i32 v = (i32)(l_rng(s) >> 20) + (i32)(l_rng(s) >> 20)
          + (i32)(l_rng(s) >> 20) + (i32)(l_rng(s) >> 20) - 8190;
    return l_mul((v * 7094) >> 12, sigma);
}

#if SCENARIO != 1
#error "lite32.h: реализован только сценарий ABRUPT (SCENARIO=1)"
#endif

INLINE void l_sensor(u32 *s, u32 t, i32 *x_out, i32 *y_out)
{
    i32 ph = (i32)(t & 255);
    i32 tri = ph < 128 ? ph : 256 - ph;
    i32 x = tri * 320 + l_gauss(s, L(0.2));
    i32 b = t >= T0 ? L(22.0) : L(20.0);
    *x_out = x;
    *y_out = l_mul(L(0.8), x) + b + l_gauss(s, L(0.5));
}

INLINE i32 l_resid(i32 x, i32 y) { return y - l_mul(L(0.8), x) - L(20.0); }

#define L_SEED ((u32)(SEED) * 0x9E3779B9u)
#define L_WARMUP 128

typedef struct { i32 mean20, up, up_min, dn, dn_max; u32 n, k; } l_ph_t;

INLINE int l_ph_update(l_ph_t *d, i32 r)
{
    d->n++;
    if (d->k < 9 && ((u32)2 << d->k) <= d->n)
        d->k++;
    i32 r20 = r * 256;
    d->mean20 = d->n == 1 ? r20 : d->mean20 + ((r20 - d->mean20) >> d->k);
    if (d->n < L_WARMUP)
        return 0;
    i32 e = r - (d->mean20 >> 8);
    d->up += e - L(0.25);
    d->up_min = l_min(d->up_min, d->up);
    d->dn += e + L(0.25);
    d->dn_max = l_max(d->dn_max, d->dn);
    return d->up - d->up_min > L(25.0) || d->dn_max - d->dn > L(25.0);
}

typedef struct { i32 sp, sn; u32 n; } l_cusum_t;

INLINE int l_cusum_update(l_cusum_t *d, i32 r)
{
    d->n++;
    d->sp = l_max(0, d->sp + r - L(0.5));
    d->sn = l_max(0, d->sn - r - L(0.5));
    if (d->n < L_WARMUP)
        return 0;
    return d->sp > L(5.0) || d->sn > L(5.0);
}

typedef struct { i32 s; u32 n; } l_err_t;

INLINE int l_err_update(l_err_t *d, i32 r)
{
    d->n++;
    d->s = l_max(0, d->s + l_abs(r) - L(0.60));
    if (d->n < L_WARMUP)
        return 0;
    return d->s > L(6.0);
}

INLINE int l_static_step(i32 r) { return l_abs(r) > L(1.5); }

typedef struct { i32 bias, mae; } l_recal_t;

INLINE int l_recal_step(l_recal_t *p, i32 r0)
{
    i32 r = r0 - p->bias;
    int anomaly = l_abs(r) > l_mul(L(3.76), p->mae);
    i32 lim = p->mae * 8;
    i32 rc = l_max(l_min(r, lim), -lim);
    p->bias += rc >> 6;
    p->mae  += (l_abs(rc) - p->mae) >> 7;
    return anomaly;
}

#endif
