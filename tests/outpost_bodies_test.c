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
        if (b == OB_SPARTAN_F_MARK_VI) { CHECK(heads[b] == 0, "no seed draws the player-only Mark VI"); continue; }
        if (b == OB_GRUNT) { CHECK(heads[b] == 0, "no seed draws the player-only grunt"); continue; }
        const unsigned expect = 1000u / ob_class_heads[ob_bodies[b].cls];
        CHECK(heads[b] * 10u >= expect * 7u, "head %s starved: %u of %u", ob_bodies[b].name, heads[b], expect);
        printf("spread %s %u\n", ob_bodies[b].name, heads[b]);
    }

    /* the grunt (a refused callsign's player body, Halo: DCE DEPARTURE): the last row, never in a class's bodies, drawn at its real size, everyone else at 1 */
    CHECK(OB_GRUNT == OB_BODIES - 1 && ob_bodies[OB_GRUNT].row == 8u && ob_bodies[OB_GRUNT].row != OB_NO_ROW, "grunt row 8");
    CHECK(!strcmp(ob_bodies[OB_GRUNT].name, "GRUNT"), "grunt name");
    for (int cls = 0; cls < OB_CLASSES; cls++) CHECK(ob_class_first[cls] + ob_class_heads[cls] <= OB_GRUNT && ob_class_first[cls] != OB_GRUNT, "class %d reaches the grunt", cls);
    CHECK(ob_body_scale(OB_GRUNT) > 0.5f && ob_body_scale(OB_GRUNT) < 0.95f, "grunt scale %f", ob_body_scale(OB_GRUNT));
    CHECK(OB_GRUNT_SCALE_PM == 756 && ob_body_scale(OB_GRUNT) == 0.756f, "the grunt's measured scale (tools/assets/outpost_bodies.py GRUNT_SCALE_PM)");
    for (int b = 0; b < OB_BODIES; b++) if (b != OB_GRUNT) CHECK(ob_body_scale(b) == 1.0f, "body %d scale", b);
    CHECK(ob_body_scale(-1) == 1.0f && ob_body_scale(OB_BODIES) == 1.0f, "unknown body scale 1");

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

    {   /* squad slots: the companions' fixed rows 45..47 and colours; a seeded Spartan a recruit row 30..44 in its palette colour; a marine recruit no row; the worn mask */
        const char *names[4] = { "REEF", "KILN", "ASHLAR", "BEANS" };
        const uint8_t sp[4] = { 0, 1, 1, 0 }, fe[4] = { 1, 0, 0, 0 };
        ob_slot_t s[4];
        ob_squad_slots(names, sp, fe, 4, s);
        CHECK(s[0].body == OB_MARINE_F_LORRAINE && s[0].row == 45 && s[0].argb == OB_BLUE, "REEF slot");
        CHECK(s[1].body == OB_SPARTAN_M && s[1].row == 46 && s[1].argb == OB_RED, "KILN slot");
        CHECK(s[2].body == OB_SPARTAN_M && s[2].row >= OB_RECRUIT_ROW0 && s[2].row < OB_RECRUIT_ROW0 + OB_RECRUIT_COLOURS
              && s[2].argb == ob_recruit_palette[s[2].row - OB_RECRUIT_ROW0], "ASHLAR slot %u", s[2].row);
        CHECK(ob_bodies[s[3].body].cls == OB_CLASS_MARINE_M && s[3].row == OB_NO_CC_ROW, "BEANS slot");
        const uint64_t m = ob_rows_mask(s, 4);
        CHECK(m == (((uint64_t)1 << 45) | ((uint64_t)1 << 46) | ((uint64_t)1 << s[2].row)), "worn rows");
        CHECK(ob_rows_mask(s, 2) == (((uint64_t)1 << 45) | ((uint64_t)1 << 46)), "only the match's bots");
        const char *twins[3] = { "FLINT", "FLINT", "FLINT" };   /* one callsign three times: three different looks */
        const uint8_t sp3[3] = { 1, 1, 1 }, fe3[3] = { 0, 0, 0 };
        ob_squad_slots(twins, sp3, fe3, 3, s);
        CHECK(s[0].row != s[1].row && s[1].row != s[2].row && s[0].row != s[2].row, "no twins %u %u %u", s[0].row, s[1].row, s[2].row);
    }
    printf(fails ? "outpost_bodies_test: %d FAILED\n" : "outpost_bodies_test: ok\n", fails);
    return fails != 0;
}
