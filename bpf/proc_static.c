/*
 * Логика обработки v1: статическая модель + порог 3*sigma0.
 * Возврат: (аномалий после T0) << 32 | (аномалий до T0).
 */
#include "prog.h"
#include "model.h"

PROG_ENTRY
{
    UNUSED(ctx);
    sensor_t s;
    u64 before = 0, after = 0;
    sensor_init(&s, SEED, SCENARIO, T0);

    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        if (proc_static_step(x, y)) {
            if (t < T0) before++; else after++;
        }
    }
    return (after << 32) | before;
}
