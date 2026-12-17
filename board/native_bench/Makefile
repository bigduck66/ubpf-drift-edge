# Нативный baseline на плате: та же логика, что в bpf/*.c, но скомпилированная
# прямо в прошивку RIOT (без виртуальной машины). Время меряется ztimer_usec.
#
#   make BOARD=weact-f411ce RIOTBASE=$HOME/micro-bpf/RIOT flash term
#
APPLICATION = ubpf_native_bench
BOARD ?= weact-f411ce
RIOTBASE ?= $(CURDIR)/../../../micro-bpf/RIOT
DEVELHELP ?= 0
QUIET ?= 1

USEMODULE += ztimer ztimer_usec fmt

CFLAGS += -I$(CURDIR)/../../include
# те же параметры эксперимента, что и у eBPF-программ
CFLAGS += -DN_SAMPLES=4096 -DT0=2048 -DSEED=1 -DSCENARIO=1

include $(RIOTBASE)/Makefile.include
