/*
 * Логика обработки v2: модель с онлайн-перекалибровкой смещения
 * и адаптивным порогом. Та же сигнатура результата, что у proc_static,
 * поэтому её можно загрузить «поверх» v1 без изменения прошивки.
 * Возврат: (аномалий после T0) << 32 | (аномалий до T0).
 */
#include "prog.h"
#include "model.h"

PROG_ENTRY
{
    UNUSED(ctx);
    sensor_t s;
    recal_t p;
    u64 before = 0, after = 0;
    sensor_init(&s, SEED, SCENARIO, T0);
    recal_init(&p);

    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        if (proc_recal_step(&p, x, y)) {
            if (t < T0) before++; else after++;
        }
    }
    return (after << 32) | before;
}
