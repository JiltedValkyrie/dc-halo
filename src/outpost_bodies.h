#ifndef OUTPOST_BODIES_H
#define OUTPOST_BODIES_H
/* OUTPOST / FIREFIGHT bot bodies and the stable seed (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no recruits;
 * docs/archive/outpost/OUTPOST.md 3.8 and 8.1). Portable C (host tested, tests/outpost_bodies_test.c): no Dreamcast headers.
 *
 * Bodies: meshes on the Chief's 19 node rig (tools/assets/outpost_bodies.py), hidden gallery.pak rows whose catalog is OB_ROW_CATALOG | row;
 * the male Spartan is the Chief's own low body (the player body model: no row). Her picks by eye, 2026-10-25.
 *
 * The seed (53's rule, PSO's Section ID idea): seed = CRC-32 (zlib's, polynomial 0xEDB88320) of the name in upper ASCII with its spaces left out
 * ("Reef" = "REEF" = " r e e f "). From it:
 *   HEAD ID  = (seed >> 16) & 0xFF, shown as two hex digits next to a TAG ("HEAD ID 3F"); head = HEAD ID % the class's heads;
 *   colour   = ob_recruit_palette[(seed >> 8) % OB_RECRUIT_COLOURS] for a Spartan (the companions' exact blue, red and white are not in it);
 *   twins    = two recruits of one squad with the same body and colour: the later one re-rolls with the seed of the name + "1", then "2", ...
 * Walk-ins (8.2): pick_seed = CRC-32 of (contract id u16 little endian, the save's seed byte); female when pick_seed % 10 == 0 (her 90 / 10 rule),
 * then a name of that gender from tools/assets/outpost_names.json. The class follows kind and gender: a marine never wears Spartan armour. */
#include <stddef.h>
#include <stdint.h>

enum { OB_MARINE_M_MARCUS, OB_MARINE_M_CHARLES, OB_MARINE_M_CAP, OB_MARINE_F_LAURA, OB_MARINE_F_LORRAINE, OB_MARINE_F_MICHELLE, OB_SPARTAN_F, OB_SPARTAN_M,
       OB_SPARTAN_F_MARK_VI,   /* the female player's Mark VI (O12, 03): never drawn by a seed or a squad slot, only by oa_body */
       OB_GRUNT,               /* the player body of a refused callsign (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST.md "GRUNT"): never drawn by a seed or a squad slot, only by oa_body */
       OB_BODIES };
enum { OB_CLASS_SPARTAN_M, OB_CLASS_SPARTAN_F, OB_CLASS_MARINE_M, OB_CLASS_MARINE_F, OB_CLASSES };
#define OB_ROW_CATALOG 0xFE00u   /* gallery.pak row catalog = OB_ROW_CATALOG | row (build_gallery ROW_BODY rows) */
#define OB_NO_ROW 0xFFu          /* the Chief's own body */
#define OB_NO_COLOUR 0xFFu       /* a marine: no armour colour */
#define OB_REROLLS 16u

typedef struct { const char *name; uint8_t cls, row; uint16_t tris; } ob_body_t;
static const ob_body_t ob_bodies[OB_BODIES] = {
    { "MARINE M MARCUS", OB_CLASS_MARINE_M, 0, 558 }, { "MARINE M CHARLES", OB_CLASS_MARINE_M, 1, 558 }, { "MARINE M CAP", OB_CLASS_MARINE_M, 2, 542 },
    { "MARINE F LAURA", OB_CLASS_MARINE_F, 3, 750 }, { "MARINE F LORRAINE", OB_CLASS_MARINE_F, 4, 802 }, { "MARINE F MICHELLE", OB_CLASS_MARINE_F, 5, 846 },
    { "SPARTAN F", OB_CLASS_SPARTAN_F, 6, 612 }, { "SPARTAN M", OB_CLASS_SPARTAN_M, OB_NO_ROW, 653 },
    { "SPARTAN F MARK VI", OB_CLASS_SPARTAN_F, 7, 819 },
    { "GRUNT", OB_CLASS_SPARTAN_M, 8, 342 },   /* the Covenant grunt's super low (far) mesh on the cyborg rig; not in ob_class_first, so no seed reaches it */
};
/* The grunt is drawn at its real size: a per-placement scale about the feet (placement_t.scale), per mille. tools/assets/outpost_bodies.py prints the value
 * it measured (GRUNT_SCALE_PM) and writes it into this header's check (tests/test_outpost_bodies.py); every other body is drawn at 1. */
