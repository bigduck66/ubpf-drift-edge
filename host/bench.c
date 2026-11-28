/*
 * Хост-бенчмарк: качество детекторов и логики обработки на множестве
 * прогонов (seed'ов). Использует ровно те же заголовки, что и eBPF-программы,
 * поэтому оценивает именно тот алгоритм, который будет загружен на устройство.
 *
 * Выходные файлы (в каталог argv[1], по умолчанию results/):
 *   detectors.csv  — по сценарию и детектору: доля ложных тревог,
 *                    доля обнаружений, средняя/медианная задержка;
 *   processing.csv — доля аномалий до/после T0 для v1 static и v2 recal;
 *   timing.csv     — нативное время на отсчёт (нс) для каждой логики;
 *   trace_<scn>.csv— одна траектория (seed=1) для графиков.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "model.h"
#include "detectors.h"

#define RUNS   200
#define NS     4096
#define TT0    2048
#define DET_RAW DET_COUNT  /* PH по «сырому» y без модели — антипример */
#define NDET   (DET_COUNT + 1)

static const char *SCN_NAME[SCN_COUNT] = {"none", "abrupt", "gradual", "variance", "virtual"};
static const char *DET_NAME[NDET] = {"PH", "CUSUM", "ERR", "PH_raw"};

/* первая тревога детектора det в прогоне (seed, scn); -1 если не было */
static int first_alarm(int det, u64 seed, u32 scn)
{
    sensor_t s;
    ph_t ph; cusum_t cu; err_t er;
    sensor_init(&s, seed, scn, TT0);
    ph_init(&ph); cusum_init(&cu); err_init(&er);
    for (u32 t = 0; t < NS; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        i64 r = y - model_predict(x);
        int a = 0;
        switch (det) {
        case DET_PH:    a = ph_update(&ph, r); break;
        case DET_CUSUM: a = cusum_update(&cu, r); break;
        case DET_ERR:   a = err_update(&er, r); break;
        case DET_RAW:   a = ph_update(&ph, y - SIM_B0); break;
        }
        if (a)
            return (int)t;
    }
    return -1;
}

static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static void bench_detectors(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/detectors.csv", dir);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "scenario,detector,runs,false_alarm_rate,detection_rate,mean_delay,median_delay\n");
    printf("\n%-9s %-7s %8s %8s %10s %10s\n", "сценарий", "детект.", "ложн.", "обнар.", "ср.задерж", "медиана");
    for (u32 scn = 0; scn < SCN_COUNT; scn++) {
        int drift = scn == SCN_ABRUPT || scn == SCN_GRADUAL || scn == SCN_VARIANCE;
        for (int d = 0; d < NDET; d++) {
            int fa = 0, det = 0, nd = 0;
            int delays[RUNS];
            long sum = 0;
            for (int k = 0; k < RUNS; k++) {
                int t = first_alarm(d, (u64)k + 1, scn);
                if (t < 0) continue;
                if (t < TT0 || !drift) { fa++; continue; }
                det++;
                delays[nd++] = t - TT0;
                sum += t - TT0;
            }
            double mean = nd ? (double)sum / nd : -1;
            double med = -1;
            if (nd) { qsort(delays, nd, sizeof(int), cmp_int); med = delays[nd / 2]; }
            fprintf(f, "%s,%s,%d,%.3f,%.3f,%.1f,%.1f\n", SCN_NAME[scn], DET_NAME[d], RUNS,
                    (double)fa / RUNS, drift ? (double)det / RUNS : 0.0, mean, med);
            printf("%-9s %-7s %8.3f %8.3f %10.1f %10.1f\n", SCN_NAME[scn], DET_NAME[d],
                   (double)fa / RUNS, drift ? (double)det / RUNS : 0.0, mean, med);
        }
    }
    fclose(f);
}

static void bench_processing(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/processing.csv", dir);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "scenario,logic,anomaly_rate_before,anomaly_rate_after\n");
    printf("\n%-9s %-7s %12s %12s\n", "сценарий", "логика", "аном. до", "аном. после");
    for (u32 scn = 0; scn < SCN_COUNT; scn++) {
        for (int v = 0; v < 2; v++) {
            long before = 0, after = 0;
            for (int k = 0; k < RUNS; k++) {
                sensor_t s;
                recal_t p;
                sensor_init(&s, (u64)k + 1, scn, TT0);
                recal_init(&p);
                for (u32 t = 0; t < NS; t++) {
                    i64 x, y;
                    sensor_read(&s, t, &x, &y);
                    int a = v == 0 ? proc_static_step(x, y) : proc_recal_step(&p, x, y);
                    if (a) { if (t < TT0) before++; else after++; }
                }
            }
            double rb = (double)before / ((double)RUNS * TT0);
            double ra = (double)after / ((double)RUNS * (NS - TT0));
            fprintf(f, "%s,%s,%.5f,%.5f\n", SCN_NAME[scn], v ? "v2_recal" : "v1_static", rb, ra);
            printf("%-9s %-7s %12.4f %12.4f\n", SCN_NAME[scn], v ? "recal" : "static", rb, ra);
        }
    }
    fclose(f);
}

static double now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e9 + ts.tv_nsec;
}

static volatile long sink;

