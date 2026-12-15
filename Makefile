# Halo: DCE. Needs KOS environment (source $KOS_BASE/environ.sh; tools/build-game.ps1 does it).
# No literal paths: everything via env vars (KOS_BASE, DC_OUT).
ifndef HALO2_XISO
$(error HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana)
endif

ifndef KOS_BASE
$(error KOS_BASE not set. Use launcher or tools/build-game.ps1)
endif
# ABI guard (2026-11-10, b11 ICE): environ.sh silently falls back to -m4-single-only when sh-elf-gcc cannot run at source time (MinGW DLLs not on PATH yet).
ifneq ($(findstring -m4-single-only,$(KOS_CFLAGS)),)
$(error KOS_CFLAGS has -m4-single-only, not the image ABI -m4-single: put MinGW bin and KOS_CC_BASE/bin on PATH before sourcing environ.sh)
endif
# NDEBUG (2026-11-23, F-NDEBUG-GUARD v4): this Makefile carries -DNDEBUG itself, so the release flags are in git and do not depend on a local, git-ignored environ.sh (a hand-made or older one could lack the line and build with asserts, silently).
# kos-cc reads KOS_CFLAGS from the environment, so the flag is added to the exported KOS_CFLAGS only when environ.sh did not already carry it (never doubled). ALLOW_ASSERTS=1 (environment or make argument) is the ONE explicit asserts-on switch: it takes -DNDEBUG out.
# The safety net after it stops the build if -DNDEBUG is still missing (or a later -UNDEBUG undoes it) with asserts not asked for.
ifneq ($(strip $(KOS_CFLAGS)),)
ifeq ($(ALLOW_ASSERTS),1)
override KOS_CFLAGS := $(filter-out -DNDEBUG,$(KOS_CFLAGS))
else
ifeq ($(findstring -DNDEBUG,$(KOS_CFLAGS)),)
override KOS_CFLAGS := $(KOS_CFLAGS) -DNDEBUG
endif
ifeq ($(findstring -DNDEBUG,$(KOS_CFLAGS)),)
$(error KOS_CFLAGS has no -DNDEBUG and this Makefile could not add it: build with ALLOW_ASSERTS=1 only if you want asserts on)
endif
ifneq ($(findstring -UNDEBUG,$(KOS_CFLAGS)),)
$(error KOS_CFLAGS has -UNDEBUG, which turns asserts back on: build with ALLOW_ASSERTS=1 only if you want asserts on)
endif
endif
export KOS_CFLAGS
endif

DC_OUT ?= out
# SH4DER-PVR (third_party/SH4DER-PVR, fetched at one pinned commit by tools/fresh_deps.py, git-ignored): the effect library, and the game's only copy
# of the two maths libraries, its submodules at the commits it records. One pin to move: REPOS in tools/fresh_deps.py (tools/setup-repos.ps1 the same).
SH4DER_PVR ?= third_party/SH4DER-PVR
# SH4ZAM (SH4DER-PVR's submodule, built with the KOS toolchain): XMTRX / FIPR math, fast sqrt, sincos, 1/x; the lib is built into build/sh4zam (tools/sh4zam_lib.mk)
SH4ZAM ?= $(SH4DER_PVR)/third_party/sh4zam
SH4ZAM_LIB = build/sh4zam/libsh4zam.a
# KOSMOS Maths (SH4DER-PVR's submodule, github.com/JiltedValkyrie/kosmaths): batch and reworked maths on top of SH4ZAM, header only
# (ksma_ routines, include/ksma_*.h; docs/plans/FEATURE_GAPS.md F-KOSMATHS)
KOSMATHS ?= $(SH4DER_PVR)/third_party/kosmaths
# OPTFLAGS: the game's own optimisation flags (KOS adds -O2 -fomit-frame-pointer etc. itself).
OPTFLAGS ?= -O2
MATHFLAGS = -I$(SH4ZAM)/include -I$(KOSMATHS)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno
# Every object depends on where the maths headers come from. The .d files name header paths, so when the folders move (the layout before
# SH4DER-PVR had its own SH4ZAM folder, still on disk until it is recycled) no .d file sees a change, and objects built against the old
# headers would be linked with the new library. A changed path rebuilds everything once; the file is rewritten only when its text changes.
MATH_STAMP = build/math_paths_stamp.txt
$(MATH_STAMP): FORCE
	@mkdir -p build
	@echo "$(SH4DER_PVR) $(SH4ZAM) $(KOSMATHS)" | cmp -s - $@ || echo "$(SH4DER_PVR) $(SH4ZAM) $(KOSMATHS)" > $@
