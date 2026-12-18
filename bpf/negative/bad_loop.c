#include "prog.h"

PROG_ENTRY
{
    UNUSED(ctx);
    volatile u64 x = 0;
    for (;;)
        x++;
    return x;
}
