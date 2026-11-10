/* The official crossplay servers. None live in the source: the disc names them in XPPINS.CFG
 * at its root (packaged by mp-disc from XP_OFFICIAL_PINS_FILE; checked at build time by
 * tools/net/prepare_crossplay_pins.py, the same rules as crossplay_official_parse).
 *
 * File: 1 to 4 lines, each "<invite><TAB><name>", LF or CRLF, last line ending optional.
 *   invite: 64 lowercase hex. The first 32 are the hash of the host's key, which a tunnel
 *           join proves, so a name or a copied row earns nothing; the rest is the token.
 *   name:   1 to 15 printable ASCII characters (the wire's name length), no tab.
 * Every line is an official server, broadband and modem alike (owner 2026-11-10); the modem profile joins only those with crossplay on.
 * Any bad line, a blank line, a repeated key hash or more than 4 lines refuses the whole
 * file. No file or a refused file: no official server on this disc.
 * No address: the invite reaches the server wherever it runs. */
#ifndef DCE_CROSSPLAY_OFFICIAL_H
#define DCE_CROSSPLAY_OFFICIAL_H
#include <stddef.h>
#define CROSSPLAY_OFFICIAL_HASH_HEX 32u
#define CROSSPLAY_OFFICIAL_INVITE_HEX 64u
#define CROSSPLAY_OFFICIAL_PIN_MAX 4u
#define CROSSPLAY_OFFICIAL_NAME_MAX 15u
/* Longest file the rules allow: four full CRLF lines (328 bytes). */
#define CROSSPLAY_OFFICIAL_FILE_MAX (CROSSPLAY_OFFICIAL_PIN_MAX * (CROSSPLAY_OFFICIAL_INVITE_HEX + 1u + CROSSPLAY_OFFICIAL_NAME_MAX + 2u))

typedef struct {
    char invite[CROSSPLAY_OFFICIAL_INVITE_HEX + 1u];
    char name[CROSSPLAY_OFFICIAL_NAME_MAX + 1u];
} crossplay_official_pin_t;
typedef struct {
    crossplay_official_pin_t pins[CROSSPLAY_OFFICIAL_PIN_MAX];
    unsigned count;
} crossplay_official_set_t;

/* Pure: 0 and the pins, or -1 and count 0. Never reads past size. */
int crossplay_official_parse(const char *text, size_t size, crossplay_official_set_t *out);
/* Platform seam (KOS: crossplay_provider_kos.c, a mock in host tests): reads at most cap
 * bytes of XPPINS.CFG, 0 = missing. */
size_t crossplay_platform_pins(char *out, size_t cap);
/* First call reads and parses the disc file; later calls do nothing. The public list worker
 * calls it before each fetch; the menu thread reads the pins only after that worker is done. */
void crossplay_official_load(void);
unsigned crossplay_official_count(void);
const crossplay_official_pin_t *crossplay_official_get(unsigned index); /* NULL past count */
/* Every line of the file is an official server, broadband and modem alike (owner 2026-11-10). */
int crossplay_official_exists(void);
int crossplay_official_is(const char *invite);   /* the key hash of any pin */
/* Index of the pin this invite proves (key hash), or -1. */
int crossplay_official_pin(const char *invite);
#endif
