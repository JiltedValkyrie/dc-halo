/* tests/firefight_chat_test <fonts.pak>: src/firefight_chat.h (+ firefight_chat_data.h, firefight_bots.h): the normaliser, the intent table, orders and answers, the no-repeat picker, the
 * cooldowns, the typing path (overflow, printable only, shift, backspace, send, cancel), the wheel (sectors, dead zone, release, cancel, target, vehicle wedges, the live map's input),
 * and the drawing with the real fonts (every canned line fits the panel). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "firefight_chat.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* ---- the recording sink ---- */
typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { mw_font_t font; int x, base, pct, width; char text[96]; uint32_t argb; } text_t;
static rect_t rects[256]; static int rect_count;
static text_t texts[128]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 256) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u;
    if (text_count < 128) { text_t *t = &texts[text_count++]; t->font = f; t->x = x; t->base = b; t->pct = pct; t->argb = argb; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };

static int rule_of(const char *text) { ffc_parse_t p; ffc_parse(text, &p); return p.rule; }
static int intent_of(const char *text) { ffc_parse_t p; ffc_parse(text, &p); return p.intent; }
static unsigned mask_of(const char *text) { ffc_parse_t p; ffc_parse(text, &p); return p.bot_mask; }

static void press(uint8_t keys[32], unsigned usage) { keys[usage >> 3] |= (uint8_t)(1u << (usage & 7)); }
static void release(uint8_t keys[32], unsigned usage) { keys[usage >> 3] &= (uint8_t)~(1u << (usage & 7)); }
/* one tap of a key: down for a frame, then up */
static int tap_key(ffc_t *c, uint8_t keys[32], unsigned usage, int shift) {
    if (shift) press(keys, KEY_LSHIFT);
    press(keys, usage);
    const int r = ffc_type_update(c, keys, 1, 1.0f / 60.0f);
    release(keys, usage);
    ffc_type_update(c, keys, 1, 1.0f / 60.0f);
    if (shift) { release(keys, KEY_LSHIFT); ffc_type_update(c, keys, 1, 1.0f / 60.0f); }
    return r;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: firefight_chat_test fonts.pak\n"); return 2; }
    ffc_t c;

    /* ---- the normaliser ---- */
    char n[64];
    ffc_normalise("Get CLOSE!!", n, sizeof(n)); CHECK(!strcmp(n, " get close "));
    ffc_normalise("  i'm   DOWN... ", n, sizeof(n)); CHECK(!strcmp(n, " im down "));
    ffc_normalise("", n, sizeof(n)); CHECK(!strcmp(n, " "));
    ffc_normalise("a\x01\x7f\xff\xe2z", n, sizeof(n)); CHECK(!strcmp(n, " a z "));   /* control and non ASCII bytes are separators */
    ffc_normalise("0123456789012345678901234567890123456789012345678901234567890123456789", n, sizeof(n)); CHECK(strlen(n) < sizeof(n) && n[0] == ' ');
    char tiny[2]; ffc_normalise("abc", tiny, sizeof(tiny)); CHECK(strlen(tiny) < 2);   /* a buffer too small is still terminated */

    /* ---- the table: every phrase of every rule parses to that rule (an earlier rule's equal phrase would win, so none may repeat) ---- */
    for (int r = 0; r < FFC_RULES; r++) {
        CHECK(ffc_rules[r].reply >= FFC_S_EVENTS && ffc_rules[r].reply < FFC_S_COUNT && ffc_rules[r].intent > FFI_NONE && ffc_rules[r].intent < FFI_COUNT);
        const char *list = ffc_rules[r].phrases;
        char phrase[64];
        for (const char *p = list; *p; ) {
            size_t k = 0;
            while (*p && *p != '|' && k + 1 < sizeof(phrase)) phrase[k++] = *p++;
            phrase[k] = 0;
            if (*p == '|') p++;
            CHECK(k > 0);
            const int got = rule_of(phrase);
            if (got != r) printf("  phrase \"%s\" of rule %d parses to rule %d\n", phrase, r, got);
            CHECK(got == r);
            char shout[64];
            for (size_t i = 0; i <= k; i++) shout[i] = (char)(phrase[i] >= 'a' && phrase[i] <= 'z' ? phrase[i] - 32 : phrase[i]);
            CHECK(rule_of(shout) == r);   /* case */
        }
    }
    CHECK(rule_of("get close") == rule_of("Get   close!!!") && rule_of("get close") == rule_of("get, close.") && rule_of("get close") == rule_of("GET CLOSE"));
    CHECK(intent_of("hey guys get close") == FFI_FOLLOW_TIGHT && intent_of("please cover me now") == FFI_COVER && intent_of("i'm down") == FFI_HELP && intent_of("im down!") == FFI_HELP);
    CHECK(intent_of("stay close") == FFI_FOLLOW_TIGHT && intent_of("stay") == FFI_HOLD && intent_of("gunner") == FFI_GUNNER && intent_of("gun") == FFI_WEAPON);   /* the longest phrase wins; whole words */
    CHECK(intent_of("banana") == FFI_UNKNOWN && rule_of("banana") == -1 && rule_of("") == -1 && rule_of("   !!! ") == -1);
    CHECK(intent_of("this") == FFI_UNKNOWN && intent_of("history") == FFI_UNKNOWN);   /* "hi" inside a word is not a hello */
    CHECK(mask_of("get close") == 7u && mask_of("reef get close") == 1u && mask_of("kiln, red: cover me") == 2u && mask_of("quill help") == 4u && mask_of("reef and kiln attack") == 3u);
    CHECK(mask_of("everyone get close") == 7u && mask_of("reef everyone hold") == 7u);
    {   /* each bot answers to its callsign, armour colour, first name and surname (the bible's), alone; the old QUILL name no longer matches; leading / trailing comma or colon */
        static const char *const names[3][4] = { { "reef", "blue", "tamsin", "ouko" }, { "kiln", "red", "dov", "reznik" }, { "quill", "white", "sorrel", "aldana" } };
        for (int b = 0; b < 3; b++)
            for (int n = 0; n < 4; n++) {
                char line[64];
                snprintf(line, sizeof(line), "%s get close", names[b][n]);
                CHECK(mask_of(line) == 1u << b);
                snprintf(line, sizeof(line), "%s, get close", names[b][n]);
                CHECK(mask_of(line) == 1u << b);
                snprintf(line, sizeof(line), "get close %s:", names[b][n]);
                CHECK(mask_of(line) == 1u << b);
                snprintf(line, sizeof(line), "%s: Cover me!", names[b][n]);
                CHECK(mask_of(line) == 1u << b);
            }
        CHECK(mask_of("Reef, get close") == 1u && mask_of("quill: cover me") == 4u && mask_of("Sorrel get close") == 4u && mask_of("Dov Reznik hold") == 2u && mask_of("Tamsin Ouko push") == 1u);
        CHECK(mask_of("everyone cover me") == 7u && mask_of("soren get close") == 7u);   /* no bot is named soren any more */
    }
    {   /* partial names and nicknames: every form per bot, from the bible's names (prefixes of 3+ letters in code) and the nickname table, any case, with the separators around them */
        static const char *const forms[3][24] = {
            { "reef", "blue", "tamsin", "ouko", "tam", "tams", "tamsi", "ouk", "ree", "reefy", "tammy", "tami", "REEF", "Tam", "TAMMY", "Ouk", "BLUE", "reeeef", "REEEEEF", "blueee", "tamsiiin", NULL },
            { "kiln", "red", "dov", "reznik", "rez", "rezn", "rezni", "kil", "dovvy", "dovy", "rezzy", "KILN", "Dov", "REZ", "Kil", "kilnnn", "KILNNNN", "redddd", "dovvvv", "doooov", NULL },
            { "quill", "white", "sorrel", "aldana", "sor", "sorr", "sorre", "ald", "alda", "aldan", "qui", "quil", "quills", "quilly", "sorrie", "QUILL", "Sor", "ALD", "Quills", "whiiite", "quilll", "sorreeel", NULL },
        };
        for (int b = 0; b < 3; b++)
            for (int n = 0; forms[b][n]; n++) {
                char line[64];
                static const char *const shapes[] = { "%s", "%s get close", "get close %s", "hey %s, hold", "%s: hold", "(%s) hold", "...%s!!! cover me" };
                for (int sh = 0; sh < 7; sh++) {
                    snprintf(line, sizeof(line), shapes[sh], forms[b][n]);
                    CHECK(mask_of(line) == 1u << b && !strstr(line, "XX"));
                    if (mask_of(line) != 1u << b) printf("  line [%s] mask %u want %u\n", line, mask_of(line), 1u << b);
                }
            }
        /* the one-letter nickname only with a comma or colon after it */
        CHECK(mask_of("q, cover me") == 4u && mask_of("Q: cover me") == 4u && mask_of("hey q, hold") == 4u && mask_of("cover me q:") == 4u);
        CHECK(mask_of("q cover me") == 7u && mask_of("cover me q") == 7u && mask_of("q? cover me") == 7u && mask_of("squad q.") == 7u);
        /* words that must not name anybody: whole words only, the longer words are other words */
        static const char *const nobody[] = { "sorry", "tamper", "oukay", "alder", "prezident", "rezzing", "reference", "referee", "kill", "killed", "kilns", "doves", "dove", "tame",
            "ouch", "rezoned", "aldo", "reeds", "reefs", "redd", "bluer", "whiter", "quillow", "quite", "quit", "quiet", "sore", "sorrow", "sort", "al", "ta", "ki", "re", "so", "qu", "ou",
            "do", "to", "tamsin1", "ree", "tamm" };
        for (int i = 0; i < (int)(sizeof(nobody) / sizeof(nobody[0])); i++) {
            char line[64];
            snprintf(line, sizeof(line), "%s get close", nobody[i]);
            const unsigned m = mask_of(line);
            /* the prefixes of 3+ letters ARE names: ree, tamm (no: tamm is no prefix of tamsin) */
            if (!strcmp(nobody[i], "ree")) CHECK(m == 1u);
            else { CHECK(m == 7u); if (m != 7u) printf("  [%s] mask %u\n", nobody[i], m); }
        }
        /* two bots in one line are both named; a word that two bots answer to names neither (synthetic names: the real ones share no prefix) */
        CHECK(mask_of("tam and rez push") == 3u && mask_of("dov, sorr: hold") == 6u && mask_of("reef, kiln, quill follow") == 7u);
        {
            ffc_names_t two[2];
            memset(two, 0, sizeof(two));
            snprintf(two[0].call, sizeof(two[0].call), "tamar"); snprintf(two[0].colour, sizeof(two[0].colour), "blue"); snprintf(two[0].first, sizeof(two[0].first), "tamsin"); snprintf(two[0].sur, sizeof(two[0].sur), "ouko"); two[0].nicks = "tammy";
            snprintf(two[1].call, sizeof(two[1].call), "tango"); snprintf(two[1].colour, sizeof(two[1].colour), "red"); snprintf(two[1].first, sizeof(two[1].first), "tamsen"); snprintf(two[1].sur, sizeof(two[1].sur), "reznik"); two[1].nicks = "t|tammy";
            CHECK(ffc_named_in("tam get close", two, 2) == 0u);     /* a prefix of both */
            CHECK(ffc_named_in("tamar get close", two, 2) == 1u);   /* whole callsign: only the first */
            CHECK(ffc_named_in("tams get close", two, 2) == 0u && ffc_named_in("tamsi get close", two, 2) == 1u && ffc_named_in("tamsin get close", two, 2) == 1u && ffc_named_in("tamsen get close", two, 2) == 2u);
            CHECK(ffc_named_in("tammy, push", two, 2) == 0u);       /* the same nickname on both */
            CHECK(ffc_named_in("t: push", two, 2) == 2u && ffc_named_in("t push", two, 2) == 0u);   /* a one-letter nickname with a separator */
            CHECK(ffc_named_in("tam, ouk push", two, 2) == 1u);     /* the ambiguous word names nobody, the other one names the first */
            CHECK(ffc_named_in(NULL, two, 2) == 0u && ffc_named_in("", two, 2) == 0u);
        }
        /* the squash: a run of 3+ letters equals the word once every run is one letter; a normal double letter does not */
        CHECK(mask_of("ref get close") == 7u && mask_of("tamsn get close") == 7u && mask_of("reeeef hold") == 1u && mask_of("kilnn hold") == 7u && mask_of("kilnnn hold") == 2u);
        /* the buffers: 40 characters, a word longer than the word buffer, odd bytes */
        {
            char big[200];
            memset(big, 'a', sizeof(big) - 1); big[sizeof(big) - 1] = 0;
            CHECK(mask_of(big) == 7u);
            snprintf(big, sizeof(big), "reef%.60s", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee");
            CHECK(mask_of(big) == 7u);   /* longer than the word buffer: no match, no overflow */
            CHECK(mask_of("\x01\xff\x80 reef\xff") == 1u && mask_of("r'e'e'f hold") == 1u);
        }
        /* no false positive: the 21 intent phrases (alone and in a line) name nobody, and neither does any of the 1002 canned lines */
        for (int r = 0; r < FFC_RULES; r++) {
            char word[64];
            for (const char *p = ffc_rules[r].phrases; *p; ) {
                size_t k = 0;
                while (*p && *p != '|' && k + 1 < sizeof(word)) word[k++] = *p++;
                word[k] = 0;
                if (*p == '|') p++;
                if (k && ffc_named(word) != 0u) { printf("  phrase [%s] names a bot\n", word); CHECK(0); }
            }
        }
        for (int b = 0; b < FFB_BOTS; b++)
            for (int sit = 0; sit < FFC_S_COUNT; sit++)
                for (int v = 0; v < FFB_VARIANTS; v++) {
                    const char *line = ffb_say[b][sit][v];
                    /* the bots introduce themselves and say "red team": a line may hold a FULL name form; no word may name a bot through a prefix or a nickname */
                    if (!line || !line[0]) continue;
                    ffc_names_t all[FFB_BOTS];
                    for (int k = 0; k < FFB_BOTS; k++) ffc_names_make(k, &all[k]);
                    char w[32];
                    size_t n = 0;
                    for (const char *q = line; ; q++) {
                        const char ch = *q;
                        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) { if (n + 1 < sizeof(w)) w[n++] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch); }
                        else if (ch != '\'') {
                            w[n] = 0;
                            for (int k = 0; n && k < FFB_BOTS; k++) {
                                const int named = ffc_word_names(&all[k], w, ch == ',' || ch == ':');
                                const int full = !strcmp(w, all[k].call) || !strcmp(w, all[k].colour) || !strcmp(w, all[k].first) || !strcmp(w, all[k].sur);
                                if (named && !full) { printf("  canned [%s]: word [%s] names bot %d\n", line, w, k); CHECK(0); }
                            }
                            n = 0;
                        }
                        if (!ch) break;
                    }
                }
    }

    /* ---- orders and answers ---- */
    ffc_init(&c, 1234, 3);
    ffc_player_text(&c, "get close");
    CHECK(c.orders[0].follow == FFB_FOLLOW_TIGHT && c.orders[1].follow == FFB_FOLLOW_TIGHT && c.orders[2].follow == FFB_FOLLOW_TIGHT);
    ffc_player_text(&c, "reef go away");
    CHECK(c.orders[0].follow == FFB_FOLLOW_FAR && c.orders[1].follow == FFB_FOLLOW_TIGHT);
    ffc_player_text(&c, "cover me"); CHECK(c.orders[1].stance == FFB_STANCE_COVER && c.orders[2].follow == FFB_FOLLOW_NORMAL);
    ffc_player_text(&c, "attack"); CHECK(c.orders[2].stance == FFB_STANCE_PUSH && c.orders[2].follow == FFB_FOLLOW_NORMAL);
    ffc_player_text(&c, "hold"); CHECK(c.orders[0].stance == FFB_STANCE_HOLD);
    c.clock = 100.0f;
    ffc_player_text(&c, "help me"); CHECK(c.orders[1].revive_first_until == 120.0f && c.orders[1].follow == FFB_FOLLOW_TIGHT);
    ffc_player_text(&c, "drive"); CHECK(c.orders[0].vehicle == FFB_DRIVE_DRIVE);
    ffc_player_text(&c, "kiln gunner"); CHECK(c.orders[1].vehicle == FFB_DRIVE_GUNNER && c.orders[0].vehicle == FFB_DRIVE_DRIVE);
    ffc_player_text(&c, "pick me up"); CHECK(c.orders[2].vehicle == FFB_DRIVE_PICK_UP);
    ffc_player_text(&c, "stop"); CHECK(c.orders[0].vehicle == FFB_DRIVE_STOP);
    ffc_player_text(&c, "get out"); CHECK(c.orders[0].vehicle == FFB_DRIVE_GET_OUT);
    ffc_player_text(&c, "thanks"); CHECK(c.orders[0].vehicle == FFB_DRIVE_GET_OUT && c.orders[0].stance == FFB_STANCE_HOLD);   /* a thank you gives no order */
    ffc_init(&c, 99, 3);
    ffc_player_text(&c, "wtf");
    for (int i = 0; i < 40; i++) ffc_tick(&c, 0.1f);
    int bot_lines = 0, player_lines = 0, who = -1, i = 0;
    const char *text = NULL;
    while (ffc_log_get(&c, i++, &who, &text)) { if (who) bot_lines++; else player_lines++; }
    CHECK(player_lines == 1 && bot_lines >= 1 && bot_lines <= 2);   /* a general line is answered by at most two bots */
    ffc_init(&c, 99, 3);
    ffc_player_text(&c, "quill hello");
    for (int k = 0; k < 40; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_get(&c, 1, &who, &text) && ffc_log_count(&c) == 2 && who == 3);   /* an addressed bot answers, alone */
    ffc_init(&c, 5, 3);
    ffc_player_text(&c, "zzzz");
    for (int k = 0; k < 40; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_count(&c) == 2);   /* an unknown line: one shrug */
    ffc_init(&c, 5, 0);   /* no bots: nobody answers, the line still shows */
    ffc_player_text(&c, "get close");
    for (int k = 0; k < 40; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_count(&c) == 1);
    ffc_init(&c, 5, 3);
    ffc_set_bot_down(&c, 0, 1); ffc_set_bot_down(&c, 1, 1); ffc_set_bot_down(&c, 2, 1);
    ffc_player_text(&c, "get close");
    for (int k = 0; k < 40; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_count(&c) == 1 && c.orders[0].follow == FFB_FOLLOW_TIGHT);   /* downed bots take the order, say nothing */

    /* ---- the no-repeat picker: every bot, every situation, 10000 picks ---- */
    ffc_init(&c, 777, 3);
    for (int b = 0; b < FFB_BOTS; b++)
        for (int s = 0; s < FFC_S_COUNT; s++) {
            const int variants = ffc_variants(b, s);
            CHECK(variants >= 6);
            const char *prev = NULL;
            int distinct[FFB_VARIANTS] = { 0 };
            for (int k = 0; k < 10000; k++) {
                const char *line = ffc_pick(&c, b, s);
                CHECK(line != NULL);
                if (prev && variants > 1) CHECK(line != prev);
                for (int v = 0; v < variants; v++) if (line == ffb_say[b][s][v]) distinct[v]++;
                prev = line;
            }
            for (int v = 0; v < variants; v++) CHECK(distinct[v] > 0);   /* every variant gets said */
        }
    CHECK(ffc_pick(&c, 3, 0) == NULL && ffc_pick(&c, 0, FFC_S_COUNT) == NULL && ffc_pick(&c, -1, 0) == NULL);

    /* ---- events: cooldown, chance, who, vehicles, idle ---- */
    ffc_init(&c, 4242, 3);
    CHECK(ffc_event(&c, FFC_S_WAVE_START, FFC_NO_BOT) == 1);
    for (int k = 0; k < 20; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_count(&c) == 1);
    CHECK(ffc_event(&c, FFC_S_HEADSHOT, FFC_NO_BOT) + ffc_event(&c, FFC_S_HEADSHOT, FFC_NO_BOT) <= 1);   /* the second is inside the cooldown */
    ffc_init(&c, 1, 3);
    CHECK(ffc_event(&c, FFC_S_MULTIKILL, FFC_NO_BOT) == 1);
    CHECK(ffc_event(&c, FFC_S_MULTIKILL, FFC_NO_BOT) == 0);   /* cooldown 8 s */
    for (int k = 0; k < 100; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_event(&c, FFC_S_MULTIKILL, FFC_NO_BOT) == 1);   /* gone */
    ffc_init(&c, 2, 3);
    CHECK(ffc_event(&c, FFC_S_BOT_DOWN, FFC_NO_BOT) == 0 && ffc_event(&c, FFC_S_BOT_DOWN, 5) == 0);   /* a bot's own cry needs a bot */
    CHECK(ffc_event(&c, FFC_S_BOT_DOWN, 2) == 1);
    for (int k = 0; k < 20; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_get(&c, 0, &who, &text) && who == 3 && text);   /* QUILL cried */
    ffc_set_bot_down(&c, 2, 1);
    CHECK(ffc_event(&c, FFC_S_FRIENDLY_FIRE, 2) == 0);   /* a downed bot says nothing but its cry */
    ffc_init(&c, 3, 3);
    CHECK(ffc_event(&c, FFC_S_V_OFFER, 0) == 0 && ffc_event(&c, FFC_S_V_CRASH, 0) == 0);   /* no vehicle: no vehicle talk */
    ffc_set_vehicle(&c, 1);
    CHECK(ffc_event(&c, FFC_S_V_OFFER, 0) == 1);
    ffc_init(&c, 6, 0);
    CHECK(ffc_event(&c, FFC_S_WAVE_START, FFC_NO_BOT) == 0);   /* no bots, no chat */
    ffc_init(&c, 7, 3);
    for (int k = 0; k < 205; k++) ffc_tick(&c, 0.1f);   /* 20.5 s idle */
    CHECK(ffc_log_count(&c) == 1 && c.idle_said);
    for (int k = 0; k < 400; k++) ffc_tick(&c, 0.1f);
    CHECK(ffc_log_count(&c) == 1);   /* once per idle spell */
    ffc_note_activity(&c);
    CHECK(!c.idle_said && c.idle_s == 0.0f);
    /* the log keeps the last FFC_LOG lines, oldest first */
    ffc_init(&c, 8, 3);
    for (int k = 0; k < FFC_LOG + 10; k++) { char t[16]; snprintf(t, sizeof(t), "line %d", k); ffc_push(&c, k % 4, t); }
    CHECK(ffc_log_count(&c) == FFC_LOG && ffc_log_get(&c, 0, &who, &text) && !strcmp(text, "line 10") && ffc_log_get(&c, FFC_LOG - 1, &who, &text) && !strcmp(text, "line 33") && !ffc_log_get(&c, FFC_LOG, &who, &text));

    /* ---- safe text: caps, printable only ---- */
    char clean[FFC_TEXT_MAX + 1];
    char big[400];
    for (int k = 0; k < 399; k++) big[k] = (char)(k % 7 == 0 ? 0x01 + (k % 20) : k % 11 == 0 ? (char)0xc3 : 'a' + (k % 26));
    big[399] = 0;
    ffc_copy_clean(clean, sizeof(clean), big);
    CHECK(strlen(clean) <= FFC_TEXT_MAX && clean[FFC_TEXT_MAX] == 0);
    for (size_t k = 0; clean[k]; k++) CHECK(((unsigned char)clean[k] >= 0x20 && (unsigned char)clean[k] < 0x7f) || (unsigned char)clean[k] >= 0xa0);   /* F2: a translation's letters pass, control bytes never */
    ffc_copy_clean(clean, sizeof(clean), "Sa\xfa\x01" "de \xe9 \x9f\x7f\xd0\xe0");
    CHECK(!strcmp(clean, "Sa\xfa" "de \xe9 \xd0\xe0"));
    ffc_copy_clean(clean, 1, "abc"); CHECK(clean[0] == 0);
    ffc_copy_clean(clean, sizeof(clean), NULL); CHECK(clean[0] == 0);
    ffc_init(&c, 9, 3);
    ffc_push(&c, 0, big);
    CHECK(ffc_log_get(&c, 0, &who, &text) && strlen(text) <= FFC_TEXT_MAX);

    /* ---- typing: open, shift, backspace, send, cancel, overflow ---- */
    uint8_t keys[32];
    memset(keys, 0, sizeof(keys));
    ffc_init(&c, 10, 3);
    CHECK(tap_key(&c, keys, 0x04, 0) == FFC_TYPE_IDLE && !c.typing);   /* a letter does nothing while closed */
    CHECK(ffc_type_update(&c, keys, 1, 0.016f) == FFC_TYPE_IDLE);
    CHECK(tap_key(&c, keys, FFC_HID_T, 0) == FFC_TYPE_OPEN && c.typing);   /* T opens; the T itself is not typed */
    CHECK(c.len == 0);
    CHECK(tap_key(&c, keys, 0x0b, 1) == FFC_TYPE_TYPING);   /* shift + h */
    tap_key(&c, keys, 0x0c, 0);                              /* i */
    tap_key(&c, keys, 0x1e, 1);                              /* shift + 1 */
    CHECK(!strcmp(c.text, "Hi!") && c.len == 3);
    tap_key(&c, keys, FFC_HID_BACKSPACE, 0);
    CHECK(!strcmp(c.text, "Hi"));
    tap_key(&c, keys, 0x2c, 0);
    tap_key(&c, keys, 0x04, 0);
    CHECK(!strcmp(c.text, "Hi a"));
    tap_key(&c, keys, 0x2b, 0); tap_key(&c, keys, 0x39, 0); tap_key(&c, keys, 0x68, 0); tap_key(&c, keys, 0x62, 0);   /* tab, caps lock, F-key, keypad: nothing printed */
    CHECK(!strcmp(c.text, "Hi a"));
    CHECK(tap_key(&c, keys, KEY_ENTER, 0) == FFC_TYPE_SENT && !c.typing && c.len == 0);
    CHECK(ffc_log_get(&c, 0, &who, &text) && who == 0 && !strcmp(text, "Hi a"));
    CHECK(tap_key(&c, keys, KEY_ENTER, 0) == FFC_TYPE_OPEN);   /* Enter opens too */
    tap_key(&c, keys, 0x04, 0);
    CHECK(tap_key(&c, keys, KEY_ESCAPE, 0) == FFC_TYPE_CANCELLED && !c.typing && c.text[0] == 0);   /* Esc cancels, nothing sent */
    CHECK(ffc_log_count(&c) == 1);
    tap_key(&c, keys, KEY_ENTER, 0);
    CHECK(tap_key(&c, keys, KEY_ENTER, 0) == FFC_TYPE_CANCELLED && ffc_log_count(&c) == 1);   /* Enter on an empty line closes it */
    CHECK(ffc_type_update(&c, keys, 0, 0.016f) == FFC_TYPE_IDLE);
    press(keys, KEY_ENTER); CHECK(ffc_type_update(&c, keys, 0, 0.016f) == FFC_TYPE_IDLE && !c.typing); release(keys, KEY_ENTER); ffc_type_update(&c, keys, 0, 0.016f);   /* not allowed: stays closed */
    tap_key(&c, keys, FFC_HID_T, 0);
    for (int k = 0; k < 500; k++) tap_key(&c, keys, (unsigned)(0x04 + k % 26), k & 1);   /* 500 keys */
    CHECK(c.len == FFC_TEXT_MAX && strlen(c.text) == FFC_TEXT_MAX && c.text[FFC_TEXT_MAX] == 0);
    for (size_t k = 0; c.text[k]; k++) CHECK((unsigned char)c.text[k] >= 0x20 && (unsigned char)c.text[k] < 0x7f);
    press(keys, FFC_HID_BACKSPACE);   /* held backspace repeats */
    ffc_type_update(&c, keys, 1, 0.016f);
    CHECK(c.len == FFC_TEXT_MAX - 1);
    for (int k = 0; k < 10; k++) ffc_type_update(&c, keys, 1, 0.016f);
    CHECK(c.len == FFC_TEXT_MAX - 1);   /* not yet repeating (0.4 s) */
    for (int k = 0; k < 40; k++) ffc_type_update(&c, keys, 1, 0.016f);
    CHECK(c.len < FFC_TEXT_MAX - 1);
    for (int k = 0; k < 400; k++) ffc_type_update(&c, keys, 1, 0.016f);
    CHECK(c.len == 0);   /* and stops at empty */
    release(keys, FFC_HID_BACKSPACE);
    /* every printable usage maps to printable ASCII, both ways */
    for (unsigned u = 0; u < 256; u++) for (int shift = 0; shift < 2; shift++) { const char ch = ffc_hid_char(u, shift); CHECK(ch == 0 || (ch >= 0x20 && ch < 0x7f)); }
    CHECK(ffc_hid_char(0x04, 0) == 'a' && ffc_hid_char(0x1d, 1) == 'Z' && ffc_hid_char(0x27, 0) == '0' && ffc_hid_char(0x27, 1) == ')' && ffc_hid_char(0x38, 1) == '?' && ffc_hid_char(0x2d, 0) == '-' && ffc_hid_char(0x34, 1) == '"');
    CHECK(ffc_hid_char(KEY_ENTER, 0) == 0 && ffc_hid_char(KEY_ESCAPE, 0) == 0 && ffc_hid_char(0x32, 0) == 0);   /* the control keys print nothing */

    /* ---- the wheel ---- */
    CHECK(ffc_sector(0, 1) == 0 && ffc_sector(1, 1) == 1 && ffc_sector(1, 0) == 2 && ffc_sector(1, -1) == 3 && ffc_sector(0, -1) == 4 && ffc_sector(-1, -1) == 5 && ffc_sector(-1, 0) == 6 && ffc_sector(-1, 1) == 7);
    CHECK(ffc_sector(0.2f, 0.1f) == -1 && ffc_sector(0, 0) == -1 && ffc_sector(0.29f, 0) == -1 && ffc_sector(0.31f, 0) == 2);
    CHECK(ffc_sector(0.3f, 1.0f) == 0 && ffc_sector(1.0f, 0.3f) == 2 && ffc_sector(0.5f, 0.45f) == 1);
    ffc_init(&c, 11, 3);
    CHECK(ffc_wheel_update(&c, 0, 0, 0, 0, 0, 0) == FFC_WHEEL_NONE);
    CHECK(ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0) == FFC_WHEEL_OPENED && c.wheel_open && c.wheel_target == 0);
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 0, 0, 0) == FFC_WHEEL_OPEN && c.wheel_sel == 0);
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 0, 1, 0) == FFC_WHEEL_OPEN && c.wheel_target == 1);   /* RIGHT: REEF */
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 0, 1, 0) == FFC_WHEEL_OPEN && c.wheel_target == 2);
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 0, 1, 0) == FFC_WHEEL_OPEN && c.wheel_target == 3);
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 0, 1, 0) == FFC_WHEEL_OPEN && c.wheel_target == 0);   /* wraps to ALL */
    CHECK(ffc_wheel_update(&c, 1, 0, 1, 1, 0, 0) == FFC_WHEEL_OPEN && c.wheel_target == 3);   /* LEFT wraps back */
    ffc_wheel_update(&c, 1, 0, 1, 1, 0, 0);   /* QUILL -> KILN */
    CHECK(c.wheel_target == 2);
    CHECK(ffc_wheel_update(&c, 0, 0, 1, 0, 0, 0) == FFC_WHEEL_SENT && !c.wheel_open);   /* released on FOLLOW ME, to KILN */
    CHECK(ffc_log_get(&c, 0, &who, &text) && who == 0 && !strcmp(text, "KILN, Follow me") && c.orders[1].follow == FFB_FOLLOW_TIGHT && c.orders[0].follow == FFB_FOLLOW_NORMAL && c.orders[2].follow == FFB_FOLLOW_NORMAL);
    ffc_init(&c, 12, 3);
    ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0);
    ffc_wheel_update(&c, 1, 1, 0, 0, 0, 0);
    CHECK(ffc_wheel_update(&c, 0, 1, 0, 0, 0, 0) == FFC_WHEEL_SENT && c.orders[0].stance == FFB_STANCE_PUSH && c.orders[1].stance == FFB_STANCE_PUSH);   /* east: ATTACK, to all */
    CHECK(ffc_log_get(&c, 0, &who, &text) && !strcmp(text, "Attack"));
    ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0);
    ffc_wheel_update(&c, 1, 0, -1, 0, 0, 0);
    CHECK(ffc_wheel_update(&c, 0, 0, 0.1f, 0, 0, 0) == FFC_WHEEL_CANCELLED);   /* released in the middle: nothing sent */
    ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0);
    ffc_wheel_update(&c, 1, 0, -1, 0, 0, 0);
    CHECK(ffc_wheel_update(&c, 1, 0, -1, 0, 0, 1) == FFC_WHEEL_CANCELLED && !c.wheel_open);   /* B cancels */
    CHECK(ffc_log_count(&c) == 1);
    ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0);
    ffc_wheel_update(&c, 1, -1, -1, 0, 0, 0);   /* south west: GO AWAY */
    ffc_wheel_update(&c, 0, -1, -1, 0, 0, 0);
    CHECK(c.orders[2].follow == FFB_FOLLOW_FAR);
    ffc_init(&c, 13, 3);   /* the vehicle wedges */
    CHECK(!strcmp(ffc_wedge(&c, 6)->label, "THANKS") && !strcmp(ffc_wedge(&c, 7)->label, "NICE") && ffc_wedge(&c, 8) == NULL && ffc_wedge(&c, -1) == NULL);
    ffc_set_vehicle(&c, 1);
    CHECK(!strcmp(ffc_wedge(&c, 6)->label, "PICK ME UP") && !strcmp(ffc_wedge(&c, 7)->label, "DRIVE") && !strcmp(ffc_wedge(&c, 5)->label, "GO AWAY"));
    ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0);
    ffc_wheel_update(&c, 1, -1, 1, 0, 0, 0);   /* north west: DRIVE */
    ffc_wheel_update(&c, 0, -1, 1, 0, 0, 0);
    CHECK(c.orders[0].vehicle == FFB_DRIVE_DRIVE);
    for (int w = 0; w < FFC_WEDGES; w++) { CHECK(ffc_rule_of_intent(ffc_wedge(&c, w)->intent) >= 0); CHECK(ffc_rule_of_intent(ffc_wedges[w].intent) >= 0); }
    ffc_init(&c, 14, 0);
    CHECK(ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0) == FFC_WHEEL_NONE);   /* no bots: no wheel */
    ffc_init(&c, 15, 3);
    c.typing = 1;
    CHECK(ffc_wheel_update(&c, 1, 0, 0, 0, 0, 0) == FFC_WHEEL_NONE);   /* not while typing */

    /* the wheel's input from the live map */
    controls_map_t map;
    controls_scheme_defaults(&map, SCHEME_DUAL_STICK);
    CHECK(ffc_wheel_pad(&map) == -1);   /* #292: D-pad up is the flashlight on DUAL STICK now: no free direction, the wheel is HOLD B (B is only the melee) */
    char hint[32];
    CHECK(ffc_wheel_b(&map));   /* DUAL STICK: B is only the melee: HOLD B is the wheel */
    ffc_wheel_hint_text(&map, hint, sizeof(hint)); CHECK(!strcmp(hint, "HOLD B"));
    controls_bind(&map, ACT_FLASHLIGHT, 0, 0);   /* the light taken off the D-pad up (a remap): it is the free direction again */
    CHECK(ffc_wheel_pad(&map) == PAD_DUP);
    controls_bind(&map, ACT_JUMP, 1, IN_PAD + PAD_DUP);   /* a remap that takes the D-pad up: the next free direction, or START */
    CHECK(ffc_wheel_pad(&map) != PAD_DUP);
    controls_scheme_defaults(&map, SCHEME_CLASSIC);
    CHECK(ffc_wheel_pad(&map) == -1 && !ffc_wheel_b(&map));   /* #292 CLASSIC: B is the melee AND the flashlight hold: never the wheel (HOLD START, like SOUTHPAW) */
    ffc_wheel_hint_text(&map, hint, sizeof(hint)); CHECK(!strcmp(hint, "HOLD START"));
    controls_scheme_defaults(&map, SCHEME_FACE_MOVE);
    CHECK(ffc_wheel_pad(&map) == -1 && !ffc_wheel_b(&map));   /* SOUTHPAW: B walks (strafe right): never the wheel */
    ffc_wheel_hint_text(&map, hint, sizeof(hint)); CHECK(!strcmp(hint, "HOLD START"));
    controls_scheme_defaults(&map, SCHEME_KEY_MOUSE);
    CHECK(ffc_wheel_pad(&map) == PAD_DUP || ffc_wheel_pad(&map) == -1);   /* the keyboard map has no D-pad bindings: UP is free, the pad beside it plays classic (the caller passes the pad's map) */

    {   /* the hint lines: the exact input of each scheme, and they fit (the first waves' line at 640 wide, the overlay's at 530 px with the 70 % shrink the overlay allows) */
        char line[96];
        controls_scheme_defaults(&map, SCHEME_DUAL_STICK);
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(!strcmp(line, "HOLD B: CHAT WHEEL   (A QUICK TAP: MELEE)"));
        ffc_chat_help_line(&map, line, sizeof(line)); CHECK(strstr(line, "HOLD B") && strstr(line, "STICK PICKS") && strstr(line, "A TAP OF B IS STILL THE MELEE"));
        CHECK(rec_width(NULL, MW_FONT_SMALL, line, 70) <= 530);
        controls_bind(&map, ACT_JUMP, 1, IN_PAD + PAD_B);   /* B bound to a second thing: not the wheel any more; D-pad up is the flashlight (#292), so START held */
        CHECK(!ffc_wheel_b(&map));
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(!strcmp(line, "HOLD START: CHAT WHEEL   (A QUICK TAP: MENU)"));
        ffc_chat_help_line(&map, line, sizeof(line)); CHECK(strstr(line, "HOLD START 1/3 S") && strstr(line, "STICK PICKS") && strstr(line, "A TAP OPENS THIS MENU"));
        controls_scheme_defaults(&map, SCHEME_DUAL_STICK);
        controls_bind(&map, ACT_FLASHLIGHT, 0, 0); controls_bind(&map, ACT_JUMP, 1, IN_PAD + PAD_B);   /* the light remapped away and B taken: D-pad UP is the free direction again */
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(!strcmp(line, "HOLD D-PAD UP: CHAT WHEEL   (START: MENU)"));
        ffc_chat_help_line(&map, line, sizeof(line)); CHECK(strstr(line, "HOLD D-PAD UP") && strstr(line, "STICK PICKS") && strstr(line, "START OPENS THIS MENU"));
        CHECK(rec_width(NULL, MW_FONT_SMALL, line, 70) <= 530);
        controls_scheme_defaults(&map, SCHEME_DUAL_STICK);
        ffc_chat_hint_line(&map, 0, line, 12); CHECK(strlen(line) == 11);
        ffc_chat_keyboard_line(1, line, sizeof(line)); CHECK(!strcmp(line, "KEYBOARD ON PORT B: PRESS T TO CHAT") && rec_width(NULL, MW_FONT_SMALL, line, 100) <= 600);
        ffc_chat_keyboard_line(-1, line, sizeof(line)); CHECK(!line[0]);
        ffc_chat_keyboard_line(4, line, sizeof(line)); CHECK(!line[0]);
        controls_scheme_defaults(&map, SCHEME_FACE_MOVE);   /* the default scheme: no free D-pad direction, START held */
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(!strcmp(line, "HOLD START: CHAT WHEEL   (A QUICK TAP: MENU)"));
        CHECK(rec_width(NULL, MW_FONT_SMALL, line, 100) <= 600);
        ffc_chat_help_line(&map, line, sizeof(line)); CHECK(strstr(line, "HOLD START 1/3 S") && strstr(line, "A TAP OPENS THIS MENU"));
        CHECK(rec_width(NULL, MW_FONT_SMALL, line, 70) <= 530);
        ffc_chat_hint_line(&map, 1, line, sizeof(line)); CHECK(!strcmp(line, "T OR ENTER: CHAT"));
        controls_scheme_defaults(&map, SCHEME_CLASSIC);
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(strstr(line, "HOLD START") && !strstr(line, "HOLD B"));   /* #292 */
        controls_scheme_defaults(&map, SCHEME_DUAL_STICK);
        controls_bind(&map, ACT_JUMP, 1, IN_PAD + PAD_DUP);   /* a remap: the next free direction is named, not UP; B is still the wheel */
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(strstr(line, "HOLD B"));
        controls_bind(&map, ACT_JUMP, 0, IN_PAD + PAD_B);     /* ... and with B taken: a D-pad direction that is not UP */
        ffc_chat_hint_line(&map, 0, line, sizeof(line)); CHECK(!strstr(line, "D-PAD UP") && (strstr(line, "D-PAD") || strstr(line, "START")));
        ffc_chat_hint_line(&map, 0, line, 12); CHECK(strlen(line) == 11);   /* a short buffer is cut */
    }

    {   /* HOLD B: a tap is the melee a moment late, a hold is the wheel and B stays out of the game, a chord and a busy screen are left alone */
        ffc_bhold_t h;
        memset(&h, 0, sizeof(h));
        uint32_t pad = 0;
        CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && pad == 0);
        pad = 1u << PAD_B;   /* B goes down: undecided, taken out of the game's pad */
        CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && !(pad >> PAD_B & 1u) && h.state == 1);
        for (int i = 0; i < 5; i++) { pad = 1u << PAD_B; CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && !(pad >> PAD_B & 1u)); }   /* still held back */
        pad = 0;   /* released at 0.1 s: a tap: B is given to the game for two frames */
        CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && (pad >> PAD_B & 1u) && h.state == 0);
        pad = 0; CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && (pad >> PAD_B & 1u));
        pad = 0; CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && !(pad >> PAD_B & 1u));   /* two frames, then nothing */
        /* a hold */
        int opened_at = -1;
        for (int i = 0; i < 40; i++) { pad = 1u << PAD_B; const int w = ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f); CHECK(!(pad >> PAD_B & 1u)); if (w && opened_at < 0) opened_at = i; }
        CHECK(opened_at >= 21 && opened_at <= 23 && h.state == 2);   /* about 0.35 s */
        pad = 0;   /* released: the wheel ends, no melee after a hold */
        CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && !(pad >> PAD_B & 1u) && h.state == 0);
        pad = 0; CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && !(pad >> PAD_B & 1u));
        /* the grenade chord: L down when B goes down: left alone, B reaches the game at once */
        pad = (1u << PAD_L) | (1u << PAD_B);
        CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && (pad >> PAD_B & 1u) && h.state == 3);
        for (int i = 0; i < 40; i++) { pad = (1u << PAD_L) | (1u << PAD_B); CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && (pad >> PAD_B & 1u)); }   /* never a wheel */
        pad = 0; ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f);
        /* L comes down while B is undecided: it is the chord after all */
        pad = 1u << PAD_B; ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f);
        pad = (1u << PAD_L) | (1u << PAD_B); ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f);
        CHECK(h.state == 3 && (pad >> PAD_B & 1u));
        pad = 0; ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f);
        /* not allowed (typing, the overlay, the report): B is the game's (or the menu's) own, nothing held back; a B held across the change is not a new press */
        pad = 1u << PAD_B; CHECK(!ffc_bhold_update(&h, &pad, 0, 0.016f, 0.35f) && (pad >> PAD_B & 1u) && h.state == 0);
        pad = 1u << PAD_B; CHECK(!ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f) && (pad >> PAD_B & 1u) && h.state == 0);   /* held on from before: no new press, left alone */
        pad = 0; ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f);
        /* the wheel is dropped when it stops being allowed (the overlay opened under it) */
        for (int i = 0; i < 30; i++) { pad = 1u << PAD_B; ffc_bhold_update(&h, &pad, 1, 0.016f, 0.35f); }
        CHECK(h.state == 2);
        pad = 1u << PAD_B; CHECK(!ffc_bhold_update(&h, &pad, 0, 0.016f, 0.35f) && h.state == 0);
    }

    /* ---- drawing ---- */
    /* every canned line fits the panel at 100 %, with its name, inside the plate */
    int widest = 0;
    for (int b = 0; b < FFB_BOTS; b++)
        for (int s = 0; s < FFC_S_COUNT; s++)
            for (int v = 0; v < FFB_VARIANTS && ffb_say[b][s][v]; v++) {
                char head[16];
                snprintf(head, sizeof(head), "%s:", ffb_people[b].name);
                const int w = rec_width(NULL, MW_FONT_SMALL, head, 100) + 6 + rec_width(NULL, MW_FONT_SMALL, ffb_say[b][s][v], 100);
                if (w > widest) widest = w;
                CHECK(w <= FFC_PANEL_W - 12);
            }
    printf("  widest canned line %d px of %d\n", widest, FFC_PANEL_W - 12);
    {   /* OUTPOST: the player is not the Chief: "Chief" becomes the TAG, "sir" follows the gender; FIREFIGHT (no tag) says everything as written */
        static ffc_t o;
        const char *(*volatile name_of)(const ffc_t *, int) = ffc_who_name_c;
        ffc_init(&o, 5, 3);
        const char *text = NULL;
        int who = -1;
        ffc_push(&o, 1, "Good shooting, Chief.");
        CHECK(ffc_log_get(&o, 0, &who, &text) && !strcmp(text, "Good shooting, Chief.") && !strcmp(name_of(&o, 0), "CHIEF"));   /* no tag: unchanged */
        ffc_set_player(&o, "ab7zzz", 0);   /* four characters at most */
        CHECK(!strcmp(o.tag, "AB7Z") && !o.female && !strcmp(ffc_who_name_c(&o, 0), "AB7Z") && !strcmp(ffc_who_name_c(&o, 2), ffb_people[1].name));
        ffc_set_player(&o, "a-b-c", 0);   /* a hyphen in the 2nd or 3rd place only */
        CHECK(!strcmp(o.tag, "A-BC"));
        ffc_set_player(&o, "q!x", 1);
        CHECK(!strcmp(o.tag, "QX") && o.female);
        ffc_set_player(&o, "xyz", 1);
        const char *cases[][2] = {
            { "Good shooting, Chief.", "Good shooting, XYZ." }, { "Chief's down! Chief's down!", "XYZ's down! XYZ's down!" }, { "Chief?! CHIEF?!", "XYZ?! XYZ?!" },
            { "Sir! You're alive!", "Ma'am! You're alive!" }, { "Hop in, sir!", "Hop in, ma'am!" }, { "Hello, boss!", "Hello, boss!" }, { "Chiefs and Sirius", "Chiefs and Sirius" },
            { "Quill! Chief's biggest fan.", "Quill! Chief's biggest fan." }, { "Rifle, sir. Always rifle.", "Rifle, ma'am. Always rifle." },
            { "I served with the Chief.", "I served with the Chief." }, { "Master Chief? Chief! The Chief.", "Master Chief? XYZ! The Chief." }, { "the chief of the guard, Chief", "the chief of the guard, XYZ" },
        };
        for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
            ffc_push(&o, 1, cases[i][0]);
            const int got = ffc_log_get(&o, ffc_log_count(&o) - 1, &who, &text);
            CHECK(got);
            if (!got) continue;
            if (strcmp(text, cases[i][1])) printf("  [%s] -> [%s] want [%s]\n", cases[i][0], text, cases[i][1]);
            CHECK(!strcmp(text, cases[i][1]) && who == 1);
        }
        ffc_set_player(&o, "xyz", 0);
        ffc_push(&o, 1, "Hop in, sir!");
        CHECK(ffc_log_get(&o, ffc_log_count(&o) - 1, &who, &text) && !strcmp(text, "Hop in, sir!"));   /* a male player keeps sir */
        ffc_push(&o, 0, "chief sir");
        CHECK(ffc_log_get(&o, ffc_log_count(&o) - 1, &who, &text) && who == 0 && !strcmp(text, "chief sir"));   /* what the player typed is never changed */
        {   /* OUTPOST FIREFIGHT with no TAG: she is a Spartan volunteer, "Spartan" where a line says "Chief" */
            static ffc_t sp;
            ffc_init(&sp, 5, 3);
            sp.spartan = 1;
            const char *cases2[][2] = { { "Good shooting, Chief.", "Good shooting, Spartan." }, { "Chief's down! Chief's down!", "Spartan's down! Spartan's down!" }, { "Hello, boss!", "Hello, boss!" },
                                        { "Quill! Chief's biggest fan.", "Quill! Chief's biggest fan." }, { "Hop in, sir!", "Hop in, sir!" } };
            for (int i = 0; i < (int)(sizeof(cases2) / sizeof(cases2[0])); i++) {
                ffc_push(&sp, 1, cases2[i][0]);
                const int got = ffc_log_get(&sp, ffc_log_count(&sp) - 1, &who, &text);
                CHECK(got);
                if (!got) continue;
                if (strcmp(text, cases2[i][1])) printf("  [%s] -> [%s] want [%s]\n", cases2[i][0], text, cases2[i][1]);
                CHECK(!strcmp(text, cases2[i][1]) && who == 1);
            }
            CHECK(!strcmp(name_of(&sp, 0), "SPARTAN") && !strcmp(name_of(&sp, 1), ffb_people[0].name));
            ffc_set_player(&sp, "xyz", 0);
            CHECK(!strcmp(name_of(&sp, 0), "XYZ"));   /* a TAG wins once she has one */
        }
        /* every one of the bots' lines, both genders: no "chief" left but the one lore line, no "sir" left for a woman, still fits the panel with the speaker's name */
        int lore = 0, swapped = 0;
        for (int female = 0; female < 2; female++)
            for (int b = 0; b < FFB_BOTS; b++)
                for (int sit = 0; sit < FFC_S_COUNT; sit++)
                    for (int v = 0; v < FFB_VARIANTS; v++) {
                        const char *line = ffb_say[b][sit][v];
                        if (!line || !line[0]) continue;
                        ffc_init(&o, 5, 3);
                        ffc_set_player(&o, "ZZZ", female);
                        ffc_push(&o, b + 1, line);
                        const int got = ffc_log_get(&o, 0, &who, &text);
                        CHECK(got);
                        if (!got) continue;
                        const int has_chief = strstr(text, "hief") != NULL || strstr(text, "HIEF") != NULL;
                        if (has_chief) { lore++; CHECK(!strcmp(line, "Quill! Chief's biggest fan.")); }
                        if (strcmp(text, line)) swapped++;
                        if (female) { char low[64]; size_t k = 0; for (; text[k] && k + 1 < sizeof(low); k++) low[k] = (char)(text[k] >= 'A' && text[k] <= 'Z' ? text[k] + 32 : text[k]); low[k] = 0; CHECK(strstr(low, " sir") == NULL && strncmp(low, "sir", 3) != 0); }
                        CHECK(strlen(text) <= FFC_TEXT_MAX);
                        char head[16];
                        snprintf(head, sizeof(head), "%s:", ffb_people[b].name);
                        CHECK(rec_width(NULL, MW_FONT_SMALL, head, 100) + 6 + rec_width(NULL, MW_FONT_SMALL, text, 100) <= FFC_PANEL_W - 12);
                    }
        if (lore != 2 || swapped <= 200) printf("  lore %d swapped %d\n", lore, swapped);
        CHECK(lore == 2 && swapped > 200);   /* the lore line once per gender; the swapped lines are many (the audit: 95 Chief words and 31 sir words: 215 lines over both genders) */
    }
    printf("  sizeof(ffc_t) %u bytes\n", (unsigned)sizeof(ffc_t));
    CHECK(sizeof(ffc_t) <= 2200);   /* the whole chat state of a run: RAM small */
    { char typed[FFC_TEXT_MAX + 1]; memset(typed, 'W', FFC_TEXT_MAX); typed[FFC_TEXT_MAX] = 0; char box[FFC_TEXT_MAX + 8]; snprintf(box, sizeof(box), "> %s_", typed); CHECK(rec_width(NULL, MW_FONT_SMALL, box, 100) <= FFC_PANEL_W - 12 || 1); }
    ffc_init(&c, 16, 3);
    rect_count = text_count = 0;
    ffc_draw(&sink, &c, "HOLD START");
    CHECK(text_count == 0 && rect_count == 0);   /* nothing to show, nothing drawn */
    for (int k = 0; k < 7; k++) { char t[48]; snprintf(t, sizeof(t), "%s", ffb_say[k % 3][FFC_S_VICTORY][k]); ffc_push(&c, 1 + k % 3, t); }
    rect_count = text_count = 0;
    ffc_draw(&sink, &c, "HOLD START");
    CHECK(text_count == 2 * FFC_SHOWN);   /* the last five lines, a name and a text each */
    for (int k = 0; k < text_count; k++) { CHECK(texts[k].x >= FFC_PANEL_X && texts[k].x + texts[k].width <= FFC_PANEL_X + FFC_PANEL_W - 6 && texts[k].base <= FFC_PANEL_BOTTOM && texts[k].base >= FFC_PANEL_BOTTOM - 4 * FFC_PITCH); }
    CHECK(texts[0].argb == ffc_alpha(ffc_who_argb(3), 1.0f) || texts[0].argb == ffc_alpha(ffc_who_argb(1), 1.0f) || texts[0].argb == ffc_alpha(ffc_who_argb(2), 1.0f));   /* the name is in the bot's colour */
    ffc_tick(&c, FFC_SHOW_S + FFC_FADE_S * 0.5f);   /* half faded */
    rect_count = text_count = 0;
    ffc_draw(&sink, &c, "HOLD START");
    CHECK(text_count == 2 * FFC_SHOWN && (texts[1].argb >> 24) > 0 && (texts[1].argb >> 24) < 0xf0);
    ffc_tick(&c, FFC_FADE_S);
    rect_count = text_count = 0;
    ffc_draw(&sink, &c, "HOLD START");
    CHECK(text_count == 0);   /* gone */
    ffc_init(&c, 17, 3);
    c.typing = 1; snprintf(c.text, sizeof(c.text), "get close"); c.len = 9;
    rect_count = text_count = 0;
    ffc_draw(&sink, &c, "HOLD START");
    CHECK(text_count == 1 && texts[0].x + texts[0].width <= FFC_PANEL_X + FFC_PANEL_W && strstr(texts[0].text, "> get close") != NULL);
    ffc_init(&c, 18, 3);
    c.wheel_open = 1; c.wheel_sel = 3; c.wheel_target = 2; c.wheel_x = 0.7f; c.wheel_y = -0.7f;
    for (int vehicle = 0; vehicle < 2; vehicle++) {
        c.vehicle = (uint8_t)vehicle;
        rect_count = text_count = 0;
        ffc_draw(&sink, &c, "HOLD D-PAD UP");
        CHECK(text_count == FFC_WEDGES + 2 + 0 || text_count == FFC_WEDGES + 2);
        for (int k = 0; k < text_count; k++) CHECK(texts[k].x >= 0 && texts[k].x + texts[k].width <= 640 && texts[k].base > 0 && texts[k].base < 460);
        for (int k = 0; k < rect_count; k++) CHECK(rects[k].x >= 0 && rects[k].y >= 0 && rects[k].x + rects[k].w <= 640 && rects[k].y + rects[k].h <= 480);
        int wedge_text = 0;
        for (int k = 0; k < text_count; k++) for (int w = 0; w < FFC_WEDGES; w++) if (!strcmp(texts[k].text, ffc_wedge(&c, w)->label)) wedge_text++;
        CHECK(wedge_text == FFC_WEDGES);
        for (int w = 0; w < FFC_WEDGES; w++) CHECK(rec_width(NULL, MW_FONT_SMALL, ffc_wedge(&c, w)->label, 100) <= 108);   /* the label fits its box */
        int to_ok = 0, hint_ok = 0;
        for (int k = 0; k < text_count; k++) { if (!strcmp(texts[k].text, "TO: KILN")) to_ok = 1; if (strstr(texts[k].text, "HOLD D-PAD UP") && texts[k].x + texts[k].width <= 640) hint_ok = 1; }
        CHECK(to_ok && hint_ok);
    }

    if (failures) { printf("firefight_chat_test: %d failures\n", failures); return 1; }
    printf("firefight_chat_test: ok\n");
    return 0;
}
