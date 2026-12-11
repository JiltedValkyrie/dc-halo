#include "directory_crypto.h"
#include "directory_native_crypto.h" /* generated from exact pinned OpenCE */
#include <string.h>
#include "../dce_mem.h"

static int verify(void *context, const uint8_t key[32], const uint8_t *message,
                  size_t length, const uint8_t signature[64]) {
    (void)context;
    if (!key || !signature || (!message && length) || length > DIRECTORY_RESPONSE_MAX) return 0;
    /* Native implementation includes Ed25519->X25519 small-order rejection,
     * followed by Monocypher RFC8032 verification (not its Blake2b EdDSA). */
    return p2p_ed25519_verify(key, message, (int)length, signature) == 1;
}
static int sha256(void *context, const uint8_t *message, size_t length, uint8_t out[32]) {
    (void)context;
    if (!out) return 0;
    if ((!message && length) || length > DIRECTORY_RESPONSE_MAX) {
        dce_memset(out, 0, 32); return 0;
    }
    p2p_sha256(message, (int)length, out);
    return 1;
}
void directory_crypto_native(directory_crypto_t *out) {
    if (!out) return;
    out->verify = verify; out->sha256 = sha256; out->context = NULL;
}
