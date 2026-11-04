/* OpenCE p2p_lobby.c listing_read/listing_signed format, isolated from UI.
 * This parses ONE host listing, not master JSON or transport. Caller must
 * separately verify pinned master signature, signed time and entry expiry. */
#ifndef DCE_DIRECTORY_LISTING_H
#define DCE_DIRECTORY_LISTING_H
#include <stddef.h>
#include <stdint.h>
#define DIRECTORY_LISTING_MIN 140u
#define DIRECTORY_LISTING_MAX 268u
typedef struct {
    uint32_t sequence, time;
    uint16_t network_version;
    uint8_t flags, players, capacity, engine, kind;
    uint8_t key[32];
    /* Password entries retain sealed bytes, never expose them as plain token. */
    uint8_t token[16], sealed_token[56];
    char name[33], map[33], gametype[25];
} directory_listing_t;
/* Must return exactly 1 only for valid RFC8032 Ed25519 signature AND valid
 * non-small-order public key, matching OpenCE p2p_ed25519_verify. No provider
 * shipped here. Callback borrows pointers only for duration of call. */
typedef int (*directory_verify_fn)(void *context, const uint8_t key[32],
    const uint8_t *message, size_t length, const uint8_t signature[64]);
/* Clear output on any refusal. Input/output must not overlap. Reject closed,
 * wrong-version and invalid-capacity games; no socket/admission implied.
 * now/freshness, master metadata and invite derivation belong to provider. */
int directory_listing_read(directory_listing_t *, const uint8_t *, size_t,
    uint16_t expected_network_version, directory_verify_fn, void *context);
#endif
