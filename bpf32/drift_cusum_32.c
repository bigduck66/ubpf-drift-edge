#include "lite32.h"

PROG_ENTRY
{
    UNUSED(ctx);
    u32 s = L_SEED;
    l_cusum_t d = {0};
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i32 x, y;
        l_sensor(&s, t, &x, &y);
        if (l_cusum_update(&d, l_resid(x, y)))
            return t + 1;
    }
    return 0;
}
