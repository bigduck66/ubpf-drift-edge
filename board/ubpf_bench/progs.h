#ifndef PROGS_H
#define PROGS_H
#include <stdint.h>

typedef struct {
    const char *name;
    const uint8_t *elf;
    uint32_t elf_len, text_off, text_len;
    uint64_t (*native)(void *ctx);
} prog_t;

extern const prog_t progs[];
extern const unsigned progs_num;
#endif
