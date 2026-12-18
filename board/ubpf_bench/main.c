#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fmt.h"
#include "hashes/sha256.h"
#include "mutex.h"
#include "periph_conf.h"
#include "shell.h"
#include "thread.h"
#include "ztimer.h"
#include "progs.h"

typedef struct {
    uint64_t result;
    uint32_t load_us, min_us, sum_us, heap_peak, code_bytes;
    char err[96];
} out_t;

extern int ub_interp(const uint8_t *p, size_t len, int raw_elf, uint32_t repeat, out_t *o);
extern int ub_jit(uint8_t *elf, size_t len, uint8_t *buf, size_t cap, uint32_t repeat, out_t *o);

uint32_t bench_now_us(void) { return ztimer_now(ZTIMER_USEC); }

void __attribute__((noreturn)) bench_panic(const char *msg, size_t len)
{
    printf("PANIC %.*s\n", (int)len, msg);
    while (1) { thread_sleep(); }
}

#define ELF_MAX 2560
#define SLOTS   2
static uint8_t jit_code[8192] __attribute__((aligned(8)));
static uint8_t elf_copy[ELF_MAX] __attribute__((aligned(8)));

static struct { uint8_t elf[ELF_MAX]; uint32_t len, text_off, text_len; } slot[SLOTS]
    __attribute__((aligned(8)));
static int active = -1;

static char work_stack[8192] __attribute__((aligned(8)));
static struct {
    const uint8_t *elf; uint32_t elf_len, text_off, text_len;
    uint64_t (*native)(void *);
    char mode; uint32_t repeat; int rc; out_t out;
} job;
static mutex_t done = MUTEX_INIT_LOCKED;

static void *worker(void *arg)
{
    (void)arg;
    out_t *o = &job.out;
    switch (job.mode) {
    case 'n':
        o->min_us = UINT32_MAX;
        for (uint32_t i = 0; i < job.repeat; i++) {
            uint32_t t0 = bench_now_us();
            o->result = job.native(NULL);
            uint32_t dt = bench_now_us() - t0;
            if (dt < o->min_us) o->min_us = dt;
            o->sum_us += dt;
        }
        break;
    case 't': job.rc = ub_interp(job.elf + job.text_off, job.text_len, 0, job.repeat, o); break;
    case 'e': job.rc = ub_interp(job.elf, job.elf_len, 1, job.repeat, o); break;
    case 'j':
        memcpy(elf_copy, job.elf, job.elf_len);
        job.rc = ub_jit(elf_copy, job.elf_len, jit_code, sizeof(jit_code), job.repeat, o);
        break;
    }
    mutex_unlock(&done);
    return NULL;
}

static int run_job(const char *name, const char *mode, const char *repeat)
{
    job.mode = mode[0];
    job.repeat = atoi(repeat);
    if (!strchr("ntej", job.mode) || !job.repeat || job.elf_len > ELF_MAX
        || (job.mode == 'n' && !job.native)) {
        puts("ERR args");
        return 1;
    }
    memset(&job.out, 0, sizeof(job.out));
    job.rc = 0;

    uintptr_t *w = (uintptr_t *)(uintptr_t)work_stack;
    for (unsigned i = 0; i < sizeof(work_stack) / sizeof(*w); i++) {
        w[i] = (uintptr_t)&w[i];
    }
    kernel_pid_t pid = thread_create(work_stack, sizeof(work_stack), THREAD_PRIORITY_MAIN + 1,
                                     0, worker, NULL, "work");
    if (pid < 0) { puts("ERR busy"); return 1; }
    mutex_lock(&done);
    ztimer_sleep(ZTIMER_USEC, 1000);
    unsigned used = sizeof(work_stack) - thread_measure_stack_free(work_stack);
    char r[24];
    r[fmt_u64_dec(r, job.out.result)] = '\0';
    if (job.rc) {
        printf("ROW %s,%s,error,,,,,,,,%s\n", name, mode, job.out.err);
    }
    else {
        printf("ROW %s,%s,ok,%s,%lu,%lu,%lu,%lu,%u,%lu,\n", name, mode, r,
               (unsigned long)job.out.load_us, (unsigned long)job.out.min_us,
               (unsigned long)(job.out.sum_us / job.repeat),
               (unsigned long)job.out.heap_peak, used, (unsigned long)job.out.code_bytes);
    }
    return 0;
}

