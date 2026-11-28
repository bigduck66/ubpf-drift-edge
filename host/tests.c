/* Юнит-тесты ядра (хост). Запуск: make test */
#include <stdio.h>
#include <math.h>

#include "model.h"
#include "detectors.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void test_fixed(void)
{
    CHECK(FX(1.0) == 65536, "FX(1.0)");
    CHECK(FX(-0.5) == -32768, "FX(-0.5)");
    CHECK(fx_abs(fx_mul(FX(0.8), FX(10.0)) - FX(8.0)) <= 4, "0.8*10 = %lld (допуск 4 ед. Q16)", (long long)fx_mul(FX(0.8), FX(10.0)));
    CHECK(fx_mul(FX(-2.0), FX(3.0)) == FX(-6.0), "-2*3");
    CHECK(fx_abs(FX(-1.25)) == FX(1.25), "abs");
    CHECK(fx_ewma(0, FX(1.0), 1) == FX(0.5), "ewma");
}

static void test_rng(void)
{
    rng_t a, b;
    rng_seed(&a, 7); rng_seed(&b, 7);
    for (int i = 0; i < 100; i++)
        CHECK(rng_next(&a) == rng_next(&b), "детерминизм");
    rng_seed(&a, 1);
    double s = 0, s2 = 0;
    const int N = 200000;
    for (int i = 0; i < N; i++) {
        double v = rng_gauss(&a, FX(0.5)) / 65536.0;
        s += v; s2 += v * v;
    }
    double mean = s / N, sd = sqrt(s2 / N - mean * mean);
    CHECK(fabs(mean) < 0.01, "среднее шума %f", mean);
    CHECK(fabs(sd - 0.5) < 0.01, "СКО шума %f", sd);
}

static void test_sensor(void)
{
    sensor_t s;
    sensor_init(&s, 3, SCN_ABRUPT, 100);
    double before = 0, after = 0;
    for (u32 t = 0; t < 200; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        double r = (y - model_predict(x)) / 65536.0;
        if (t < 100) before += r; else after += r;
    }
    CHECK(fabs(before / 100) < 0.2, "до t0 остаток ~0: %f", before / 100);
    CHECK(fabs(after / 100 - 2.0) < 0.2, "после t0 остаток ~2: %f", after / 100);

    sensor_init(&s, 3, SCN_VIRTUAL, 0);
    double rs = 0;
    for (u32 t = 0; t < 1000; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        rs += (y - model_predict(x)) / 65536.0;
    }
    CHECK(fabs(rs / 1000) < 0.1, "virtual drift не меняет остаток: %f", rs / 1000);
}

static int first(int det, u32 scn, u64 seed)
{
    sensor_t s; ph_t p; cusum_t c; err_t e;
    sensor_init(&s, seed, scn, 2048);
    ph_init(&p); cusum_init(&c); err_init(&e);
    for (u32 t = 0; t < 4096; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        i64 r = y - model_predict(x);
        int a = det == DET_PH ? ph_update(&p, r) : det == DET_CUSUM ? cusum_update(&c, r) : err_update(&e, r);
        if (a) return (int)t;
    }
    return -1;
}

static void test_detectors(void)
{
    for (int d = 0; d < DET_COUNT; d++) {
        for (u64 seed = 1; seed <= 20; seed++) {
            CHECK(first(d, SCN_NONE, seed) < 0, "det %d seed %llu: ложная тревога", d, (unsigned long long)seed);
            CHECK(first(d, SCN_VIRTUAL, seed) < 0, "det %d seed %llu: тревога на virtual", d, (unsigned long long)seed);
            int t = first(d, SCN_ABRUPT, seed);
            CHECK(t >= 2048 && t < 2048 + 64, "det %d seed %llu: abrupt обнаружен в %d", d, (unsigned long long)seed, t);
        }
    }
    int t = first(DET_ERR, SCN_VARIANCE, 1);
    CHECK(t >= 2048 && t < 2048 + 100, "ERR видит рост дисперсии: %d", t);
}

static void test_recal(void)
{
    sensor_t s;
    recal_t p;
    sensor_init(&s, 5, SCN_ABRUPT, 0);
    recal_init(&p);
    for (u32 t = 0; t < 1000; t++) {
        i64 x, y;
        sensor_read(&s, t, &x, &y);
        proc_recal_step(&p, x, y);
    }
    CHECK(fabs(p.bias / 65536.0 - 2.0) < 0.2, "смещение перекалибровано: %f", p.bias / 65536.0);
}

int main(void)
{
    test_fixed();
    test_rng();
    test_sensor();
    test_detectors();
    test_recal();
    if (fails) { printf("%d проверок не прошло\n", fails); return 1; }
    printf("все юнит-тесты прошли\n");
    return 0;
}
