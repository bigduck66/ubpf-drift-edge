/*
 * Симулятор пары датчиков на edge-устройстве.
 *
 *   x_t — «нагрузка» оборудования (0..10 усл. ед., треугольный режим + шум),
 *   y_t — температура узла, °C:  y = a * x + b + шум.
 *
 * Модель обучена в режиме A: a = 0.8, b = 20.0, sigma = 0.5.
 * Начиная с момента t0 включается один из сценариев изменения:
 *
 *   SCN_NONE      — изменений нет (контроль ложных тревог);
 *   SCN_ABRUPT    — внезапный концептуальный дрейф: b += 2.0
 *                   (замена/перекалибровка датчика, P(y|x) изменилась);
 *   SCN_GRADUAL   — постепенный концептуальный дрейф: a растёт 0.8 -> 1.0
 *                   за 1024 отсчёта (износ, ухудшение теплоотвода);
 *   SCN_VARIANCE  — рост шума: sigma 0.5 -> 1.5 (вибрация, деградация датчика);
 *   SCN_VIRTUAL   — «виртуальный» дрейф (covariate shift): меняется только
 *                   распределение x (+10), зависимость y(x) та же. Модель
 *                   остаётся верной — хороший детектор НЕ должен срабатывать.
 */
#ifndef SENSOR_SIM_H
#define SENSOR_SIM_H

#include "rng.h"

#define SCN_NONE     0
#define SCN_ABRUPT   1
#define SCN_GRADUAL  2
#define SCN_VARIANCE 3
#define SCN_VIRTUAL  4
#define SCN_COUNT    5

/* параметры режима A (на них «обучена» модель) */
#define SIM_A0      FX(0.8)
#define SIM_B0      FX(20.0)
#define SIM_SIGMA0  FX(0.5)

/* величины изменений */
#define SIM_DB          FX(2.0)   /* ABRUPT   */
#define SIM_DA          FX(0.2)   /* GRADUAL  */
#define SIM_RAMP_LOG2   10        /* GRADUAL: длина рампы 2^10 = 1024 */
#define SIM_SIGMA1      FX(1.5)   /* VARIANCE */
#define SIM_DX          FX(10.0)  /* VIRTUAL  */
#define SIM_X_NOISE     FX(0.2)

typedef struct {
    rng_t rng;
    u32 scenario;
    u32 t0;
} sensor_t;

INLINE void sensor_init(sensor_t *s, u64 seed, u32 scenario, u32 t0)
{
    rng_seed(&s->rng, seed);
    s->scenario = scenario;
    s->t0 = t0;
}

/* Отсчёт в момент t. Возврат через указатели: агрегаты по значению
 * в BPF-бэкенде не поддерживаются. */
INLINE void sensor_read(sensor_t *s, u32 t, i64 *x_out, i64 *y_out)
{
    i64 a = SIM_A0, b = SIM_B0, sigma = SIM_SIGMA0;

    /* треугольник периода 256: 0..128..0, масштаб 10/128 = 5120 в Q16 */
    i64 ph = (i64)(t & 255);
    i64 tri = ph < 128 ? ph : 256 - ph;
    i64 x = tri * 5120 + rng_gauss(&s->rng, SIM_X_NOISE);

    if (t >= s->t0) {
        u32 dt = t - s->t0;
        switch (s->scenario) {
        case SCN_ABRUPT:
            b += SIM_DB;
            break;
        case SCN_GRADUAL: {
            i64 k = dt < (1u << SIM_RAMP_LOG2) ? (i64)dt : (i64)(1u << SIM_RAMP_LOG2);
            a += (SIM_DA * k) >> SIM_RAMP_LOG2;
            break;
        }
        case SCN_VARIANCE:
            sigma = SIM_SIGMA1;
            break;
        case SCN_VIRTUAL:
            x += SIM_DX;
            break;
        default:
            break;
        }
    }

    *x_out = x;
    *y_out = fx_mul(a, x) + b + rng_gauss(&s->rng, sigma);
}

#endif
