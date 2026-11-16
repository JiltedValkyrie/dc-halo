/* Silent-failure rule for the campaign runtime (level.c campaign_events): an event type the level has no handler for was acked and dropped without a word. campaign.c load already
 * refuses a package with a type above CAMP_SOUND_AT (campaign_valid, `in->a>CAMP_SOUND_AT`), and no converter emits CAMP_TUTORIAL, so today nothing reaches this; the row is the guard for
 * the day a converter or a hand edit does. One serial row a type ("CAMP event N unhandled"), at most CAMP_UNHANDLED_ROWS a level. Portable and host tested (tests/camp_unhandled_test.c). */
#ifndef DCE_CAMP_UNHANDLED_H
#define DCE_CAMP_UNHANDLED_H

#include <stdint.h>
#include "campaign.h"

#define CAMP_UNHANDLED_ROWS 4u

/* 1: campaign_events has no branch for this type (every type up to CAMP_SOUND_AT is handled there or in campaign.c campaign_ack, except CAMP_TUTORIAL) */
static inline int camp_event_unhandled(uint32_t type) { return type == CAMP_TUTORIAL || type > CAMP_SOUND_AT; }

/* 1: print the row for this type now: it is unhandled, not shown before (seen is a 32 bit set of type & 31), under the cap (rows counts the printed ones) */
static inline int camp_unhandled_first(uint32_t *seen, uint8_t *rows, uint32_t type) {
    if (!camp_event_unhandled(type) || *rows >= CAMP_UNHANDLED_ROWS || ((*seen >> (type & 31u)) & 1u)) return 0;
    *seen |= 1u << (type & 31u);
    (*rows)++;
    return 1;
}

#endif
