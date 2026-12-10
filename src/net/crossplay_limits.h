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
    uint16_t broadband_version; /* a second network version a broadband console may join (0: none); a modem joins network_version only */
    uint16_t delta_first, delta_last; /* Chupathingy's Delta layouts a broadband console may join (0, 0: none): 43 .. 44 (opence_session.h OPENCE_SESSION_NETWORK_DELTA_*) */
} crossplay_limits_t;
/* 1 when a listed game of this network version may be joined: our own number, or on broadband the second version and the Delta range */
static inline int crossplay_limits_joins(const crossplay_limits_t *l, unsigned version, int modem) {
    if (version == l->network_version) return 1;
    if (modem) return 0;
    return (l->broadband_version && version == l->broadband_version) || (l->delta_first && version >= l->delta_first && version <= l->delta_last);
}

/* The table in force. */
const crossplay_limits_t *crossplay_limits(void);
/* 1 when a listed map leaf name ("bloodgulch") is one of the stock maps this disc ships (opence_content.c stock_maps, the table the join checks). */
int crossplay_limits_map(const char *leaf);
#endif
