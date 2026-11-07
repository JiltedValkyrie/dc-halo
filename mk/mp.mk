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
# Boot route: disc 3 boots this ELF directly; F15.exec (her order 2026-11-03, overturns the v1 no-hop ruling) adds the arch_exec hop both ways (src/exec_hop.h).

MP_NAME      = halo-dce-mp
MP_TARGET    = $(DC_OUT)/$(MP_NAME).elf
MP_OBJS      = $(patsubst build/%,build/mp/%,$(OBJS))
MP_COLD_OBJS = $(patsubst build/%,build/mp/%,$(COLD_OBJS))
MP_FLAGS     = -DDCE_MULTIPLAYER=1
# MP-only objects (no campaign counterpart, built from src/net/, not src/*.c): the network link (F-NET-TRANSPORT, API src/net.h) and the MULTIPLAYER
# HOST / JOIN pages' use of it (F-NET-JOIN-UI, menu.h's weak menu_net_* hooks), the passive Xbox probe (F-MP-XBOX-PROBE) and FIND MATCH's two hook points (F-MP-FIND-HOOKS)
MP_ONLY_OBJS = build/mp/net_kos.o build/mp/menu_net.o build/mp/xbox_probe.o build/mp/find_hooks.o build/mp/pubaddr.o
# libppp (KOS addons) is the modem's PPP stack: net_kos.o calls ppp_init / ppp_connect, so only the MP link takes it (the campaign link has no -lppp)
MP_LIBS      = -lppp
MP_DISC_ASSETS ?= assets_build/discs/disc3
MP_CDI_OUT   ?= $(DC_OUT)/$(shell "$(PYTHON)" tools/build_number.py name --content multiplayer)
# F15.content (MP_PORT_PLAN.md sec 14.7): MP_PADDING=0 for the MULTIPLAYER-only SINGLE image (emulator / GDemu): no data-track padding (it only speeds a real
# drive; HYPOTHESIS GDemu does not care, her check), so a 0.3 GB image is not padded to 0.65 GB. Release disc 3 keeps the padding (1, the default).
MP_PADDING   ?= 1
MP_CDI_TMP    = $(basename $(MP_CDI_OUT)).tmp.cdi
MP_SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(MP_CDI_OUT)),1,0)
# F15.exec: a campaign disc folder holding the MULTIPLAYER maps (the single image of both halves, build-game.ps1 -Content both) carries MP.BIN, so `make disc`
# builds the MP ELF first; its serial rows follow the image's name. A campaign-only folder (no */mpgame.bin) changes nothing here.
ifneq ($(wildcard $(DISC_ASSETS)/*/mpgame.bin),)
disc: $(MP_TARGET)
MP_SERIAL_VERBOSE = $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)
endif

# The campaign's per-object flags, mirrored one for one onto build/mp/ (keep in step with the Makefile: the test compares each object's command line)
# The MP ELF's own version stamp: the same build number the image name gets (one counter, tools/build_number.py next / name) and the hash. The MP version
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
# SERIAL_VERBOSE from the MP image's name, its own stamp (the campaign stamp keeps the campaign value)
MP_SERIAL_STAMP = build/mp/serial_verbose_stamp.txt
$(MP_SERIAL_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_SERIAL_VERBOSE)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/level.o build/mp/sfx.o build/mp/menu_draw.o build/mp/menu_net.o build/mp/collision.o build/mp/objcoll.o build/mp/devices.o: $(MP_SERIAL_STAMP)
build/mp/level.o build/mp/sfx.o build/mp/menu_draw.o build/mp/menu_net.o build/mp/collision.o build/mp/objcoll.o build/mp/devices.o: EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE)
# F15.exec PARITYTEST switch (src/exec_hop.c): a PARITYTEST MP image takes the way back's prompt path on a single image too
build/mp/exec_hop.o: $(MP_SERIAL_STAMP)
build/mp/exec_hop.o: EXTRA_CFLAGS += -DMP_EXEC_FORCE_SWAP=$(MP_SERIAL_VERBOSE)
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
# PERCEPTION_ON for the MP ELF's level.o and gameplay.o (Makefile has the note): always 0, enemy hearing is the campaign's (her order 2026-11-05); its own stamp
MP_PERCEPTION_ON_NOW = 0
MP_PERCEPTION_STAMP = build/mp/perception_stamp.txt
$(MP_PERCEPTION_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_PERCEPTION_ON_NOW)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
build/mp/level.o build/mp/gameplay.o: $(MP_PERCEPTION_STAMP)
build/mp/level.o build/mp/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(MP_PERCEPTION_ON_NOW)
build/mp/level.o build/mp/sh4dow_dc.o: $(COLUMNS_STAMP)
build/mp/level.o: EXTRA_CFLAGS += -DFIREFIGHT_BSP_ARENA=$(FIREFIGHT_BSP_ARENA)
build/mp/main.o: $(GALLERY_STAMP)
build/mp/main.o: EXTRA_CFLAGS += -DHALO_GALLERY_ONLY=$(GALLERY_ONLY)
build/mp/scene.o: $(TITLE_PITCH_STAMP)
build/mp/scene.o: EXTRA_CFLAGS += -DTITLE_PITCH_DEG=$(TITLE_PITCH)
$(MP_COLD_OBJS): EXTRA_CFLAGS += -Os
$(MP_COLD_OBJS): Makefile mk/mp.mk

build/mp/%.o: src/%.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MATHFLAGS_SHADERS) $(MP_FLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

# The network link lives in src/net/, outside the Makefile's src/*.c wildcard, so the campaign never builds it. Same flags as the rule above except the shader math flags (MATHFLAGS_SHADERS) and EXTRA_CFLAGS: it has no shader code
build/mp/net_kos.o: src/net/net_kos.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

# The passive Xbox probe (src/net/xbox_probe.c, F-MP-XBOX-PROBE) and FIND MATCH's hook points (src/net/find_hooks.c, F-MP-FIND-HOOKS): as net_kos.o
build/mp/xbox_probe.o build/mp/find_hooks.o build/mp/pubaddr.o: build/mp/%.o: src/net/%.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

# The pages' link (src/net/menu_net.c): as net_kos.o, plus SERIAL_VERBOSE (a PARITYTEST image sends net_play's 1 Hz traffic row)
build/mp/menu_net.o: src/net/menu_net.c $(SHADERS_STAMP)
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) $(EXTRA_CFLAGS) -MMD -MP -c $< -o $@

build/mp/sh4dow_dc.o: $(SH4DOW_DC)/src/sh4dow_dc.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

build/mp/sh4der_%.o: $(SH4DER_CORE)/src/sh4der_%.c
	@mkdir -p build/mp
	kos-cc $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) $(MP_FLAGS) -MMD -MP -c $< -o $@

$(MP_TARGET): $(MP_OBJS) $(MP_ONLY_OBJS) $(SH4ZAM_LIB)
	@mkdir -p $(DC_OUT)
	kos-cc $(if $(filter 1,$(SHADERS_TEST)),-Wl$(comma)--wrap=malloc$(comma)--wrap=calloc$(comma)--wrap=realloc$(comma)--wrap=aligned_alloc$(comma)--wrap=memalign) -o $@ $(MP_OBJS) $(MP_ONLY_OBJS) $(SH4ZAM_LIB) $(MP_LIBS)

mp-elf: $(MP_TARGET)

# Disc 3, the PARITYTEST image: the staged disc3 folder (MP maps + shared root files), the MP ELF as 1ST_READ.BIN. No load-order sort file (tools/disc_sort.py
# knows the campaign maps only) and no cutscene profile bake (campaign). Same disc serial as discs 1-2 (HALODCE001, docs/BUILD.md): one VMU card for the game.
mp-disc: $(MP_TARGET)
	@case "$(MP_CDI_OUT)" in *-PARITYTEST.cdi) ;; *) echo "mp-disc: $(MP_CDI_OUT) must end in -PARITYTEST.cdi (the MP image is a Parity test image)"; exit 1 ;; esac
	@test ! -e "$(MP_CDI_OUT)" || { echo "mp-disc: $(MP_CDI_OUT) exists; give another MP_CDI_OUT (an image is never overwritten)"; exit 1; }
	@test -f "$(MP_DISC_ASSETS)/hangemhigh/mpgame.bin" -o -f "$(MP_DISC_ASSETS)/bloodgulch/mpgame.bin" || { echo "mp-disc: $(MP_DISC_ASSETS) holds no MP map (python tools/stage_discs.py after the MP bake, plan section 13)"; exit 1; }
	"$(PYTHON)" tools/devmode.py "$(MP_DISC_ASSETS)"
	"$(PYTHON)" tools/verify_build_inputs.py "$(MP_DISC_ASSETS)" --cdi "$(MP_CDI_OUT)"
	"$(PYTHON)" tools/scrub_build_identity.py "$(MP_TARGET)"
	@mkdir -p build/mp
	"$(PYTHON)" tools/mp_exec_image.py --disc "$(MP_DISC_ASSETS)" build/mp/exec --mp-elf "$(MP_TARGET)" > build/mp/exec_files.txt   # F15.exec: MP.BIN on release disc 3 (the hop from disc 1); none on the MULTIPLAYER-only single image
	"$(MKDCDISC)" -e "$(MP_TARGET)" -D "$(MP_DISC_ASSETS)" -o "$(MP_CDI_TMP)" -n "HALO DCE MP" -s "HALODCE001" $(if $(filter 0,$(MP_PADDING)),--no-padding) --allow-overwrite $$(cat build/mp/exec_files.txt)
	mv -f "$(MP_CDI_TMP)" "$(MP_CDI_OUT)"

# The MP build's own outputs only, as the campaign `clean` does (its listed files, never a folder wipe; AGENTS.md: build steps may rewrite their own output
# in build/). Not part of `clean`: the campaign target stays as it was. Never touches a CDI (images are never deleted by the build).
mp-clean:
	rm -f $(MP_OBJS) $(MP_OBJS:.o=.d) $(MP_ONLY_OBJS) $(MP_ONLY_OBJS:.o=.d) $(MP_SERIAL_STAMP) $(MP_CINE_SHAKE_STAMP) $(MP_PERCEPTION_STAMP) $(MP_VERSION_STAMP) "$(MP_TARGET)"

-include $(MP_OBJS:.o=.d) $(MP_ONLY_OBJS:.o=.d)

.PHONY: mp-elf mp-disc mp-clean
