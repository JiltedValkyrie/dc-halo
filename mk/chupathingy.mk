# The DCE_CHUPATHINGY flag of the native session (opence_session.[ch]). The lifecycle library chupathingy_flow.[ch] is gone (2026-11-19, her go: no game code ever called it).
# Include after MP_ONLY_OBJS is populated. No DCE v7 protocol change.
MP_CHUPATHINGY ?= 0
ifneq ($(words $(MP_CHUPATHINGY)),1)
$(error MP_CHUPATHINGY must be 0 or 1)
endif
ifeq ($(filter 0 1,$(MP_CHUPATHINGY)),)
$(error MP_CHUPATHINGY must be 0 or 1)
endif
ifeq ($(MP_CHUPATHINGY),1)
ifneq ($(MP_OPENCE),1)
$(error MP_CHUPATHINGY=1 requires MP_OPENCE=1)
endif
MP_FLAGS += -DDCE_CHUPATHINGY=1
endif

# Switching OFF must also rebuild any previously ON multiplayer units.
CHUPA_OPTION_STAMP = build/mp/chupathingy_option.txt
$(CHUPA_OPTION_STAMP): FORCE
	@mkdir -p build/mp
	@echo "$(MP_CHUPATHINGY)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(MP_OBJS) $(MP_ONLY_OBJS): $(CHUPA_OPTION_STAMP)
