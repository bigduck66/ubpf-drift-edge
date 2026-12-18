#ifndef MODEL_H
#define MODEL_H

#include "sensor_sim.h"

#ifndef MODEL_A0
#define MODEL_A0 SIM_A0
#endif
#ifndef MODEL_B0
#define MODEL_B0 SIM_B0
#endif
#define MODEL_SIGMA0 SIM_SIGMA0
#define ANOM_K       FX(3.0)

INLINE i64 model_predict(i64 x) { return fx_mul(MODEL_A0, x) + MODEL_B0; }

INLINE int proc_static_step(i64 x, i64 y)
{
    i64 r = y - model_predict(x);
    return fx_abs(r) > fx_mul(ANOM_K, MODEL_SIGMA0);
}

#define RECAL_BIAS_SHIFT 6
#define RECAL_MAE_SHIFT  7

typedef struct {
    i64 bias;
    i64 mae;
} recal_t;

INLINE void recal_init(recal_t *p)
{
    p->bias = 0;
    p->mae = fx_mul(FX(0.7979), MODEL_SIGMA0);
}

INLINE int proc_recal_step(recal_t *p, i64 x, i64 y)
{
    i64 r = y - model_predict(x) - p->bias;

    int anomaly = fx_abs(r) > fx_mul(FX(3.76), p->mae);

    i64 rc = fx_max(fx_min(r, fx_mul(FX(8.0), p->mae)), -fx_mul(FX(8.0), p->mae));
    p->bias = fx_ewma(p->bias, p->bias + rc, RECAL_BIAS_SHIFT);
    p->mae  = fx_ewma(p->mae, fx_abs(rc), RECAL_MAE_SHIFT);
    return anomaly;
}

#endif