#define OB_GRUNT_SCALE_PM 756
static inline float ob_body_scale(int body) { return body == OB_GRUNT ? (float)OB_GRUNT_SCALE_PM / 1000.0f : 1.0f; }
/* a class's bodies (its heads): the first body and the count */
static const uint8_t ob_class_first[OB_CLASSES] = { OB_SPARTAN_M, OB_SPARTAN_F, OB_MARINE_M_MARCUS, OB_MARINE_F_LAURA };
static const uint8_t ob_class_heads[OB_CLASSES] = { 1, 1, 3, 3 };
static inline int ob_class_of(int spartan, int female) { return spartan ? (female ? OB_CLASS_SPARTAN_F : OB_CLASS_SPARTAN_M) : (female ? OB_CLASS_MARINE_F : OB_CLASS_MARINE_M); }

/* Armour colours, ARGB. The companions' are FIREFIGHT's bot colours (firefight_allies.h ffa_argb slots 1..3); the recruits' palette is a DCE design
 * table (O1 owns the player palette: replace these values with it, keeping the companions' three out). */
#define OB_BLUE 0xff4f8cffu
#define OB_RED 0xffe05050u
#define OB_WHITE 0xfff0f0f0u
static const uint32_t ob_recruit_palette[] = { 0xff2a2a2au, 0xff8a8a8au, 0xffd8c040u, 0xff3c8c3cu, 0xffe08cb0u, 0xff7a4aa8u, 0xff40c8d0u, 0xff2848a0u,
                                               0xffe08030u, 0xff2c8c84u, 0xff9aa880u, 0xff6a4a30u, 0xffc8b088u, 0xff702030u, 0xffe8907au };
#define OB_RECRUIT_COLOURS (sizeof(ob_recruit_palette) / sizeof(ob_recruit_palette[0]))

/* The three main companions: a fixed look each (her picks via the lead, 2026-10-25). One line each: swap a body or colour here. The FIREFIGHT
 * bot slot k (1..3) is companion k - 1. REEF's blue on a marine is a darkening tint of her uniform (a vertex mask multiply cannot lighten). */
typedef struct { const char *callsign; uint8_t body; uint32_t argb; } ob_companion_t;
static const ob_companion_t ob_companions[3] = {
    { "REEF", OB_MARINE_F_LORRAINE, OB_BLUE },
    { "KILN", OB_SPARTAN_M, OB_RED },
    { "QUILL", OB_SPARTAN_F, OB_WHITE },
};

