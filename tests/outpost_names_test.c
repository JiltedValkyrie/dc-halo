/* OUTPOST walk-in names (src/outpost_names.h): the gender roll, the list pick, the taken skip, each name's class and look. */
#include <stdio.h>
#include <string.h>
#include "outpost_names.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    uint8_t taken[ON_TAKEN_BYTES];
    memset(taken, 0, sizeof(taken));
    unsigned female = 0, per[ON_NAMES] = { 0 };
    for (unsigned c = 0; c < 24; c++)
        for (unsigned s = 0; s < 256; s++) {
            const uint32_t pick = ob_walkin_seed((uint16_t)c, (uint8_t)s);
            const int i = on_walkin_name(pick, taken);
            CHECK(i >= 0 && i < ON_NAMES, "contract %u seed %u: %d", c, s, i);
            CHECK(on_names[i].female == (uint8_t)ob_walkin_female(pick), "%s: the name's gender is the roll's", on_names[i].callsign);
            female += on_names[i].female;
            per[i]++;
        }
    printf("walkin female %u / %u\n", female, 24u * 256u);
    CHECK(female * 100u >= 24u * 256u * 7u && female * 100u <= 24u * 256u * 13u, "female share %u", female);
    for (unsigned i = 0; i < ON_NAMES; i++) CHECK(per[i] > 0, "%s never picked", on_names[i].callsign);
    for (uint32_t v = 0; v < 10; v++) printf("roll %u %d\n", (unsigned)v, ob_walkin_female(v));

    /* taken: the next free name of the same gender along the list; all taken: none */
    const uint32_t pick = ob_walkin_seed(7, 3);
    const int first = on_walkin_name(pick, taken);
    taken[first >> 3] |= (uint8_t)(1u << (first & 7));
    const int second = on_walkin_name(pick, taken);
    CHECK(second >= 0 && second != first && on_names[second].female == on_names[first].female, "skip %d -> %d", first, second);
    for (int i = 0; i < ON_NAMES; i++) if (on_names[i].female == on_names[first].female) taken[i >> 3] |= (uint8_t)(1u << (i & 7));
    CHECK(on_walkin_name(pick, taken) == -1, "every name of the gender taken");

    /* every name's look: its class, and never a companion's exact look */
    for (int i = 0; i < ON_NAMES; i++) {
        const int cls = on_class(i);
        const ob_look_t l = ob_look(cls, ob_seed(on_names[i].callsign, 0));
        CHECK(ob_bodies[l.body].cls == cls, "%s class", on_names[i].callsign);
        CHECK(ob_companion_index(on_names[i].callsign) < 0, "%s is a companion", on_names[i].callsign);
        if (l.colour != OB_NO_COLOUR)
            for (int k = 0; k < 3; k++) CHECK(ob_recruit_palette[l.colour] != ob_companions[k].argb, "%s wears %s's colour", on_names[i].callsign, ob_companions[k].callsign);
        printf("look %s %u %u\n", on_names[i].callsign, l.body, l.colour);
    }
    printf(fails ? "outpost_names_test: %d FAILED\n" : "outpost_names_test: ok\n", fails);
    return fails != 0;
}