# GALLERY_ONLY=1 (set by `make gallery`): the DREAMCAST MAGIC test image (docs/BUILD.md "Gallery-only test image"), its own ELF name, main.c boots into the viewer
GALLERY_ONLY ?= 0
NAME    = $(if $(filter 1,$(GALLERY_ONLY)),halo-dce-gallery,halo-dce)
TARGET  = $(DC_OUT)/$(NAME).elf
# The image is the next numbered one (docs/VERSIONING.md "CDI file names"): halo-dce-v<NN>-b<N>.cdi from tools/build_number.py name
CDI_OUT ?= $(DC_OUT)/$(if $(filter 1,$(GALLERY_ONLY)),gallery.cdi,$(shell "$(PYTHON)" tools/build_number.py name))
CDI_TMP = $(basename $(CDI_OUT)).tmp.cdi
SRCS    = $(wildcard src/*.c)
# pass 2 (Lead 11-03): no cost pips, no VIDEO time key on the menu: video_costs.c is not linked; its source stays for the host tests (video_costs_test.c, menu_layout_test.c)
SRCS   := $(filter-out src/video_costs.c,$(SRCS))
# F-OCEAN-GALLERY: src/ocean_water.c is built only into the MP ELF of an image named ...-OCEAN-PARITYTEST.cdi (mk/mp.mk OCEAN_GALLERY); no other ELF links it
SRCS   := $(filter-out src/ocean_water.c,$(SRCS))
OBJS    = $(patsubst src/%.c,build/%.o,$(SRCS))
# SH4DER-PVR ($(SH4DER_PVR), docs/archive/graphics/SH4DER_CORE.md): the whole effect library, SH4DOW-DC (the soft limb self-shadow, src/sh4dow_dc.c, include/sh4dow_dc.h) is part of it
# since 2026-11-26; the game is a client: its headers on the include path, the .c files it uses built with the game's flags
SH4DER_CORE = $(SH4DER_PVR)
# SH4DOW_COLUMN_MAX 16 (the library's default is 32): a character takes at most 14 columns (level.c HEAD_SS_MAX), so a pack is 528 B, not 1,040; level.c and sh4dow_dc.o agree
# through MATHFLAGS, and COLUMNS_STAMP rebuilds both when the value changes (the struct sizes must match)
SH4DOW_COLUMNS = 16
MATHFLAGS += -I$(SH4DER_CORE)/include -DSH4DOW_COLUMN_MAX=$(SH4DOW_COLUMNS)
MATHFLAGS += -I$(SH4DER_CORE)/tools/netload
OBJS    += build/sh4dow_dc.o
# The effect parts of that library, the same client arrangement: the shared parts (sh4der_core.o: breath, glint), the blade effect (the energy sword, docs/archive/graphics/SH4DER_DC.md) and the holo effect (Cortana's
# chest core, CORTANA2, docs/archive/graphics/SH4DER_CORTANA.md); no size macro shared with level.c
# #275 torch (campaign only: level.c torch_draw)
OBJS    += build/sh4der_core.o build/sh4der_blade.o build/sh4der_holo.o build/sh4der_bloom.o build/sh4der_torch.o
# The PVR-DMA copies between RAM and video memory (sh4der_pvrx.c); the link keeps only the calls used.
OBJS    += build/sh4der_pvrx.o
# The PVR DMA queue (sh4der_dmaq.c) owns the DMA channel; it opens its gate at every scene
# finish and shuts it at every begin, which the two link-time wraps report. vram_copy.c wraps
# pvr_mem_free: a block a copy still writes into is freed only once that copy has ended.
OBJS    += build/sh4der_dmaq.o build/sh4der_pvrx_wrap.o build/sh4der_pvrx_wrap_begin.o
# Every file the game reads from /cd goes through SH4DER-PVR's file opener (src/asset_open.h). ASSET_PC_ROOT
# empty (the default, and every release image): disc only, the PC side is not compiled. ASSET_PC_ROOT set
# to a PC folder written as /pc/<drive letter>/..., for a development build: a file missing from the disc
# is read from that folder through dcload, so one build runs from a disc or over dcload-ip.
ASSET_PC_ROOT ?=
ASSET_FLAGS = $(if $(ASSET_PC_ROOT),-DSH4DER_ASSET_PC_ROOT='"$(ASSET_PC_ROOT)"',-DSH4DER_ASSET_DISC_ONLY)
ASSET_STAMP = build/asset_open_stamp.txt
$(ASSET_STAMP): FORCE
	@mkdir -p build
	@echo "$(ASSET_FLAGS)" | cmp -s - $@ || echo "$(ASSET_FLAGS)" > $@
OBJS    += build/sh4der_assetopen.o
DMAQ_WRAPS = -Wl$(comma)--wrap=pvr_scene_begin$(comma)--wrap=pvr_scene_begin_txr
DMAQ_WRAPS += -Wl$(comma)--wrap=pvr_scene_begin_rtt$(comma)--wrap=pvr_scene_finish
DMAQ_WRAPS += -Wl$(comma)--wrap=pvr_mem_free
# vram_watch.c (a SERIAL_VERBOSE=1 link only): every VRAM allocation and texture load is
# checked against the live blocks.
VRAM_WATCH_WRAPS = $(if $(filter 1,$(SERIAL_VERBOSE)),-Wl$(comma)--wrap=pvr_mem_malloc$(comma)--wrap=pvr_txr_load$(comma)--wrap=pvr_txr_load_ex)
# vram_copy.c wraps the GD-ROM reads too: the queue is empty before each one starts.
DMAQ_WRAPS += -Wl$(comma)--wrap=cdrom_read_sectors_ex
# discio.c's stream-request retry and read bracket; mk/mp.mk links its own.
CAMP_DISC_WRAPS = -Wl$(comma)--wrap=cdrom_stream_request
MKDCDISC ?= $(if $(wildcard third_party/mkdcdisc/build/mkdcdisc.exe),third_party/mkdcdisc/build/mkdcdisc.exe,$(if $(wildcard tools/bin/mkdcdisc.exe),tools/bin/mkdcdisc.exe,mkdcdisc))
MENU_ASSETS ?= assets_build/menu
# python tools/assets/build_map.py --map a10 stages menu files + a10/ (+ every built Alpha map) here; the disc uses it when present
DISC_ASSETS ?= $(if $(wildcard assets_build/disc/a10/map.bin),assets_build/disc,$(MENU_ASSETS))

# Load-order sort file for mkdcdisc -S (tools/disc_sort.py, docs/archive/campaign/DISC_LOAD_PLAN.md D2): a map's files in the order the port reads them.
# DISC_SORT=0 (environment or make argument) builds the disc in mkdcdisc's own order (alphabetical inside a map), as before D2.
DISC_SORT ?= 1
DISC_SORT_ON = $(filter-out 0,$(DISC_SORT))
DISC_SORT_FILE = $(basename $(CDI_OUT)).sort.txt

all: h2-map $(TARGET)

# The version's build metadata (src/version.h): the build number (HALO_BUILD, committed: #411, a clone shows the same build; read with sed, no Python; tools/build_number.py reads the same line) and short hash from git, into src/version.c only. The stamp is rewritten only when it
# changes, so only version.o recompiles (a commit or a dirty tree changes it). No git: hash "nogit". Dirty = a changed tracked file (docs/BUILDS.md aside) or an untracked file under src, mk, Makefile, tools, import
# (tools/release_gate.py INPUT_PREFIXES keeps the same list); tools/build_number.py record writes no BUILDS row for a -dirty stamp.
BUILD_NUMBER := $(shell sed -n 's/^.define HALO_BUILD \([0-9][0-9]*\).*/\1/p' src/version.h)
BUILD_HASH := $(shell h=$$(git rev-parse --short=7 HEAD 2>/dev/null) || h=nogit; [ "$$h" = nogit ] || { git diff --quiet HEAD -- . ':(exclude)docs/BUILDS.md' 2>/dev/null && [ -z "$$(git ls-files --others --exclude-standard -- src mk Makefile tools import 2>/dev/null)" ]; } || h="$$h-dirty"; echo "$$h")
VERSION_STAMP = build/version_stamp.h
$(VERSION_STAMP): FORCE
	@mkdir -p build
	@printf '#define HALO_BUILD_NUMBER %s\n#define HALO_BUILD_HASH "%s"\n' "$(BUILD_NUMBER)" "$(BUILD_HASH)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/version.o: $(VERSION_STAMP)
build/version.o: EXTRA_CFLAGS += -include $(VERSION_STAMP)

# SHADOW_BENCH=1 (make argument or environment): the DREAMCAST MAGIC shadow bench (level.c sb_draw) for a bench image; 0, the default,
# compiles it out. The stamp rebuilds level.o whenever the value changes, so a bench object never reaches a normal image.
# SHADERS_TEST=1: the test image's FORCE DETAIL and DETAIL FADE rows (GRASS, SNOW and the near ground pass were removed 2026-12-02); 0, the default, compiles them out. It changes video_t, so every object rebuilds with it.
SHADERS_TEST ?= 0
comma := ,
MATHFLAGS_SHADERS = -DSHADERS_TEST=$(SHADERS_TEST)
SHADERS_STAMP = build/shaders_stamp.txt
$(SHADERS_STAMP): FORCE
	@mkdir -p build
	@echo "$(SHADERS_TEST)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
SHADOW_BENCH ?= 0
BENCH_STAMP = build/bench_stamp.txt
$(BENCH_STAMP): FORCE
	@mkdir -p build
	@echo "$(SHADOW_BENCH)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(DEV_OVERLAYS)
build/bipmove.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(DEV_OVERLAYS)
build/level.o: $(BENCH_STAMP)
build/level.o: EXTRA_CFLAGS += -DSHADOW_BENCH=$(SHADOW_BENCH)

# FLASH_SHAFT=1 (make argument or environment): the flashlight shaft test image (level.c
# shaft_send: the beam as a modifier volume, the world it reaches in two-volume intensity
# mode); never a numbered image. 0, the default, compiles it out.
#   make disc FLASH_SHAFT=1 CDI_OUT=out/flashshaft-1.cdi
FLASH_SHAFT ?= 0
FLASH_SHAFT_STAMP = build/flash_shaft_stamp.txt
$(FLASH_SHAFT_STAMP): FORCE
	@mkdir -p build
	@echo "$(FLASH_SHAFT)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(FLASH_SHAFT_STAMP)
build/level.o: EXTRA_CFLAGS += -DFLASH_SHAFT=$(FLASH_SHAFT)

# X10PERF=1 (make argument or environment): the CINEMA PERF test image (level.c CP_*: toggles in a baked scene, hold L + R, D-pad, A; a CPERF serial row a second),
# never a numbered image; 0, the default, compiles it out. The stamp rebuilds level.o whenever the value changes.
#   make disc X10PERF=1 CDI_OUT=out/x10perf-1.cdi
X10PERF ?= 0
X10PERF_STAMP = build/x10perf_stamp.txt
$(X10PERF_STAMP): FORCE
	@mkdir -p build
	@echo "$(X10PERF)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(X10PERF_STAMP)
build/level.o: EXTRA_CFLAGS += -DX10PERF=$(X10PERF)

# VRAM_COPY_QUEUE: 1 sends lazy loads and texture swaps through the PVR DMA queue; 0, the
# default here, never starts the queue and makes every copy by the CPU between two scenes
# (src/vram_copy.c). The stamp rebuilds vram_copy.o whenever the value changes.
#   make VRAM_COPY_QUEUE=1
VRAM_COPY_QUEUE ?= 0
VRAM_COPY_STAMP = build/vram_copy_queue_stamp.txt
$(VRAM_COPY_STAMP): FORCE
	@mkdir -p build
	@echo "$(VRAM_COPY_QUEUE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/vram_copy.o build/mp/vram_copy.o: $(VRAM_COPY_STAMP)
build/vram_copy.o build/mp/vram_copy.o: EXTRA_CFLAGS += -DVRAM_COPY_QUEUE=$(VRAM_COPY_QUEUE)

# TITLE_PITCH (2026-11-03, Gouache GOOD; FEATURE_GAPS F-TITLE-PITCH, DEPARTURE): degrees the title / main menu camera looks up from the ring_loop path, every
# frame (src/scene.c); 7 the shipped framing, 0 the Xbox one (scene.o byte-identical to before). No player setting. The stamp rebuilds scene.o whenever the value changes.
TITLE_PITCH ?= 7
TITLE_PITCH_STAMP = build/title_pitch_stamp.txt
$(TITLE_PITCH_STAMP): FORCE
	@mkdir -p build
	@echo "$(TITLE_PITCH)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/scene.o: $(TITLE_PITCH_STAMP)
build/scene.o: EXTRA_CFLAGS += -DTITLE_PITCH_DEG=$(TITLE_PITCH)

# SERIAL_VERBOSE (src/serial_tier.h, docs/BUILD.md): 1 the image sends every serial row, 0 the QUIET rows only. A PARITYTEST image (its CDI_OUT name) is 1, make argument or environment overrides. The stamp rebuilds these objects whenever the value changes (collision.o and objcoll.o carry only the verbose collision observer, F-FRAMETIME-CATCHUP phase 2; their release code is unchanged; devices.o only the ELEV rows, #36; campaign.o and map.o only the a10 HATCH start point, #121; hud.o and menu_sink_hud.o only the VRAM CHECK owners, #263).
SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)
# NET LOG (src/bbalog.c): DEBUG > INFO NET LOG sends the console log over the Broadband Adapter. It follows SERIAL_VERBOSE, so a PARITYTEST image only (tools/release_gate.py holds it);
# a release or tester image compiles bbalog.c to an empty object and links no adapter code. The campaign link then wraps net_input and net_reg_device, so no network stack is linked.
NET_LOG ?= $(SERIAL_VERBOSE)
# SERIAL_BOOT (F-SERIAL-OFF, 2026-12-05, Lead ruling; src/serial_out.h): the boot tier of the serial log, from the name. A numbered TESTER / release name 1 ERRORS (errors and one-line
# summaries: the review gate's UPFAIL / Texture upload failed / SFX NOT loaded rows stay); a PARITYTEST or unnumbered name 0 OFF (no cable detect, 87 us a byte on hardware). 2 FULL, 3 FLOOD
# (PARITYTEST only): a Flycast / Parity run, `make disc SERIAL_BOOT=2`. A dev image's DEBUG > SERIAL LOG changes it for the session.
SERIAL_BOOT ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),0,$(if $(filter halo-dce-v%,$(notdir $(CDI_OUT))),1,0))
SERIAL_STAMP = build/serial_verbose_stamp.txt
# #303 SH4DER-PVR effects of DEBUG > SH4DER and LENS: compiled and linked ONLY into a PARITYTEST / dev campaign image (PVR_FX, default = SERIAL_VERBOSE; Lead's ruling 2026-11-11, Parity's memory line):
# a release / TESTER image and the match ELF get no object, no hook, no menu row and no video_t field (src/pvr_fx.h PVR_FX_LIVE).
# Two tiers (2026-11-12 spec, #132 / #303; src/pvr_fx.h): PVR_FX 2 = the RELEASE subset (the player's BLOOM, GODRAYS, SH4FTS: frame read, glow, shafts; VIGNETTE and GRAIN removed #511),
# PVR_FX 1 = the dev tier on a PARITYTEST image (the subset plus the DEBUG tabs; CA, TAA, FOCUS, AO, VISOR removed 2026-12-02). The match ELF never gets either (mk/mp.mk filters the objects out).
PVR_FX ?= $(if $(filter 1,$(SERIAL_VERBOSE)),1,2)
# F-RAM-DEV-OVERLAYS (2026-11-27): the dev screens (src/dev_overlays.h) are compiled only into a PARITYTEST / dev image: default = SERIAL_VERBOSE, `make DEV_OVERLAYS=1` forces them. A release / TESTER image drops about 18 KB of text (tests/test_dev_overlays.py).
DEV_OVERLAYS ?= $(SERIAL_VERBOSE)
MATHFLAGS += -DDCE_PVR_FX=$(PVR_FX)
ifeq ($(PVR_FX),2)
OBJS    += build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o
endif
ifeq ($(PVR_FX),1)
# pvr_fx.o is already in OBJS (src/pvr_fx.c is in the src/*.c wildcard; it compiles to an empty object when PVR_FX_LIVE is 0): listing it again here made the PARITYTEST link fail with multiple definitions (found by the first b2 image build).
OBJS    += build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o   # CA, FOCUS, VISOR objects left with removal (B), 2026-12-02: both tiers link the same four
endif
$(SERIAL_STAMP): FORCE
	@mkdir -p build
	@echo "$(SERIAL_VERBOSE) $(PVR_FX) $(DEV_OVERLAYS) $(SERIAL_BOOT) $(NET_LOG)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/bipmove.o: $(SERIAL_STAMP)   # DEV_OVERLAYS (bipmove_decode_bench): here, not with the flag above, because a prerequisite is expanded where the rule is read and SERIAL_STAMP is empty before its definition
