#include "prog.h"

PROG_ENTRY
{
    UNUSED(ctx);
    volatile u32 a[32];
    for (u32 i = 0; i < 32; i++)
        a[i] = i * i;
    u64 sum = 0;
    for (u32 i = 0; i < 32; i++)
        if ((a[i] & 1) == 0)
            sum += a[i];
    return sum;
}
