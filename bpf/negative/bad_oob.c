#include "prog.h"

PROG_ENTRY
{
    UNUSED(ctx);
    volatile u64 buf[4];
    volatile u64 idx = 4096;
    buf[0] = 1;
    buf[idx] = 0xdead;
    return buf[0];
}