build/controls_dc.o build/level.o build/pvr_fx.o build/crt_filter.o build/sfx.o build/vehsound.o build/menu_draw.o build/menu.o build/collision.o build/objcoll.o build/devices.o build/alloc_tag.o build/loading.o build/campaign.o build/map.o build/hud.o build/menu_sink_hud.o build/vram_copy.o build/vram_watch.o build/crash_screen.o: $(SERIAL_STAMP)
build/controls_dc.o build/level.o build/pvr_fx.o build/crt_filter.o build/sfx.o build/vehsound.o build/menu_draw.o build/menu.o build/collision.o build/objcoll.o build/devices.o build/alloc_tag.o build/loading.o build/campaign.o build/map.o build/hud.o build/menu_sink_hud.o build/pvrx_bench.o build/vram_copy.o build/vram_watch.o build/crash_screen.o: EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(SERIAL_VERBOSE)
build/main.o build/serial_out.o build/level.o build/menu.o build/menu_draw.o: EXTRA_CFLAGS += -DSERIAL_BOOT=$(SERIAL_BOOT)
build/bbalog.o build/menu.o build/menu_draw.o: EXTRA_CFLAGS += -DNET_LOG=$(NET_LOG)
build/bbalog.o: $(SERIAL_STAMP)
# NET_LOG_TARGET (config.local, optional): the PC that reads the network log, "a.b.c.d" with no
# leading zeros; the log goes to that address instead of a broadcast. NET_LOG_TARGET_MAC
# (optional): that PC's adapter, "aa:bb:cc:dd:ee:ff" or "aa-bb-cc-dd-ee-ff" (ipconfig /all), so
# the Ethernet frame is addressed to it too. Both empty: broadcast, as before.
NET_LOG_TARGET ?=
NET_LOG_TARGET_MAC ?=
NET_LOG_IP_BYTES = $(subst .,$(comma),$(strip $(NET_LOG_TARGET)))
NET_LOG_MAC_BYTES = 0x$(subst :,$(comma)0x,$(subst -,:,$(strip $(NET_LOG_TARGET_MAC))))
NET_LOG_TARGET_FLAGS = $(if $(strip $(NET_LOG_TARGET)),-DBBALOG_TARGET_IP=$(NET_LOG_IP_BYTES))
NET_LOG_MAC_FLAG = -DBBALOG_TARGET_MAC=$(NET_LOG_MAC_BYTES)
NET_LOG_TARGET_FLAGS += $(if $(strip $(NET_LOG_TARGET_MAC)),$(NET_LOG_MAC_FLAG))
NET_LOG_TARGET_STAMP = build/net_log_target_stamp.txt
$(NET_LOG_TARGET_STAMP): FORCE
	@mkdir -p build
	@echo "$(NET_LOG_TARGET) $(NET_LOG_TARGET_MAC)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/bbalog.o: $(NET_LOG_TARGET_STAMP)
