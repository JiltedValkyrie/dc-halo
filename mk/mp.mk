# MULTIPLAYER ELF and disc 3 test image (F15; docs/archive/multiplayer/MP_PORT_PLAN.md sections 12 + 13). Read by the Makefile's last line (-include), so
# every campaign variable above (OBJS, COLD_OBJS, flags, stamps) is already set. Nothing here changes a campaign target: `make disc` / `make all` build
# what they built before (tests/test_mp_makefile.py compares their `make -n` output with and without this file).
#
#   make mp-elf                                  out/halo-dce-mp.elf: every object built again in build/mp/ with -DDCE_MULTIPLAYER=1, same flags and -Os list
#   make mp-disc MP_DISC_ASSETS=<DEST>/disc3     the PARITYTEST image of disc 3 (tools/stage_discs.py makes DEST/disc3): the MP ELF is its 1ST_READ.BIN
#   make mp-disc MP_DISC_ASSETS=assets_build/disc_mp MP_PADDING=0   the MULTIPLAYER-only single image (stage_discs.py --mp-stage), unpadded
#   make mp-clean                                removes the MP objects, their .d files, the MP serial and cine shake stamps and the MP ELF (never a CDI)
# Run make from an MSYS2 shell (C:/msys64/usr/bin/bash.exe, tools/build-game.ps1) or from Windows Python / PowerShell, never from Git Bash: Git Bash and MSYS2 are
# two msys runtimes, and MSYS2's make started from Git Bash loses its arguments and environment.
#
# The MP image name always carries -PARITYTEST (AGENTS.md "Version and image": a Parity test image, never sent to testers): MP_CDI_OUT defaults to the
# next numbered name (halo-dce-v<NN>-b<N>-mp<0.NN>-PARITYTEST.cdi, 0.NN = the MP version label) and mp-disc refuses any other name and any existing file (an image is never overwritten). A PARITYTEST image
# sends every serial row (SERIAL_VERBOSE 1, src/serial_tier.h), as the campaign Makefile does for a PARITYTEST CDI_OUT.
# Boot route: disc 3 boots this ELF directly; F15.exec (2026-11-03, overturns the v1 no-hop ruling) adds the arch_exec hop both ways (src/exec_hop.h).

MP_NAME      = halo-dce-mp
MP_TARGET    = $(DC_OUT)/$(MP_NAME).elf
# The release multiplayer program hands OUTPOST to the campaign program (src/main.c
# MAIN_MP_ONLY), so OUTPOST's story pictures, its reader and opening scene and its TALK page
# are not linked into it; the FIREFIGHT test build (MP_FF with MP_SERIAL_VERBOSE, as
# MP_FF_NOW below) keeps them. Expanded where the link rule reads it.
MP_OUTPOST_OBJS = build/mp/outpost_story_art.o build/mp/outpost_story_art_dc.o \
                  build/mp/outpost_intro_play.o build/mp/outpost_intro_text.o \
                  build/mp/outpost_talk.o
MP_OUTPOST_FF = $(if $(filter 1,$(MP_SERIAL_VERBOSE)),$(filter 1,$(MP_FF)),)
MP_OUTPOST_CUT = $(if $(MP_OUTPOST_FF),,$(MP_OUTPOST_OBJS))
# The SH4DER-PVR rows are the campaign ELF's (a match has no DEBUG rows); ocean_water.o: the
# campaign OCEAN flag (Makefile CAMPAIGN_OCEAN) never reaches the match ELF, mp.mk
# OCEAN_GALLERY adds its own.
MP_CUT_OBJS = build/mp/sh4der_frame.o build/mp/sh4der_glow.o build/mp/sh4der_shafts.o \
              build/mp/pvr_fx.o build/mp/ocean_water.o build/mp/pc_water.o build/mp/pc_flame.o build/mp/pc_fuelrod.o build/mp/sh4der_lens.o \
              build/mp/hacc_bloom.o build/mp/film_grain.o $(MP_OUTPOST_CUT)