static inline uint32_t ob_crc32(const void *data, size_t n, uint32_t crc) {   /* zlib.crc32(data, crc) */
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* The name as the seed reads it: upper ASCII, spaces left out, at most cap - 1 characters. -> its length. */
static inline size_t ob_name_key(const char *name, char *out, size_t cap) {
    size_t n = 0;
    for (; name && *name && n + 1 < cap; name++) {
        char c = *name;
        if (c == ' ' || c == '\t') continue;
        out[n++] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
    }
    out[n] = 0;
    return n;
}

/* seed of a name; reroll 0 is the name itself, reroll k the name followed by the decimal k ("REEF1", "REEF2", ...) */
static inline uint32_t ob_seed(const char *name, unsigned reroll) {
    char key[40];
    size_t n = ob_name_key(name, key, sizeof(key) - 4);
    if (reroll) {
        char d[4];
        int m = 0;
        for (unsigned r = reroll; r && m < 3; r /= 10) d[m++] = (char)('0' + r % 10);
        while (m) key[n++] = d[--m];
    }
    return ob_crc32(key, n, 0);
}

static inline unsigned ob_head_id(uint32_t seed) { return (seed >> 16) & 0xFFu; }
/* "3F": the HEAD ID of a TAG or callsign, two upper case hex digits */
static inline void ob_head_id_hex(const char *name, char out[3]) {
    static const char hex[] = "0123456789ABCDEF";
    const unsigned id = ob_head_id(ob_seed(name, 0));
    out[0] = hex[id >> 4]; out[1] = hex[id & 15u]; out[2] = 0;
}

typedef struct { uint8_t body, colour; uint32_t seed; } ob_look_t;   /* colour: ob_recruit_palette index, OB_NO_COLOUR for a marine */

static inline ob_look_t ob_look(int cls, uint32_t seed) {
    ob_look_t l;
    l.seed = seed;
    l.body = (uint8_t)(ob_class_first[cls] + ob_head_id(seed) % ob_class_heads[cls]);
    l.colour = cls == OB_CLASS_SPARTAN_M || cls == OB_CLASS_SPARTAN_F ? (uint8_t)((seed >> 8) % OB_RECRUIT_COLOURS) : (uint8_t)OB_NO_COLOUR;
    return l;
}

/* A companion keeps its fixed look; anyone else takes the seeded look of the class its kind and gender give. */
static inline int ob_companion_index(const char *callsign) {
    char a[40], b[40];
    ob_name_key(callsign, a, sizeof(a));
    for (int i = 0; i < 3; i++) {
        ob_name_key(ob_companions[i].callsign, b, sizeof(b));
        size_t k = 0;
        while (a[k] && a[k] == b[k]) k++;
        if (!a[k] && !b[k]) return i;
    }
    return -1;
}

/* The looks of a squad (count members, each a callsign, Spartan flag and female flag): companions fixed, the others seeded, a twin of an earlier member
 * re-rolled (same body and same colour). out[i].colour for a companion is OB_NO_COLOUR (its ARGB is ob_companions[].argb). */
static inline void ob_squad_looks(const char *const *callsigns, const uint8_t *spartan, const uint8_t *female, unsigned count, ob_look_t *out) {
    for (unsigned i = 0; i < count; i++) {
        const int c = ob_companion_index(callsigns[i]);
        if (c >= 0) { out[i].body = ob_companions[c].body; out[i].colour = OB_NO_COLOUR; out[i].seed = 0; continue; }
        const int cls = ob_class_of(spartan[i], female[i]);
        for (unsigned r = 0; r <= OB_REROLLS; r++) {
            out[i] = ob_look(cls, ob_seed(callsigns[i], r));
            unsigned twin = 0;
            for (unsigned j = 0; j < i && !twin; j++) twin = out[j].body == out[i].body && out[j].colour == out[i].colour;
            if (!twin) break;
        }
    }
}

/* The armour colour copies of the Spartan bodies (convert_bitmaps.py / outpost_bodies.py bake them at data index 0xC0 + row): the companions' three at rows
 * 45..47 (REEF, KILN, QUILL), the recruit palette's at OB_RECRUIT_ROW0 + its index (30..44). The weapons.bin palette of a host stays below 30 (the bake checks). */
#define OB_COMPANION_ROW0 45u
#define OB_RECRUIT_ROW0 30u
#define OB_NO_CC_ROW 0xFFu
_Static_assert(OB_RECRUIT_ROW0 + OB_RECRUIT_COLOURS <= OB_COMPANION_ROW0, "the recruit palette's copy rows run into the companions'");
/* The player's 8 armour swatches (O12, 03; her pick: a palette of 8, not a free hue): indices into ob_recruit_palette, so the player wears a recruit's baked copy row
 * (OB_RECRUIT_ROW0 + index) and nothing new is baked. None is the companions' blue, red or white. */
#define OB_PLAYER_SWATCHES 8u
static const uint8_t ob_player_swatch[OB_PLAYER_SWATCHES] = { 0, 2, 3, 5, 6, 7, 8, 13 };   /* charcoal, gold, green, purple, cyan, navy, orange, maroon */
static inline uint8_t ob_player_row(unsigned swatch) { return swatch < OB_PLAYER_SWATCHES ? (uint8_t)(OB_RECRUIT_ROW0 + ob_player_swatch[swatch]) : (uint8_t)OB_NO_CC_ROW; }
/* The swatch (0..7) nearest an ARGB colour (squared distance in RGB): the PROFILE page's colour choice, whatever form it is kept in, picks the baked copy that is worn. */
static inline unsigned ob_player_swatch_nearest(uint32_t argb) {
    unsigned best = 0;
    long best_d = -1;
    for (unsigned k = 0; k < OB_PLAYER_SWATCHES; k++) {
        const uint32_t c = ob_recruit_palette[ob_player_swatch[k]];
        const long dr = (long)((argb >> 16) & 255u) - (long)((c >> 16) & 255u), dg = (long)((argb >> 8) & 255u) - (long)((c >> 8) & 255u), db = (long)(argb & 255u) - (long)(c & 255u);
        const long d = dr * dr + dg * dg + db * db;
        if (best_d < 0 || d < best_d) { best_d = d; best = k; }
    }
    return best;
}
/* A colour GENERATED from a TAG or callsign (a bot, another player): the stable seed's recruit palette entry, as a Spartan recruit gets it (never blue, red or white). -> its copy row. */
static inline uint8_t ob_tag_row(const char *tag) {
    const ob_look_t l = ob_look(OB_CLASS_SPARTAN_M, ob_seed(tag, 0));
    return (uint8_t)(OB_RECRUIT_ROW0 + l.colour);
}

/* A squad slot as drawn: its body, its colour copy row (OB_NO_CC_ROW: a marine recruit, the uniform untinted) and its ARGB (the vertex mask's colour, the tag). */
typedef struct { uint8_t body, row; uint32_t argb; } ob_slot_t;
#define OB_SQUAD_MAX 8u
static inline void ob_squad_slots(const char *const *callsigns, const uint8_t *spartan, const uint8_t *female, unsigned count, ob_slot_t *out) {
    ob_look_t looks[OB_SQUAD_MAX];
    if (count > OB_SQUAD_MAX) count = OB_SQUAD_MAX;
    ob_squad_looks(callsigns, spartan, female, count, looks);
    for (unsigned i = 0; i < count; i++) {
        const int c = ob_companion_index(callsigns[i]);
        if (c >= 0) { out[i].body = ob_companions[c].body; out[i].row = (uint8_t)(OB_COMPANION_ROW0 + (unsigned)c); out[i].argb = ob_companions[c].argb; continue; }
        out[i].body = looks[i].body;
        out[i].row = looks[i].colour == OB_NO_COLOUR ? (uint8_t)OB_NO_CC_ROW : (uint8_t)(OB_RECRUIT_ROW0 + looks[i].colour);
        out[i].argb = looks[i].colour == OB_NO_COLOUR ? 0xffffffffu : ob_recruit_palette[looks[i].colour];
    }
}
/* the copy rows a squad's first count slots wear (bit row): only these count against the VRAM guard */
static inline uint64_t ob_rows_mask(const ob_slot_t *slots, unsigned count) {
    uint64_t m = 0;
    for (unsigned i = 0; i < count; i++) if (slots[i].row < 64u) m |= (uint64_t)1u << slots[i].row;
    return m;
}

/* Walk-ins: the stable pick seed of a contract's first clear, and the gender it draws (her rule: 1 in 10 female). */
static inline uint32_t ob_walkin_seed(uint16_t contract, uint8_t save_seed) {
    const uint8_t b[3] = { (uint8_t)(contract & 0xFFu), (uint8_t)(contract >> 8), save_seed };
    return ob_crc32(b, 3, 0);
}
static inline int ob_walkin_female(uint32_t pick_seed) { return pick_seed % 10u == 0; }

/* The FIREFIGHT bot slot's body (1..3: REEF, KILN, QUILL). */
static inline int ob_bot_body(unsigned slot) { return slot >= 1 && slot <= 3 ? ob_companions[slot - 1].body : OB_SPARTAN_M; }
#endif
