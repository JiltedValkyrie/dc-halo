/* The official crossplay server: the one place its identity lives. The first 32 hex
 * of an invite are the hash of the host's key, which a tunnel join proves, so a
 * name or a copied row earns nothing. No address: the invite reaches it wherever it
 * runs. Empty invite: no official server in this build. */
#ifndef DCE_CROSSPLAY_OFFICIAL_H
#define DCE_CROSSPLAY_OFFICIAL_H
#include <string.h>
#ifndef CROSSPLAY_OFFICIAL_INVITE
#define CROSSPLAY_OFFICIAL_INVITE "75516e23975c99195a0f0654d5656e120c6ece1f7a294b0cc6be64c42142d748"
#endif
#define CROSSPLAY_OFFICIAL_NAME "Halo Dreamcast Edition Official" /* the wire's name is cut to 15 characters */
#define CROSSPLAY_OFFICIAL_HASH_HEX 32u
static inline int crossplay_official_exists(void) { return sizeof CROSSPLAY_OFFICIAL_INVITE == 65u; }
static inline int crossplay_official_is(const char *invite) {
    return crossplay_official_exists() && invite && strlen(invite) == 64u &&
        !memcmp(invite, CROSSPLAY_OFFICIAL_INVITE, CROSSPLAY_OFFICIAL_HASH_HEX);
}
#endif
