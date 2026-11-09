# MP-only authenticated directory runtime. Immutable dependency preparation;
# no source or library installed into shared SDK. OPENCE_SOURCE is private config.
DIRECTORY_DEPS ?= build/directory-deps
# Environment or make argument first (tools/build-game.ps1 exports it), else config/config.local. Lazy: campaign targets never read it.
OPENCE_SOURCE ?= $(shell sed -n 's/^OPENCE_SOURCE=//p' config/config.local 2>/dev/null | tail -n 1 | tr -d '\r')
DIRECTORY_TLS = $(DIRECTORY_DEPS)/mbedtls
DIRECTORY_NATIVE = $(DIRECTORY_DEPS)/native
DIRECTORY_TLS_NAMES = aes asn1parse asn1write bignum bignum_core cipher cipher_wrap constant_time ctr_drbg ecdh ecdsa ecp ecp_curves entropy gcm hkdf md oid pk pk_ecc pk_wrap pkparse platform platform_util sha256 sha512 ssl_ciphersuites ssl_client ssl_msg ssl_tls ssl_tls12_client x509 x509_crt
DIRECTORY_TLS_OBJS = $(addprefix build/mp/directory-tls/,$(addsuffix .o,$(DIRECTORY_TLS_NAMES)))
DIRECTORY_CFLAGS = -Os -Wall -Wextra -ffunction-sections -fdata-sections -I$(DIRECTORY_TLS)/include -I$(DIRECTORY_TLS)/library -Isrc -Isrc/net -I$(DIRECTORY_NATIVE) -DMBEDTLS_CONFIG_FILE=\"directory_tls_profile.h\"
MP_ONLY_OBJS += $(addprefix build/mp/,directory_runtime.o directory_setup.o directory_publish.o directory_relay.o directory_fetch.o directory_http.o directory_seed.o directory_dce.o directory_sign.o directory_crypto.o directory_request.o directory_response.o directory_listing.o directory_native_crypto.o directory_monocypher.o directory_ed25519.o)
MP_LIBS += build/mp/libdirectory-tls.a
# Console online setup. Stays off by default; wording in src/net/directory_console_text.h.
# The modem crossplay profile (MP_XP_MODEM_PROFILE=1) turns it on: the disc is built for a console with a DreamPi and no PC step, and without it the
# disc can neither create nor renew HALONETR/HALONETK ("cannot be created in this build"), so a setup made elsewhere is refused (flag 2 record, console RTC).
DIRECTORY_CONSOLE_SETUP ?= $(if $(filter 1,$(MP_XP_MODEM_PROFILE)),1,0)
ifeq ($(DIRECTORY_CONSOLE_SETUP),1)
MP_FLAGS += -DDIRECTORY_CONSOLE_SETUP=1
MP_ONLY_OBJS += build/mp/directory_console.o build/mp/directory_console_kos.o
endif
# Every unit built by the directory_%.o rule; layout of reply/job follows SERIAL_VERBOSE. Same value as menu_net.o (mk/mp.mk). Vendored crypto rules stay out.
DIRECTORY_SERIAL_OBJS = $(addprefix build/mp/,directory_console.o directory_console_kos.o directory_runtime.o directory_setup.o directory_publish.o directory_relay.o directory_fetch.o directory_http.o directory_seed.o directory_dce.o directory_sign.o directory_crypto.o directory_request.o directory_response.o directory_listing.o)

$(DIRECTORY_TLS)/provenance.json:
	@test -n "$(OPENCE_SOURCE)" || { echo "Set OPENCE_SOURCE to pinned native checkout for directory TLS"; exit 1; }
	"$(if $(PYTHON),$(PYTHON),python3)" tools/net/prepare_directory_tls.py --source "$(OPENCE_SOURCE)" --output "$(DIRECTORY_TLS)"
$(DIRECTORY_NATIVE)/directory_native_crypto.c:
	@test -n "$(OPENCE_SOURCE)" || { echo "Set OPENCE_SOURCE to pinned native checkout for directory signatures"; exit 1; }
	"$(if $(PYTHON),$(PYTHON),python3)" tools/net/prepare_directory_crypto.py --source "$(OPENCE_SOURCE)" --output "$(DIRECTORY_NATIVE)"

build/mp/directory-tls/%.o: $(DIRECTORY_TLS)/provenance.json src/net/directory_tls_profile.h
	@mkdir -p build/mp/directory-tls
	kos-cc $(DIRECTORY_CFLAGS) -MMD -MP -c $(DIRECTORY_TLS)/library/$*.c -o $@
build/mp/libdirectory-tls.a: $(DIRECTORY_TLS_OBJS)
	$(KOS_CC_BASE)/bin/$(KOS_CC_PREFIX)-ar rcs $@ $^
build/mp/directory_%.o: src/net/directory_%.c $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(DIRECTORY_CFLAGS) $(MP_FLAGS) -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE) -MMD -MP -c $< -o $@
build/mp/directory_native_crypto.o: $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(DIRECTORY_CFLAGS) -MMD -MP -c $< -o $@
build/mp/directory_monocypher.o: $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(DIRECTORY_CFLAGS) -MMD -MP -c $(DIRECTORY_NATIVE)/monocypher.c -o $@
build/mp/directory_ed25519.o: $(DIRECTORY_NATIVE)/directory_native_crypto.c
	@mkdir -p build/mp
	kos-cc $(DIRECTORY_CFLAGS) -MMD -MP -c $(DIRECTORY_NATIVE)/monocypher-ed25519.c -o $@
.PHONY: directory-deps
directory-deps: $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c
# These files are compiler side effects. Prevent make's built-in executable
# rule from trying to rebuild an included *.d via *.d.o and running dependency
# preparation even for unrelated campaign targets (including make -n -B).
$(DIRECTORY_TLS_OBJS:.o=.d): ;
-include $(DIRECTORY_TLS_OBJS:.o=.d)