static int cmd_list(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("INFO core=%lu jit=%s\n", (unsigned long)CLOCK_CORECLOCK, JIT_VARIANT);
    for (unsigned i = 0; i < progs_num; i++) {
        printf("PROG %s,%lu,%lu\n", progs[i].name,
               (unsigned long)progs[i].text_len, (unsigned long)progs[i].elf_len);
    }
    puts("END");
    return 0;
}

static int cmd_run(int argc, char **argv)
{
    for (unsigned i = 0; argc == 4 && i < progs_num; i++) {
        const prog_t *p = &progs[i];
        if (strcmp(p->name, argv[1]) == 0) {
            job.elf = p->elf; job.elf_len = p->elf_len;
            job.text_off = p->text_off; job.text_len = p->text_len;
            job.native = p->native;
            return run_job(p->name, argv[2], argv[3]);
        }
    }
    puts("ERR usage");
    return 1;
}

static uint8_t rx[ELF_MAX], want[SHA256_DIGEST_LENGTH];
static uint32_t rx_len, rx_pos, rx_toff, rx_tlen;
static int rx_slot = -1;

static int cmd_put(int argc, char **argv)
{
    rx_slot = -1;
    if (argc != 6 || strlen(argv[5]) != 2 * SHA256_DIGEST_LENGTH) { puts("ERR usage"); return 1; }
    int s = atoi(argv[1]);
    rx_len = atoi(argv[2]); rx_toff = atoi(argv[3]); rx_tlen = atoi(argv[4]); rx_pos = 0;
    if (s < 0 || s >= SLOTS || rx_len > ELF_MAX || rx_toff > rx_len || rx_tlen > rx_len - rx_toff) {
        puts("ERR range");
        return 1;
    }
    fmt_hex_bytes(want, argv[5]);
    rx_slot = s;
    puts("+");
    return 0;
}

static int cmd_d(int argc, char **argv)
{
    size_t n = argc == 2 ? strlen(argv[1]) / 2 : 0;
    if (rx_slot < 0 || !n || n > rx_len - rx_pos) { puts("ERR data"); return 1; }
    fmt_hex_bytes(rx + rx_pos, argv[1]);
    rx_pos += n;
    if (rx_pos < rx_len) { puts("+"); return 0; }

    uint8_t got[SHA256_DIGEST_LENGTH];
    sha256(rx, rx_len, got);
    int s = rx_slot;
    rx_slot = -1;

    if (memcmp(got, want, sizeof(got)) != 0) { puts("ERR sha256"); return 1; }
    if (s == active) { puts("ERR slot active"); return 1; }
    memcpy(slot[s].elf, rx, rx_len);
    slot[s].len = rx_len; slot[s].text_off = rx_toff; slot[s].text_len = rx_tlen;
    puts("STORED");
    return 0;
}

static int cmd_act(int argc, char **argv)
{
    int s = argc == 2 ? atoi(argv[1]) : -1;
    if (s < 0 || s >= SLOTS || !slot[s].len) { puts("ERR slot"); return 1; }
    uint32_t t0 = bench_now_us();
    active = s;
    uint32_t dt = bench_now_us() - t0;
    printf("ACTIVE %d switch_us=%lu uptime_us=%lu\n", s, (unsigned long)dt, (unsigned long)bench_now_us());
    return 0;
}

static int cmd_exec(int argc, char **argv)
{
    if (argc != 3 || active < 0) { puts("ERR usage"); return 1; }
    job.elf = slot[active].elf; job.elf_len = slot[active].len;
    job.text_off = slot[active].text_off; job.text_len = slot[active].text_len;
    job.native = NULL;
    return run_job("slot", argv[1], argv[2]);
}

static const shell_command_t cmds[] = {
    { "list", "", cmd_list }, { "run", "", cmd_run }, { "put", "", cmd_put },
    { "d", "", cmd_d }, { "act", "", cmd_act }, { "exec", "", cmd_exec },
    { NULL, NULL, NULL }
};

int main(void)
{
    static char line[160];
    shell_run(cmds, line, sizeof(line));
    return 0;
}