build/bbalog.o: EXTRA_CFLAGS += $(NET_LOG_TARGET_FLAGS)
build/serial_out.o: $(SERIAL_STAMP)
# #340 VRAM MAP: a SERIAL_VERBOSE=1 link also wraps pvr_mem_malloc (alloc_tag.c, PARITYTEST
# only; a release link and its objects are unchanged).
# alloc_tag.o (HEAP GATE) also has its own stamp holding the link's wrap condition, so the wrappers and the --wrap flags always agree (b12: an empty alloc_tag.o from the
# older rule was newer than an unchanged serial stamp, so it was not rebuilt)
ALLOC_WRAP_STAMP = build/alloc_wrap_stamp.txt
$(ALLOC_WRAP_STAMP): FORCE
	@mkdir -p build
	@echo "$(SHADERS_TEST) $(SERIAL_VERBOSE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/alloc_tag.o: $(ALLOC_WRAP_STAMP)
# F15.exec PARITYTEST switch (MP_PORT_PLAN.md sec 12, Parity condition 3): a PARITYTEST image (SERIAL_VERBOSE 1, same stamp) takes the release disc's prompt path on a single image too; release images compile it out
build/exec_hop.o: $(SERIAL_STAMP)
build/exec_hop.o: EXTRA_CFLAGS += -DMP_EXEC_FORCE_SWAP=$(SERIAL_VERBOSE)
# DISC GATE (her design 2026-12-04, src/disc_prompt.h disc_gate_run): a start that needs the other disc asks with one pop-up over the menu, B back. ONLY the GD-ROM (CD-R) discs:
# the launcher passes DISC_GATE=1 for PLAY_MODE gdrom (launcher/launcher.py disc / mp-disc make arguments); emulator, GDemu and build images leave it 0 and compile none of it
# (their objects are byte-identical: tests/test_disc_gate.py). The stamp is rewritten only when the value changes, so the objects that read it
# rebuild on a mode switch and never link stale.
DISC_GATE ?= 0
DISC_GATE_STAMP = build/disc_gate_stamp.txt
$(DISC_GATE_STAMP): FORCE
	@mkdir -p build
	@echo "$(DISC_GATE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
DISC_GATE_OBJS = build/main.o build/disc_prompt.o build/menu.o build/menu_draw.o build/exec_hop.o build/audio.o build/dialogue.o
$(DISC_GATE_OBJS): $(DISC_GATE_STAMP)
$(DISC_GATE_OBJS): EXTRA_CFLAGS += $(if $(filter 1,$(DISC_GATE)),-DDCE_DISC_GATE=1,)
# CINE_SHAKE_OFF (src/level.c, tracker F-CINE-CHIEF-STAR): 1 draws no camera shake in a baked scene and prints one `CINE SHAKE OFF` row at every BSP load of the scene, to tell a shake desync from a model fault.
# Honoured only when SERIAL_VERBOSE is 1 (a PARITYTEST name, or `make SERIAL_VERBOSE=1`): every image with SERIAL_VERBOSE 0 gets 0 whatever is passed, so a release level.o is byte-identical. `make disc CINE_SHAKE_OFF=1`. Its own stamp rebuilds level.o when the value changes.
CINE_SHAKE_OFF ?= 0
CINE_SHAKE_OFF_NOW = $(if $(filter 1,$(SERIAL_VERBOSE)),$(if $(filter 1,$(CINE_SHAKE_OFF)),1,0),0)
CINE_SHAKE_STAMP = build/cine_shake_stamp.txt
$(CINE_SHAKE_STAMP): FORCE
	@mkdir -p build
	@echo "$(CINE_SHAKE_OFF_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(CINE_SHAKE_STAMP)
build/level.o: EXTRA_CFLAGS += -DCINE_SHAKE_OFF=$(CINE_SHAKE_OFF_NOW)
# The normal maps (F-TORCH-BUMP-B40, F-TORCH-C) are not a switch (2026-12-02): src/pvr_fx.h sets TORCH_BUMP (campaign 1, MULTIPLAYER 0), the bake always makes the layers
# (tools/assets/torch_bump.py). No make argument, no environment; a TORCH_BUMP define on a compile line is an #error.
# PERF_MARKS (src/perf_marks.h, src/level.c, tracker F-PERF-MARKS): 1 (the default) keeps every timing mark of level.o as it is, and passes no flag, so the compile line and the object are the ones before this switch. 0 turns the statistic marks (MOD_TIMED, FX_TIMED,
# PROFILE_JOB, UPD_MARK, PHYS_JOB and the four world traces) into plain statements: the job runs, no timer read, no bucket bookkeeping; the perf overlay buckets read 0. The marks the game reads (frame end, VBLANK / OVERLAY, pace, dt, the mover budgets)
# stay. A SERIAL_VERBOSE image (PARITYTEST) keeps all marks whatever is passed. For an A/B run on the console (ms of the same route), never a numbered image: `make PERF_MARKS=0`. Its own stamp rebuilds level.o (and the MP ELF's, mk/mp.mk) when the value changes.
PERF_MARKS ?= 1
PERF_MARKS_STAMP = build/perf_marks_stamp.txt
$(PERF_MARKS_STAMP): FORCE
	@mkdir -p build
	@echo "$(PERF_MARKS)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(PERF_MARKS_STAMP)
build/level.o: EXTRA_CFLAGS += $(if $(filter 0,$(PERF_MARKS)),-DPERF_MARKS=0,)
# PERCEPTION_ON (src/level.c, tracker F21): 1 (the default, 2026-11-05) starts every campaign level with the ENEMY EYES FROM TAGS flag on (stage 1 vision, stage 2 awareness, stage 3 hearing of shots) and compiles the stage 3 hearing in.
# The MP ELF never has it (mk/mp.mk passes 0). `make disc PERCEPTION_ON=0` builds the campaign without any of it (the bytes of the image before this switch). Its own stamp rebuilds level.o and gameplay.o when the value changes.
PERCEPTION_ON ?= 1
PERCEPTION_ON_NOW = $(if $(filter 1,$(PERCEPTION_ON)),1,0)
PERCEPTION_STAMP = build/perception_stamp.txt
$(PERCEPTION_STAMP): FORCE
	@mkdir -p build
	@echo "$(PERCEPTION_ON_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o build/gameplay.o: $(PERCEPTION_STAMP)
build/level.o build/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(PERCEPTION_ON_NOW)
# F-OCEAN-GALLERY, campaign side (#444, a30): the ocean (a30's sea) is the game's own now (2026-11-19): links src/ocean_water.c and compiles level.c's ocean hooks in every image; `make CAMPAIGN_OCEAN=0`
# builds without (the byte compare). Own name (CAMPAIGN_OCEAN), so the MP ELF keeps mk/mp.mk's OCEAN_GALLERY. Its own stamp.
CAMPAIGN_OCEAN ?= 1
CAMPAIGN_OCEAN_NOW = $(if $(filter 0,$(strip $(CAMPAIGN_OCEAN))),0,1)
CAMPAIGN_OCEAN_STAMP = build/ocean_gallery_stamp.txt
$(CAMPAIGN_OCEAN_STAMP): FORCE
	@mkdir -p build
	@echo "$(CAMPAIGN_OCEAN_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(CAMPAIGN_OCEAN_STAMP)
ifeq ($(CAMPAIGN_OCEAN_NOW),1)
OBJS    += build/ocean_water.o
build/level.o build/ocean_water.o build/ambient.o: EXTRA_CFLAGS += -DOCEAN_GALLERY=1
endif
build/ambient.o: $(CAMPAIGN_OCEAN_STAMP)
# GREN_STAGGER (src/ai.c, tracker F-GRENADE-STAGGER, #122): 1 compiles in the staggered, heading-first grenade walk (used only with DEBUG > RENDER GRENADE FLEE on; ai.o text +961 B, data +4 B).
# Default = SERIAL_VERBOSE: a PARITYTEST image has it, a release image does not (its ai.o the OpenCE timing, no growth) until hardware boot. Her A / B: `make disc GREN_STAGGER=0` with a PARITYTEST name. Own stamp.
GREN_STAGGER ?= $(SERIAL_VERBOSE)
GREN_STAGGER_NOW = $(if $(filter 1,$(GREN_STAGGER)),1,0)
GREN_STAGGER_STAMP = build/gren_stagger_stamp.txt
$(GREN_STAGGER_STAMP): FORCE
	@mkdir -p build
	@echo "$(GREN_STAGGER_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/ai.o: $(GREN_STAGGER_STAMP)
build/ai.o: EXTRA_CFLAGS += -DAI_GREN_STAGGER=$(GREN_STAGGER_NOW)

# SH4DOW_COLUMNS (above): level.o and sh4dow_dc.o rebuild together whenever it changes
COLUMNS_STAMP = build/sh4dow_columns_stamp.txt
$(COLUMNS_STAMP): FORCE
	@mkdir -p build
	@echo "$(SH4DOW_COLUMNS)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o build/sh4dow_dc.o: $(COLUMNS_STAMP)

