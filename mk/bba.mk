# BBA boot (tracker F-BBA-BOOT): the campaign and MULTIPLAYER ELFs linked again with build/bba_fs.o (src/bba/bba_fs.c), which reads /cd from folders on
# the PC when dcload-ip boots the game over the Broadband Adapter. tools/bba_boot.py runs these after a normal build of the same content, with that
# build's CDI_OUT and switches, so make compiles only what changed since that build (often nothing) and links:
#   make bba-campaign BBA_ROOTS="/<checkout>/build/bba_exec;/<checkout>/assets_build/disc"   -> $(DC_OUT)/halo-dce-bba.elf
#   make bba-mp BBA_ROOTS=...                                                                 -> $(DC_OUT)/halo-dce-mp-bba.elf
# BBA_ROOTS: ';'-separated folders on the drive dc-tool-ip runs from, each without its drive letter. A release image never links bba_fs.o (LINK_EXTRA is empty).
BBA_CAMPAIGN_ELF = $(DC_OUT)/$(NAME)-bba.elf
BBA_MP_ELF = $(DC_OUT)/$(MP_NAME)-bba.elf

build/bba_fs.o: src/bba/bba_fs.c FORCE_BBA
	@test -n "$(BBA_ROOTS)" || { echo "bba: BBA_ROOTS is empty (tools/bba_boot.py sets it)"; exit 1; }
	@mkdir -p build
	kos-cc $(OPTFLAGS) -Wall -Wextra -DBBA_ROOTS='"$(BBA_ROOTS)"' -c $< -o $@

bba-campaign: build/bba_fs.o
	$(MAKE) TARGET=$(BBA_CAMPAIGN_ELF) LINK_EXTRA=build/bba_fs.o $(BBA_CAMPAIGN_ELF)

bba-mp: build/bba_fs.o
	$(MAKE) MP_TARGET=$(BBA_MP_ELF) LINK_EXTRA=build/bba_fs.o $(BBA_MP_ELF)

.PHONY: bba-campaign bba-mp FORCE_BBA
FORCE_BBA:
