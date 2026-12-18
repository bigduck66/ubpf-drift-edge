#ifndef PROG_H
#define PROG_H

#include "ubpf_types.h"

#ifndef N_SAMPLES
#define N_SAMPLES 4096
#endif
#ifndef T0
#define T0 2048
#endif
#ifndef SEED
#define SEED 1
#endif
#ifndef SCENARIO
#define SCENARIO 1
#endif

#ifdef HOST_RUN
int printf(const char *, ...);
#define PROG_ENTRY                                              \
    static u64 prog_entry(void *ctx);                           \
    int main(void)                                              \
    {                                                           \
        printf("%llu\n", (unsigned long long)prog_entry(0));    \
        return 0;                                               \
    }                                                           \
    static u64 prog_entry(void *ctx)
#else
#define PROG_ENTRY u64 prog_entry(void *ctx)
#endif

#define UNUSED(x) ((void)(x))

#endif
