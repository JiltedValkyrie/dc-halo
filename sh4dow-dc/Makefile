# SH4DOW-DC
#   make test           host check of the plain C path (any C compiler, no SH4ZAM): builds and runs test/shade_test and example/example
#   make dc SH4ZAM=...  the Dreamcast library build/libsh4dow_dc.a (KallistiOS environment sourced: kos-cc on PATH; SH4ZAM = the SH4ZAM checkout)
#   make clean

CC      ?= cc
CFLAGS  ?= -O2
WARN     = -Wall -Wextra
BUILD    = build

KOS_CC  ?= kos-cc
SH4ZAM  ?=
DC_FLAGS = -O2 $(WARN) -Iinclude -I$(SH4ZAM)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno

.PHONY: test dc clean

test: $(BUILD)/shade_test $(BUILD)/example
	$(BUILD)/shade_test
	$(BUILD)/example

$(BUILD)/shade_test: test/shade_test.c src/sh4dow_dc.c include/sh4dow_dc.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -DSH4DOW_DC_NO_SH4ZAM -Iinclude test/shade_test.c src/sh4dow_dc.c -lm -o $@

$(BUILD)/example: example/example.c src/sh4dow_dc.c include/sh4dow_dc.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -DSH4DOW_DC_NO_SH4ZAM -Iinclude example/example.c src/sh4dow_dc.c -lm -o $@

dc: $(BUILD)/libsh4dow_dc.a

$(BUILD)/libsh4dow_dc.a: src/sh4dow_dc.c include/sh4dow_dc.h
	@test -n "$(SH4ZAM)" || (echo "set SH4ZAM to your SH4ZAM checkout"; exit 1)
	@mkdir -p $(BUILD)
	$(KOS_CC) $(DC_FLAGS) -c src/sh4dow_dc.c -o $(BUILD)/sh4dow_dc.o
	$(KOS_AR) rcs $@ $(BUILD)/sh4dow_dc.o

clean:
	rm -rf $(BUILD)
