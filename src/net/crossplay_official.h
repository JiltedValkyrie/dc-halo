/* The official crossplay server: the one place its identity lives. The first 32 hex
 * of an invite are the hash of the host's key, which a tunnel join proves, so a
 * name or a copied row earns nothing. No address: the invite reaches it wherever it
 * runs. Empty invite: no official server in this build. */
#ifndef DCE_CROSSPLAY_OFFICIAL_H
#define DCE_CROSSPLAY_OFFICIAL_H
#include <string.h>
#ifndef CROSSPLAY_OFFICIAL_INVITE
#define CROSSPLAY_OFFICIAL_INVITE "e1b49cfcd64be90e2ea2ceda5597fc9a1bdb66cd1cc3b8ac2c46caee8a751da4"
#endif
#define CROSSPLAY_OFFICIAL_NAME "Halo Dreamcast Edition Official" /* the wire's name is cut to 15 characters */
#define CROSSPLAY_OFFICIAL_HASH_HEX 32u
static inline int crossplay_official_exists(void) { return sizeof CROSSPLAY_OFFICIAL_INVITE == 65u; }
static inline int crossplay_official_is(const char *invite) {
    return crossplay_official_exists() && invite && strlen(invite) == 64u &&
        !memcmp(invite, CROSSPLAY_OFFICIAL_INVITE, CROSSPLAY_OFFICIAL_HASH_HEX);
}
#endif
