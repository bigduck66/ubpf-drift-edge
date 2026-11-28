# Сборка eBPF-программ для µBPF и хостовых инструментов.
#
#   make            — eBPF-программы + хостовые бинарники
#   make test       — юнит-тесты + сверка байткода с нативной сборкой
#   make bench      — бенчмарк качества детекторов -> results/*.csv
#   make report     — таблица размеров и графики -> results/
#   make SCENARIO=3 — пересобрать программы под другой сценарий
#                     (0 none, 1 abrupt, 2 gradual, 3 variance, 4 virtual)

CLANG    ?= clang
CC       ?= gcc
PYTHON   ?= python3

N_SAMPLES ?= 4096
T0        ?= 2048
SEED      ?= 1
SCENARIO  ?= 1

DEFS      = -DN_SAMPLES=$(N_SAMPLES) -DT0=$(T0) -DSEED=$(SEED) -DSCENARIO=$(SCENARIO)
# -mcpu=v2: без инструкций класса JMP32 (v3), которые rbpf/µBPF может не знать
BPF_FLAGS = -O2 -target bpf -mcpu=v2 -Iinclude -Wall -Wextra -Werror $(DEFS)
HOST_FLAGS= -O2 -Iinclude -Wall -Wextra $(DEFS)

PROGS    := $(basename $(notdir $(wildcard bpf/*.c)))
NEG      := $(basename $(notdir $(wildcard bpf/negative/*.c)))
HEADERS  := $(wildcard include/*.h)

BPF_OBJS := $(PROGS:%=build/bpf/%.o) $(NEG:%=build/bpf/%.o) \
            build/bpf/proc_static_b22.o
HOST_BIN := $(PROGS:%=build/host/%)

.PHONY: all bpf host test bench report clean
all: bpf host

bpf: $(BPF_OBJS)
host: $(HOST_BIN) build/bench build/tests

build/bpf/%.o: bpf/%.c $(HEADERS) | build/bpf
	$(CLANG) $(BPF_FLAGS) -c $< -o $@

build/bpf/%.o: bpf/negative/%.c $(HEADERS) | build/bpf
	$(CLANG) $(BPF_FLAGS) -c $< -o $@

# «Обновление параметров»: та же логика v1, но с перекалиброванным
# смещением модели B0 = 22.0 (новое значение после ABRUPT-дрейфа)
build/bpf/proc_static_b22.o: bpf/proc_static.c $(HEADERS) | build/bpf
	$(CLANG) $(BPF_FLAGS) -DMODEL_B0='FX(22.0)' -c $< -o $@

build/host/%: bpf/%.c $(HEADERS) | build/host
	$(CC) $(HOST_FLAGS) -DHOST_RUN $< -o $@

build/bench: host/bench.c $(HEADERS) | build
	$(CC) -O2 -Iinclude -Wall -Wextra $< -o $@

build/tests: host/tests.c $(HEADERS) | build
	$(CC) -O2 -Iinclude -Wall -Wextra $< -lm -o $@

build build/bpf build/host results:
	mkdir -p $@

test: all
	./build/tests
	$(PYTHON) tools/check_equiv.py

bench: build/bench | results
	./build/bench results

report: bpf bench
	$(PYTHON) tools/check_equiv.py --csv results/bpf_programs.csv
	$(PYTHON) scripts/plot.py results

clean:
	rm -rf build
