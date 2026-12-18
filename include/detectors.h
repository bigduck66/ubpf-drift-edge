#ifndef DETECTORS_H
#define DETECTORS_H

#include "fixed.h"

#define DET_PH    0
#define DET_CUSUM 1
#define DET_ERR   2
#define DET_COUNT 3

#ifndef DET_WARMUP
#define DET_WARMUP 128
#endif

#ifndef PH_DELTA
#define PH_DELTA  FX(0.25)
#endif
#ifndef PH_LAMBDA
#define PH_LAMBDA FX(25.0)
#endif
#define PH_MEAN_SHIFT 9

typedef struct {
    i64 mean;
    i64 up, up_min;
    i64 dn, dn_max;
    u32 n;
    u32 k;
} ph_t;

INLINE void ph_init(ph_t *d)
{
    d->mean = 0; d->up = 0; d->up_min = 0; d->dn = 0; d->dn_max = 0; d->n = 0; d->k = 0;
}

INLINE int ph_update(ph_t *d, i64 r)
{
    d->n++;

    if (d->k < PH_MEAN_SHIFT && ((u32)2 << d->k) <= d->n)
        d->k++;
    d->mean = d->n == 1 ? r : fx_ewma(d->mean, r, (int)d->k);

    if (d->n < DET_WARMUP)
        return 0;

    d->up += r - d->mean - PH_DELTA;
    d->up_min = fx_min(d->up_min, d->up);
    d->dn += r - d->mean + PH_DELTA;
    d->dn_max = fx_max(d->dn_max, d->dn);

    return (d->up - d->up_min > PH_LAMBDA) || (d->dn_max - d->dn > PH_LAMBDA);
}

#ifndef CUSUM_K
#define CUSUM_K FX(0.5)
#endif
#ifndef CUSUM_H
#define CUSUM_H FX(5.0)
#endif

typedef struct {
    i64 sp, sn;
    u32 n;
} cusum_t;

INLINE void cusum_init(cusum_t *d) { d->sp = 0; d->sn = 0; d->n = 0; }

INLINE int cusum_update(cusum_t *d, i64 r)
{
    d->n++;
    d->sp = fx_max(0, d->sp + r - CUSUM_K);
    d->sn = fx_max(0, d->sn - r - CUSUM_K);
    if (d->n < DET_WARMUP)
        return 0;
    return d->sp > CUSUM_H || d->sn > CUSUM_H;
}

#ifndef ERR_MAE0
#define ERR_MAE0 FX(0.40)
#endif
#ifndef ERR_K
#define ERR_K    FX(0.20)
#endif
#ifndef ERR_H
#define ERR_H    FX(6.0)
#endif

typedef struct {
    i64 s;
    u32 n;
} err_t;

INLINE void err_init(err_t *d) { d->s = 0; d->n = 0; }

INLINE int err_update(err_t *d, i64 r)
{
    d->n++;
    d->s = fx_max(0, d->s + fx_abs(r) - ERR_MAE0 - ERR_K);
    if (d->n < DET_WARMUP)
        return 0;
    return d->s > ERR_H;
}

#endif