static void bench_timing(const char *dir)
{
    const char *names[] = {"sensor_only", "PH", "CUSUM", "ERR", "v1_static", "v2_recal"};
    const int REP = 2000;
    char path[512];
    snprintf(path, sizeof path, "%s/timing.csv", dir);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "logic,ns_per_sample_native_host\n");
    printf("\nнативное время на отсчёт (хост, включая симуляцию датчика):\n");
    for (int m = 0; m < 6; m++) {
        double t0 = now_ns();
        long acc = 0;
        for (int rep = 0; rep < REP; rep++) {
            sensor_t s; ph_t ph; cusum_t cu; err_t er; recal_t p;
            sensor_init(&s, (u64)rep + 1, SCN_ABRUPT, TT0);
            ph_init(&ph); cusum_init(&cu); err_init(&er); recal_init(&p);
            for (u32 t = 0; t < NS; t++) {
                i64 x, y;
                sensor_read(&s, t, &x, &y);
                i64 r = y - model_predict(x);
                switch (m) {
                case 0: acc += r; break;
                case 1: acc += ph_update(&ph, r); break;
                case 2: acc += cusum_update(&cu, r); break;
                case 3: acc += err_update(&er, r); break;
                case 4: acc += proc_static_step(x, y); break;
                case 5: acc += proc_recal_step(&p, x, y); break;
                }
            }
        }
        sink = acc;
        double ns = (now_ns() - t0) / ((double)REP * NS);
        fprintf(f, "%s,%.2f\n", names[m], ns);
        printf("  %-12s %6.2f нс\n", names[m], ns);
    }
    fclose(f);
}

/*
 * Компромисс «ложные тревоги / задержка» для CUSUM: перебор порога h
 * (k фиксирован = 1 sigma). Ложные тревоги — на сценарии none,
 * задержка — на gradual (самый трудный для обнаружения сдвиг среднего).
 * Логика повторяет cusum_update, но с параметрами во время выполнения.
 */
static void bench_sweep(const char *dir)
{
    const double hs[] = {0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0};
    const int NH = sizeof hs / sizeof hs[0];
    char path[512];
    snprintf(path, sizeof path, "%s/cusum_sweep.csv", dir);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "h_sigma,false_alarm_rate,gradual_detection_rate,gradual_mean_delay\n");
    printf("\nCUSUM: перебор порога h (в единицах sigma=0.5)\n");
    printf("  %6s %8s %8s %10s\n", "h/sig", "ложн.", "обнар.", "задержка");
    for (int i = 0; i < NH; i++) {
        i64 H = (i64)(hs[i] * 0.5 * 65536.0), K = CUSUM_K;
        int fa = 0, det = 0;
        long dsum = 0;
        for (u32 scn = SCN_NONE; scn <= SCN_GRADUAL; scn += SCN_GRADUAL) {
            for (int k = 0; k < RUNS; k++) {
                sensor_t s;
                i64 sp = 0, sn = 0;
                int alarm = -1;
                sensor_init(&s, (u64)k + 1, scn, TT0);
                for (u32 t = 0; t < NS; t++) {
                    i64 x, y;
                    sensor_read(&s, t, &x, &y);
                    i64 r = y - model_predict(x);
                    sp = fx_max(0, sp + r - K);
                    sn = fx_max(0, sn - r - K);
                    if (t + 1 >= DET_WARMUP && (sp > H || sn > H)) { alarm = (int)t; break; }
                }
                if (scn == SCN_NONE) { if (alarm >= 0) fa++; }
                else if (alarm >= TT0) { det++; dsum += alarm - TT0; }
                else if (alarm >= 0) fa++;
            }
        }
        double far = (double)fa / (2.0 * RUNS);
        double dr = (double)det / RUNS;
        double md = det ? (double)dsum / det : -1;
        fprintf(f, "%.1f,%.3f,%.3f,%.1f\n", hs[i], far, dr, md);
        printf("  %6.1f %8.3f %8.3f %10.1f\n", hs[i], far, dr, md);
    }
    fclose(f);
}

static void dump_traces(const char *dir)
{
    for (u32 scn = 0; scn < SCN_COUNT; scn++) {
        char path[512];
        snprintf(path, sizeof path, "%s/trace_%s.csv", dir, SCN_NAME[scn]);
        FILE *f = fopen(path, "w");
        if (!f) { perror(path); exit(1); }
        fprintf(f, "t,x,y,residual,anom_static,anom_recal\n");
        sensor_t s;
        recal_t p;
        sensor_init(&s, 1, scn, TT0);
        recal_init(&p);
        for (u32 t = 0; t < NS; t++) {
            i64 x, y;
            sensor_read(&s, t, &x, &y);
            int a1 = proc_static_step(x, y);
            int a2 = proc_recal_step(&p, x, y);
            fprintf(f, "%u,%.4f,%.4f,%.4f,%d,%d\n", t, x / 65536.0, y / 65536.0,
                    (y - model_predict(x)) / 65536.0, a1, a2);
        }
        fclose(f);
        /* индексы первых тревог для этой траектории */
        snprintf(path, sizeof path, "%s/trace_%s_alarms.csv", dir, SCN_NAME[scn]);
        f = fopen(path, "w");
        fprintf(f, "detector,first_alarm\n");
        for (int d = 0; d < NDET; d++)
            fprintf(f, "%s,%d\n", DET_NAME[d], first_alarm(d, 1, scn));
        fclose(f);
    }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "results";
    printf("прогонов на сценарий: %d, отсчётов: %d, изменение в t0=%d\n", RUNS, NS, TT0);
    bench_detectors(dir);
    bench_processing(dir);
    bench_timing(dir);
    bench_sweep(dir);
    dump_traces(dir);
    printf("\nCSV записаны в %s/\n", dir);
    return 0;
}
