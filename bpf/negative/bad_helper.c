/*
 * НЕГАТИВНЫЙ ТЕСТ: вызов несуществующего хелпера.
 * В eBPF хелпер вызывается по номеру (call imm). Верификатор µBPF
 * проверяет, что номер входит в разрешённый набор, и должен отклонить
 * программу ещё до выполнения.
 */
#include "prog.h"

static u64 (*const bpf_no_such_helper)(u64) = (void *)999;

PROG_ENTRY
{
    UNUSED(ctx);
    return bpf_no_such_helper(1);
}
