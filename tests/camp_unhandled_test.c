/* silent-failure guard of level.c campaign_events (src/camp_unhandled.h): which types count as unhandled, one row a type, the cap. Exit 1 on a failed check. */
#include <stdio.h>
#include "camp_unhandled.h"

int main(void) {
    int fails = 0;
    for (uint32_t t = 0; t <= CAMP_SOUND_AT; t++)
        if (camp_event_unhandled(t) != (t == CAMP_TUTORIAL)) { printf("FAIL: type %u\n", (unsigned)t); fails++; }
    if (!camp_event_unhandled(CAMP_SOUND_AT + 1u) || !camp_event_unhandled(0xFFFFu)) { printf("FAIL: a type past the enum\n"); fails++; }
    uint32_t seen = 0; uint8_t rows = 0;
    if (camp_unhandled_first(&seen, &rows, CAMP_MOVIE) || rows) { printf("FAIL: a handled type printed\n"); fails++; }
    if (!camp_unhandled_first(&seen, &rows, CAMP_TUTORIAL) || rows != 1) { printf("FAIL: first CAMP_TUTORIAL\n"); fails++; }
    if (camp_unhandled_first(&seen, &rows, CAMP_TUTORIAL) || rows != 1) { printf("FAIL: second CAMP_TUTORIAL repeated\n"); fails++; }
    unsigned printed = 1;
    for (uint32_t t = CAMP_SOUND_AT + 1u; t < CAMP_SOUND_AT + 20u; t++) printed += (unsigned)camp_unhandled_first(&seen, &rows, t);
    printf("rows printed %u (cap %u)\n", printed, CAMP_UNHANDLED_ROWS);
    if (printed != CAMP_UNHANDLED_ROWS || rows != CAMP_UNHANDLED_ROWS) { printf("FAIL: the cap\n"); fails++; }
    printf("%d fails\n", fails);
    return fails ? 1 : 0;
}
