/* Eight-symbol OUTPOST Friend ID tests. Halo: DCE DEPARTURE, not OpenCE.
 * gcc -std=c11 -O2 -Wall -Wextra -Werror -I src tests/outpost_share_test.c */
#include <stdio.h>
#include <stdlib.h>
#include "outpost_share.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
static uint32_t rng = 0x1234567u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static void raw_payload(uint64_t payload, char out[OPSH_TEXT_LEN]) {
    opsh_text_from_word((payload << 12) | opsh_crc12(payload), out);
}
static uint64_t word_of(const char *text) {
    uint64_t word = 0;
    for (; *text; text++) word = (word << 6) | (unsigned)opsh_symbol(*text);
    return word;
}
static int dec_tag(const char *tag) {
    uint32_t value;
    char text[OPSH_TEXT_LEN];
    ops_share_t out;
    if (opsh_tag_pack(tag, &value)) {
        CHECK(0);
        return OPSH_E_BAD;
    }
    raw_payload((uint64_t)value * 48u * OPSH_INTEREST_SETS, text);
    return opsh_decode(text, &out);
}
static int same(const ops_share_t *a, const ops_share_t *b) {
    return !strcmp(a->tag, b->tag) && a->gender == b->gender && a->swatch == b->swatch &&
        a->tier == b->tier && a->interests == b->interests;
}
static int count_lower(const char *s) { for (; *s; s++) if (*s >= 'a' && *s <= 'z') return 1; return 0; }

static int tag_text_ok_unpack_exhaustive(void) {
    static uint8_t seen[OPSH_TAG_VALUES];
    unsigned ok = 0;
    for (uint32_t v = 0; v < OPSH_TAG_VALUES; v++) {
        char tag[OPS_TAG_LEN + 1];
        if (opsh_tag_unpack(v, tag)) continue;
        uint32_t back = 0xFFFFFFFFu;
        if (opsh_tag_pack(tag, &back) || back != v) { printf("FAIL tag value %u -> %s -> %u\n", (unsigned)v, tag, (unsigned)back); return -1; }
        ok++;
    }
    /* every legal TAG string, enumerated by the profile's own rule, packs to a distinct value that unpacks to it */
    unsigned strings = 0;
    for (int l = 1; l <= OPS_TAG_LEN; l++) {
        char c[OPS_TAG_LEN + 1] = { 0 };
        unsigned cells[OPS_TAG_LEN] = { 0 };
        for (;;) {
            for (int i = 0; i < l; i++) {
                const unsigned k = cells[i];
                c[i] = k < 26 ? (char)('A' + k) : k < 36 ? (char)('0' + k - 26) : '-';
            }
            c[l] = 0;
            uint32_t v = 0;
            if (opsh_tag_pack(c, &v) || v >= OPSH_TAG_VALUES || seen[v]) { printf("FAIL tag string %s\n", c); return -1; }
            seen[v] = 1;
            char back[OPS_TAG_LEN + 1];
            if (opsh_tag_unpack(v, back) || strcmp(back, c)) { printf("FAIL tag string back %s\n", c); return -1; }
            strings++;
            int i = l - 1;   /* next string: odometer over the allowed cells */
            for (; i >= 0; i--) {
                const unsigned top = (i == 1 || i == 2) ? 36u : 35u;
                if (cells[i] < top) { cells[i]++; break; }
                cells[i] = 0;
            }
            if (i < 0) break;
        }
    }
    if (strings != ok) { printf("FAIL legal strings %u vs unpackable values %u\n", strings, ok); return -1; }
    return (int)ok;
}

