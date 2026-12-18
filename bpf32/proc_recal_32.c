#include "lite32.h"

PROG_ENTRY
{
    UNUSED(ctx);
    u32 s = L_SEED, before = 0, after = 0;
    l_recal_t p = { 0, L(0.39895) };
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i32 x, y;
        l_sensor(&s, t, &x, &y);
        if (l_recal_step(&p, l_resid(x, y))) {
            if (t < T0) before++; else after++;
        }
    }
    return (after << 16) | before;
}
