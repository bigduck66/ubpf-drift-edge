#include "prog.h"

PROG_ENTRY
{
    UNUSED(ctx);
    volatile u32 a[64];
    for (u32 i = 0; i < 64; i++)
        a[i] = (i * 7 + 3) & 255;
    u32 s1 = 0, s2 = 0;
    for (u32 k = 0; k < 64; k++)
        for (u32 i = 0; i < 64; i++) {
            s1 = (s1 + a[i]) % 255;
            s2 = (s2 + s1) % 255;
        }
    return (s2 << 8) | s1;
}
