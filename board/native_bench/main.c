/*
 * Нативный baseline на микроконтроллере.
 *
 * Выполняет ту же логику, что и eBPF-программы из bpf/, с теми же
 * параметрами, и печатает результат (он должен совпасть с ответом µBPF)
 * и время выполнения в микросекундах. Каждая программа прогоняется
 * REPEAT раз, печатаются минимум и среднее.
 */
#include <stdio.h>
#include "ztimer.h"
#include "fmt.h"

#include "prog.h"
#include "model.h"
#include "detectors.h"

#define REPEAT 10

static u64 run_sensor_only(void)
{
    sensor_t s; i64 acc = 0;
    sensor_init(&s, SEED, SCENARIO, T0);
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y; sensor_read(&s, t, &x, &y);
        acc += y - model_predict(x);
    }
    return (u64)acc;
}

#define DRIFT_FN(name)                                              \
static u64 run_drift_##name(void)                                   \
{                                                                   \
    sensor_t s; name##_t d;                                         \
    sensor_init(&s, SEED, SCENARIO, T0); name##_init(&d);           \
    for (u32 t = 0; t < N_SAMPLES; t++) {                           \
        i64 x, y; sensor_read(&s, t, &x, &y);                       \
        if (name##_update(&d, y - model_predict(x)))                \
            return (u64)t + 1;                                      \
    }                                                               \
    return 0;                                                       \
}
DRIFT_FN(ph)
DRIFT_FN(cusum)
DRIFT_FN(err)

static u64 run_proc_static(void)
{
    sensor_t s; u64 before = 0, after = 0;
    sensor_init(&s, SEED, SCENARIO, T0);
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y; sensor_read(&s, t, &x, &y);
        if (proc_static_step(x, y)) { if (t < T0) before++; else after++; }
    }
    return (after << 32) | before;
}

static u64 run_proc_recal(void)
{
    sensor_t s; recal_t p; u64 before = 0, after = 0;
    sensor_init(&s, SEED, SCENARIO, T0); recal_init(&p);
    for (u32 t = 0; t < N_SAMPLES; t++) {
        i64 x, y; sensor_read(&s, t, &x, &y);
        if (proc_recal_step(&p, x, y)) { if (t < T0) before++; else after++; }
    }
    return (after << 32) | before;
}

static const struct { const char *name; u64 (*fn)(void); } progs[] = {
    { "sensor_only", run_sensor_only },
    { "drift_ph",    run_drift_ph },
    { "drift_cusum", run_drift_cusum },
    { "drift_err",   run_drift_err },
    { "proc_static", run_proc_static },
    { "proc_recal",  run_proc_recal },
};

int main(void)
{
    printf("ubpf native bench: N_SAMPLES=%d SCENARIO=%d REPEAT=%d\n",
           N_SAMPLES, SCENARIO, REPEAT);
    printf("program,result,min_us,avg_us\n");
    for (unsigned i = 0; i < sizeof(progs) / sizeof(progs[0]); i++) {
        u64 res = 0;
        uint32_t min = UINT32_MAX, sum = 0;
        for (int r = 0; r < REPEAT; r++) {
            uint32_t t0 = ztimer_now(ZTIMER_USEC);
            res = progs[i].fn();
            uint32_t dt = ztimer_now(ZTIMER_USEC) - t0;
            if (dt < min) min = dt;
            sum += dt;
        }
        char buf[24];
        buf[fmt_u64_dec(buf, res)] = '\0';   /* newlib-nano не печатает %llu */
        printf("%s,%s,%lu,%lu\n", progs[i].name, buf,
               (unsigned long)min, (unsigned long)(sum / REPEAT));
    }
    puts("done");
    return 0;
}
