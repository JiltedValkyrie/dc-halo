/* tests/outpost_chat_test <fonts.pak> <fixture.bin> <lines.bin>: src/outpost_chat.h (OUTPOST's bio chat engine, docs/archive/outpost/OUTPOST.md 3.5).
 * fixture.bin: a small hand-written image (tests/test_outpost_chat.py packs it) that exercises the picker: tiers, facts, gender, the romance gate, relations, targets, voices, rotation.
 * lines.bin: the real authored lines (the text files under tools/assets/outpost_lines): every record sane, every token filled at its worst case and the line inside the panel with the real font.
 * Also the parser (28 topics, slots, orders), the relation list, the memory facts, the wheel and the fill. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "outpost_chat.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = (uint8_t *)malloc(*n + 1);
    if (d && fread(d, 1, *n, f) != *n) { free(d); d = NULL; }
    fclose(f);
    return d;
}
static oct_mem_t fresh(void) {
    oct_mem_t m;
    memset(&m, 0, sizeof(m));
    snprintf(m.tag, sizeof(m.tag), "%s", "XYZ");
    m.romance = 1;
    m.gender = OAF_GENDER_MALE;
    return m;
}
static int word_px(const char *s) { return font_width_scaled(FONT_SMALL, s, 100); }

int main(int argc, char **argv) {
    if (argc < 4 || font_load(argv[1]) != 0) { printf("usage: outpost_chat_test fonts.pak fixture.bin lines.bin\n"); return 2; }
    size_t fn = 0, ln = 0;
    uint8_t *fb = slurp(argv[2], &fn), *lb = slurp(argv[3], &ln);
    CHECK(fb && lb);
    if (!fb || !lb) return 2;

    /* ---- the image ---- */
    oct_img_t fx, real;
    CHECK(oct_img_open(&fx, fb, fn) && fx.count > 10);
    CHECK(oct_img_open(&real, lb, ln) && real.count > 100);
    oct_img_t bad;
    CHECK(!oct_img_open(&bad, fb, 8) && !oct_img_open(&bad, fb, 11) && !oct_img_open(&bad, NULL, 100));
    {
        uint8_t *c = (uint8_t *)malloc(fn);
        memcpy(c, fb, fn);
        c[0] = 'X';
        CHECK(!oct_img_open(&bad, c, fn));        /* the magic */
        memcpy(c, fb, fn);
        c[4] = (uint8_t)(c[4] + 1);
        CHECK(!oct_img_open(&bad, c, fn));        /* the count no longer matches the pool offset */
        memcpy(c, fb, fn);
        CHECK(!oct_img_open(&bad, c, fn - 1) || fn - 1 > fx.pool + oct_u24(oct_rec(&fx, fx.count - 1) + 5));   /* a pool cut short */
        memcpy(c, fb, fn);
        uint8_t t[8];
        memcpy(t, c + 12, 8); memcpy(c + 12, c + 12 + 8 * (fx.count - 1), 8); memcpy(c + 12 + 8 * (fx.count - 1), t, 8);
        CHECK(!oct_img_open(&bad, c, fn));        /* records out of order */
        free(c);
    }

    /* ---- relations ---- */
    CHECK(oct_relation(0, 14) == OCT_R_MENTOR && oct_relation(14, 0) == OCT_R_STUDENT && oct_relation(9, 15) == OCT_R_ESTRANGED && oct_relation(15, 9) == OCT_R_ESTRANGED);
    CHECK(oct_relation(3, 4) == OCT_R_NEUTRAL && oct_relation(5, 5) == OCT_R_NEUTRAL && oct_relation(-1, 2) == OCT_R_NEUTRAL && oct_relation(0, 12) == OCT_R_FRIEND && oct_relation(12, 0) == OCT_R_FRIEND);
    CHECK(oct_relation(12, 14) == OCT_R_KIN && oct_relation(14, 12) == OCT_R_KIN && oct_relation(5, 13) == OCT_R_RIVAL);
    for (int i = 0; i < OCT_PAIRS; i++) {
        CHECK(oct_pairs[i].a < OPX_SIM && oct_pairs[i].b < OPX_SIM && oct_pairs[i].a != oct_pairs[i].b && oct_pairs[i].rel > OCT_R_NEUTRAL && oct_pairs[i].rel != OCT_R_STUDENT);
        for (int j = 0; j < i; j++) CHECK(!(oct_pairs[i].a == oct_pairs[j].a && oct_pairs[i].b == oct_pairs[j].b) && !(oct_pairs[i].a == oct_pairs[j].b && oct_pairs[i].b == oct_pairs[j].a));
    }
    {   /* every bot knows somebody; nobody is alone in the platoon */
        int known[OPX_SIM] = { 0 };
        for (int i = 0; i < OCT_PAIRS; i++) { known[oct_pairs[i].a]++; known[oct_pairs[i].b]++; }
        for (int b = 0; b < OPX_SIM; b++) CHECK(known[b] >= 1);
    }

    /* ---- the facts ---- */
    {
        oct_mem_t m = fresh();
        m.backstory[OPX_B_LOSS] = 5;   /* nobody */
        uint64_t f = oct_facts(&m, 1);
        CHECK(f >> OCT_F_LAST_NONE & 1u && !(f >> OCT_F_LAST_WIN & 1u) && !(f >> OCT_F_CLEARED_ANY & 1u) && !(f >> OCT_F_LOSS_REAL & 1u));
        m.backstory[OPX_B_LOSS] = 1; m.backstory[OPX_B_SERVICE] = 5; m.backstory[OPX_B_WHY] = 4;
        m.last_result = 1; m.last_side = OPX_SIDE_COVENANT; m.cleared = 1; m.global = 0x0011u; m.bot_flags[1] = 0x0005u; m.interests = OPX_I(OPX_I_SHOTGUNS);
        f = oct_facts(&m, 1);
        CHECK((f >> OCT_F_LOSS_REAL & 1u) && (f >> OCT_F_SERVICE_RING & 1u) && (f >> OCT_F_WHY_CHIEF & 1u) && !(f >> OCT_F_WHY_STORY & 1u));
        CHECK((f >> OCT_F_LAST_WIN & 1u) && (f >> OCT_F_SIDE_COVENANT & 1u) && !(f >> OCT_F_SIDE_FLOOD & 1u) && (f >> OCT_F_CLEARED_ANY & 1u));
        CHECK((f >> OCT_F_TOLD_WHO & 1u) && (f >> OCT_F_TOLD_FAMILY & 1u) && !(f >> OCT_F_TOLD_BACKSTORY & 1u));   /* this bot's flags: bits 0 and 2 */
        CHECK((f >> OCT_F_FIRST_REVIVE & 1u) && (f >> OCT_F_FIRST_TERMINUS_TRY & 1u) == 0 && (f >> OCT_F_SIM_ONLINE & 1u));   /* the global word 0x11: bits 0 and 4 -> 16 and 20 */
        CHECK(f >> OCT_F_SHARED_INTEREST & 1u);                 /* KILN likes shotguns, so does she */
        CHECK(!(oct_facts(&m, 3) >> OCT_F_TOLD_WHO & 1u));      /* another bot's flags are its own */
        m.walkin[5] = 1;
        CHECK(oct_facts(&m, 5) >> OCT_F_WALKIN & 1u);
        m.last_result = 2; m.last_side = OPX_SIDE_FORERUNNER;
        f = oct_facts(&m, 1);
        CHECK((f >> OCT_F_LAST_LOSS & 1u) && (f >> OCT_F_SIDE_FORERUNNER & 1u));
        CHECK(OCT_F_COUNT <= 64 && OCT_F_LOSS_REAL == 32 && OCT_F_FIRST_REVIVE == 16);
    }

    /* ---- the picker on the fixture ---- */
    {
        static oct_state_t st;
        static oct_mem_t m;
        m = fresh();
        char out[64];
        oct_query_t q;
        memset(&q, 0, sizeof(q));
        q.bot = 1; q.voice = -1; q.topic = OCT_T_BACKSTORY; q.rel = -1; q.other = -1;
        /* tier 0: two lines, never the same twice in a row */
        const char *prev = NULL;
        int distinct = 0;
        for (int i = 0; i < 40; i++) {
            const char *l = oct_pick(&fx, &st, &q);
            CHECK(l && !strstr(l, "ring"));
            CHECK(l != prev);
            if (prev && l != prev) distinct = 1;
            prev = l;
        }
        CHECK(distinct);
        q.tier = 2;
        const char *deep = oct_pick(&fx, &st, &q);
        CHECK(deep && strstr(deep, "ring"));                                 /* the deepest line she has earned */
        const char *again = oct_pick(&fx, &st, &q);
        CHECK(again && !strstr(again, "ring"));                              /* a lone best line gives way when it was just said */
        const char *third = oct_pick(&fx, &st, &q);
        CHECK(third && strstr(third, "ring"));
        q.tier = 4;
        memset(&st, 0, sizeof(st));
        const char *t4 = oct_pick(&fx, &st, &q);
        CHECK(t4 && strstr(t4, "ring"));                                     /* tier 4 without the fact: still the ring line */
        q.facts = 1ull << OCT_F_TOLD_BACKSTORY;
        const char *told = oct_pick(&fx, &st, &q);
        CHECK(told && strstr(told, "told you"));                             /* the fact makes the line apply, and it is more specific */
        q.facts = 0; q.tier = 1;
        CHECK(!strstr(oct_pick(&fx, &st, &q), "ring"));                      /* a tier 2 line is not available at tier 1 */
        /* voice lines stand in for a bot without its own; a walk-in has only the voice */
        memset(&q, 0, sizeof(q));
        q.bot = 10; q.voice = -1; q.topic = FFC_S_KILL; q.rel = -1; q.other = -1;
        CHECK(oct_pick(&fx, &st, &q) != NULL);                               /* TALLOW is STEADY: the voice's KILL line */
        q.bot = -1; q.voice = OPX_V_STEADY;
        CHECK(oct_pick(&fx, &st, &q) != NULL);
        q.voice = OPX_V_WIRED;
        CHECK(oct_pick(&fx, &st, &q) == NULL);                               /* no WIRED lines in the fixture */
        q.bot = 3; q.voice = -1; q.topic = OCT_T_FAMILY;
        CHECK(oct_pick(&fx, &st, &q) == NULL && !oct_any(&fx, &q));
        /* event lines through the helper: filled, and NULL when the image has none */
        CHECK(oct_event_line(&fx, &st, &m, 10, -1, FFC_S_KILL, out, sizeof(out)) && !strchr(out, '%'));
        CHECK(oct_event_line(&fx, &st, NULL, -1, OPX_V_STEADY, FFC_S_KILL, out, sizeof(out)) != NULL);
        CHECK(oct_event_line(&fx, &st, &m, 3, -1, FFC_S_V_ABANDON, out, sizeof(out)) == NULL);
        CHECK(oct_event_line(&fx, &st, &m, 10, -1, FFC_S_PLAYER_LOW, out, sizeof(out)) && strstr(out, "XYZ"));   /* %T */

        /* the romance gate: KILN never flirts; SLOE (interested in men) flirts with a man, not with a woman; the switch and the tier matter */
        m = fresh();
        m.affinity[1] = 100; m.affinity[6] = 75;
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_FLIRT, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strstr(out, "mint"));                                         /* KILN's row has flirt 0 */
        oct_reply(&fx, &st, &m, 6, &(oct_ask_t){ OCT_T_FLIRT, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "You run fast for a man, XYZ."));                 /* pm line for a male player */
        m.gender = OAF_GENDER_FEMALE;
        oct_reply(&fx, &st, &m, 6, &(oct_ask_t){ OCT_T_FLIRT, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "..."));                                          /* SLOE is not interested in women: no flirt line at all */
        m.gender = OAF_GENDER_MALE; m.romance = 0;
        oct_reply(&fx, &st, &m, 6, &(oct_ask_t){ OCT_T_FLIRT, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "..."));                                          /* the switch is off */
        m.romance = 1; m.affinity[6] = 69;
        oct_reply(&fx, &st, &m, 6, &(oct_ask_t){ OCT_T_FLIRT, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "..."));                                          /* TRUSTED is not close enough */

        /* about a bot: a line about that bot first, else the relation, else the neutral one; %B is filled */
        m = fresh();
        oct_ask_t about = { OCT_T_ABOUT_BOT, 11, -1, -1 };
        oct_reply(&fx, &st, &m, 1, &about, out, sizeof(out));
        CHECK(!strcmp(out, "Gantry and I go back a long way."));             /* KILN and GANTRY: the line about GANTRY, over the FRIEND one */
        about.other = 16;
        oct_reply(&fx, &st, &m, 1, &about, out, sizeof(out));
        CHECK(!strcmp(out, "A good man, Nails."));                           /* FRIEND */
        about.other = 10;
        oct_reply(&fx, &st, &m, 1, &about, out, sizeof(out));
        CHECK(!strcmp(out, "I barely know Tallow."));                        /* NEUTRAL */
        about.other = 20;
        oct_reply(&fx, &st, &m, 1, &about, out, sizeof(out));
        CHECK(!strcmp(out, "I barely know the sim."));

        /* the arena the question is about gates the line; the last mission's arena is the default of LAST_MISSION */
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_MAP_HISTORY, -1, -1, 0 }, out, sizeof(out));
        CHECK(!strcmp(out, "Landfall was a hard drop."));
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_MAP_HISTORY, -1, -1, 3 }, out, sizeof(out));
        CHECK(!strcmp(out, "Never saw that one."));
        m.last_result = 1; m.last_arena = 2;
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_LAST_MISSION, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "We held Kestrel Yard."));
        m.last_result = 0; m.last_arena = 0;
        /* "do you like X": the shared-interest fact is about X */
        oct_ask_t like = { OCT_T_LIKE_X, -1, OPX_I_COOKING, -1 };
        oct_reply(&fx, &st, &m, 4, &like, out, sizeof(out));
        CHECK(!strcmp(out, "Cooking? My favourite!"));                       /* SALVE likes cooking */
        like.interest = OPX_I_SNIPING;
        oct_reply(&fx, &st, &m, 4, &like, out, sizeof(out));
        CHECK(!strcmp(out, "sniping? Not really my thing."));

        /* a told topic is marked and the next answer knows */
        m = fresh();
        memset(&st, 0, sizeof(st));
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_BACKSTORY, -1, -1, -1 }, out, sizeof(out));
        CHECK((m.bot_flags[1] >> OCT_F_TOLD_BACKSTORY & 1u) && !(m.bot_flags[0] >> OCT_F_TOLD_BACKSTORY & 1u));
        m.affinity[1] = 95;
        oct_reply(&fx, &st, &m, 1, &(oct_ask_t){ OCT_T_BACKSTORY, -1, -1, -1 }, out, sizeof(out));
        CHECK(strstr(out, "told you"));

        /* a topic without lines falls back to the situation lines (thanks -> R_THANKS), the main companions to their own ffb_say */
        m = fresh();
        oct_reply(&fx, &st, &m, 10, &(oct_ask_t){ OCT_T_THANKS, -1, -1, -1 }, out, sizeof(out));
        CHECK(strcmp(out, "...") != 0);                                      /* TALLOW: the STEADY R_THANKS lines in the fixture */
        oct_reply(&fx, &st, &m, 0, &(oct_ask_t){ OCT_T_THANKS, -1, -1, -1 }, out, sizeof(out));
        CHECK(strcmp(out, "...") != 0);                                      /* REEF: her own ffb_say R_THANKS */
        oct_reply(&fx, &st, &m, 14, &(oct_ask_t){ OCT_T_FAMILY, -1, -1, -1 }, out, sizeof(out));
        CHECK(!strcmp(out, "..."));                                          /* nothing at all: the dots */

        /* the legend phrase from the backstory survives the player-name swap */
        m = fresh();
        m.backstory[OPX_B_WHY] = 4;
        oct_fill(&m, "I came for %W.", -1, -1, -1, out, sizeof(out));
        CHECK(!strcmp(out, "I came for the Chief."));
        static ffc_t c;
        ffc_init(&c, 5, 3);
        ffc_set_player(&c, "XYZ", 0);
        ffc_push(&c, 1, out);
        const char *shown = NULL;
        ffc_log_get(&c, 0, NULL, &shown);
        CHECK(shown && !strcmp(shown, "I came for the Chief."));
    }

    /* ---- the wheel ---- */
    {
        static oct_mem_t m;
        m = fresh();
        uint8_t w[32];
        int n = oct_wheel(&fx, &m, 1, w, 32);
        CHECK(n >= 3 && n <= OCT_WHEEL_MAX);
        int has_backstory = 0, has_flirt = 0, has_last = 0;
        for (int i = 0; i < n; i++) {
            CHECK(w[i] >= OCT_T_GREETING && w[i] < OCT_T_END);
            for (int j = 0; j < i; j++) CHECK(w[i] != w[j]);
            if (w[i] == OCT_T_BACKSTORY) has_backstory = i + 1;
            if (w[i] == OCT_T_FLIRT) has_flirt = 1;
            if (w[i] == OCT_T_LAST_MISSION) has_last = 1;
        }
        CHECK(has_backstory && !has_flirt && !has_last);                      /* no flirt for KILN, no last mission before one was played */
        m.bot_flags[1] |= 1u << OCT_F_TOLD_BACKSTORY;
        n = oct_wheel(&fx, &m, 1, w, 32);
        CHECK(w[n - 1] == OCT_T_BACKSTORY);                                   /* a told topic goes to the back */
        CHECK(oct_wheel(&fx, &m, 1, w, 2) == 2);                               /* the cap */
        m.affinity[6] = 80;
        n = oct_wheel(&fx, &m, 6, w, 32);
        has_flirt = 0;
        for (int i = 0; i < n; i++) if (w[i] == OCT_T_FLIRT) has_flirt = 1;
        CHECK(has_flirt);                                                     /* SLOE at CLOSE with a man: the flirt topic is offered */
        for (int t = 0; t < OCT_TOPICS; t++) CHECK(oct_topic_label[t] && strlen(oct_topic_label[t]) <= 14);
    }

    /* ---- the fill ---- */
    {
        oct_mem_t m = fresh();
        char out[64];
        m.backstory[OPX_B_HOME] = 3; m.backstory[OPX_B_JOB] = 2; m.backstory[OPX_B_SERVICE] = 5; m.backstory[OPX_B_LOSS] = 4;
        char big[128];
        oct_fill(&m, "%T from %H, %J, %S, %L; %B at %M likes %I. 100%% %z", 9, OPX_I_OLD_WAR_STORIES, 5, big, sizeof(big));
        CHECK(!strcmp(big, "XYZ from Reach, a medic's aide, the ring, a mentor; Brigand at Dead Light likes old war stories. 100% %z"));
        oct_fill(NULL, "%T %H %B %M %I", -1, -1, -1, out, sizeof(out));
        CHECK(!strcmp(out, "Spartan somewhere someone the site that"));
        oct_fill(&m, "%T and more and more", -1, -1, -1, out, 8);
        CHECK(strlen(out) == 7);
        oct_fill(&m, "%B", 20, -1, -1, out, sizeof(out));
        CHECK(!strcmp(out, "the sim"));
        oct_fill(&m, "trailing %", -1, -1, -1, out, sizeof(out));
        CHECK(!strcmp(out, "trailing %"));
    }

    /* ---- the parser ---- */
    {
        struct { const char *typed; int topic, bot, interest, arena, order; } cases[] = {
            { "hello there", OCT_T_GREETING, -1, -1, -1, 0 },
            { "how are you doing?", OCT_T_HOW_ARE_YOU, -1, -1, -1, 0 },
            { "Who are you?", OCT_T_WHO_ARE_YOU, -1, -1, -1, 0 },
            { "where are you from", OCT_T_BACKSTORY, -1, -1, -1, 0 },
            { "do you have any family", OCT_T_FAMILY, -1, -1, -1, 0 },
            { "why did you join", OCT_T_WHY_JOIN, -1, -1, -1, 0 },
            { "what's your favourite weapon", OCT_T_FAV_WEAPON, -1, -1, -1, 0 },
            { "do you drive", OCT_T_DRIVING, -1, -1, -1, 0 },
            { "what scares you", OCT_T_FEARS, -1, -1, -1, 0 },
            { "what do you do for fun", OCT_T_INTERESTS, -1, -1, -1, 0 },
            { "do you like cooking?", OCT_T_LIKE_X, -1, OPX_I_COOKING, -1, 0 },
            { "snipers", OCT_T_LIKE_X, -1, OPX_I_SNIPING, -1, 0 },
            { "do you like the shotgun", OCT_T_LIKE_X, -1, OPX_I_SHOTGUNS, -1, 0 },
            { "what do you think of Kiln", OCT_T_ABOUT_BOT, 1, -1, -1, 0 },
            { "kiln", OCT_T_ABOUT_BOT, 1, -1, -1, 0 },
            { "Ferreira-Boyd", OCT_T_ABOUT_BOT, 10, -1, -1, 0 },
            { "what about teague ng", OCT_T_ABOUT_BOT, 17, -1, -1, 0 },
            { "hey kiln and reef", OCT_T_GREETING, -1, -1, -1, 0 },
            { "tell me about the platoon", OCT_T_PLATOON, -1, -1, -1, 0 },
            { "how did the last mission go", OCT_T_LAST_MISSION, -1, -1, -1, 0 },
            { "what happened here", OCT_T_MAP_HISTORY, -1, -1, -1, 0 },
            { "tell me about landfall", OCT_T_MAP_HISTORY, -1, -1, 0, 0 },
            { "salt pan", OCT_T_MAP_HISTORY, -1, -1, 1, 0 },
            { "any tips?", OCT_T_ADVICE, -1, -1, -1, 0 },
            { "what are you good at", OCT_T_SKILL, -1, -1, -1, 0 },
            { "what do you know about me", OCT_T_YOU, -1, -1, -1, 0 },
            { "thanks", OCT_T_THANKS, -1, -1, -1, 0 },
            { "sorry about that", OCT_T_SORRY, -1, -1, -1, 0 },
            { "tell me a joke", OCT_T_JOKE, -1, -1, -1, 0 },
            { "any good music", OCT_T_MUSIC, -1, OPX_I_MUSIC, -1, 0 },
            { "good job", OCT_T_COMPLIMENT, -1, -1, -1, 0 },
            { "go out for dinner sometime", OCT_T_FLIRT, -1, -1, -1, 0 },
            { "bye", OCT_T_GOODBYE, -1, -1, -1, 0 },
            { "what can i ask you", OCT_T_HELP, -1, -1, -1, 0 },
            { "nice weather", OCT_T_SMALL_TALK, -1, -1, -1, 0 },
            { "so tired today", OCT_T_SMALL_TALK, -1, -1, -1, 0 },
            { "xyzzy plugh", OCT_T_UNKNOWN, -1, -1, -1, 0 },
            { "", OCT_T_UNKNOWN, -1, -1, -1, 0 },
            { "cover me", OCT_T_UNKNOWN, -1, -1, -1, 1 },
            { "drive", OCT_T_UNKNOWN, -1, -1, -1, 1 },
            { "get close", OCT_T_UNKNOWN, -1, -1, -1, 1 },
            { "kiln, cover me", OCT_T_ABOUT_BOT, 1, -1, -1, 1 },
        };
        for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            oct_parse_t p;
            oct_parse(cases[i].typed, &p);
            const int ok = p.topic == cases[i].topic && p.bot == cases[i].bot && p.interest == cases[i].interest && p.arena == cases[i].arena && oct_wants_order(&p) == cases[i].order;
            if (!ok) printf("  [%s] -> topic %d bot %d interest %d arena %d order %d (want %d %d %d %d %d)\n", cases[i].typed, p.topic, p.bot, p.interest, p.arena, oct_wants_order(&p),
                            cases[i].topic, cases[i].bot, cases[i].interest, cases[i].arena, cases[i].order);
            CHECK(ok);
        }
        oct_parse_t p;
        oct_parse("do you drive", &p);
        CHECK(p.order_rule >= 0 && p.order_score < p.topic_score);            /* the old DRIVE rule matches "drive" but the question is longer */
        oct_parse("thanks", &p);
        CHECK(p.order_rule >= 0 && !oct_wants_order(&p));                     /* the old thanks rule changes no order: a chat topic */
        CHECK(oct_slot_kind(OCT_T_ABOUT_BOT) == OCT_SLOT_BOT && oct_slot_kind(OCT_T_LIKE_X) == OCT_SLOT_INTEREST && oct_slot_kind(OCT_T_MAP_HISTORY) == OCT_SLOT_MISSION && oct_slot_kind(OCT_T_JOKE) == OCT_SLOT_NONE);
        /* every chat topic can be reached by some typed phrase */
        int reached[OCT_TOPICS] = { 0 };
        for (int r = 0; r < OCT_RULES; r++) reached[oct_rules[r].topic - OCT_T_GREETING] = 1;
        reached[OCT_T_UNKNOWN - OCT_T_GREETING] = reached[OCT_T_ABOUT_BOT - OCT_T_GREETING] = 1;
        for (int t = 0; t < OCT_TOPICS; t++) CHECK(reached[t]);
        for (int r = 0; r < OCT_RULES; r++) {   /* every phrase is already normalised (lower case, no apostrophes) and no phrase is in two rules */
            for (const char *s = oct_rules[r].phrases; *s; s++) CHECK((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == ' ' || *s == '|');
        }
        for (int a = 0; a < OCT_RULES; a++)
            for (int b = a + 1; b < OCT_RULES; b++) {
                char phrase[64];
                for (const char *s = oct_rules[a].phrases; *s;) {
                    size_t k = 0;
                    while (*s && *s != '|' && k + 1 < sizeof(phrase)) phrase[k++] = *s++;
                    phrase[k] = 0;
                    if (*s == '|') s++;
                    char pad[70];
                    snprintf(pad, sizeof(pad), "|%s|", phrase);
                    char other[512];
                    snprintf(other, sizeof(other), "|%s|", oct_rules[b].phrases);
                    if (strstr(other, pad)) { printf("  phrase [%s] is in rules %d and %d\n", phrase, a, b); failures++; }
                }
            }
    }

    /* ---- the real lines: every record sane, every token at its worst case inside the panel ---- */
    {
        int per_topic[OCT_ALL_TOPICS] = { 0 };
        const int name_px = word_px("MOTHBALL:") + 6;
        int widest = 0;
        for (unsigned i = 0; i < real.count; i++) {
            const uint8_t *r = oct_rec(&real, i);
            const char *text = oct_rec_text(&real, i);
            const int limit = r[1] < FFC_S_COUNT ? FFC_PANEL_W - 12 : OCT_TALK_PANEL_W - 12;   /* a mission line fits the chat panel, a TALK line the TALK page's */
            CHECK((r[0] < OAF_BOTS || (r[0] >= OCT_VOICE_BASE && r[0] < OCT_VOICE_BASE + OPX_VOICES)) && r[1] < OCT_ALL_TOPICS && r[2] <= 4);
            CHECK((r[3] & ~127u) == 0);
            if (r[3] & OCT_L_FACT) CHECK(r[4] < OCT_F_COUNT);
            if (r[3] & OCT_L_REL) CHECK(r[4] < OCT_R_COUNT);
            if (r[3] & OCT_L_TARGET) CHECK(r[4] < OPX_SIM);
            per_topic[r[1]]++;
            CHECK(text[0] && strlen(text) <= 60);
            /* the worst case of each token */
            char out[96];
            oct_mem_t m = fresh();
            for (int o = -1; o < OAF_BOTS; o++) {
                oct_fill(&m, text, o, -1, -1, out, sizeof(out));
                CHECK(strlen(out) <= FFB_LINE_MAX);
                const int px = word_px(out);
                if (px > widest) widest = px;
                CHECK(name_px + px <= limit);
                CHECK(!strchr(out, '%'));
            }
            for (int i2 = 0; i2 < OPX_INTERESTS; i2++) { oct_fill(&m, text, 0, i2, 0, out, sizeof(out)); CHECK(strlen(out) <= FFB_LINE_MAX && name_px + word_px(out) <= limit); }
            for (int a = 0; a < 8; a++) { oct_fill(&m, text, 0, 0, a, out, sizeof(out)); CHECK(strlen(out) <= FFB_LINE_MAX && name_px + word_px(out) <= limit); }
            for (int b = 0; b < OPX_BACKSTORY; b++)
                for (int o = 0; o < OPX_B_OPTIONS; o++) {
                    memset(m.backstory, 0, sizeof(m.backstory));
                    m.backstory[b] = (uint8_t)o;
                    oct_fill(&m, text, 0, 0, 0, out, sizeof(out));
                    CHECK(strlen(out) <= FFB_LINE_MAX && name_px + word_px(out) <= limit);
                }
            m = fresh();
            snprintf(m.tag, sizeof(m.tag), "%s", "WWWW");
            oct_fill(&m, text, 0, 0, 0, out, sizeof(out));
            CHECK(strlen(out) <= FFB_LINE_MAX && name_px + word_px(out) <= limit);
            /* the legend is only ever "the Chief" (or "Master Chief"): the player-name swap leaves it alone and never changes anything else of the line */
            ffc_t c;
            ffc_init(&c, 5, 3);
            ffc_set_player(&c, "XYZ", 0);
            char swapped[2 * FFC_TEXT_MAX + 8];
            oct_fill(&m, text, 0, 0, 0, out, sizeof(out));
            ffc_subst(&c, out, swapped, sizeof(swapped));
            CHECK(!strcmp(out, swapped));
        }
        printf("  real lines: %u, widest %d px of %d\n", real.count, widest, OCT_TALK_PANEL_W - 12 - name_px);
        /* the whole table of a voice that has lines: every situation has at least 4 */
        for (int v = 0; v < OPX_VOICES; v++) {
            int any = 0;
            for (unsigned i = 0; i < real.count; i++) if (oct_rec(&real, i)[0] == OCT_VOICE_BASE + v) { any = 1; break; }
            if (!any) continue;
            for (int s = 0; s < FFC_S_COUNT; s++) {
                int n = 0;
                for (unsigned i = oct_lower_bound(&real, (unsigned)(OCT_VOICE_BASE + v), (unsigned)s); i < real.count; i++) {
                    const uint8_t *r = oct_rec(&real, i);
                    if (r[0] != OCT_VOICE_BASE + v || r[1] != s) break;
                    n++;
                }
                if (n < 4) printf("  voice %d situation %d has %d lines\n", v, s, n);
                CHECK(n >= 4);
            }
        }
    }

    /* ---- every named bot can answer everything the TALK page offers (the real lines) ---- */
    {
        static oct_state_t st;
        static oct_mem_t m;
        char out[96];
        int owned = 0;
        for (unsigned i = 0; i < real.count; i++) if (oct_rec(&real, i)[0] < OPX_SIM && oct_rec(&real, i)[1] >= FFC_S_COUNT) owned = 1;
        if (owned) {
            for (int bot = 0; bot < OPX_SIM; bot++) {
                m = fresh();
                m.romance = 1; m.affinity[bot] = 100; m.last_result = 1; m.last_arena = 3; m.last_side = OPX_SIDE_COVENANT; m.interests = 0x00ffu; m.cleared = 1;
                uint8_t w[32];
                const int n = oct_wheel(&real, &m, bot, w, 32);
                static const uint8_t want[] = { OCT_T_GREETING, OCT_T_WHO_ARE_YOU, OCT_T_BACKSTORY, OCT_T_LAST_MISSION, OCT_T_ABOUT_BOT, OCT_T_LIKE_X, OCT_T_FAMILY, OCT_T_WHY_JOIN, OCT_T_SKILL,
                                                OCT_T_FEARS, OCT_T_ADVICE, OCT_T_YOU, OCT_T_MAP_HISTORY, OCT_T_PLATOON, OCT_T_MUSIC, OCT_T_JOKE, OCT_T_SMALL_TALK, OCT_T_COMPLIMENT, OCT_T_GOODBYE };
                for (unsigned k = 0; k < sizeof(want); k++) {
                    int have = 0;
                    for (int j = 0; j < n; j++) if (w[j] == want[k]) have = 1;
                    if (!have) printf("  %s has no answer for topic %d\n", opx_people[bot].callsign, want[k]);
                    CHECK(have);
                }
                int flirty = 0;
                for (int j = 0; j < n; j++) if (w[j] == OCT_T_FLIRT) flirty = 1;
                CHECK(flirty == (opx_people[bot].flirt && (opx_people[bot].interested_in & OPX_INTERESTED_M) ? 1 : 0));   /* the flirt topic is on the wheel for exactly the bots that flirt with a man (the player here) */
                /* every pair, every interest, every arena, every result: a real line, never the dots */
                for (int other = 0; other < OPX_SIM; other++) {
                    if (other == bot) continue;
                    oct_reply(&real, &st, &m, bot, &(oct_ask_t){ OCT_T_ABOUT_BOT, other, -1, -1 }, out, sizeof(out));
                    CHECK(strcmp(out, "...") != 0);
                }
                for (int in = 0; in < OPX_INTERESTS; in++) { oct_reply(&real, &st, &m, bot, &(oct_ask_t){ OCT_T_LIKE_X, -1, in, -1 }, out, sizeof(out)); CHECK(strcmp(out, "...") != 0); }
                for (int a = 0; a < 8; a++) { oct_reply(&real, &st, &m, bot, &(oct_ask_t){ OCT_T_MAP_HISTORY, -1, -1, a }, out, sizeof(out)); CHECK(strcmp(out, "...") != 0); }
                for (int res = 0; res < 3; res++)
                    for (int side = 0; side < 3; side++) {
                        m.last_result = (uint8_t)res; m.last_side = (uint8_t)side;
                        oct_reply(&real, &st, &m, bot, &(oct_ask_t){ OCT_T_LAST_MISSION, -1, -1, -1 }, out, sizeof(out));
                        CHECK(strcmp(out, "...") != 0);
                    }
                /* a stranger and a close friend both get answers; the typed topics reachable from the keyboard too */
                for (int tier_aff = 0; tier_aff <= 100; tier_aff += 25) {
                    m = fresh(); m.affinity[bot] = (uint8_t)tier_aff;
                    for (int t = OCT_T_GREETING; t < OCT_T_END; t++) {
                        if (t == OCT_T_ABOUT_BOT || t == OCT_T_LIKE_X || t == OCT_T_MAP_HISTORY || t == OCT_T_LAST_MISSION || t == OCT_T_FLIRT) continue;
                        oct_reply(&real, &st, &m, bot, &(oct_ask_t){ t, -1, -1, -1 }, out, sizeof(out));
                        if (!strcmp(out, "...") && t != OCT_T_HELP && t != OCT_T_HOW_ARE_YOU && t != OCT_T_UNKNOWN) { printf("  %s tier-aff %d topic %d: dots\n", opx_people[bot].callsign, tier_aff, t); }
                        if (t != OCT_T_HELP && t != OCT_T_HOW_ARE_YOU && t != OCT_T_UNKNOWN) CHECK(strcmp(out, "...") != 0);
                    }
                }
            }
        }
    }

    free(fb);
    free(lb);
    if (failures) { printf("outpost_chat_test: %d failures\n", failures); return 1; }
    printf("outpost_chat_test: ok\n");
    return 0;
}
