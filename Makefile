# Halo: DCE. Needs KOS environment (source $KOS_BASE/environ.sh; tools/build-game.ps1 does it).
# No literal paths: everything via env vars (KOS_BASE, DC_OUT).
ifndef KOS_BASE
$(error KOS_BASE not set. Use launcher or tools/build-game.ps1)
endif

DC_OUT ?= out
# SH4ZAM (third_party/sh4zam, built with the KOS toolchain): XMTRX / FIPR math, fast sqrt, sincos, 1/x
SH4ZAM ?= third_party/sh4zam
SH4ZAM_LIB = $(SH4ZAM)/build/libsh4zam.a
MATHFLAGS = -I$(SH4ZAM)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno
NAME    = halo-dce
TARGET  = $(DC_OUT)/$(NAME).elf
CDI_OUT ?= $(DC_OUT)/$(NAME).cdi
CDI_TMP = $(basename $(CDI_OUT)).tmp.cdi
SRCS    = $(wildcard src/*.c)
OBJS    = $(patsubst src/%.c,build/%.o,$(SRCS))
MKDCDISC ?= $(if $(wildcard tools/bin/mkdcdisc.exe),tools/bin/mkdcdisc.exe,mkdcdisc)
MENU_ASSETS ?= assets_build/menu
# python tools/assets/build_a10.py stages menu files + a10/ (+ every built Alpha map) here; the disc uses it when present
DISC_ASSETS ?= $(if $(wildcard assets_build/disc/a10/map.bin),assets_build/disc,$(MENU_ASSETS))

all: $(TARGET)

build/%.o: src/%.c
	@mkdir -p build
	kos-cc -O2 -Wall -Wextra $(MATHFLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

$(TARGET): $(OBJS) $(SH4ZAM_LIB)
	@mkdir -p $(DC_OUT)
	kos-cc -o $@ $(OBJS) $(SH4ZAM_LIB)

# Self-boot MIL-CD, including bootstrap, scrambled executable and both sessions.
disc: $(TARGET) cutscene-profile-bake
	@test -f "$(MENU_ASSETS)/music.dat" || (echo "Run python tools/extract-menu-audio.py first"; exit 1)
	"$(MKDCDISC)" -e "$(TARGET)" -D "$(DISC_ASSETS)" -o "$(CDI_TMP)" -n "HALO DCE" --allow-overwrite
	mv -f "$(CDI_TMP)" "$(CDI_OUT)"

# A pinned dce-map-editor version is frozen and baked (placements, cinematics, scripted cards) before disc staging.
# Ordinary builds without an editor project keep using the existing campaign assets.
# The bake needs WINDOWS Python with numpy + Pillow. tools/build-game.ps1 runs it first and sets PROFILE_BAKED=1 so this
# target does nothing; run bare `make disc` and PYTHON must name that interpreter (MSYS2's python has no numpy).
PYTHON ?= python
PROFILE_BAKED ?=
cutscene-profile-bake:
	@if [ -z "$(PROFILE_BAKED)" ] && { [ -f assets_editable/dce-map-editor/project.json ] || [ -f assets_editable/cutscene-editor/project.json ]; }; then \
		"$(PYTHON)" -c "import numpy, PIL" 2>/dev/null || { \
			echo "cutscene-profile-bake: '$(PYTHON)' has no numpy/Pillow (the MSYS2 python?)."; \
			echo "  Use tools/build-game.ps1 (bakes with Windows Python first), or: make PYTHON=<path to Windows python.exe> disc,"; \
			echo "  or skip it with: make PROFILE_BAKED=1 disc (builds with the assets already in assets_build)."; \
			exit 1; }; \
		"$(PYTHON)" tools/assets/build_a10.py --only profile-bake; \
	fi

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) "$(TARGET)" "$(DC_OUT)/$(NAME).cdi"

-include $(OBJS:.o=.d)

.PHONY: all disc cutscene-profile-bake clean
