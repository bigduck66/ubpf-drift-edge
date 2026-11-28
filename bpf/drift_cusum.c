/*
 * Детектор дрейфа CUSUM поверх модели y_hat = A0*x + B0.
 * Прогоняет N_SAMPLES отсчётов сценария SCENARIO (изменение в T0).
 * Возврат: индекс первой тревоги + 1 (0 — тревоги не было).
 */
#include "prog.h"
#include "model.h"
#include "detectors.h"

PROG_ENTRY
{
    UNUSED(ctx);
    sensor_t s;
    cusum_t det;
    sensor_init(&s, SEED, SCENARIO, T0);
    cusum_init(&det);

    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        if (cusum_update(&det, y - model_predict(x)))
            return (u64)t + 1;
    }
    return 0;
}
