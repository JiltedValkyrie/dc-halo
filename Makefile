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
MKDCDISC ?= $(if $(wildcard tools/bin/mkdcdisc.exe),tools/bin/mkdcdisc.exe,mkdcdisc)
MENU_ASSETS ?= assets_build/menu

all: $(TARGET)

build/%.o: src/%.c
	@mkdir -p build
	kos-cc -O2 -Wall -Wextra -MMD -MP -c $< -o $@

$(TARGET): $(OBJS)
	@mkdir -p $(DC_OUT)
	kos-cc -o $@ $^

# Self-boot MIL-CD, including bootstrap, scrambled executable and both sessions.
disc: $(TARGET)
	@test -f "$(MENU_ASSETS)/music.dat" || (echo "Run python tools/extract-menu-audio.py first"; exit 1)
	"$(MKDCDISC)" -e "$(TARGET)" -D "$(MENU_ASSETS)" -o "$(DC_OUT)/$(NAME).tmp.cdi" -n "HALO DCE" --allow-overwrite
	mv -f "$(DC_OUT)/$(NAME).tmp.cdi" "$(DC_OUT)/$(NAME).cdi"

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) "$(TARGET)" "$(DC_OUT)/$(NAME).cdi"

-include $(OBJS:.o=.d)

.PHONY: all disc clean
