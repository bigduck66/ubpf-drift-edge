#include <stdio.h>
#include <string.h>
#include "auto_init_utils.h"
#include "net/sock/udp.h"
#include "panic.h"
#include "periph/pm.h"
#include "periph/wdt.h"
#include "sched.h"
#include "thread.h"
#include "usb_board_reset.h"

#define MAGIC 0x5AFEC0DE
static struct { uint32_t magic, count; int code, pid; char msg[48]; } last
    __attribute__((section(".noinit")));

static char stack[1536];

void panic_app(core_panic_t code, const char *msg)
{
    last.count = last.magic == MAGIC ? last.count + 1 : 1;
    last.magic = MAGIC;
    last.code = code;
    last.pid = thread_getpid();
    strncpy(last.msg, msg, sizeof(last.msg) - 1);
    last.msg[sizeof(last.msg) - 1] = '\0';
    pm_reboot();
}

static size_t status(char *b, size_t cap)
{
    size_t n = last.magic == MAGIC
        ? snprintf(b, cap, "panics=%lu code=%d pid=%d msg=%s\n", (unsigned long)last.count,
                   last.code, last.pid, last.msg)
        : snprintf(b, cap, "panics=0\n");
    for (kernel_pid_t p = KERNEL_PID_FIRST; p <= KERNEL_PID_LAST && n < cap; p++) {
        thread_t *t = thread_get(p);
        if (t) {
            n += snprintf(b + n, cap - n, "%d %s free=%u/%u\n", p, thread_get_name(t),
                          (unsigned)thread_measure_stack_free(thread_get_stackstart(t)),
                          (unsigned)thread_get_stacksize(t));
        }
    }
    return n < cap ? n : cap;
}

static void *ctl(void *arg)
{
    (void)arg;
    static sock_udp_t sock;
    static char in[8], out[700];
    sock_udp_ep_t local = SOCK_IPV6_EP_ANY, rem;
    local.port = 9999;
    if (sock_udp_create(&sock, &local, NULL, 0) < 0) {
        return NULL;
    }
    wdt_setup_reboot(0, 8000);
    wdt_start();
    while (1) {
        ssize_t n = sock_udp_recv(&sock, in, sizeof(in), 1000000, &rem);
        wdt_kick();
        if (n != 3) continue;
        if (!memcmp(in, "rst", 3)) pm_reboot();
        if (!memcmp(in, "dfu", 3)) usb_board_reset_in_bootloader();
        if (!memcmp(in, "sta", 3)) sock_udp_send(&sock, out, status(out, sizeof(out)), &rem);
    }
}

static void board_ctl_init(void)
{
    thread_create(stack, sizeof(stack), THREAD_PRIORITY_MAIN - 3, THREAD_CREATE_STACKTEST,
                  ctl, NULL, "board_ctl");
}
AUTO_INIT(board_ctl_init, 9999);