MP_OBJS      = $(filter-out $(MP_CUT_OBJS),$(patsubst build/%,build/mp/%,$(OBJS)))
MP_COLD_OBJS = $(patsubst build/%,build/mp/%,$(COLD_OBJS))
MP_FLAGS     = -DDCE_MULTIPLAYER=1   # TORCH_BUMP is 0 here by src/pvr_fx.h (F-MP-TORCHBUMP-BUILD: the muzzle normal-map code is campaign only; a match draws no torch normal map)
# Up to 32 players in a network match (mp_engine.h MP_LARGE_MATCH). MP_LARGE_MATCH=0 keeps 16.
MP_LARGE_MATCH ?= 1
MP_FLAGS += -DMP_LARGE_MATCH=$(MP_LARGE_MATCH)
# Experimental, direct native client. Requires both compile-time and menu opt-in.
MP_CHUPATHINGY ?= 0
# Exactly one word, 0 or 1: yes, "0 1" and an empty value are refused too (tests/test_nw_mp_gate.py pins each; the gate had lost its test)
ifneq ($(words $(MP_CHUPATHINGY)),1)
$(error MP_CHUPATHINGY must be 0 or 1)
endif
ifneq ($(filter-out 0 1,$(MP_CHUPATHINGY)),)
$(error MP_CHUPATHINGY must be 0 or 1)
endif
ifeq ($(MP_CHUPATHINGY),1)
MP_OPENCE ?= 1
MP_OPENCE_WORLD_PROBE ?= 1
# Decision 2026-12-10 (#538): a broadband crossplay match takes the host's vehicles; a modem row with vehicles stays refused (crossplay_modem_limits.h).
XP_VEHICLES ?= 1
ifneq ($(MP_OPENCE),1)
$(error MP_CHUPATHINGY requires MP_OPENCE=1)
endif
ifneq ($(MP_OPENCE_WORLD_PROBE),1)
$(error MP_CHUPATHINGY requires MP_OPENCE_WORLD_PROBE=1)
endif
MP_FLAGS += -DDCE_CHUPATHINGY_POC=1
endif
# Official crossplay servers (XPPINS.CFG on a crossplay disc): deployment identity. The official rows ARE in the repository (config/xppins.cfg, 2026-11-13,
# DEPARTURE S3-7, #338); a private deployment names its own file.
# Make argument or environment first, else config/config.local (layout: config/xppins.example.cfg). Lazy: only mp-disc reads it.
# Unset: the repo's own config/xppins.cfg (the official servers, 2026-11-13); no file at all = no official server (one warning line).
XP_OFFICIAL_PINS_FILE ?= $(or $(shell sed -n 's/^XP_OFFICIAL_PINS_FILE=//p' config/config.local 2>/dev/null | tail -n 1 | tr -d '\r'),$(wildcard config/xppins.cfg))
# The public DCE directory config (DIRDCE.CFG on a disc with ONLINE SETUP, #339).
# Make argument or environment first, else config/config.local, else the repo's own config/dirdce.cfg (public values like config/xppins.cfg: a fresh clone builds a disc that can go online).
# No file at all: one warning line, no file on the disc, the build goes on.
DIRECTORY_CONFIG_FILE ?= $(or $(shell sed -n 's/^DIRECTORY_CONFIG_FILE=//p' config/config.local 2>/dev/null | tail -n 1 | tr -d '\r'),$(wildcard config/dirdce.cfg))
MP_OPENCE ?= 0
MP_OPENCE_WORLD_PROBE ?= 0
ifeq ($(MP_OPENCE_WORLD_PROBE),1)
ifneq ($(MP_OPENCE),1)
$(error MP_OPENCE_WORLD_PROBE requires MP_OPENCE=1)
endif
MP_FLAGS += -DDCE_OPENCE_WORLD_PROBE=1
endif
# Crossplay vehicles (src/net/opence_vehicles.h): native vehicle objects, seats and riders; on with MP_CHUPATHINGY (above), off without it.
XP_VEHICLES ?= 0
ifneq ($(filter-out 0 1,$(XP_VEHICLES)),)
$(error XP_VEHICLES must be 0 or 1)
endif
ifeq ($(XP_VEHICLES),1)
ifneq ($(MP_CHUPATHINGY),1)
$(error XP_VEHICLES requires MP_CHUPATHINGY=1)
endif
MP_FLAGS += -DDCE_XP_VEHICLES=1
endif
# Modem crossplay profile (official server only); default off until proven on a console.
MP_XP_MODEM_PROFILE ?= 0
ifeq ($(MP_XP_MODEM_PROFILE),1)
MP_FLAGS += -DDCE_XP_MODEM_PROFILE=1
endif
# Explicit native-PC test image; ordinary DC and campaign builds remain identical.
# The CROSSPLAY runtime choice in this image still starts OFF.
ifeq ($(MP_OPENCE),1)
MP_FLAGS += -DDCE_OPENCE=1
endif
# MP-only objects (no campaign counterpart, built from src/net/, not src/*.c): the network link (F-NET-TRANSPORT, API src/net.h) and the MULTIPLAYER
# HOST / JOIN pages' use of it (F-NET-JOIN-UI, menu.h's weak menu_net_* hooks) and the typed-direct host's public-address lookup (F-MP-PUBADDR)
MP_ONLY_OBJS = build/mp/kos_net_tcp.o build/mp/kos_cdrom.o build/mp/mp_net_vehicles.o build/mp/net_kos.o build/mp/menu_net.o build/mp/mp_data_kos.o build/mp/net_manifest_io.o build/mp/pubaddr.o build/mp/pc_flame.o build/mp/pc_fuelrod.o
ifeq ($(MP_OPENCE),1)
MP_ONLY_OBJS += build/mp/opence_session.o build/mp/opence_transport.o build/mp/opence_content.o build/mp/opence_content_kos.o build/mp/opence_lobby.o
ifeq ($(MP_OPENCE_WORLD_PROBE),1)
MP_ONLY_OBJS += build/mp/opence_world.o build/mp/opence_distributed.o build/mp/opence_player_state.o build/mp/opence_clock.o
MP_ONLY_OBJS += build/mp/dce_compact.o
# Actual native client tick/input/prediction and host-authority application.
# Keep the same explicit native runtime guard; linking grants no capability.
ifeq ($(MP_CHUPATHINGY),1)
MP_ONLY_OBJS += build/mp/opence_tick.o build/mp/opence_control.o build/mp/opence_prediction.o
MP_ONLY_OBJS += build/mp/opence_authority.o build/mp/opence_weapons.o build/mp/opence_reports.o
MP_ONLY_OBJS += build/mp/xp_tunnel.o build/mp/xp_route_kos.o build/mp/ikcp.o
MP_ONLY_OBJS += build/mp/crossplay_catalog.o build/mp/crossplay_limits.o build/mp/crossplay_route.o build/mp/crossplay_http.o build/mp/crossplay_warthog.o build/mp/crossplay_plain.o build/mp/crossplay_official.o build/mp/crossplay_provider.o build/mp/crossplay_provider_kos.o
ifeq ($(XP_VEHICLES),1)
MP_ONLY_OBJS += build/mp/opence_vehicles.o
endif
endif
endif
endif
# libppp (KOS addons) is the modem's PPP stack: net_kos.o calls ppp_init / ppp_connect, so only the MP link takes it (the campaign link has no -lppp)
MP_LIBS      = -lppp
# Test images only: NET_MODEM_DIAG=1 numbers on the failure pop-up, connect speed in the lobby status, host input rejects. Off in release.
NET_MODEM_DIAG ?= 0
ifeq ($(NET_MODEM_DIAG),1)
MP_FLAGS += -DNET_MODEM_DIAG=1
MP_LIBS += -Wl,--wrap=modem_write_data -Wl,--wrap=modem_read_data
endif
# Test images only (owner 2026-11-10, "it seems like you can automate this"): XP_AUTOJOIN=1 goes from the menu straight to the crossplay list and
# joins the disc's official row (XPPINS.CFG line 1), again after a failure; XP_QA_AUTOPILOT drives the local player in a native match
# (src/net/xp_autopilot.h): 1 = the script on ticket slot 0 and wander on the other, 2 = wander, 3 = the script. Never in a player disc.
XP_AUTOJOIN ?= 0
XP_QA_AUTOPILOT ?= 0
ifneq ($(XP_AUTOJOIN)$(XP_QA_AUTOPILOT),00)
ifneq ($(NET_MODEM_DIAG),1)
$(error XP_AUTOJOIN and XP_QA_AUTOPILOT are test-image switches: they need NET_MODEM_DIAG=1)
endif
ifneq ($(MP_CHUPATHINGY),1)
$(error XP_AUTOJOIN and XP_QA_AUTOPILOT need MP_CHUPATHINGY=1)
endif
endif
ifeq ($(XP_AUTOJOIN),1)
MP_FLAGS += -DDCE_XP_AUTOJOIN=1
endif
ifneq ($(XP_QA_AUTOPILOT),0)
ifneq ($(XP_VEHICLES),1)
$(error XP_QA_AUTOPILOT needs XP_VEHICLES=1)
endif
MP_FLAGS += -DDCE_XP_QA_AUTOPILOT=$(XP_QA_AUTOPILOT)
MP_ONLY_OBJS += build/mp/xp_autopilot.o
endif
# Test images only: MP_UPLOAD_LOG=1 a row per texture upload in a match. NET_CEILING_TEST=1 the host steps SNAP to modem peers, 2 to every peer (needs NET_MODEM_DIAG=1 for the row).
MP_UPLOAD_LOG ?= 0
# NET_CEILING_AB=1 with NET_CEILING_TEST: the steps turn about 10 and 7.5 Hz, 120 s each (tools/net/ceiling_report.py reads the result).
NET_CEILING_TEST ?= 0
NET_CEILING_AB ?= 0
ifeq ($(MP_UPLOAD_LOG),1)
MP_FLAGS += -DMP_UPLOAD_LOG=1
endif
ifneq ($(NET_CEILING_TEST),0)
MP_FLAGS += -DNET_CEILING_TEST=$(NET_CEILING_TEST) -DNET_CEILING_AB=$(NET_CEILING_AB)
endif
include mk/directory.mk
MP_DISC_ASSETS ?= assets_build/discs/disc3
MP_CDI_OUT   ?= $(DC_OUT)/$(shell "$(PYTHON)" tools/build_number.py name --content multiplayer)
# F15.content (MP_PORT_PLAN.md sec 14.7): MP_PADDING=0 for the MULTIPLAYER-only SINGLE image (emulator / GDemu): no data-track padding (it only speeds a real
# drive; HYPOTHESIS GDemu does not care, her check), so a 0.3 GB image is not padded to 0.65 GB. Release disc 3 keeps the padding (1, the default).
MP_PADDING   ?= 1
MP_CDI_TMP    = $(basename $(MP_CDI_OUT)).tmp.cdi
MP_SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(MP_CDI_OUT)),1,0)
# NET LOG follows the MP image's SERIAL_VERBOSE (the Makefile has the note)
MP_NET_LOG ?= $(MP_SERIAL_VERBOSE)
# BENCH BOTS (src/mp_engine.h): a PARITYTEST image seats up to 15 bots offline.
# A release or tester image keeps 7.
MP_BENCH_BOTS ?= $(if $(findstring PARITYTEST,$(MP_CDI_OUT)),1,0)
MP_FLAGS += -DMP_BENCH_BOTS=$(MP_BENCH_BOTS)
# SPECTATE (src/spec_cam.h): a PARITYTEST image watches an offline bot match (Y on START).
# A release or tester image has no spectator code.
MP_SPECTATE ?= $(if $(findstring PARITYTEST,$(MP_CDI_OUT)),1,0)
MP_FLAGS += -DMP_SPECTATE=$(MP_SPECTATE)
# F15.exec: a campaign disc folder holding the MULTIPLAYER maps (the single image of both halves, build-game.ps1 -Content both) carries MP.BIN, so `make disc`
# builds the MP ELF first; its serial rows follow the image's name. A campaign-only folder (no */mpgame.bin) changes nothing here.
ifneq ($(wildcard $(DISC_ASSETS)/*/mpgame.bin),)
disc: disc-mp-switch-gate
disc: $(MP_TARGET)
MP_SERIAL_VERBOSE = $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)
MP_NET_LOG = $(MP_SERIAL_VERBOSE)
MP_BENCH_BOTS = $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)
MP_SPECTATE = $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)
endif

# The campaign's per-object flags, mirrored one for one onto build/mp/ (keep in step with the Makefile: the test compares each object's command line)
# The MP ELF's own version stamp: the same build number the image name gets (one counter, src/version.h HALO_BUILD: tools/build_number.py next / name) and the hash. The MP version
# (src/version.h HALO_MP_VERSION_*) is read by src/ directly and is in the MP image name as a label (tools/build_number.py mpversion), never a counter.
# Rewritten only when it changes, so only build/mp/version.o recompiles; the campaign stamp is untouched.
MP_VERSION_STAMP = build/mp/version_stamp.h
$(MP_VERSION_STAMP): FORCE
	@mkdir -p build/mp
	@printf '#define HALO_BUILD_NUMBER %s\n#define HALO_BUILD_HASH "%s"\n' "$(BUILD_NUMBER)" "$(BUILD_HASH)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/version.o: $(MP_VERSION_STAMP)
build/mp/version.o: EXTRA_CFLAGS += -include $(MP_VERSION_STAMP)
build/mp/level.o: $(BENCH_STAMP) $(X10PERF_STAMP) $(ARENA_STAMP)
build/mp/level.o: EXTRA_CFLAGS += -DSHADOW_BENCH=$(SHADOW_BENCH)
build/mp/level.o: EXTRA_CFLAGS += -DX10PERF=$(X10PERF)
# F-OCEAN-GALLERY (2026-11-18): a gallery-only side image, halo-dce-v<NN>-b<N>-mp<P>-OCEAN-PARITYTEST.cdi (docs/VERSIONING.md): Zanzibar draws the SH4DER-PVR ocean demo's water (src/ocean_water.c,
# the level.c hooks: the water, the Zanzibar scene of no bots / pickups / vehicles). OCEAN_GALLERY is 1 only for such a name (or OCEAN_GALLERY=1 on the command line); 0 builds no ocean object and compiles no hook: the release and the
# ordinary PARITYTEST MP ELF are byte for byte what they were (tests/test_ocean_gallery.py pins the flag, the filter and the guards). The stamp rebuilds the objects that read it when the value changes.
# on in every image (2026-11-19); OCEAN_GALLERY=0 builds without it. NO comment after the value: make keeps the spaces before a trailing # in the variable, and ifeq ($(OCEAN_GALLERY),1) then fails (b13 link).
OCEAN_GALLERY ?= 1
# the gallery SCENE (no bots / pickups / vehicles) only for a -OCEAN- image
OCEAN_SCENE ?= $(if $(findstring -OCEAN-,$(MP_CDI_OUT)),1,0)
# normalised: an empty or spaced value from the environment is 1, only a 0 switches it off
OCEAN_GALLERY := $(if $(filter 0,$(strip $(OCEAN_GALLERY))),0,1)
MP_OCEAN_STAMP = build/mp/ocean_gallery_stamp.txt
$(MP_OCEAN_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(OCEAN_GALLERY)$(OCEAN_SCENE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/level.o: $(MP_OCEAN_STAMP)
build/mp/level.o: EXTRA_CFLAGS += -DOCEAN_SCENE=$(OCEAN_SCENE)
ifeq ($(OCEAN_GALLERY),1)
MP_ONLY_OBJS += build/mp/ocean_water.o build/mp/pc_water.o
build/mp/level.o build/mp/ocean_water.o build/mp/pc_water.o build/mp/ambient.o: EXTRA_CFLAGS += -DOCEAN_GALLERY=1
endif
build/mp/ambient.o: $(MP_OCEAN_STAMP)
# SERIAL_VERBOSE from the MP image's name, its own stamp (the campaign stamp keeps the campaign value)
MP_SERIAL_STAMP = build/mp/serial_verbose_stamp.txt
# F-RAM-DEV-OVERLAYS: the MP ELF follows its own image name too (src/dev_overlays.h)
MP_DEV_OVERLAYS ?= $(MP_SERIAL_VERBOSE)
build/mp/level.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(MP_DEV_OVERLAYS)
# @pc trial (Halo PC retail stock maps, src/net/opence_content.h): PARITYTEST images only, from the serial switch the release gate holds
build/mp/level.o: EXTRA_CFLAGS += -DDCE_XP_PC_MAPS=$(MP_SERIAL_VERBOSE)
build/mp/bipmove.o: EXTRA_CFLAGS += -DDEV_OVERLAYS=$(MP_DEV_OVERLAYS)
build/mp/bipmove.o: $(MP_SERIAL_STAMP)
$(MP_SERIAL_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_SERIAL_VERBOSE) $(MP_DEV_OVERLAYS) $(SERIAL_BOOT) $(MP_NET_LOG) $(MP_SPECTATE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
# F-SERIAL-OFF: the match ELF boots with the same SERIAL_BOOT (Makefile: tester name 1 ERRORS, PARITYTEST / unnumbered 0 OFF)
build/mp/main.o build/mp/serial_out.o build/mp/level.o build/mp/menu.o build/mp/menu_draw.o: EXTRA_CFLAGS += -DSERIAL_BOOT=$(SERIAL_BOOT)
build/mp/main.o build/mp/serial_out.o: $(MP_SERIAL_STAMP)
build/mp/bbalog.o build/mp/menu.o build/mp/menu_draw.o: EXTRA_CFLAGS += -DNET_LOG=$(MP_NET_LOG)
build/mp/bbalog.o build/mp/net_kos.o: $(MP_SERIAL_STAMP)
build/mp/bbalog.o: $(NET_LOG_TARGET_STAMP)   # the log's PC, as the Makefile's
build/mp/bbalog.o: EXTRA_CFLAGS += $(NET_LOG_TARGET_FLAGS)
# campaign.o / map.o: the a10 HATCH start point rows (#121), as the Makefile's list
build/mp/controls_dc.o build/mp/level.o build/mp/crt_filter.o build/mp/sfx.o build/mp/vehsound.o build/mp/menu_draw.o build/mp/menu.o build/mp/menu_net.o build/mp/collision.o build/mp/objcoll.o build/mp/devices.o build/mp/mp_data_kos.o build/mp/alloc_tag.o build/mp/loading.o build/mp/campaign.o build/mp/map.o build/mp/hud.o build/mp/menu_sink_hud.o build/mp/vram_copy.o build/mp/vram_watch.o build/mp/crash_screen.o: $(MP_SERIAL_STAMP)
build/mp/controls_dc.o build/mp/level.o build/mp/crt_filter.o build/mp/sfx.o build/mp/vehsound.o build/mp/menu_draw.o build/mp/menu.o build/mp/menu_net.o build/mp/collision.o build/mp/objcoll.o build/mp/devices.o build/mp/mp_data_kos.o build/mp/alloc_tag.o build/mp/loading.o build/mp/campaign.o build/mp/map.o build/mp/hud.o build/mp/menu_sink_hud.o build/mp/vram_copy.o build/mp/vram_watch.o build/mp/crash_screen.o: EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE)
# alloc_tag.o's own stamp: the MP link's wrap condition (the Makefile has the note)
MP_ALLOC_WRAP_STAMP = build/mp/alloc_wrap_stamp.txt
$(MP_ALLOC_WRAP_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(SHADERS_TEST) $(MP_SERIAL_VERBOSE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/alloc_tag.o: $(MP_ALLOC_WRAP_STAMP)
$(DIRECTORY_SERIAL_OBJS): $(MP_SERIAL_STAMP)
# the crossplay objects and xp_route_kos.o get -DSERIAL_VERBOSE in their own rules: without the stamp a TESTER build after a PARITYTEST one in the same tree kept their verbose copies (+1,064 B text)
$(filter build/mp/crossplay_%.o build/mp/xp_route_kos.o,$(MP_ONLY_OBJS)): $(MP_SERIAL_STAMP)
# the opence objects too (D1): the XPLEAVE, XPEPOCH and XPSTART rows were compiled into no image; a PARITYTEST image prints them, a release image stays quiet (SERIAL_VERBOSE 0)
$(filter build/mp/opence_%.o,$(MP_ONLY_OBJS)): $(MP_SERIAL_STAMP)
# F15.exec PARITYTEST switch (src/exec_hop.c): a PARITYTEST MP image takes the way back's prompt path on a single image too
build/mp/exec_hop.o: $(MP_SERIAL_STAMP)
build/mp/exec_hop.o: EXTRA_CFLAGS += -DMP_EXEC_FORCE_SWAP=$(MP_SERIAL_VERBOSE)
# DISC GATE for the MP ELF (the Makefile has the note): the same switch and stamp, plus the browser's JOIN (menu.o) and the lobby's data check
MP_DISC_GATE_OBJS = build/mp/main.o build/mp/disc_prompt.o build/mp/menu.o build/mp/menu_draw.o build/mp/exec_hop.o build/mp/opence_lobby.o build/mp/audio.o build/mp/dialogue.o
$(MP_DISC_GATE_OBJS): $(DISC_GATE_STAMP)
$(MP_DISC_GATE_OBJS): EXTRA_CFLAGS += $(if $(filter 1,$(DISC_GATE)),-DDCE_DISC_GATE=1,)
# CINE_SHAKE_OFF for the MP ELF's level.o (Makefile has the note): the same rule on the MP ELF's own SERIAL_VERBOSE, its own stamp
CINE_SHAKE_OFF ?= 0
MP_CINE_SHAKE_OFF_NOW = $(if $(filter 1,$(MP_SERIAL_VERBOSE)),$(if $(filter 1,$(CINE_SHAKE_OFF)),1,0),0)
MP_CINE_SHAKE_STAMP = build/mp/cine_shake_stamp.txt
$(MP_CINE_SHAKE_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_CINE_SHAKE_OFF_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/level.o: $(MP_CINE_SHAKE_STAMP)
build/mp/level.o: EXTRA_CFLAGS += -DCINE_SHAKE_OFF=$(MP_CINE_SHAKE_OFF_NOW)
# PERF_MARKS (Makefile): the MP ELF's level.o takes the campaign's switch and stamp; the default passes no flag
build/mp/level.o: $(PERF_MARKS_STAMP)
build/mp/level.o: EXTRA_CFLAGS += $(if $(filter 0,$(PERF_MARKS)),-DPERF_MARKS=0,)
# PERCEPTION_ON for the MP ELF's level.o and gameplay.o (Makefile has the note): always 0, enemy hearing is the campaign's (2026-11-05); its own stamp
MP_PERCEPTION_ON_NOW = 0
MP_PERCEPTION_STAMP = build/mp/perception_stamp.txt
$(MP_PERCEPTION_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_PERCEPTION_ON_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/level.o build/mp/gameplay.o: $(MP_PERCEPTION_STAMP)
build/mp/level.o build/mp/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(MP_PERCEPTION_ON_NOW)
# GREN_STAGGER (Makefile has the note): the MP ELF greys GRENADE FLEE, so its ai.o never has the stagger
build/mp/ai.o: EXTRA_CFLAGS += -DAI_GREN_STAGGER=0
build/mp/level.o build/mp/sh4dow_dc.o: $(COLUMNS_STAMP)
build/mp/level.o: EXTRA_CFLAGS += -DFIREFIGHT_BSP_ARENA=$(FIREFIGHT_BSP_ARENA)
build/mp/main.o: $(GALLERY_STAMP)
build/mp/main.o: EXTRA_CFLAGS += -DHALO_GALLERY_ONLY=$(GALLERY_ONLY)
build/mp/scene.o: $(TITLE_PITCH_STAMP)
build/mp/scene.o: EXTRA_CFLAGS += -DTITLE_PITCH_DEG=$(TITLE_PITCH)
$(MP_COLD_OBJS): EXTRA_CFLAGS += -Os
$(MP_COLD_OBJS): Makefile mk/mp.mk
# COLLISION_O3 (Makefile): the same five objects of the MP ELF, the campaign's stamp
MP_COLLISION_O3_OBJS = $(patsubst build/%,build/mp/%,$(COLLISION_O3_OBJS))
$(MP_COLLISION_O3_OBJS): $(COLLISION_O3_STAMP)
ifeq ($(COLLISION_O3),1)
$(MP_COLLISION_O3_OBJS): EXTRA_CFLAGS += -O3
endif
# MODEL_SUPPORT_O3 (Makefile): the same five objects of the MP ELF, the campaign's stamp
MP_MODEL_SUPPORT_O3_OBJS = $(patsubst build/%,build/mp/%,$(MODEL_SUPPORT_O3_OBJS))
$(MP_MODEL_SUPPORT_O3_OBJS): $(MODEL_SUPPORT_O3_STAMP)
ifeq ($(MODEL_SUPPORT_O3),1)
$(MP_MODEL_SUPPORT_O3_OBJS): EXTRA_CFLAGS += -O3
endif
# LEVEL_MODELS_O3 (Makefile): the MP ELF's level.o, the campaign's stamp
build/mp/level.o: $(LEVEL_OPT_STAMP)
ifeq ($(LEVEL_MODELS_O3),1)
build/mp/level.o: EXTRA_CFLAGS += -DLEVEL_MODELS_O3=1
endif
ifeq ($(LEVEL_COLD_SIZE),1)
build/mp/level.o: EXTRA_CFLAGS += -DLEVEL_COLD_SIZE=1
endif

# Switching the explicit image option invalidates objects with conditional menu
# layout/linkage; never reuse an OFF object's definitions in an ON image.
# DIRECTORY_CONSOLE_SETUP too: it moves menu.h's MP_HUB_* rows and campaign.c's probe (a mixed tree linked an ELF with half its objects built without it).
MP_OPENCE_STAMP = build/mp/opence_stamp.txt
$(MP_OPENCE_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_OPENCE) $(MP_OPENCE_WORLD_PROBE) $(MP_CHUPATHINGY) $(DIRECTORY_CONSOLE_SETUP)$(if $(filter 1,$(XP_VEHICLES)), vehicles)$(if $(filter 1,$(XP_AUTOJOIN)), autojoin)$(if $(filter-out 0,$(XP_QA_AUTOPILOT)), autopilot$(XP_QA_AUTOPILOT))" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(MP_OBJS) $(MP_ONLY_OBJS): $(MP_OPENCE_STAMP)
$(MP_OBJS) $(MP_ONLY_OBJS): $(MATH_STAMP)   # the maths header folders (Makefile MATH_STAMP)

build/mp/%.o: src/%.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MATHFLAGS_SHADERS) $(MP_FLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

# The network link lives in src/net/, outside the Makefile's src/*.c wildcard, so the campaign never builds it. Same flags as the rule above except the shader math flags (MATHFLAGS_SHADERS) and EXTRA_CFLAGS: it has no shader code
build/mp/net_kos.o: src/net/net_kos.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -DNET_LOG=$(MP_NET_LOG) -MMD -MP -c $< -o $@

# The connect values (no disc read), and the PC admission worker of an MP_OPENCE image; only in the MP executable.
build/mp/mp_data_kos.o: src/net/mp_data_kos.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

# Vehicles on the wire: cold per-SNAP code, built for size (resident offset budget), absent from campaign.
build/mp/mp_net_vehicles.o: src/net/mp_net_vehicles.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -Os -MMD -MP -c $< -o $@

# One shared read loop for both DC and native admission, absent from campaign.
build/mp/net_manifest_io.o: src/net/net_manifest_io.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

build/mp/opence_%.o: src/net/opence_%.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) -DDCE_XP_PC_MAPS=$(MP_SERIAL_VERBOSE) -Os -MMD -MP -c $< -o $@

# Test images only (XP_QA_AUTOPILOT): the QA script that plays the local player, built for size
build/mp/xp_autopilot.o: src/net/xp_autopilot.c src/net/xp_autopilot.h $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -Os -MMD -MP -c $< -o $@

# Network version 42 compact forms (src/net/dce_compact.c, a copy of the server tree's): as the opence_ objects, but the NaN and infinity
# guards (clamp_round, axes_pack: `x - x == 0`) need IEEE semantics: -ffast-math's -ffinite-math-only folds them to true (issue #240 A1,
# probed on host gcc: fast-math gave q(NaN) = -8388607, the flag gives 0). The rest of -ffast-math stays.
build/mp/dce_compact.o: src/net/dce_compact.c src/net/dce_compact.h $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) -fno-finite-math-only $(MP_FLAGS) -Os -MMD -MP -c $< -o $@

build/mp/ikcp.o: third_party/kcp/ikcp.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -O2 -w -Ithird_party/kcp -c $< -o $@
# NET_MODEM_DIAG reaches this object too (the DCESTREAM row, xp_stream_diag, is compiled only in diag images: issue #240 C2-1)
build/mp/xp_tunnel.o: src/net/xp_tunnel.c src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -O2 -Wall -Wextra -Ithird_party/kcp -I$(DIRECTORY_NATIVE) -Isrc/net -DNET_MODEM_DIAG=$(NET_MODEM_DIAG) -MMD -MP -c $< -o $@
build/mp/xp_route_kos.o: src/net/xp_route_kos.c src/net/xp_route.h src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(if $(XP_OWN_BROKER_HOST),-DXP_OWN_BROKER_HOST=\"$(XP_OWN_BROKER_HOST)\") $(OPTFLAGS) -Wall -Wextra $(MP_FLAGS) -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) -I$(DIRECTORY_NATIVE) -Isrc/net -Os -MMD -MP -c $< -o $@
build/mp/crossplay_%.o: src/net/crossplay_%.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) -DDCE_XP_PC_MAPS=$(MP_SERIAL_VERBOSE) -Isrc/net -Os -MMD -MP -c $< -o $@

# F-MP-PUBADDR: the typed-direct HOST page's public address (src/net/pubaddr.c): as net_kos.o
build/mp/pubaddr.o: src/net/pubaddr.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

# The pages' link (src/net/menu_net.c): as net_kos.o, plus SERIAL_VERBOSE (a PARITYTEST image sends net_play's 1 Hz traffic row)
build/mp/menu_net.o: src/net/menu_net.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

# F-MP-CONSOLE-FIN: KOS's net_tcp.c with one patch, built here from the checked out KOS; the file and libkallisti.a stay as they are. net_tcp.o's only exports are net_tcp_init and
# net_tcp_shutdown, so this object keeps the archive's copy out of the link. A KOS that moved away from the patch stops the build here.
build/mp/kos_net_tcp.c: tools/kos-patches/net_tcp-early-fin.patch $(KOS_BASE)/kernel/net/net_tcp.c
	@mkdir -p build/mp
	cp "$(KOS_BASE)/kernel/net/net_tcp.c" $@.tmp
	patch -s $@.tmp tools/kos-patches/net_tcp-early-fin.patch
	mv $@.tmp $@

build/mp/kos_net_tcp.o: build/mp/kos_net_tcp.c
	kos-cc -O2 -I"$(KOS_BASE)/kernel/net" -c $< -o $@

# F-MP-DMA-STUCK: KOS's cdrom.c with the GD-ROM patch, built the same way. Same exports as the archive's cdrom.o, so this object keeps that copy out of the link.
build/mp/kos_cdrom.c: tools/kos-patches/cdrom-dma-done.patch $(KOS_BASE)/kernel/arch/dreamcast/hardware/cdrom.c
	@mkdir -p build/mp
	cp "$(KOS_BASE)/kernel/arch/dreamcast/hardware/cdrom.c" $@.tmp
	patch -s $@.tmp tools/kos-patches/cdrom-dma-done.patch
	mv $@.tmp $@

build/mp/kos_cdrom.o: build/mp/kos_cdrom.c
	kos-cc -O2 -c $< -o $@

build/mp/sh4dow_dc.o: $(SH4DER_CORE)/src/sh4dow_dc.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

build/mp/sh4der_pvrx_wrap_begin.o: MATHFLAGS += -DSH4DER_PVRX_HAVE_RTT

build/mp/sh4der_%.o: $(SH4DER_CORE)/src/sh4der_%.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

$(MP_TARGET): $(MP_OBJS) $(MP_ONLY_OBJS) $(SH4ZAM_LIB) build/mp/libdirectory-tls.a $(LINK_EXTRA)
	@mkdir -p $(DC_OUT)
	kos-cc -Wl$(comma)--wrap=pvr_prim $(SCENE_WRAPS) $(if $(filter 1,$(MP_SERIAL_VERBOSE)),-Wl$(comma)--wrap=pvr_mem_malloc$(comma)--wrap=pvr_txr_load$(comma)--wrap=pvr_txr_load_ex) $(if $(filter 1,$(SHADERS_TEST) $(MP_SERIAL_VERBOSE)),-Wl$(comma)--wrap=malloc$(comma)--wrap=calloc$(comma)--wrap=realloc$(comma)--wrap=aligned_alloc$(comma)--wrap=memalign$(comma)--wrap=free) -Wl,--wrap=cdrom_stream_request,--wrap=cdrom_read_toc -o $@ $(MP_OBJS) $(MP_ONLY_OBJS) $(SH4ZAM_LIB) $(MP_LIBS) $(LINK_EXTRA)

mp-elf: $(MP_TARGET)

# Disc 3, the PARITYTEST image: the staged disc3 folder (MP maps + shared root files), the MP ELF as 1ST_READ.BIN. No load-order sort file (tools/disc_sort.py
# knows the campaign maps only) and no cutscene profile bake (campaign). Same disc serial as discs 1-2 (HALODCE001, docs/BUILD.md): one VMU card for the game.
# TC-1: the MP image's name decides its serial tier, the dev screens and the ocean scene; an environment variable or make argument that disagrees is refused before the compile (tools/release_gate.py switches).
# disc-mp-switch-gate is the same for the single image that carries the MP half (build-game.ps1 -Content both): the image is CDI_OUT, and the MP ELF takes its switches from that name (above).
MP_RELEASE_SWITCHES = MP_SERIAL_VERBOSE MP_NET_LOG MP_BENCH_BOTS MP_SPECTATE MP_DEV_OVERLAYS OCEAN_SCENE XP_AUTOJOIN XP_QA_AUTOPILOT NET_CEILING_TEST NET_CEILING_AB NET_MODEM_DIAG MP_UPLOAD_LOG XP_VEHICLES MP_XP_MODEM_PROFILE OCEAN_GALLERY MP_OPENCE MP_OPENCE_WORLD_PROBE
.PHONY: mp-release-switch-gate disc-mp-switch-gate
mp-release-switch-gate:
	"$(PYTHON)" tools/release_gate.py switches --cdi "$(MP_CDI_OUT)" --set "MP_CHUPATHINGY=$(MP_CHUPATHINGY)" $(foreach v,$(MP_RELEASE_SWITCHES),--set "$(v)=$($(v))")

disc-mp-switch-gate:
	"$(PYTHON)" tools/release_gate.py switches --cdi "$(CDI_OUT)" --set "MP_CHUPATHINGY=$(MP_CHUPATHINGY)" $(foreach v,$(MP_RELEASE_SWITCHES),--set "$(v)=$($(v))")

MP_DISC_NAME   ?= HALO DCE MP
MP_DISC_SERIAL ?= HALODCE001
mp-disc: mp-release-switch-gate $(MP_TARGET)
	@case "$(MP_CDI_OUT)" in *-PARITYTEST.cdi) ;; *) echo "mp-disc: $(MP_CDI_OUT) must end in -PARITYTEST.cdi (the MP image is a Parity test image)"; exit 1 ;; esac
	@test ! -e "$(MP_CDI_OUT)" || { echo "mp-disc: $(MP_CDI_OUT) exists; give another MP_CDI_OUT (an image is never overwritten)"; exit 1; }
	@test -f "$(MP_DISC_ASSETS)/hangemhigh/mpgame.bin" -o -f "$(MP_DISC_ASSETS)/bloodgulch/mpgame.bin" || { echo "mp-disc: $(MP_DISC_ASSETS) holds no MP map (python tools/stage_discs.py after the MP bake, plan section 13)"; exit 1; }
	"$(PYTHON)" tools/devmode.py "$(MP_DISC_ASSETS)"
	env $${VERIFY_KOS_BASE:+KOS_BASE="$$VERIFY_KOS_BASE"} $${VERIFY_PATH:+PATH="$$(cygpath -up "$$VERIFY_PATH")"} "$(VERIFY_PYTHON)" tools/verify_build_inputs.py "$(MP_DISC_ASSETS)" --cdi "$(MP_CDI_OUT)"
	"$(PYTHON)" tools/scrub_build_identity.py "$(MP_TARGET)"
	$(if $(filter 1,$(MP_CHUPATHINGY)),"$(PYTHON)" tools/net/stage_native_content.py --check "$(MP_DISC_ASSETS)")   # #424: a join needs each map's native content on the disc: the stage writes it, this refuses a disc without it
	"$(PYTHON)" tools/net/net_version.py "$(MP_TARGET)" "$(MP_DISC_ASSETS)"   # the connect check is the version only: the staged bytes are checked here, once
	@mkdir -p build/mp
	"$(PYTHON)" tools/mp_exec_image.py --disc "$(MP_DISC_ASSETS)" build/mp/exec --mp-elf "$(MP_TARGET)" > build/mp/exec_files.txt   # F15.exec: MP.BIN on release disc 3 (the hop from disc 1); none on the MULTIPLAYER-only single image
ifeq ($(MP_CHUPATHINGY),1)
	"$(PYTHON)" tools/net/prepare_crossplay_pins.py --disc "$(MP_DISC_ASSETS)" build/mp/crossplay --pins "$(XP_OFFICIAL_PINS_FILE)" >> build/mp/exec_files.txt
endif
	$(if $(filter 1,$(DIRECTORY_CONSOLE_SETUP)),"$(PYTHON)" tools/net/stage_directory_config.py --disc "$(MP_DISC_ASSETS)" build/mp/directory --config "$(DIRECTORY_CONFIG_FILE)" >> build/mp/exec_files.txt)   # #339: DIRDCE.CFG, warns when unset
	$(PYTHON) tools/check_disc_tail.py "$(MP_DISC_ASSETS)"
	"$(MKDCDISC)" -e "$(MP_TARGET)" -D "$(MP_DISC_ASSETS)" -o "$(MP_CDI_TMP)" -n "$(MP_DISC_NAME)" -s "$(MP_DISC_SERIAL)" $(if $(filter 0,$(MP_PADDING)),--no-padding) --allow-overwrite $$(tr -d '\r' < build/mp/exec_files.txt)
	mv -f "$(MP_CDI_TMP)" "$(MP_CDI_OUT)"

# The MP build's own outputs only, as the campaign `clean` does (its listed files, never a folder wipe; AGENTS.md: build steps may rewrite their own output
# in build/). Not part of `clean`: the campaign target stays as it was. Never touches a CDI (images are never deleted by the build).
mp-clean:
	rm -f $(MP_OBJS) $(MP_OBJS:.o=.d) $(MP_ONLY_OBJS) $(MP_ONLY_OBJS:.o=.d) $(MP_SERIAL_STAMP) $(MP_ALLOC_WRAP_STAMP) $(MP_CINE_SHAKE_STAMP) $(MP_PERCEPTION_STAMP) $(MP_VERSION_STAMP) "$(MP_TARGET)"

-include $(MP_OBJS:.o=.d) $(MP_ONLY_OBJS:.o=.d)

.PHONY: mp-elf mp-disc mp-clean

# Private POC ELF only: no map download, public server or automatic image build.
.PHONY: chupathingy-poc-elf
chupathingy-poc-elf:
	$(MAKE) mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1

# MP_FF (FF-NET slice S0, Lead 2026-12-04; scope: Junior's ff_net_scope.md sec 5-6): the MP ELF's FIREFIGHT row opens FIREFIGHT in this ELF, SOLO, instead of the hop
# to HALO.BIN, and COVENANT finds Two Betrayals' FIREFIGHT copy (/cd/ffc40) on a disc without c40 or b30 (disc 3). A memory and load test only: `make mp-disc MP_FF=1` with a
# PARITYTEST name; honoured only with MP_SERIAL_VERBOSE 1, so a release MP ELF is byte-identical whatever is passed. Own stamp.
MP_FF ?= 0
MP_FF_NOW = $(if $(filter 1,$(MP_SERIAL_VERBOSE)),$(if $(filter 1,$(MP_FF)),1,0),0)
MP_FF_STAMP = build/mp/mp_ff_stamp.txt
$(MP_FF_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_FF_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ || cp -f $@.tmp $@
# The objects built differently in the FIREFIGHT test build (DCE_MP_FF)
MP_FF_OBJS := build/mp/main.o build/mp/menu.o build/mp/menu_draw.o build/mp/level.o \
              build/mp/weapon.o
$(MP_FF_OBJS): $(MP_FF_STAMP)
$(MP_FF_OBJS): EXTRA_CFLAGS += $(if $(filter 1,$(MP_FF_NOW)),-DDCE_MP_FF=1,)
