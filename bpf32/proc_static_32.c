#include "lite32.h"

PROG_ENTRY
{
    UNUSED(ctx);
    u32 s = L_SEED, before = 0, after = 0;
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i32 x, y;
        l_sensor(&s, t, &x, &y);
        if (l_static_step(l_resid(x, y))) {
            if (t < T0) before++; else after++;
        }
    }
    return (after << 16) | before;
}
