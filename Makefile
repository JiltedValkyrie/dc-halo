# Halo: DCE. Needs KOS environment (source $KOS_BASE/environ.sh; tools/build-game.ps1 does it).
# No literal paths: everything via env vars (KOS_BASE, DC_OUT).
ifndef KOS_BASE
$(error KOS_BASE not set. Use launcher or tools/build-game.ps1)
endif

DC_OUT ?= out
NAME    = halo-dce
TARGET  = $(DC_OUT)/$(NAME).elf
SRCS    = $(wildcard src/*.c)
OBJS    = $(patsubst src/%.c,build/%.o,$(SRCS))
KUTILS  = $(KOS_BASE)/utils
SH4ZAM_DIR ?= third_party/sh4zam
INCS    = -I$(SH4ZAM_DIR)/include
LIBS    = $(SH4ZAM_DIR)/build/libsh4zam.a

all: $(TARGET)

build/%.o: src/%.c
	@mkdir -p build
	kos-cc -O2 -Wall $(INCS) -c $< -o $@

$(TARGET): $(OBJS)
	@mkdir -p $(DC_OUT)
	kos-cc -o $@ $^ $(LIBS)

# Bootable disc image (data track, unscrambled+scrambled 1ST_READ.BIN, IP.BIN, ISO9660)
disc: $(TARGET)
	@mkdir -p build/disc
	kos-objcopy -R .stack -O binary $(TARGET) build/disc/1ST_READ.unscrambled
	$(KUTILS)/scramble/scramble build/disc/1ST_READ.unscrambled build/disc/1ST_READ.BIN
	rm -f build/disc/1ST_READ.unscrambled
	$(KUTILS)/makeip/makeip -f -l $(KUTILS)/makeip/img/logo.png build/disc/IP.BIN 2>/dev/null || \
	  $(KUTILS)/makeip/makeip -f build/disc/IP.BIN
	xorrisofs -V HALO_DCE -G build/disc/IP.BIN -joliet -rock -l -o $(DC_OUT)/$(NAME).iso build/disc/1ST_READ.BIN

clean:
	rm -rf build $(DC_OUT)/$(NAME).elf $(DC_OUT)/$(NAME).iso

.PHONY: all disc clean
