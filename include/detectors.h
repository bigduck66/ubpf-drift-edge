/*
 * Детекторы изменений в потоке остатков модели r_t (Q16).
 * Все работают за O(1) памяти и O(1) операций на отсчёт, без деления.
 *
 *   PH   — двусторонний тест Пейджа–Хинкли относительно скользящего (EWMA)
 *          среднего. Ловит сдвиги среднего, в т.ч. постепенные.
 *   CUSUM— двусторонний CUSUM относительно известного целевого среднего 0
 *          (модель обучена => остаток в норме центрирован). Быстрее всего
 *          реагирует на резкие сдвиги.
 *   ERR  — односторонний CUSUM по |r|: следит за ростом ошибки модели.
 *          Единственный из трёх, кто видит рост дисперсии (SCN_VARIANCE),
 *          т.к. среднее остатка там не меняется.
 *
 * Пороги подобраны так, чтобы при 4096 отсчётах в стационарном режиме
 * ложные тревоги были редкими (см. results/ и docs/experiments.md).
 */
#ifndef DETECTORS_H
#define DETECTORS_H

#include "fixed.h"

#define DET_PH    0
#define DET_CUSUM 1
#define DET_ERR   2
#define DET_COUNT 3

#ifndef DET_WARMUP
#define DET_WARMUP 128      /* отсчётов на «прогрев» без тревог */
#endif

/* ---- Page–Hinkley ---- */
#ifndef PH_DELTA
#define PH_DELTA  FX(0.25)  /* допуск: меньшие сдвиги считаем нормой */
#endif
#ifndef PH_LAMBDA
#define PH_LAMBDA FX(25.0)  /* порог тревоги */
#endif
#define PH_MEAN_SHIFT 9     /* EWMA среднего, окно ~512 */

typedef struct {
    i64 mean;
    i64 up, up_min;
    i64 dn, dn_max;
    u32 n;
    u32 k;      /* текущий сдвиг EWMA среднего */
} ph_t;

INLINE void ph_init(ph_t *d)
{
    d->mean = 0; d->up = 0; d->up_min = 0; d->dn = 0; d->dn_max = 0; d->n = 0; d->k = 0;
}

INLINE int ph_update(ph_t *d, i64 r)
{
    d->n++;
    /*
     * Пока n < 2^PH_MEAN_SHIFT, шаг EWMA = 2^-floor(log2 n): это
     * приближает кумулятивное среднее без деления и не даёт среднему
     * «залипнуть» на первых отсчётах. Затем — обычный EWMA.
     */
    if (d->k < PH_MEAN_SHIFT && ((u32)2 << d->k) <= d->n)
        d->k++;
    d->mean = d->n == 1 ? r : fx_ewma(d->mean, r, (int)d->k);

    /* суммы копим только после прогрева, когда среднее уже оценено */
    if (d->n < DET_WARMUP)
        return 0;

    d->up += r - d->mean - PH_DELTA;
    d->up_min = fx_min(d->up_min, d->up);
    d->dn += r - d->mean + PH_DELTA;
    d->dn_max = fx_max(d->dn_max, d->dn);

    return (d->up - d->up_min > PH_LAMBDA) || (d->dn_max - d->dn > PH_LAMBDA);
}

/* ---- CUSUM ---- */
#ifndef CUSUM_K
#define CUSUM_K FX(0.5)     /* = 1 sigma: настроен на сдвиги >= 2 sigma */
#endif
#ifndef CUSUM_H
#define CUSUM_H FX(5.0)     /* = 10 sigma */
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

/* ---- ERR: CUSUM по абсолютной ошибке ---- */
#ifndef ERR_MAE0
#define ERR_MAE0 FX(0.40)   /* E|r| в норме: 0.5 * sqrt(2/pi) ≈ 0.399 */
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
