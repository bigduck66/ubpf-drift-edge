/*
 * Обвязка точки входа eBPF-программы.
 *
 * В режиме BPF (clang -target bpf) объявляется единственная функция
 * в секции .text — её µBPF и вызывает (контекст в R1, результат в R0).
 *
 * В режиме HOST_RUN (обычный gcc) та же программа превращается в
 * исполняемый файл, который печатает результат. Это:
 *   - нативный baseline для сравнения времени;
 *   - эталон для сверки с выполнением байткода (tools/ebpf_ref_vm.py).
 */
#ifndef PROG_H
#define PROG_H

#include "ubpf_types.h"

/* Параметры эксперимента — переопределяются через -D при сборке.
 * Новая сборка с другими -D = новая версия логики для загрузки на устройство. */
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
