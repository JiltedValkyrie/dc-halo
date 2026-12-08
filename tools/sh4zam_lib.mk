# 60eda9edcba941c4f9e0be57aeae9a1c5e24d8ee source list (SH4ZAM at the commit SH4DER-PVR records; the same eight files as the v0.10.0 import of 10-25).
# Builds build/sh4zam/libsh4zam.a from that checkout's source/ with the KOS toolchain and the project's MATHFLAGS; nothing is written into the fetched tree.
SHZ_DIR ?= third_party/SH4DER-PVR/third_party/sh4zam
SHZ_OUT := build/sh4zam
SHZ_CSRC := $(SHZ_DIR)/source/sh4/shz_complex_sh4.c $(SHZ_DIR)/source/sh4/shz_matrix_sh4.c $(SHZ_DIR)/source/shz_version.c $(SHZ_DIR)/source/sw/shz_complex_sw.c $(SHZ_DIR)/source/sw/shz_matrix_sw.c $(SHZ_DIR)/source/sw/shz_xmtrx_sw.c
SHZ_SSRC := $(SHZ_DIR)/source/sh4/shz_mem_sh4.s $(SHZ_DIR)/source/sh4/shz_xmtrx_sh4.s
SHZ_OBJS := $(patsubst $(SHZ_DIR)/source/%.c,$(SHZ_OUT)/obj/%.o,$(SHZ_CSRC)) $(patsubst $(SHZ_DIR)/source/%.s,$(SHZ_OUT)/obj/%.s.o,$(SHZ_SSRC))
SHZ_CFLAGS := -O2 -Wall -I$(SHZ_DIR)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno
$(SHZ_OUT)/libsh4zam.a: $(SHZ_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	sh-elf-ar rcs $@ $(SHZ_OBJS)
$(SHZ_OUT)/obj/%.o: $(SHZ_DIR)/source/%.c
	@mkdir -p $(dir $@)
	kos-cc $(SHZ_CFLAGS) -c $< -o $@
$(SHZ_OUT)/obj/%.s.o: $(SHZ_DIR)/source/%.s
	@mkdir -p $(dir $@)
	kos-cc -c $< -o $@
