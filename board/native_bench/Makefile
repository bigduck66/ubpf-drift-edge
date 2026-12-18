APPLICATION = ubpf_native_bench
BOARD ?= weact-f411ce
RIOTBASE ?= $(CURDIR)/../../third_party/micro-bpf/RIOT
DEVELHELP ?= 0
QUIET ?= 1

USEMODULE += ztimer ztimer_usec fmt stdin

CFLAGS += -I$(CURDIR)/../../include
CFLAGS += -DN_SAMPLES=4096 -DT0=2048 -DSEED=1 -DSCENARIO=1

include $(RIOTBASE)/Makefile.include
