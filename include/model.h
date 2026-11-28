/*
 * «Модель» на устройстве и логика обработки, которую мы обновляем через µBPF.
 *
 * Модель — линейный предиктор температуры по нагрузке, обученный в режиме A:
 *     y_hat = A0 * x + B0
 * Остаток r = y - y_hat — то, что видят детекторы дрейфа: если P(y|x)
 * изменилась, меняется распределение r.
 *
 * Две версии логики обработки (аномалии = |r| > порога):
 *   v1 static : фиксированные A0, B0 и порог 3*sigma0 — дёшево, но
 *               после дрейфа модель «врёт» и поток ложных аномалий растёт;
 *   v2 recal  : онлайн-перекалибровка смещения (EWMA остатка) и
 *               адаптивный порог по оценке СКО (sigma ≈ 1.2533 * MAE).
 */
#ifndef MODEL_H
#define MODEL_H

#include "sensor_sim.h"

/* Параметры модели можно переопределить при сборке (-DMODEL_B0=...):
 * это «обновление параметров» без смены алгоритма. */
#ifndef MODEL_A0
#define MODEL_A0 SIM_A0
#endif
#ifndef MODEL_B0
#define MODEL_B0 SIM_B0
#endif
#define MODEL_SIGMA0 SIM_SIGMA0
#define ANOM_K       FX(3.0)       /* порог в единицах sigma */

INLINE i64 model_predict(i64 x) { return fx_mul(MODEL_A0, x) + MODEL_B0; }

/* ---- v1: статическая логика ---- */
INLINE int proc_static_step(i64 x, i64 y)
{
    i64 r = y - model_predict(x);
    return fx_abs(r) > fx_mul(ANOM_K, MODEL_SIGMA0);
}

/* ---- v2: перекалибруемая логика ---- */
#define RECAL_BIAS_SHIFT 6   /* EWMA смещения, окно ~64 отсчёта  */
#define RECAL_MAE_SHIFT  7   /* EWMA |r|, окно ~128 отсчётов      */

typedef struct {
    i64 bias;   /* оценка смещения остатка */
    i64 mae;    /* оценка среднего |r - bias| */
} recal_t;

INLINE void recal_init(recal_t *p)
{
    p->bias = 0;
    p->mae = fx_mul(FX(0.7979), MODEL_SIGMA0);   /* E|N(0,s)| = s*sqrt(2/pi) */
}

INLINE int proc_recal_step(recal_t *p, i64 x, i64 y)
{
    i64 r = y - model_predict(x) - p->bias;
    /* sigma ≈ 1.2533 * MAE  =>  порог 3*sigma ≈ 3.76 * MAE */
    int anomaly = fx_abs(r) > fx_mul(FX(3.76), p->mae);
    /* аномальные точки не обновляют оценки (робастность к выбросам),
     * но ограниченно: иначе при резком сдвиге модель никогда не догонит */
    i64 rc = fx_max(fx_min(r, fx_mul(FX(8.0), p->mae)), -fx_mul(FX(8.0), p->mae));
    p->bias = fx_ewma(p->bias, p->bias + rc, RECAL_BIAS_SHIFT);
    p->mae  = fx_ewma(p->mae, fx_abs(rc), RECAL_MAE_SHIFT);
    return anomaly;
}

#endif
