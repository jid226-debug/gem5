# Builds the ECE 401 RISC-V test programs and workloads as small static,
# freestanding RISC-V Linux binaries (no C library) for gem5 SE mode.
#
#   make                 # uses clang + lld if present, else riscv64-linux-gnu-gcc
#   make CC=riscv64-linux-gnu-gcc
#   make native          # host build to check program logic (no gem5)
#
# Prebuilt binaries are committed in bin/ (built with Ubuntu clang 18.1.3),
# so the published results can be reproduced without any RISC-V compiler.

PROGS := t_xor t_and t_longhist qsort lzss interp dijkstra nqueens hashmap
SRCDIR := src
BINDIR := bin

ifeq ($(origin CC),default)
  ifneq ($(shell command -v clang 2>/dev/null),)
    CC := clang
  else
    CC := riscv64-linux-gnu-gcc
  endif
endif

COMMON := -O2 -march=rv64gc -mabi=lp64d -ffreestanding -fno-builtin \
          -nostdlib -static -fno-pie -mno-relax -Irt
ifeq ($(findstring clang,$(CC)),clang)
  RVFLAGS := --target=riscv64-unknown-linux-gnu $(COMMON) -fuse-ld=lld \
             -Wl,--no-relax
else
  RVFLAGS := $(COMMON) -no-pie -fno-tree-loop-distribute-patterns
endif

all: $(addprefix $(BINDIR)/,$(addsuffix .riscv,$(PROGS)))

$(BINDIR)/%.riscv: $(SRCDIR)/%.c rt/rt.c rt/start.S rt/rt.h | $(BINDIR)
	$(CC) $(RVFLAGS) -o $@ rt/start.S rt/rt.c $<

$(BINDIR):
	mkdir -p $@

native: $(addprefix /tmp/ece401_native_,$(PROGS))
	@for p in $(PROGS); do echo "== $$p"; /tmp/ece401_native_$$p || exit 1; done

/tmp/ece401_native_%: $(SRCDIR)/%.c rt/rt_native.c rt/rt.h
	cc -O2 -Irt -o $@ rt/rt_native.c $<

clean:
	rm -f $(BINDIR)/*.riscv /tmp/ece401_native_*

.PHONY: all native clean