int main(void) {
    CHECK(OPSH_SYMBOLS == 8 && OPSH_TEXT_LEN == 9 && OPSH_BITS == 48 && OPSH_PAYLOAD_BITS == 36);
    CHECK(OPSH_PROFILE_VALUES < (UINT64_C(1) << OPSH_PAYLOAD_BITS));
    CHECK(strlen(opsh_alphabet) == 64);
    for (int i = 0; i < 64; i++) {
        CHECK(opsh_symbol(opsh_alphabet[i]) == i);
        for (int j = i + 1; j < 64; j++) CHECK(opsh_alphabet[i] != opsh_alphabet[j]);
    }
    CHECK(opsh_symbol('O') != opsh_symbol('0') && opsh_symbol('I') != opsh_symbol('l'));
    CHECK(opsh_symbol('A') != opsh_symbol('a') && opsh_symbol('+') == 62 && opsh_symbol('/') == 63);
    CHECK(opsh_symbol('=') == -1 && opsh_symbol('_') == -1 && opsh_symbol(0) == -1);
    { uint8_t sym[OPSH_SYMBOLS]; unsigned n = 99;
      CHECK(opsh_normalise("Aa0+ /-zZ9", sym, &n) == OPSH_OK && n == 8);
      CHECK(sym[0] == 0 && sym[1] == 26 && sym[2] == 52 && sym[3] == 62 && sym[4] == 63);
      CHECK(opsh_normalise("AAAAAAAAA", sym, &n) == OPSH_E_BAD && n == 0);
      CHECK(opsh_normalise("=", sym, &n) == OPSH_E_BAD && n == 0); }
    { ops_share_t out;
      CHECK(opsh_decode(NULL, &out) == OPSH_E_INCOMPLETE);
      CHECK(opsh_decode("", &out) == OPSH_E_INCOMPLETE);
      CHECK(opsh_decode("AAAAAAA", &out) == OPSH_E_INCOMPLETE);
      CHECK(opsh_decode("7KQ2-M9XA-3TWD5", &out) == OPSH_E_BAD); }

    CHECK(tag_text_ok_unpack_exhaustive() == 1824876);
    { uint32_t v; char tag[5];
      CHECK(opsh_tag_pack("", &v) == -1 && opsh_tag_pack("a", &v) == -1);
      CHECK(opsh_tag_pack("-A", &v) == -1 && opsh_tag_pack("ABC-", &v) == -1);
      CHECK(opsh_tag_pack("ABCDE", &v) == -1);
      CHECK(opsh_tag_unpack(OPSH_TAG_VALUES, tag) == -1); }

    /* Independent cardinality/numeric enumeration pins the entire rank ordering. */
    unsigned next = 0;
    for (unsigned count = 0; count <= 3; count++) {
        for (unsigned mask = 0; mask <= 0xFFFFu; mask++) {
            if (opsh_popcount(mask) != count) continue;
            CHECK(opsh_interest_rank((uint16_t)mask) == next);
            CHECK(opsh_interest_unrank(next) == mask);
            next++;
        }
    }
    CHECK(next == OPSH_INTEREST_SETS);
    CHECK(opsh_interest_rank(0xFFFFu) == OPSH_INTEREST_SETS);

    /* Golden values computed independently with polynomial long division in Python. */
    static const struct { const char *tag; unsigned g, sw, tier, mask; const char *code; } golden[] = {
        { "XK7Q", 1, 3, 1, 0x2041, "mw++s4x/" }, { "A", 0, 0, 0, 0, "BnqbsAif" },
        { "Z9Z9", 1, 7, 2, 0xC001, "rLnHBCJk" }, { "A-B", 0, 5, 2, 0x0102, "Bn4pPHH9" },
        { "SPC", 1, 1, 0, 0x4400, "eoCtx5g0" }, { "9", 0, 2, 1, 0x8004, "74pvHLW4" },
        { "AB-C", 1, 6, 0, 0x0820, "AFihnX+I" }, { "0000", 0, 4, 2, 3, "sc+WsvIE" },
        { "AAAA", 0, 0, 0, 0, "AAAAAAk1" }, { "9--", 1, 7, 2, 0xE000, "77iAb/2h" }
    };
    for (unsigned c = 0; c < sizeof(golden) / sizeof(golden[0]); c++) {
        ops_share_t a = { {0}, 0, 0, 0, 0 }, b;
        char code[OPSH_TEXT_LEN];
        strcpy(a.tag, golden[c].tag);
        a.gender = (uint8_t)golden[c].g; a.swatch = (uint8_t)golden[c].sw;
        a.tier = (uint8_t)golden[c].tier; a.interests = (uint16_t)golden[c].mask;
        CHECK(opsh_encode(&a, code) == OPSH_OK && !strcmp(code, golden[c].code));
        CHECK(opsh_decode(code, &b) == OPSH_OK && same(&a, &b));
        for (unsigned i = 0; i < OPSH_SYMBOLS; i++) for (unsigned k = 0; k < 64; k++) {
            if (opsh_alphabet[k] == code[i]) continue;
            char typo[OPSH_TEXT_LEN]; strcpy(typo, code); typo[i] = opsh_alphabet[k];
            CHECK(opsh_decode(typo, &b) == OPSH_E_CHECK);
        }
        for (unsigned i = 0; i + 1 < OPSH_SYMBOLS; i++) {
            if (code[i] == code[i + 1]) continue;
            char typo[OPSH_TEXT_LEN]; strcpy(typo, code);
            typo[i] = code[i + 1]; typo[i + 1] = code[i];
            CHECK(opsh_decode(typo, &b) == OPSH_E_CHECK);
        }
    }
    /* Every possible nonzero burst up to 12 bits, at every position in 48 bits. */
    { const uint64_t original = word_of(golden[0].code); ops_share_t out;
      for (unsigned start = 0; start <= 36; start++) for (unsigned burst = 1; burst < 4096; burst++) {
          char typo[OPSH_TEXT_LEN];
          opsh_text_from_word(original ^ ((uint64_t)burst << start), typo);
          CHECK(opsh_decode(typo, &out) == OPSH_E_CHECK);
      } }

    /* Every interest set and appearance choice round-trips without losing fields. */
    for (unsigned rank = 0; rank < OPSH_INTEREST_SETS; rank++)
        for (unsigned g = 0; g < 2; g++) for (unsigned sw = 0; sw < 8; sw++) for (unsigned tier = 0; tier < 3; tier++) {
            ops_share_t a = { "AB-C", (uint8_t)g, (uint8_t)sw, (uint8_t)tier, opsh_interest_unrank(rank) }, b;
            char code[OPSH_TEXT_LEN];
            CHECK(opsh_encode(&a, code) == OPSH_OK && opsh_decode(code, &b) == OPSH_OK && same(&a, &b));
        }
    for (unsigned i = 0; i < 100000; i++) {
        ops_share_t a = { {0}, 0, 0, 0, 0 }, b;
        char code[OPSH_TEXT_LEN], again[OPSH_TEXT_LEN];
        do { } while (opsh_tag_unpack(rnd() % OPSH_TAG_VALUES, a.tag));
        a.gender = (uint8_t)(rnd() & 1u); a.swatch = (uint8_t)(rnd() & 7u); a.tier = (uint8_t)(rnd() % 3u);
        a.interests = opsh_interest_unrank(rnd() % OPSH_INTEREST_SETS);
        if (!oc_allowed(a.tag)) { CHECK(opsh_encode(&a, code) == OPSH_E_BANNED); continue; }
        CHECK(opsh_encode(&a, code) == OPSH_OK && opsh_decode(code, &b) == OPSH_OK && same(&a, &b));
        CHECK(opsh_encode(&b, again) == OPSH_OK && !strcmp(code, again));
    }
    /* Corrupt data never mutates caller output, including CRC-valid invalid namespaces. */
    { char text[OPSH_TEXT_LEN]; ops_share_t out, before;
      memset(&before, 0xA5, sizeof(before));
      const uint64_t bad[] = { OPSH_PROFILE_VALUES, (UINT64_C(1) << 36) - 1,
          (uint64_t)(((36u * 38u + 1u) * 37u + 36u)) * 48u * OPSH_INTEREST_SETS };
      for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
          raw_payload(bad[i], text); out = before;
          CHECK(opsh_decode(text, &out) == OPSH_E_BAD && !memcmp(&out, &before, sizeof(out)));
      }
      for (unsigned i = 0; i < 100000; i++) {
          opsh_text_from_word(((uint64_t)rnd() << 32) | rnd(), text); out = before;
          const int result = opsh_decode(text, &out);
          if (result == OPSH_OK) {
              char again[OPSH_TEXT_LEN]; CHECK(opsh_encode(&out, again) == OPSH_OK && !strcmp(text, again));
          } else CHECK(!memcmp(&out, &before, sizeof(out)));
      }
    }
    { ops_share_t a = { "XK7Q", 0, 0, 0, 0 }; char code[OPSH_TEXT_LEN] = "KEEP";
      a.gender = 2; CHECK(opsh_encode(&a, code) == OPSH_E_BAD && !strcmp(code, "KEEP"));
      a.gender = 0; a.swatch = 8; CHECK(opsh_encode(&a, code) == OPSH_E_BAD);
      a.swatch = 0; a.tier = 3; CHECK(opsh_encode(&a, code) == OPSH_E_BAD);
      a.tier = 0; a.interests = 15; CHECK(opsh_encode(&a, code) == OPSH_E_BAD);
      CHECK(dec_tag("ANAL") == OPSH_E_BANNED && dec_tag("REEF") == OPSH_E_BANNED);
      CHECK(dec_tag("F-AG") == OPSH_E_BANNED && dec_tag("XK7Q") == OPSH_OK); }

    /* (7) from the profile: swatch, row, tier */
    { ops_t o;
      ops_default(&o);
      strcpy(o.tag, "XK7Q");
      for (unsigned colour = 0; colour < 256; colour++) {
          ops_share_t s;
          o.colour = (uint8_t)colour;
          opsh_from_ops(&o, &s);
          CHECK(s.swatch == ob_player_swatch_nearest(opp_colour_argb(colour)) && s.swatch < 8);
          CHECK(ob_player_row(s.swatch) >= 30 && !(ob_player_row(s.swatch) >= 45 && ob_player_row(s.swatch) <= 47));
      }
      o.chain = 0; o.tier = 0; { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.tier == 0); }
      o.chain = 1u << 4; { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.tier == oa_tier_for(o.chain, 0) && s.tier == 1); }   /* C05 */
      o.chain = 1u << 14; { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.tier == 2 || s.tier == 1); CHECK(s.tier == oa_tier_for(o.chain, 0)); }   /* C15 */
      o.chain = (1u << 14) | (1u << 4); { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.tier == 2); }
      o.chain = 0; o.tier = 2; { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.tier == 2); }   /* the kept tier is a floor */
      o.gender = OPS_GENDER_FEMALE; o.interests = 0x2041; { ops_share_t s; opsh_from_ops(&o, &s); CHECK(s.gender == 1 && s.interests == 0x2041 && !strcmp(s.tag, "XK7Q")); }
      /* the code changes with the TAG and with the armour tier */
      char a[OPSH_TEXT_LEN], b[OPSH_TEXT_LEN], c[OPSH_TEXT_LEN];
      o.chain = 0; o.tier = 0; opsh_encode_ops(&o, a);
      strcpy(o.tag, "XK7R"); opsh_encode_ops(&o, b); CHECK(strcmp(a, b));
      strcpy(o.tag, "XK7Q"); o.chain = 1u << 4; opsh_encode_ops(&o, c); CHECK(strcmp(a, c));
      /* a three character profile tag */
      memset(o.tag, 0, sizeof(o.tag)); strcpy(o.tag, "SPC"); { ops_share_t s; CHECK(opsh_encode_ops(&o, a) == OPSH_OK && opsh_decode(a, &s) == OPSH_OK && !strcmp(s.tag, "SPC")); } }

    /* (9) the role */
    { unsigned per_role[OPSH_ROLES] = { 0 };
      for (unsigned b = 0; b < OPX_INTERESTS; b++) { CHECK(opsh_interest_role[b] < OPSH_ROLES); per_role[opsh_interest_role[b]]++; CHECK(opsh_role((uint16_t)(1u << b)) == opsh_interest_role[b]); }
      CHECK(per_role[OPSH_ROLE_DRIVER] == 2 && per_role[OPSH_ROLE_SNIPER] == 3 && per_role[OPSH_ROLE_GUNNER] == 3 && per_role[OPSH_ROLE_RUNNER] == 2 && per_role[OPSH_ROLE_MEDIC] == 3 && per_role[OPSH_ROLE_RIFLEMAN] == 3);
      CHECK(opsh_role(0) == OPSH_ROLE_RIFLEMAN);
      /* the plan's table by name */
      CHECK(opsh_interest_role[OPX_I_VEHICLES] == OPSH_ROLE_DRIVER && opsh_interest_role[OPX_I_MECHANICS] == OPSH_ROLE_DRIVER);
      CHECK(opsh_interest_role[OPX_I_SNIPING] == OPSH_ROLE_SNIPER && opsh_interest_role[OPX_I_STARS] == OPSH_ROLE_SNIPER && opsh_interest_role[OPX_I_QUIET] == OPSH_ROLE_SNIPER);
      CHECK(opsh_interest_role[OPX_I_SHOTGUNS] == OPSH_ROLE_GUNNER && opsh_interest_role[OPX_I_ROCKETS] == OPSH_ROLE_GUNNER && opsh_interest_role[OPX_I_TURRETS] == OPSH_ROLE_GUNNER);
      CHECK(opsh_interest_role[OPX_I_RUNNING] == OPSH_ROLE_RUNNER && opsh_interest_role[OPX_I_MUSIC] == OPSH_ROLE_RUNNER);
      CHECK(opsh_interest_role[OPX_I_COOKING] == OPSH_ROLE_MEDIC && opsh_interest_role[OPX_I_DOGS] == OPSH_ROLE_MEDIC && opsh_interest_role[OPX_I_BOOKS] == OPSH_ROLE_MEDIC);
      CHECK(opsh_interest_role[OPX_I_SEA] == OPSH_ROLE_RIFLEMAN && opsh_interest_role[OPX_I_BOARD_GAMES] == OPSH_ROLE_RIFLEMAN && opsh_interest_role[OPX_I_OLD_WAR_STORIES] == OPSH_ROLE_RIFLEMAN);
      /* every mask of 2 or 3 picks against an independent reference: majority, else the lowest picked bit */
      for (unsigned m = 1; m < 65536u; m++) {
          if (opsh_popcount(m) > 3) continue;
          unsigned votes[OPSH_ROLES] = { 0 }, low = 99, best = 0, want = 99;
          for (unsigned b = 0; b < 16; b++) if (m >> b & 1u) { votes[opsh_interest_role[b]]++; if (low == 99) low = b; }
          for (unsigned r = 0; r < OPSH_ROLES; r++) if (votes[r] > best) best = votes[r];
          for (unsigned r = 0; r < OPSH_ROLES; r++) if (votes[r] == best && best > 1) want = r;
          if (want == 99) want = opsh_interest_role[low];
          CHECK(opsh_role((uint16_t)m) == want);
      }
      CHECK(opsh_role((uint16_t)(OPX_I(OPX_I_SNIPING) | OPX_I(OPX_I_VEHICLES))) == OPSH_ROLE_DRIVER);   /* a 1-1 tie: the lower bit */
      CHECK(opsh_role((uint16_t)(OPX_I(OPX_I_SHOTGUNS) | OPX_I(OPX_I_SNIPING))) == OPSH_ROLE_SNIPER);
      CHECK(opsh_role((uint16_t)(OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_ROCKETS) | OPX_I(OPX_I_TURRETS))) == OPSH_ROLE_GUNNER);   /* 2 against 1 */
      CHECK(opsh_role_skill(OPSH_ROLE_DRIVER) == OPR_SKILL_DRIVER && opsh_role_skill(OPSH_ROLE_GUNNER) == OPR_SKILL_GUNNER && opsh_role_skill(OPSH_ROLE_SNIPER) == OPR_SKILL_SNIPER);
      CHECK(opsh_role_skill(OPSH_ROLE_MEDIC) == OPR_SKILL_MEDIC && opsh_role_skill(OPSH_ROLE_RUNNER) == OPR_SKILL_RUNNER && opsh_role_skill(OPSH_ROLE_RIFLEMAN) == OPR_SKILL_RIFLEMAN);
      CHECK(!strcmp(opsh_role_name(OPSH_ROLE_RIFLEMAN), "RIFLEMAN") && !strcmp(opsh_role_name(OPSH_ROLE_GUNNER), "GUNNER") && !strcmp(opsh_role_name(OPSH_ROLE_SNIPER), "SNIPER"));
      CHECK(!strcmp(opsh_role_name(OPSH_ROLE_MEDIC), "MEDIC") && !strcmp(opsh_role_name(OPSH_ROLE_DRIVER), "DRIVER") && !strcmp(opsh_role_name(OPSH_ROLE_RUNNER), "RUNNER")); }

    /* (10) names */
    { char n[8];
      opsh_name("XK7Q", 0, n); CHECK(!strcmp(n, "XK7Q-B"));
      opsh_name("XK7Q", 1, n); CHECK(!strcmp(n, "XK7Q-B0"));
      opsh_name("XK7Q", 10, n); CHECK(!strcmp(n, "XK7Q-B9"));
      opsh_name("XK7Q", 11, n); CHECK(!strcmp(n, "XK7Q-BA"));
      opsh_name("XK7Q", 36, n); CHECK(!strcmp(n, "XK7Q-BZ"));
      opsh_name("XK7Q", 37, n); CHECK(!strcmp(n, "XK7Q-B"));
      static const char z[4] = { 'A', 0, 0, 0 };
      opsh_name(z, 0, n); CHECK(!strcmp(n, "A-B"));
      opsh_name("AB-C", 5, n); CHECK(!strcmp(n, "AB-C-B4"));
      { const char h[4] = { 'A', '-', 'B', 0 }; opsh_name(h, 1, n); CHECK(!strcmp(n, "A-B-B0")); }
      for (unsigned c = 0; c <= 36; c++) { opsh_name("XK7Q", c, n); CHECK(strlen(n) == (c ? 7u : 6u)); CHECK(n[5] == 'B'); }
      /* 36 distinct counter characters */
      char seen[256] = { 0 };
      for (unsigned c = 1; c <= 36; c++) { opsh_name("XK7Q", c, n); CHECK(!seen[(unsigned char)n[6]]); seen[(unsigned char)n[6]] = 1; } }

    /* (11) the BIO */
    { unsigned masks = 0, wraps = 0, maxlen = 0;
      for (unsigned m = 0; m < 65536u; m++) {
          if (opsh_popcount(m) > 3) continue;
          for (unsigned tier = 0; tier < 3; tier++) {
              char lines[OPSH_BIO_LINES][OPSH_LINE_MAX + 1];
              const unsigned n = opsh_bio("XK7Q-B0", tier, (uint16_t)m, lines);
              CHECK(n >= 5 && n <= OPSH_BIO_LINES);
              for (unsigned i = 0; i < n; i++) { CHECK(strlen(lines[i]) <= OPSH_LINE_MAX && strlen(lines[i]) > 0); CHECK(!count_lower(lines[i])); }
              CHECK(!strcmp(lines[0], "XK7Q-B0") && !strcmp(lines[1], "A SPARTAN SHARED BY A PLAYER."));
              CHECK(!strcmp(lines[2], tier == 0 ? "WEARS VOLUNTEER GEAR." : tier == 1 ? "WEARS MARK V ARMOUR." : "WEARS MARK VI ARMOUR."));
              CHECK(!strncmp(lines[n - 1], "ROLE: ", 6));
              char want[160] = "LIKES ";
              unsigned np = 0;
              const char *pick[3];
              for (unsigned b = 0; b < 16; b++) if (m >> b & 1u) pick[np++] = opx_interest_name[b];
              if (!np) strcat(want, "NOTHING IN PARTICULAR");
              for (unsigned k = 0; k < np; k++) { if (k) strcat(want, k + 1 == np ? " AND " : ", "); strcat(want, pick[k]); }
              strcat(want, ".");
              char role[40]; snprintf(role, sizeof(role), "ROLE: %s.", opsh_role_name(opsh_role((uint16_t)m)));
              CHECK(!strcmp(lines[n - 1], role));
              if (strlen(want) <= OPSH_LINE_MAX) CHECK(n == 5 && !strcmp(lines[3], want));
              else {   /* two lines: only a join breaks them, and nothing is lost */
                  CHECK(n == 6);
                  char joined[160];
                  const size_t l3 = strlen(lines[3]);
                  const int comma = lines[3][l3 - 1] == ',', and_ = !strncmp(lines[4], "AND ", 4);
                  CHECK(comma != and_);
                  snprintf(joined, sizeof(joined), "%s %s", lines[3], lines[4]);
                  CHECK(!strcmp(joined, want));
                  wraps += tier == 0;
              }
              if (tier == 0 && strlen(want) > maxlen) maxlen = (unsigned)strlen(want);
          }
          masks++;
      }
      CHECK(masks == 1u + 16u + 120u + 560u);
      CHECK(wraps > 0);
      char lines[OPSH_BIO_LINES][OPSH_LINE_MAX + 1];
      unsigned n = opsh_bio("XK7Q-B", 1, (uint16_t)(OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_OLD_WAR_STORIES)), lines);
      CHECK(n == 5 && !strcmp(lines[3], "LIKES BOARD GAMES AND OLD WAR STORIES.") && strlen(lines[3]) == 38);
      n = opsh_bio("XK7Q-B", 1, 0, lines); CHECK(n == 5 && !strcmp(lines[3], "LIKES NOTHING IN PARTICULAR.") && !strcmp(lines[4], "ROLE: RIFLEMAN."));
      n = opsh_bio("XK7Q-B0", 1, (uint16_t)(OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_DOGS)), lines);
      CHECK(n == 5 && !strcmp(lines[3], "LIKES VEHICLES, MUSIC AND DOGS.") && !strcmp(lines[4], "ROLE: DRIVER."));
      /* the longest three-interest line wraps at the latest join that fits */
      n = opsh_bio("X-B", 2, (uint16_t)(OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_OLD_WAR_STORIES)), lines);
      CHECK(n == 6 && !strcmp(lines[3], "LIKES MECHANICS, BOARD GAMES") && !strcmp(lines[4], "AND OLD WAR STORIES.") && !strcmp(lines[2], "WEARS MARK VI ARMOUR."));
      CHECK(maxlen == 49);
      (void)n; }
    { /* opsh_import: OK, DUPLICATE with the slot, FULL, BAD (a TAG the rules refuse) */
      ops_t o; memset(&o, 0, sizeof(o));
      ops_share_t s; memset(&s, 0, sizeof(s)); memcpy(s.tag, "XK7Q", 4); s.gender = 1; s.swatch = 3; s.tier = 2; s.interests = (uint16_t)OPX_I(OPX_I_VEHICLES);
      unsigned slot = 99;
      CHECK(opsh_import(&o, &s, &slot) == OPSH_OK && slot == 0 && ops_import_count(&o) == 1);
      slot = 99;
      CHECK(opsh_import(&o, &s, &slot) == OPSH_E_DUPLICATE && slot == 0 && ops_import_count(&o) == 1);
      s.swatch = 4; slot = 99;
      CHECK(opsh_import(&o, &s, &slot) == OPSH_OK && slot == 1 && o.import[1].counter == 1);
      for (unsigned k = 2; k < OPS_IMPORTS; k++) { s.swatch = (uint8_t)(k % 8); s.tier = (uint8_t)(k / 8); s.gender = (uint8_t)(k & 1); s.interests = (uint16_t)(1u << k); CHECK(opsh_import(&o, &s, &slot) == OPSH_OK); }
      CHECK(ops_import_count(&o) == OPS_IMPORTS);
      s.interests = 0; s.swatch = 7; s.gender = 0; s.tier = 1;
      CHECK(opsh_import(&o, &s, &slot) == OPSH_E_FULL && ops_import_count(&o) == OPS_IMPORTS);
      ops_t p; memset(&p, 0, sizeof(p));
      memcpy(s.tag, "ANAL", 4);
      CHECK(opsh_import(&p, &s, &slot) == OPSH_E_BAD && ops_import_count(&p) == 0); }
    if (failures) { printf("outpost_share_test: %d failures\n", failures); return 1; }
    printf("outpost_share_test: ok\n");
    return 0;
}
