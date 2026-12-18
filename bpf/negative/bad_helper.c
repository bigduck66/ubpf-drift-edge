#include "prog.h"

static u64 (*const bpf_no_such_helper)(u64) = (void *)999;

PROG_ENTRY
{
    UNUSED(ctx);
    return bpf_no_such_helper(1);
}