# FIREFIGHT_BSP_ARENA (make argument or environment): 1, the default since her arena image boot (2026-10-25), adds the host's real-level arenas (level.c, src/firefight_arenas.h;
# 69 ARENA) to OUTPOST FIREFIGHT's ARENA row after the flat PURGATORY and TERMINUS; 0 offers the flat two only. The stamp rebuilds level.o whenever the value changes.
#   PowerShell, a flat-only image: $env:CDI_OUT = "out/halo-dce-flat.cdi"; .\tools\build-game.ps1 -MakeArgs disc,FIREFIGHT_BSP_ARENA=0
FIREFIGHT_BSP_ARENA ?= 1
ARENA_STAMP = build/arena_stamp.txt
$(ARENA_STAMP): FORCE
	@mkdir -p build
	@echo "$(FIREFIGHT_BSP_ARENA)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(ARENA_STAMP)
build/level.o: EXTRA_CFLAGS += -DFIREFIGHT_BSP_ARENA=$(FIREFIGHT_BSP_ARENA)

# GALLERY_ONLY (above): main.o rebuilds whenever the value changes, so a gallery main never reaches a game image
GALLERY_STAMP = build/gallery_only_stamp.txt
$(GALLERY_STAMP): FORCE
	@mkdir -p build
	@echo "$(GALLERY_ONLY)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/main.o: $(GALLERY_STAMP)
build/main.o: $(SERIAL_STAMP)   # #303: PVR_FX (default = SERIAL_VERBOSE) decides main.c's sh4der_fx_forget calls
build/main.o: EXTRA_CFLAGS += -DHALO_GALLERY_ONLY=$(GALLERY_ONLY)
# Cold files built for size (F-SIZE-COLD-OS, FEATURE_GAPS.md): save, settings and menu state, OUTPOST talk; not the simulation, not the render. menu_draw.o (Tier 3, F-SIZE-COLD-OS; F-MENU-BANNERS offset, Lead 11-03) is -Os: the page draw costs +30 % on the host bench, paid on page change and per frame in the resident pause (boot check: pause frame time not worse than +1 ms). EXTRA_CFLAGS comes after OPTFLAGS, so -Os wins.
COLD_OBJS = build/savegame.o build/menu.o build/outpost_talk.o build/settings.o build/outpost_intro_play.o
# Tier 1 of the 0.5.5 offset (Lead 2026-11-03, about 8.3 KB): title scene, menu widgets, credits, VMU saves of OUTPOST / FIREFIGHT, OUTPOST documents, disc swap, menu pips; never a gameplay frame
# (controls, vmu, autosave, save_world run in play: left at -O2)
COLD_OBJS += build/scene.o build/menu_banner.o build/menu_widgets.o build/menu_cache.o build/credits.o build/credits_art.o build/credits_art_load.o build/credits_clock.o build/credits_draw.o build/credits_play.o
COLD_OBJS += build/outpost_vmu.o build/firefight_vmu.o build/outpost_story_art.o build/outpost_story_art_dc.o build/art_stream.o build/outpost_files.o build/disc_prompt.o build/disc_swap.o build/exec_hop.o build/version.o
COLD_OBJS += build/loading.o build/main.o build/menu_sink_frame.o build/menu_sink_hud.o build/twiddle4.o build/outpost_voice.o   # Tier 2 (load screen, main glue, pause sink): the text offset of the monitor flight
# Tier 3 (F-SIZE-COLD-OS, Lead 11-03, -13.6 KB text on menu_draw.o): the menu pages; the offset for F-MENU-BANNERS
COLD_OBJS += build/menu_draw.o
$(COLD_OBJS): EXTRA_CFLAGS += -Os
$(COLD_OBJS): Makefile
# COLLISION_O3 (make argument or environment; tracker F-COLLISION-O3): the walk and trace objects at -O3, ON by default since 2026-11-10 (b9 PARITYTEST ran well); COLLISION_O3=0 is the A/B escape
# (collision is 29 % of one a50 frame; ELF text +18.1 KB, data / bss 0). =0 adds nothing: every compile command is the one before this switch. EXTRA_CFLAGS comes after
# OPTFLAGS, so -O3 wins. Its own stamp rebuilds these objects (and the MP ELF's, mk/mp.mk) whenever the value changes.
COLLISION_O3 ?= 1
COLLISION_O3_OBJS = build/bipmove.o build/collision.o build/objcoll.o build/actor_mover.o build/devices.o
COLLISION_O3_STAMP = build/collision_o3_stamp.txt
$(COLLISION_O3_STAMP): FORCE
	@mkdir -p build
	@echo "$(COLLISION_O3)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(COLLISION_O3_OBJS): $(COLLISION_O3_STAMP)
ifeq ($(COLLISION_O3),1)
$(COLLISION_O3_OBJS): EXTRA_CFLAGS += -O3
endif
# MODEL_SUPPORT_O3 (make argument or environment; tracker F-MODEL-SUPPORT-O3, 2026-11-12: speed, not size): the model path's support objects at -O3: anim (the skin
# matrices), fx (particles), objlight and dynlight (the light a model takes), matfx (material effects). ON by default; MODEL_SUPPORT_O3=0 is the A/B escape. level.c is not touched
# (its F78 / F82 display paths and LEVEL_HOT list are level_opt.h's). ELF text +22,340 B, data / bss 0. =0 adds nothing: every compile command is the one before this switch.
# EXTRA_CFLAGS comes after OPTFLAGS, so -O3 wins. Its own stamp rebuilds these objects (and the MP ELF's, mk/mp.mk) whenever the value changes.
MODEL_SUPPORT_O3 ?= 1
MODEL_SUPPORT_O3_OBJS = build/anim.o build/fx.o build/objlight.o build/dynlight.o build/matfx.o
MODEL_SUPPORT_O3_STAMP = build/model_support_o3_stamp.txt
$(MODEL_SUPPORT_O3_STAMP): FORCE
	@mkdir -p build
	@echo "$(MODEL_SUPPORT_O3)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(MODEL_SUPPORT_O3_OBJS): $(MODEL_SUPPORT_O3_STAMP)
ifeq ($(MODEL_SUPPORT_O3),1)
$(MODEL_SUPPORT_O3_OBJS): EXTRA_CFLAGS += -O3
endif
# LEVEL_MODELS_O3 (make argument or environment; tracker F-LEVEL-O3; src/level_opt.h): ON by default since 2026-11-10 (b9 PARITYTEST ran well, a10 displays checked by eye); LEVEL_MODELS_O3=0 is the A/B escape. level.c's 20 hot
# draw functions at -O3 (ELF text +44.6 KB, data / bss 0), the a10 F78 / F82 display paths kept at their -O2 code (tests/test_level_opt.py). =0 adds nothing:
# every compile command is the one before this switch. Its own stamp rebuilds level.o (and the MP ELF's, mk/mp.mk) whenever the value changes. A relink, no bake.
LEVEL_MODELS_O3 ?= 1
# LEVEL_COLD_SIZE (tracker F-B10-LEVEL-COLD, src/level_opt.h): ON by default (the a50_control heap gate, 2026-11-10): level.c's never-in-a-gameplay-frame
# functions (ONI DATABASE viewer, DEBUG INFO / serial diag, loaders) marked cold, built for size: level.o text -67 KB, the -O3 cost offset. =0 adds nothing.
LEVEL_COLD_SIZE ?= 1
LEVEL_OPT_STAMP = build/level_opt_stamp.txt
$(LEVEL_OPT_STAMP): FORCE
	@mkdir -p build
	@echo "$(LEVEL_MODELS_O3) $(LEVEL_COLD_SIZE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/level.o: $(LEVEL_OPT_STAMP)
