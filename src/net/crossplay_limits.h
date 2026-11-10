/* What the public list may offer as joinable. One table, read by the list reader;
 * no limit lives anywhere else. Data only: it says nothing about admission, which
 * still checks the real advertisement, settings and content after selection. */
#ifndef DCE_CROSSPLAY_LIMITS_H
#define DCE_CROSSPLAY_LIMITS_H
#include <stdint.h>

#define CROSSPLAY_MODE_BIT(engine) (1u << (engine)) /* list field 4: 1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race */
typedef struct {
    uint16_t network_version;
    uint8_t max_capacity;
    uint8_t allow_dedicated;
    uint32_t modes;            /* CROSSPLAY_MODE_BIT per playable mode */
    const char *const *maps;   /* map leaf names on the disc */
    unsigned map_count;
    uint16_t broadband_version; /* a second network version a broadband console may join (0: none); a modem joins network_version only */
} crossplay_limits_t;

/* The table in force. */
const crossplay_limits_t *crossplay_limits(void);
#endif
