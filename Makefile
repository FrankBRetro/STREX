# STREX - ARexx compatible interpreter for Atari ST/STE/TT/Falcon (TOS, MiNT, MultiTOS)
# Copyright (c) 2026 Francis C Bullen. MIT licence.
#
#   make            host build (build/rx) for quick testing on Linux/macOS
#   make test       host build + regression tests
#   make atari      RX.TTP for 68000 (ST/STE/MegaSTE), and RX.PRG: the
#                   same in a GEM window with a progress bar (rxgem.c)
#   make atari030   RX030.TTP and RX030.PRG for 68030 (TT/Falcon)
#   make all-atari  all four Atari builds, and REXXD.PRG
#
# The SDK for other programs is src/rexxst.h and src/rxsdk.c.

CROSS    ?= m68k-atari-mint-
HOSTCC   ?= cc
SRCS     = src/rxmem.c src/rxlex.c src/rxnum.c src/rxvar.c src/rxexpr.c \
           src/rxexec.c src/rxbif.c src/rxplat.c src/rxsdk.c src/rxmain.c
HDRS     = src/rexx.h src/rexxst.h
ATARILIBS = -lgem

HOSTCFLAGS  = -O2 -Wall -Wextra -Wno-unused-parameter -std=gnu99
ATARICFLAGS = -Os -fomit-frame-pointer -Wall -std=gnu99

.PHONY: host test atari atari030 all-atari rexxd clean

host: build/rx build/rexxd build/rxhost

build/rx: $(SRCS) $(HDRS)
	@mkdir -p build
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $(SRCS)

build/rexxd: src/rexxd.c src/rexxst.h
	@mkdir -p build
	$(HOSTCC) $(HOSTCFLAGS) -o $@ src/rexxd.c

build/rxhost: tests/rxhost.c src/rxsdk.c src/rexxst.h
	@mkdir -p build
	$(HOSTCC) $(HOSTCFLAGS) -o $@ tests/rxhost.c src/rxsdk.c

test: host
	sh tests/run.sh build/rx
	sh tests/ipc.sh build

atari: build/RX.TTP build/RX.PRG

atari030: build/RX030.TTP build/RX030.PRG

all-atari: atari atari030 rexxd

rexxd: build/REXXD.PRG

build/REXXD.PRG: src/rexxd.c src/rexxst.h
	@mkdir -p build
	$(CROSS)gcc -m68000 $(ATARICFLAGS) -o $@ src/rexxd.c $(ATARILIBS)
	$(CROSS)strip $@

build/RX.TTP: $(SRCS) $(HDRS)
	@mkdir -p build
	$(CROSS)gcc -m68000 $(ATARICFLAGS) -o $@ $(SRCS) $(ATARILIBS)
	$(CROSS)strip $@

# The 68030 builds: -msoft-float, so no FPU instructions and the C library
# without them too (plain -m68030 links the 68020-60 one, which needs an FPU)
build/RX030.TTP: $(SRCS) $(HDRS)
	@mkdir -p build
	$(CROSS)gcc -m68030 -msoft-float $(ATARICFLAGS) -o $@ $(SRCS) $(ATARILIBS)
	$(CROSS)strip $@

# RX.PRG: RX as a GEM program (a window with the output and a progress bar)
build/RX.PRG: $(SRCS) src/rxgem.c $(HDRS)
	@mkdir -p build
	$(CROSS)gcc -m68000 $(ATARICFLAGS) -DRX_GEM -o $@ $(SRCS) src/rxgem.c $(ATARILIBS)
	$(CROSS)strip $@

build/RX030.PRG: $(SRCS) src/rxgem.c $(HDRS)
	@mkdir -p build
	$(CROSS)gcc -m68030 -msoft-float $(ATARICFLAGS) -DRX_GEM -o $@ $(SRCS) src/rxgem.c $(ATARILIBS)
	$(CROSS)strip $@

clean:
	rm -rf build
