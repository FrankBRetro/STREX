# STREX - ARexx compatible interpreter for Atari ST/STE/TT/Falcon (TOS, MiNT, MultiTOS)
# Copyright (c) 2026 Francis C Bullen. MIT licence.
#
#   make            host build (build/rx) for quick testing on Linux/macOS
#   make test       host build + regression tests
#   make atari      RX.TTP for 68000 (ST/STE/MegaSTE)
#   make atari030   RX030.TTP for 68030 (TT/Falcon)
#   make all-atari  both Atari builds, and REXXD.PRG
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

atari: build/RX.TTP

atari030: build/RX030.TTP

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

build/RX030.TTP: $(SRCS) $(HDRS)
	@mkdir -p build
	$(CROSS)gcc -m68030 $(ATARICFLAGS) -o $@ $(SRCS) $(ATARILIBS)
	$(CROSS)strip $@

clean:
	rm -rf build
