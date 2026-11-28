/*
 * Базовые типы без libc.
 *
 * Код из include/ собирается в двух режимах:
 *   - clang -target bpf  : программа для µBPF (нет libc, нет float, стек 512 Б);
 *   - gcc/clang на хосте : тесты, бенчмарк качества, нативный baseline.
 * Поэтому здесь не подключаются <stdint.h> и прочие системные заголовки.
 */
#ifndef UBPF_TYPES_H
#define UBPF_TYPES_H

typedef __INT64_TYPE__  i64;
typedef __UINT64_TYPE__ u64;
typedef __INT32_TYPE__  i32;
typedef __UINT32_TYPE__ u32;

/*
 * Все вспомогательные функции обязаны встраиваться: в формате
 * «только секция .text» точка входа должна быть единственной функцией,
 * а bpf-to-bpf вызовы не всеми загрузчиками поддерживаются.
 */
#define INLINE static inline __attribute__((always_inline))

#endif