ifeq ($(LEVEL_MODELS_O3),1)
build/level.o: EXTRA_CFLAGS += -DLEVEL_MODELS_O3=1
endif
ifeq ($(LEVEL_COLD_SIZE),1)
build/level.o: EXTRA_CFLAGS += -DLEVEL_COLD_SIZE=1
endif

build/%.o: src/%.c $(SHADERS_STAMP) $(MATH_STAMP)
	@mkdir -p build
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MATHFLAGS_SHADERS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

build/sh4dow_dc.o: $(SH4DER_CORE)/src/sh4dow_dc.c $(MATH_STAMP)
	@mkdir -p build
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) -MMD -MP -c $< -o $@

# The begin wrap also wraps pvr_scene_begin_rtt (the ocean gallery renders to a texture).
build/sh4der_pvrx_wrap_begin.o: MATHFLAGS += -DSH4DER_PVRX_HAVE_RTT

# A pause before a disc read sleeps until the running copy's end interrupt wakes it
# (SH4DER_DMAQ_PAUSE_SLEEP, mode 1) instead of spinning; the library default is the spin (3).
build/sh4der_dmaq.o: MATHFLAGS += -DSH4DER_DMAQ_PAUSE_MODE=1

build/sh4der_assetopen.o: $(SH4DER_CORE)/tools/netload/sh4der_assetopen.c $(MATH_STAMP) $(ASSET_STAMP)
	@mkdir -p build
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(ASSET_FLAGS) -MMD -MP -c $< -o $@

build/sh4der_%.o: $(SH4DER_CORE)/src/sh4der_%.c $(MATH_STAMP)
	@mkdir -p build
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) -MMD -MP -c $< -o $@

$(TARGET): $(OBJS) $(SH4ZAM_LIB) $(LINK_EXTRA)
	@mkdir -p $(DC_OUT)
	kos-cc -Wl$(comma)--wrap=pvr_prim $(DMAQ_WRAPS) $(VRAM_WATCH_WRAPS) $(CAMP_DISC_WRAPS) $(if $(filter 1,$(SHADERS_TEST) $(SERIAL_VERBOSE)),-Wl$(comma)--wrap=malloc$(comma)--wrap=calloc$(comma)--wrap=realloc$(comma)--wrap=aligned_alloc$(comma)--wrap=memalign$(comma)--wrap=free) $(if $(filter 1,$(NET_LOG)),-Wl$(comma)--wrap=net_input$(comma)--wrap=net_reg_device) -o $@ $(OBJS) $(SH4ZAM_LIB) $(LINK_EXTRA)

# TC-1 (Parity 4.1a audit): a numbered image's name decides SERIAL_VERBOSE, the dev screens and the PVR tier, and a TESTER name (no PARITYTEST) keeps every test and A/B switch at its default.
# Every switch above is `?=`, so an environment variable or a make argument of the same name beats the name; this prerequisite (first, before the compile) refuses a numbered CDI_OUT whose switches
# disagree (tools/release_gate.py switches: one line, which switch, what the name says). An unnumbered CDI_OUT (out/x.cdi) is the A/B and test image: any switch.
# The MP half's own MP_SERIAL_VERBOSE / MP_DEV_OVERLAYS / OCEAN_SCENE and the network test switches (XP_AUTOJOIN, NET_CEILING_*, ...) are mk/mp.mk's (disc-mp-switch-gate, only when the staged folder carries MP maps: this Makefile alone is the campaign). tests/test_release_gate.py pins each default against its line.
RELEASE_SWITCHES = ASSET_PC_ROOT SERIAL_VERBOSE NET_LOG SERIAL_BOOT PVR_FX DEV_OVERLAYS SHADERS_TEST SHADOW_BENCH X10PERF CINE_SHAKE_OFF GREN_STAGGER TITLE_PITCH PERF_MARKS PERCEPTION_ON CAMPAIGN_OCEAN FIREFIGHT_BSP_ARENA COLLISION_O3 MODEL_SUPPORT_O3 LEVEL_MODELS_O3 LEVEL_COLD_SIZE GALLERY_ONLY OPTFLAGS DISC_SORT
.PHONY: release-switch-gate
release-switch-gate:
	"$(PYTHON)" tools/release_gate.py switches --cdi "$(CDI_OUT)" $(foreach v,$(RELEASE_SWITCHES),--set "$(v)=$($(v))")

# Self-boot MIL-CD, including bootstrap, scrambled executable and both sessions.
disc: release-switch-gate h2-map $(TARGET) cutscene-profile-bake
	@test ! -e "$(CDI_OUT)" || { echo "disc: $(CDI_OUT) exists; give another CDI_OUT (an image is never overwritten)"; exit 1; }
	"$(PYTHON)" tools/release_gate.py disc "$(DISC_ASSETS)" --cdi "$(CDI_OUT)" --crossplay "$(if $(filter 1,$(MP_CHUPATHINGY)),1,0)" --directory "$(if $(filter 1,$(DIRECTORY_CONSOLE_SETUP)),1,0)"   # a direct make of a staged single image: the name and the crossplay switches say what the stage holds (Parity 4.1a)
	"$(PYTHON)" tools/devmode.py "$(DISC_ASSETS)"   # /devmode.bin = 'RELS' at the disc root of every image: no dev builds (docs/VERSIONING.md "The flag file")
	env $${VERIFY_KOS_BASE:+KOS_BASE="$$VERIFY_KOS_BASE"} $${VERIFY_PATH:+PATH="$$(cygpath -up "$$VERIFY_PATH")"} "$(VERIFY_PYTHON)" tools/verify_build_inputs.py "$(DISC_ASSETS)" --cdi "$(CDI_OUT)"   # forbidden / stale inputs (the Halo CE Cortana, a stale stage or bake, the gallery; a numbered CDI_OUT = release rules): docs/BUILD.md "Strict build requirements", "Build self-checks"
	@test -f "$(MENU_ASSETS)/music.dat" || (echo "Run python tools/extract-menu-audio.py first"; exit 1)
	"$(PYTHON)" tools/scrub_build_identity.py "$(TARGET)"   # the KOS banner carries user@host:/path; same-length scrub, fails on any identity string left in the ELF
	$(if $(DISC_SORT_ON),"$(PYTHON)" tools/disc_sort.py "$(DISC_ASSETS)" "$(DISC_SORT_FILE)")
	@mkdir -p build
	# F15.exec: the plain exec images this image carries (tools/mp_exec_image.py --disc: MP.BIN + HALO.BIN on the single image of both halves, HALO.BIN on release disc 1; none otherwise)
	"$(PYTHON)" tools/mp_exec_image.py --disc "$(DISC_ASSETS)" build/exec --campaign-elf "$(TARGET)" --mp-elf "$(DC_OUT)/halo-dce-mp.elf" > build/exec_files.txt
