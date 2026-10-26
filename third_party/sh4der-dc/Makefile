# SH4DER-DC
#
#   make test                       host check of the plain C path: test/sh4der_test, example/example
#   make test-shz SH4ZAM=<checkout> host check of the SH4ZAM path (SH4ZAM's software back-end, 0.10 or later): test/sh4der_test
#   make dc SH4ZAM=<checkout>       Dreamcast library build/libsh4der_dc.a (KallistiOS environment sourced)
#   make test-dc SH4ZAM=<checkout>  build/sh4der_test.elf: the test on the Dreamcast path
#   make clean

CC      ?= cc
CFLAGS  ?= -O2
WARN     = -std=c99 -Wall -Wextra
BUILD    = build
SRC      = src/sh4der_dc.c

KOS_CC  ?= kos-cc
KOS_AR  ?= kos-ar
SH4ZAM  ?=
SH4DOW  ?= ../sh4dow-dc   # required: SH4DOW-DC's include directory (the column feather)
DC_FLAGS = -O2 -Wall -Wextra -Iinclude -I$(SH4DOW)/include -I$(SH4ZAM)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno

.PHONY: test test-shz dc test-dc clean

test: $(BUILD)/sh4der_test $(BUILD)/example
	$(BUILD)/sh4der_test
	$(BUILD)/example

$(BUILD)/%: $(SRC) include/sh4der_dc.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -DSH4DER_DC_NO_SH4ZAM -Iinclude -I$(SH4DOW)/include $(filter %.c,$^) -lm -o $@

$(BUILD)/sh4der_test: test/sh4der_test.c
$(BUILD)/example: example/example.c

test-shz: $(BUILD)/shz/sh4der_test
	$(BUILD)/shz/sh4der_test

$(BUILD)/shz/%: test/%.c $(SRC) include/sh4der_dc.h
	@test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	@mkdir -p $(BUILD)/shz
	$(CC) $(CFLAGS) -std=gnu11 -Wall -Wextra -DSH4DER_TEST_TOL=0.0005f -Iinclude -I$(SH4DOW)/include -I$(SH4ZAM)/include $(filter %.c,$^) $(SH4ZAM)/source/sw/shz_xmtrx_sw.c -lm -o $@

dc: $(BUILD)/libsh4der_dc.a

$(BUILD)/libsh4der_dc.a: $(SRC) include/sh4der_dc.h
	@test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	@mkdir -p $(BUILD)
	$(KOS_CC) $(DC_FLAGS) -c src/sh4der_dc.c -o $(BUILD)/sh4der_dc.o
	$(KOS_AR) rcs $@ $(BUILD)/sh4der_dc.o

test-dc: $(BUILD)/sh4der_test.elf

$(BUILD)/%.elf: test/%.c $(BUILD)/libsh4der_dc.a
	$(KOS_CC) $(DC_FLAGS) -DSH4DER_TEST_TOL=0.0005f $< $(BUILD)/libsh4der_dc.a -o $@

clean:
	rm -rf $(BUILD)
