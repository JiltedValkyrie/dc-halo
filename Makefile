# dc-halo. Needs env: KOS_BASE, KOS_CC_BASE (launcher exports from config.local).
# No literal paths here on purpose.
ifndef KOS_BASE
$(error KOS_BASE not set. Run: python launcher/launcher.py setup)
endif

DC_OUT ?= out
TARGET = $(DC_OUT)/dc-halo.elf
OBJS   = build/main.o

# KOS env (defines KOS_CC, KOS_CFLAGS, KOS_LIBS, ...)
include $(KOS_BASE)/Makefile.rules 2>/dev/null

all: $(TARGET)

build/%.o: src/%.c
	@mkdir -p build
	kos-cc $(KOS_CFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	@mkdir -p $(DC_OUT)
	kos-cc -o $@ $^ $(KOS_LIBS)

clean:
	rm -rf build $(DC_OUT)/dc-halo.elf

.PHONY: all clean