ifeq ($(MP_CHUPATHINGY),1)
	# Crossplay on the single image (#249): the pins file XPPINS.CFG, as mk/mp.mk mp-disc does (the game list is plain HTTP since 2026-11-19: no certificate goes on the disc)
	"$(PYTHON)" tools/net/prepare_crossplay_pins.py --disc "$(DISC_ASSETS)" build/crossplay --pins "$(XP_OFFICIAL_PINS_FILE)" >> build/exec_files.txt
endif
	$(if $(filter 1,$(DIRECTORY_CONSOLE_SETUP)),"$(PYTHON)" tools/net/stage_directory_config.py --disc "$(DISC_ASSETS)" build/directory --config "$(DIRECTORY_CONFIG_FILE)" >> build/exec_files.txt)   # #339: the public DCE directory config (DIRDCE.CFG) for ONLINE SETUP and the server list; warns when unset, never fails
	# -s: a fixed serial. Without it mkdcdisc makes IND-<hash of the binary>, and Flycast's per-game VMU (keyed on the serial) is a new, empty card every build
	"$(MKDCDISC)" -e "$(TARGET)" -D "$(DISC_ASSETS)" $(if $(DISC_SORT_ON),-S "$(DISC_SORT_FILE)") -o "$(CDI_TMP)" -n "HALO DCE" -s "HALODCE001" --allow-overwrite $$(tr -d '\r' < build/exec_files.txt)
	mv -f "$(CDI_TMP)" "$(CDI_OUT)"

# The gallery-only test image (docs/BUILD.md): `make gallery CDI_OUT=out/gallery.cdi`. Boots straight into DREAMCAST MAGIC; the disc holds only the files the viewer
# opens (tools/stage_gallery.py copies them from DISC_ASSETS into build/gallery_disc). Not a numbered release: no docs/BUILDS.md row. Refuses to overwrite an image.
GALLERY_STAGE = build/gallery_disc
gallery:
	$(MAKE) GALLERY_ONLY=1 gallery-disc

gallery-disc: $(TARGET)
	@test ! -e "$(CDI_OUT)" || { echo "gallery: $(CDI_OUT) exists; give another CDI_OUT (an image is never overwritten)"; exit 1; }
	"$(PYTHON)" tools/verify_build_inputs.py "$(DISC_ASSETS)" --gallery-only   # the staged gallery.pak is the current build (docs/BUILD.md "Build self-checks")
	"$(PYTHON)" tools/stage_gallery.py "$(DISC_ASSETS)" "$(GALLERY_STAGE)"
	"$(PYTHON)" tools/scrub_build_identity.py "$(TARGET)"
	"$(MKDCDISC)" -e "$(TARGET)" -D "$(GALLERY_STAGE)" -o "$(CDI_TMP)" -n "HALO DCE GALLERY" -s "HALODCEG01" --allow-overwrite
	mv -f "$(CDI_TMP)" "$(CDI_OUT)"

h2-map:
	@test -n "$(HALO2_XISO)" || { echo "HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana."; exit 1; }
	@test -f export/h2/maps/01b_spacestation.map || "$(PYTHON)" tools/assets/h2_cortana.py --prepare-map   # tools/build-game.ps1 already did it with Windows Python (numpy)
	@"$(PYTHON)" tools/assets/h2_maps.py   # every other Halo 2 map the bakes read, then the arena / sky / theme conversions; skips what is already there

# A pinned dce-map-editor version is frozen and baked (placements, cinematics, scripted cards) before disc staging.
# Ordinary builds without an editor project keep using the existing campaign assets.
# The bake needs WINDOWS Python with numpy + Pillow. tools/build-game.ps1 runs it first and sets PROFILE_BAKED=1 so this
# target does nothing; run bare `make disc` and PYTHON must name that interpreter (MSYS2's python has no numpy).
PYTHON ?= python
# PF-3: the image gate's bake-reuse check needs numpy. build-game.ps1 passes the Windows Python here (env VERIFY_PYTHON); a bare `make disc` falls back to PYTHON (MSYS2's: no numpy), so a numbered name
# is REFUSED there (the point of the gate). Only the verify_build_inputs.py step uses it.
VERIFY_PYTHON ?= $(PYTHON)
PROFILE_BAKED ?=
cutscene-profile-bake:
	@if [ -z "$(PROFILE_BAKED)" ] && { [ -f assets_editable/dce-map-editor/project.json ] || [ -f assets_editable/cutscene-editor/project.json ]; }; then \
		"$(PYTHON)" -c "import numpy, PIL" 2>/dev/null || { \
			echo "cutscene-profile-bake: '$(PYTHON)' has no numpy/Pillow (the MSYS2 python?)."; \
			echo "  Use tools/build-game.ps1 (bakes with Windows Python first), or: make PYTHON=<path to Windows python.exe> disc,"; \
			echo "  or skip it with: make PROFILE_BAKED=1 disc (builds with the assets already in assets_build)."; \
			exit 1; }; \
		"$(PYTHON)" tools/assets/build_map.py --map a10 --only profile-bake; \
	fi

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) $(VERSION_STAMP) "$(TARGET)" "$(DC_OUT)/$(NAME).cdi"

-include $(OBJS:.o=.d)

.PHONY: all disc gallery gallery-disc h2-map cutscene-profile-bake clean FORCE
FORCE:

# #303 PVR_FX changes the video_t / menu_t LAYOUT (menu.h fx_ fields): EVERY campaign object depends on its own stamp, so a PARITYTEST build then a TESTER build (or back) in ONE build/ dir never links a
# stale settings.o / controls_dc.o / disc_prompt.o with a wrong video_t offset (the image build does not clean per image; Parity 2026-11-11). tests/test_pvr_fx_303.py toggles the stamp.
PVR_FX_STAMP = build/pvr_fx_stamp.txt
$(PVR_FX_STAMP): FORCE
	@mkdir -p build
	@echo "$(PVR_FX)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(OBJS): $(PVR_FX_STAMP)
# SH4ZAM, the commit SH4DER-PVR records (tools/fresh_deps.py): build/sh4zam/libsh4zam.a is rebuilt from its source/ when the sources are newer (tools/sh4zam_lib.mk, the one rule set: tools/build-sh4zam.sh runs it too).
# A stale lib linked under new headers once shipped as the 0.9 build (10-25).
-include tools/sh4zam_lib.mk
-include mk/mp.mk
-include mk/bba.mk
