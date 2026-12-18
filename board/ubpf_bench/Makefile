JIT ?= fixed
APPLICATION = ubpf_bench_$(JIT)
BOARD ?= weact-f411ce
ROOT := $(abspath $(CURDIR)/../..)
RIOTBASE ?= $(ROOT)/third_party/micro-bpf/RIOT
DEVELHELP ?= 0
QUIET ?= 1

USEMODULE += ztimer ztimer_usec fmt shell hashes ps shell_cmds_default

B := $(ROOT)/build/board-$(JIT)
DEFS := -DN_SAMPLES=4096 -DT0=2048 -DSEED=1 -DSCENARIO=1
CFLAGS += -I$(ROOT)/include -I$(CURDIR) -I$(B) $(DEFS) -DJIT_VARIANT='"$(JIT)"'
CFLAGS += -DCONFIG_SHELL_NO_ECHO=1 -DSTDIO_RX_BUFSIZE=512

PROGS64 := sum_array drift_ph drift_cusum drift_err proc_static proc_recal
PROGS32 := fletcher16 drift_ph_32 drift_cusum_32 drift_err_32 proc_static_32 proc_recal_32
OBJS := $(PROGS64:%=$(B)/%.o) $(PROGS32:%=$(B)/%.o)

ARCHIVES += $(B)/ubpf_ffi.a

BPF_CC := clang -O2 -target bpf -I$(ROOT)/include -Wall -Wextra -Werror $(DEFS)
$(shell mkdir -p $(B))
DUMMY := $(shell cd $(ROOT) && for p in $(PROGS64); do $(BPF_CC) -mcpu=v2 -c bpf/$$p.c -o $(B)/$$p.o || exit 1; done; \
	for p in $(PROGS32); do $(BPF_CC) -mcpu=v3 -c bpf32/$$p.c -o $(B)/$$p.o || exit 1; done; \
	python3 $(CURDIR)/gen_progs.py $(B)/progs_gen.inc $(OBJS))

include $(RIOTBASE)/Makefile.include

$(B)/ubpf_ffi.a: rust/src/lib.rs rust/Cargo.toml.in jit_fixed.rs make_vm.py
	python3 make_vm.py $(ROOT)/third_party/micro-bpf/vm $(B)/vm $(JIT)
	mkdir -p $(B)/crate
	sed -e 's|@VM@|$(B)/vm|' -e 's|@SRC@|$(CURDIR)/rust/src|' rust/Cargo.toml.in > $(B)/crate/Cargo.toml
	env -u CFLAGS -u CC -u CXX cargo build --release --target thumbv7em-none-eabihf \
		--manifest-path $(B)/crate/Cargo.toml --target-dir $(B)/target
	cp $(B)/target/thumbv7em-none-eabihf/release/libubpf_ffi.a $@
