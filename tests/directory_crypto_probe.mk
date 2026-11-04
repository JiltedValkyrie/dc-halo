# Isolated KOS link measurement, no game target/image or emulator launch.
# Source KOS environ first. Prepare sources with prepare_directory_crypto.py.
# Output paths hold only this probe's generated artifacts; no clean/delete rule.
ROOT ?= $(CURDIR)
OUT ?= $(ROOT)/build/directory_crypto_probe
PREPARED ?= $(OUT)/native
CC = kos-cc
LD = $(KOS_CC_BASE)/bin/$(KOS_CC_PREFIX)-ld
FLAGS = -std=c11 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections -fstack-usage -fcallgraph-info=su
INCLUDES = -I$(ROOT)/src -I$(PREPARED)
OBJS = $(OUT)/provider.o $(OUT)/native.o $(OUT)/monocypher.o $(OUT)/ed25519.o
READER_OBJS = $(OUT)/directory_request.o $(OUT)/directory_response.o $(OUT)/directory_listing.o
.PHONY: all
all: $(OUT)/baseline.elf $(OUT)/provider.elf $(OUT)/provider-retained.o $(OUT)/full-retained.o $(OUT)/full.elf
$(OUT):
	mkdir -p $(OUT)
$(OUT)/baseline.o: $(ROOT)/tests/directory_crypto_probe.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -DDIRECTORY_CRYPTO_BASELINE=1 -c $< -o $@
$(OUT)/probe.o: $(ROOT)/tests/directory_crypto_probe.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/provider.o: $(ROOT)/src/net/directory_crypto.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/native.o: $(PREPARED)/directory_native_crypto.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/monocypher.o: $(PREPARED)/monocypher.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/ed25519.o: $(PREPARED)/monocypher-ed25519.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/directory_%.o: $(ROOT)/src/net/directory_%.c | $(OUT)
	$(CC) $(FLAGS) $(INCLUDES) -c $< -o $@
$(OUT)/baseline.elf: $(OUT)/baseline.o
	$(CC) -Wl,--gc-sections,-Map,$(OUT)/baseline.map $^ -o $@
$(OUT)/provider.elf: $(OUT)/probe.o $(OBJS)
	$(CC) -Wl,--gc-sections,-Map,$(OUT)/provider.map $^ -o $@
$(OUT)/provider-retained.o: $(OBJS)
	$(LD) -EL -m shlelf -r --gc-sections -u _directory_crypto_native $^ -o $@
$(OUT)/full-retained.o: $(OBJS) $(READER_OBJS)
	$(LD) -EL -m shlelf -r --gc-sections -u _directory_crypto_native -u _directory_request_begin -u _directory_request_append -u _directory_request_finish -u _directory_request_cancel -u _directory_request_tick $^ -o $@
$(OUT)/full.elf: $(OUT)/probe.o $(OUT)/full-retained.o
	$(CC) -Wl,--gc-sections,-Map,$(OUT)/full.map,-u,_directory_request_begin,-u,_directory_request_append,-u,_directory_request_finish,-u,_directory_request_cancel,-u,_directory_request_tick $^ -o $@
