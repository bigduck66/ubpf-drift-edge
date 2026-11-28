/* Простейшая программа: проверка, что конвейер C -> eBPF -> µBPF работает. */
#include "prog.h"

PROG_ENTRY
{
    UNUSED(ctx);
    return 42;
}
