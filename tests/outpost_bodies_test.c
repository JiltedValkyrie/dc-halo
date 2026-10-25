/* Host test of src/outpost_bodies.h (tests/test_outpost_bodies.py builds and runs it, then checks the CRC lines against Python's zlib). */
#include <stdio.h>
#include <string.h>
#include "outpost_bodies.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void gen_name(unsigned i, char *out) {   /* 1,000 stable made-up callsigns: 4 to 8 letters from an LCG */
    uint32_t x = 2654435761u * (i + 1u);
    unsigned n = 4u + (x >> 29) % 5u;
    for (unsigned k = 0; k < n; k++) { x = x * 1664525u + 1013904223u; out[k] = (char)('A' + (x >> 24) % 26u); }
    out[n] = 0;
}

int main(void) {
    static const char *names[] = { "REEF", "KILN", "QUILL", "ASHLAR", "BUTTONS", "MAY", "A", "" };
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) printf("crc %s %08lx\n", names[i], (unsigned long)ob_seed(names[i], 0));
    printf("crc REEF1 %08lx\n", (unsigned long)ob_seed("REEF", 1));
    printf("crc REEF12 %08lx\n", (unsigned long)ob_seed("REEF", 12));
    printf("walkin 7 3 %08lx\n", (unsigned long)ob_walkin_seed(7, 3));

    /* case and space insensitive, stable */
    CHECK(ob_seed("Reef", 0) == ob_seed("REEF", 0) && ob_seed(" r e e f ", 0) == ob_seed("REEF", 0), "case / spaces");
    char h1[3], h2[3];
    ob_head_id_hex("Reef", h1); ob_head_id_hex("REEF", h2);
    CHECK(!strcmp(h1, h2) && strlen(h1) == 2, "head id hex %s %s", h1, h2);
    printf("headid REEF %s\n", h2);

    /* every class: its bodies only, a spread over the heads, recruit colours never a companion's */
    unsigned heads[OB_BODIES] = { 0 };
    for (int cls = 0; cls < OB_CLASSES; cls++) {
        for (unsigned i = 0; i < 1000; i++) {
            char n[12];
            gen_name(i, n);
            const ob_look_t l = ob_look(cls, ob_seed(n, 0));
            CHECK(ob_bodies[l.body].cls == cls, "class %d got body %u", cls, l.body);
            const int spartan = cls == OB_CLASS_SPARTAN_M || cls == OB_CLASS_SPARTAN_F;
            CHECK(spartan ? l.colour < OB_RECRUIT_COLOURS : l.colour == OB_NO_COLOUR, "colour of class %d: %u", cls, l.colour);
            if (spartan) { const uint32_t c = ob_recruit_palette[l.colour]; CHECK(c != OB_BLUE && c != OB_RED && c != OB_WHITE, "companion colour"); }
            for (int k = 0; k < 3; k++) CHECK(!(l.body == ob_companions[k].body && spartan && ob_recruit_palette[l.colour] == ob_companions[k].argb), "a companion's look");
            heads[l.body]++;
        }
    }
    for (int b = 0; b < OB_BODIES; b++) {
        const unsigned expect = 1000u / ob_class_heads[ob_bodies[b].cls];
        CHECK(heads[b] * 10u >= expect * 7u, "head %s starved: %u of %u", ob_bodies[b].name, heads[b], expect);
        printf("spread %s %u\n", ob_bodies[b].name, heads[b]);
    }

    /* the companions keep their fixed look whatever kind / gender a caller passes; the bot slots map to them */
    const char *squad[] = { "quill", "Kiln", "REEF", "ASHLAR" };
    const uint8_t sp[] = { 0, 0, 1, 1 }, fe[] = { 0, 0, 0, 0 };
    ob_look_t looks[4];
    ob_squad_looks(squad, sp, fe, 4, looks);
    CHECK(looks[0].body == OB_SPARTAN_F && looks[1].body == OB_SPARTAN_M && looks[2].body == OB_MARINE_F_LORRAINE, "companions %u %u %u", looks[0].body, looks[1].body, looks[2].body);
    CHECK(looks[3].body == OB_SPARTAN_M, "ASHLAR male Spartan");
    CHECK(ob_bot_body(1) == OB_MARINE_F_LORRAINE && ob_bot_body(2) == OB_SPARTAN_M && ob_bot_body(3) == OB_SPARTAN_F, "bot slots");
    CHECK(ob_companions[0].argb == OB_BLUE && ob_companions[1].argb == OB_RED && ob_companions[2].argb == OB_WHITE, "companion colours");

    /* twins re-roll: the same name twice in a squad never gives the same body and colour */
    for (unsigned i = 0; i < 200; i++) {
        char n[12];
        gen_name(i, n);
        const char *pair[] = { n, n };
        const uint8_t s2[] = { 1, 1 }, f2[] = { (uint8_t)(i & 1), (uint8_t)(i & 1) };
        ob_look_t l2[2];
        ob_squad_looks(pair, s2, f2, 2, l2);
        CHECK(!(l2[0].body == l2[1].body && l2[0].colour == l2[1].colour), "twin %s", n);
        CHECK(l2[1].seed == ob_seed(n, 1) || l2[1].seed == ob_seed(n, 2) || l2[1].seed == ob_seed(n, 3), "re-roll seed of %s", n);
        ob_look_t again[2];
        ob_squad_looks(pair, s2, f2, 2, again);
        CHECK(again[1].body == l2[1].body && again[1].colour == l2[1].colour && again[1].seed == l2[1].seed, "stable");
    }

    /* walk-ins: 1 in 10 female (her rule), over 1,000 contracts and saves */
    unsigned female = 0;
    for (unsigned i = 0; i < 1000; i++) female += (unsigned)ob_walkin_female(ob_walkin_seed((uint16_t)(i % 250u), (uint8_t)(i / 250u * 61u)));
    printf("walkin female %u / 1000\n", female);
    CHECK(female >= 70 && female <= 130, "female share %u", female);
    CHECK(ob_walkin_seed(7, 3) == ob_walkin_seed(7, 3), "walk-in stable");

    printf(fails ? "outpost_bodies_test: %d FAILED\n" : "outpost_bodies_test: ok\n", fails);
    return fails != 0;
}
