/* FIREFIGHT's BOT CHAT: the bots (REEF, KILN, QUILL = players 2 to 4) talk to the player, understand typed text and the pad's command wheel, and obey with orders for the bot AI
 * (src/firefight_allies.h reads ffb_orders_t). DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat. No audio, no art: flat quads and the menu font. No LLM, no network:
 * a keyword table (src/firefight_chat_data.h) and canned lines (src/firefight_bots.h, docs/archive/firefight/FIREFIGHT_BOTS.md). Portable (no KOS), host tested by tests/firefight_chat_test.c.
 *
 * Use (level.c, a few lines): ffc_init at the run start; ffc_event(&c, FFC_S_*, bot) where something happens; ffc_note_activity when the player moves or fires; ffc_tick(&c, dt) once a frame;
 * ffc_type_update(&c, keys, allow, dt) and ffc_wheel_update(...) with the frame's input, zeroing the game's input while they return captured; ffc_draw(sink, &c, ...) in the HUD.
 * RAM: sizeof(ffc_t) about 1.9 KB static; the lines are rodata. CPU: an empty chat draws nothing and ticks a few compares; an event is a compare, a rand and a copy. */
#ifndef DCE_FIREFIGHT_CHAT_H
#define DCE_FIREFIGHT_CHAT_H

#include <stddef.h>
#include <stdint.h>
#include "lang.h"
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "controls.h"
#include "firefight_chat_data.h"
#include "firefight_slots.h"   /* OUTPOST: who sits in the bot slots */
#include "menu_widgets.h"
#include "dce_mem.h"

#define FFC_TEXT_MAX 40          /* the longest typed line (a bot's line is at most FFB_LINE_MAX) */
#define FFC_SHOWN 5              /* lines on the panel */
#define FFC_LOG 24               /* lines kept for the pause menu's chat log */
#define FFC_SHOW_S 8.0f          /* a line shows this long, then fades over FFC_FADE_S */
#define FFC_FADE_S 1.5f
#define FFC_PENDING 6
#define FFC_GLOBAL_GAP_S 1.2f    /* between two event lines */
#define FFC_IDLE_S 20.0f
#define FFC_NO_BOT (-1)
#define FFC_HID_T 0x17           /* HID usage of T (opens the chat line with Enter) */
#define FFC_HID_BACKSPACE 0x2a

typedef struct { uint8_t who; float age; char text[FFC_TEXT_MAX + 1]; } ffc_line_t;   /* who: 0 the player, 1..FFB_BOTS the bot */

typedef struct {
    ffc_line_t log[FFC_LOG];
    uint8_t log_head, log_count;                       /* the next slot; how many are valid */
    uint8_t last_variant[FFB_BOTS][FFC_S_COUNT];       /* the variant each bot said last in each situation: 0xff none */
    float cool[FFC_S_EVENTS];
    float global_cool, clock, idle_s;
    uint8_t idle_said, bots_present, vehicle;
    uint8_t bot_down[FFB_BOTS];
    struct { uint8_t bot, situation; float delay; } pending[FFC_PENDING];
    uint8_t pending_count;
    uint32_t rng;
    ffb_orders_t orders[FFB_BOTS];
    float regroup_until[FFB_BOTS];   /* the chat clock until which a FOLLOW order ("come with me", FOLLOW ME) beats the bot's own fighting (level.c sets ffa_t.regroup from it) */
    /* typing */
    uint8_t typing, len;
    char text[FFC_TEXT_MAX + 1];
    uint8_t keys_prev[32];
    float repeat_s;
    /* the wheel */
    uint8_t wheel_open, wheel_target;                  /* wheel_target: 0 all bots, 1..FFB_BOTS one bot */
    int8_t wheel_sel;                                  /* the wedge under the stick, -1 none */
    float wheel_x, wheel_y;                            /* the stick as last given (x right, y up), for the pointer */
    /* the player's name in OUTPOST: the 4 character TAG (the player is not the Chief there); tag[0] == 0: FIREFIGHT, the bots say Chief and sir as written */
    char tag[5];
    uint8_t female;
    uint8_t spartan;   /* OUTPOST FIREFIGHT with no TAG yet (no creation screen exists): the player is a Spartan volunteer, not the Chief, so the bots say "Spartan" where a line says "Chief" and the log names her SPARTAN (level.c sets it at the run's start; ffc_init leaves it 0) */
} ffc_t;

/* ---- small helpers ---- */
static inline uint32_t ffc_rand(ffc_t *c) {
    uint32_t x = c->rng ? c->rng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    c->rng = x;
    return x;
}

static inline void ffc_init(ffc_t *c, uint32_t seed, unsigned bots) {
    dce_memset(c, 0, sizeof(*c));
    c->rng = seed ? seed : 0x2545f491u;
    dce_memset(c->last_variant, 0xff, sizeof(c->last_variant));
    c->bots_present = (uint8_t)(bots > FFB_BOTS ? FFB_BOTS : bots);
    for (int b = 0; b < FFB_BOTS; b++) { c->orders[b].follow = FFB_FOLLOW_NORMAL; c->orders[b].stance = FFB_STANCE_NORMAL; c->orders[b].vehicle = FFB_DRIVE_NONE; }
    c->wheel_sel = -1;
}

/* OUTPOST: who a bot slot is. A slot with no callsign is the companion of that slot (today); a seated roster bot is its roster row: 0..2 the companions (their own text, whichever seat), 3.. a roster bot (the lines image). */
static inline int ffc_persona(int bot) { return bot >= 0 && bot < FFB_BOTS && ffa_slot_callsign[bot] ? ffa_slot_id[bot] : bot; }
/* the name and colour of a speaker: 0 the player (CHIEF; ffc_who_name_c: the TAG once ffc_set_player gave one), 1..3 the bots */
static inline const char *ffc_who_name(int who) {
    if (who < 1 || who > FFB_BOTS) return "CHIEF";
    const int p = ffc_persona(who - 1);
    return p < FFB_BOTS ? ffb_people[p].name : ffa_slot_callsign[who - 1];
}
static inline const char *ffc_who_name_c(const ffc_t *c, int who) { return who == 0 && c && c->tag[0] ? c->tag : who == 0 && c && c->spartan ? "SPARTAN" : ffc_who_name(who); }
static inline uint32_t ffc_who_argb(int who) {
    if (who < 1 || who > FFB_BOTS) return 0xfff8e8a0u;
    const int p = ffc_persona(who - 1);
    return p < FFB_BOTS ? ffb_people[p].argb : ffa_slot_argb[who - 1] ? ffa_slot_argb[who - 1] : 0xffffffffu;
}

/* ---- the log ---- */
/* Copies printable text only (ASCII 0x20-0x7E and 0xA0-0xFF: a translation's letters, Latin-1 or CP1251; never a control byte), at most FFC_TEXT_MAX
 * characters, always NUL terminated. */
static inline void ffc_copy_clean(char *out, size_t cap, const char *in) {
    size_t n = 0;
    if (cap == 0) return;
    for (; in && *in && n + 1 < cap && n < FFC_TEXT_MAX; in++) {
        const unsigned char ch = (unsigned char)*in;
        if ((ch >= 0x20 && ch < 0x7f) || ch >= 0xa0) out[n++] = (char)ch;
    }
    out[n] = 0;
}
/* F2: lower case in the language's code page: A-Z, Latin-1 0xC0-0xDE but the sign 0xD7; CP1251 0xC0-0xDF and 0xA8. English: A-Z as before. */
static inline char ffc_lower(char ch) {
    const unsigned u = (unsigned char)ch;
    const int ru = lang_get() == LANG_RU;
    if (u >= 'A' && u <= 'Z') return (char)(u + 32);
    if (u >= 0xC0 && u <= (ru ? 0xDFu : 0xDEu) && (ru || u != 0xD7)) return (char)(u + 32);
    if (ru && u == 0xA8) return (char)0xB8;
    return ch;
}
/* F2: a word letter for the swaps (ASCII, and a code page's letters 0xC0-0xFF); lower case for a compare (ASCII; the words below are ASCII). */
static inline int ffc_letter(char ch) { const unsigned u = (unsigned char)ch; return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u >= 0xc0; }
/* the English line names the legend ("the Chief", "Master Chief"): its translation's Chief words are the legend too */
static inline int ffc_legend(const char *en) {
    char prev[8] = { 0 };
    for (size_t i = 0; en[i]; ) {
        if (!ffc_letter(en[i])) { i++; continue; }
        size_t j = i;
        char word[8] = { 0 };
        while (ffc_letter(en[j])) { if (j - i < sizeof(word) - 1) word[j - i] = (char)(en[j] >= 'A' && en[j] <= 'Z' ? en[j] + 32 : en[j]); j++; }
        if (j - i >= sizeof(word)) word[0] = 0;
        if (!strcmp(word, "chief") && (!strcmp(prev, "the") || !strcmp(prev, "master"))) return 1;
        dce_memcpy(prev, word, sizeof(prev));
        i = j;
    }
    return 0;
}
/* OUTPOST: who the player is. tag: 4 characters A-Z / 0-9 (anything else is dropped, upper case), "" or NULL: back to FIREFIGHT (nothing is swapped). */
static inline void ffc_set_player(ffc_t *c, const char *tag, int female) {
    int n = 0;
    for (; tag && *tag && n < 4; tag++) {
        char ch = *tag;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || (ch == '-' && (n == 1 || n == 2))) c->tag[n++] = ch;
    }
    dce_memset(c->tag + n, 0, 5u - (unsigned)n);
    c->female = female ? 1u : 0u;
}
/* The bots' lines say "Chief" to the player and "sir": in OUTPOST the player is a new Spartan, so "Chief" (and "Chief's") becomes the TAG and "sir" follows the player's gender
 * ("ma'am"), the case of the first letter kept. Whole words only; "the Chief" and "Master Chief" are left alone (the legend, which OUTPOST's lines mention). One line is about the real Chief, not the player (Quill's "Chief's biggest fan": she is a fan of the legend, which is
 * canon-safe), and stays as written; the swap cannot tell the two uses apart, so that line is the one exception.
 * F2: in = the line in the player's language, en = its English (in itself in English). A translation's article is no clue (PT "O Chief caiu" is the player):
 * its Chief words are the player unless the English line names the legend; its "sir" word is the language's (ffc_sir_words). */
static inline void ffc_subst_tr(const ffc_t *c, const char *en, const char *in, char *out, size_t cap) {
    size_t n = 0;
    char prev[8] = { 0 };   /* the word before: "the Chief" and "Master Chief" are the legend, not the player (OUTPOST's lines, src/outpost_chat.h) */
    if (!cap) return;
    if ((!c->tag[0] && !c->spartan) || !strcmp(en, "Quill! Chief's biggest fan.")) { snprintf(out, cap, "%s", in); return; }
    /* "sir" in each language and its word for a woman (the first letter's case kept); a language with no row swaps nothing (RU: Gouache's word) */
    /* LANG DEV BEGIN: words matched in a line, not drawn: no table rows */
    static const struct { uint8_t lang; char sir[10], maam[10]; } ffc_sir_words[] = { { LANG_EN, "sir", "ma'am" }, { LANG_PT_BR, "senhor", "senhora" }, { LANG_FR, "monsieur", "madame" }, { LANG_IT, "signore", "signora" }, { LANG_DE, "herr", "frau" } };
    /* LANG DEV END */
    const int tr = in != en, legend = tr && ffc_legend(en), lang = lang_get();
    const char *sir = NULL, *maam = NULL;
    for (size_t w = 0; w < sizeof(ffc_sir_words) / sizeof(ffc_sir_words[0]); w++)
        if (ffc_sir_words[w].lang == (tr ? lang : LANG_EN)) { sir = ffc_sir_words[w].sir; maam = ffc_sir_words[w].maam; }
    for (size_t i = 0; in[i] && n + 1 < cap; ) {
        if (!ffc_letter(in[i])) { out[n++] = in[i++]; continue; }
        size_t j = i;
        while (ffc_letter(in[j])) j++;
        char word[12] = { 0 };
        const size_t wl = j - i;
        if (wl < sizeof(word)) for (size_t k = 0; k < wl; k++) word[k] = (char)(in[i + k] >= 'A' && in[i + k] <= 'Z' ? in[i + k] + 32 : in[i + k]);
        const char *swap = NULL;
        char buf[12];
        if (!strcmp(word, "chief") && (tr ? !legend : strcmp(prev, "the") && strcmp(prev, "master"))) swap = c->tag[0] ? c->tag : "Spartan";
        else if (c->female && sir && !strcmp(word, sir)) { snprintf(buf, sizeof(buf), "%s", maam); if (in[i] >= 'A' && in[i] <= 'Z') buf[0] = (char)(buf[0] - 32); swap = buf; }
        if (swap) { for (size_t k = 0; swap[k] && n + 1 < cap; k++) out[n++] = swap[k]; }
        else for (size_t k = i; k < j && n + 1 < cap; k++) out[n++] = in[k];
        dce_memcpy(prev, word, sizeof(prev));
        i = j;
    }
    out[n] = 0;
}
static inline void ffc_subst(const ffc_t *c, const char *in, char *out, size_t cap) { ffc_subst_tr(c, in, in, out, cap); }
static inline void ffc_push(ffc_t *c, int who, const char *text) {
    ffc_line_t *l = &c->log[c->log_head];
    char swapped[2 * FFC_TEXT_MAX + 8];
    if (who >= 1 && text) { ffc_subst_tr(c, text, LB(text), swapped, sizeof(swapped)); text = swapped; }   /* F2: the bot's line in the player's language, then the swaps */
    l->who = (uint8_t)who;
    l->age = 0.0f;
    ffc_copy_clean(l->text, sizeof(l->text), text);
    c->log_head = (uint8_t)((c->log_head + 1) % FFC_LOG);
    if (c->log_count < FFC_LOG) c->log_count++;
}
/* The pause menu's chat log: i = 0 is the oldest line kept. Returns 0 past the end. */
static inline int ffc_log_count(const ffc_t *c) { return c->log_count; }
static inline int ffc_log_get(const ffc_t *c, int i, int *who, const char **text) {
    if (i < 0 || i >= c->log_count) return 0;
    const ffc_line_t *l = &c->log[(c->log_head + FFC_LOG - c->log_count + (unsigned)i) % FFC_LOG];
    if (who) *who = l->who;
    if (text) *text = l->text;
    return 1;
}

/* ---- picking a line: never the same as that bot's last one in that situation ---- */
static inline int ffc_variants(int bot, int situation) {
    int n = 0;
    while (n < FFB_VARIANTS && ffb_say[bot][situation][n]) n++;
    return n;
}
static inline const char *ffc_pick(ffc_t *c, int bot, int situation) {
    if (bot < 0 || bot >= FFB_BOTS || situation < 0 || situation >= FFC_S_COUNT) return NULL;
    const int p = ffc_persona(bot);
    if (p >= FFB_BOTS) return ffc_line_hook ? ffc_line_hook(bot, situation) : NULL;   /* a roster bot: OUTPOST's lines image (outpost_chat.h oct_event_line, level.c); no image, no line */
    const int n = ffc_variants(p, situation);
    if (!n) return NULL;
    int r = (int)(ffc_rand(c) % (uint32_t)n);
    if (n > 1 && r == c->last_variant[bot][situation]) r = (r + 1) % n;
    c->last_variant[bot][situation] = (uint8_t)r;
    return ffb_say[p][situation][r];
}
static inline void ffc_say(ffc_t *c, int bot, int situation) {
    const char *line = ffc_pick(c, bot, situation);
    if (line) ffc_push(c, bot + 1, line);
}

/* ---- who speaks ---- */
static inline int ffc_bot_ready(const ffc_t *c, int bot) { return bot >= 0 && bot < c->bots_present && !c->bot_down[bot]; }
/* how often a bot speaks up: a companion's from the bible, a roster bot's from its row (outpost_team.h fills ffa_slot_talk) */
static inline unsigned ffc_talk(int bot) {
    const int p = ffc_persona(bot);
    return p < FFB_BOTS ? ffb_people[p].talk : (ffa_slot_talk[bot] ? ffa_slot_talk[bot] : 2u);
}
/* a bot picked by talkativeness among those present and up; -1 when none */
static inline int ffc_speaker(ffc_t *c) {
    unsigned total = 0;
    for (int b = 0; b < FFB_BOTS; b++) if (ffc_bot_ready(c, b)) total += ffc_talk(b);
    if (!total) return FFC_NO_BOT;
    unsigned r = ffc_rand(c) % total;
    for (int b = 0; b < FFB_BOTS; b++) {
        if (!ffc_bot_ready(c, b)) continue;
        if (r < ffc_talk(b)) return b;
        r -= ffc_talk(b);
    }
    return FFC_NO_BOT;
}
static inline void ffc_queue(ffc_t *c, int bot, int situation, float delay) {
    if (c->pending_count >= FFC_PENDING || bot < 0) return;
    c->pending[c->pending_count].bot = (uint8_t)bot;
    c->pending[c->pending_count].situation = (uint8_t)situation;
    c->pending[c->pending_count].delay = delay;
    c->pending_count++;
}

/* Something happened (an event situation, firefight_bots.h). bot: the bot it is about (FFC_NO_BOT: anyone speaks). Returns 1 when a line was queued. An event is dropped inside its
 * cooldown, by its chance, and when no bot is up; a bot's own cry (down, revived, friendly fire, reviving) needs the named bot. */
static inline int ffc_event(ffc_t *c, int situation, int bot) {
    if (situation < 0 || situation >= FFC_S_EVENTS || !c->bots_present) return 0;
    if (situation >= FFC_S_V_OFFER && situation <= FFC_S_V_ABANDON && !c->vehicle) return 0;
    if (c->cool[situation] > 0.0f) return 0;
    if (ffc_rand(c) % 100u >= ffc_event_rules[situation].chance) return 0;
    const int urgent = situation == FFC_S_PLAYER_DOWN || situation == FFC_S_BOT_DOWN || situation == FFC_S_GAME_OVER || situation == FFC_S_VICTORY || situation == FFC_S_WAVE_START ||
                       situation == FFC_S_WAVE_CLEAR || situation == FFC_S_WAVE_10 || situation == FFC_S_GOT_REVIVED || situation == FFC_S_BOT_REVIVED;
    if (c->global_cool > 0.0f && !urgent) return 0;
    int who;
    if (FFC_SELF_SPEAKER(situation)) {
        if (bot < 0 || bot >= c->bots_present) return 0;
        if (situation != FFC_S_BOT_DOWN && c->bot_down[bot]) return 0;   /* a downed bot only cries for itself */
        who = bot;
    } else {
        who = ffc_speaker(c);
        if (who < 0) return 0;
    }
    c->cool[situation] = ffc_event_rules[situation].cooldown;
    ffc_queue(c, who, situation, urgent ? 0.15f : 0.3f + (float)(ffc_rand(c) % 6u) * 0.1f);
    return 1;
}
/* The bot state the events cannot say: a downed bot does not talk (except to cry), a revived one does again. */
/* The typing dots over an ally's head (src/firefight_tags.h): a bot is "about to type" from the moment its line is queued (an event or a reply: the delay before ffc_tick shows it) until the line
 * is shown or dropped (ffc_tick removes the entry in the same tick it shows or drops it, so the dots stop on that very frame); the player is typing while the chat line is open. No new timer. */
static inline int ffc_bot_typing(const ffc_t *c, int bot) {
    for (unsigned i = 0; i < c->pending_count; i++) if (c->pending[i].bot == bot) return 1;
    return 0;
}
static inline int ffc_player_typing(const ffc_t *c) { return c->typing != 0; }
static inline void ffc_set_bot_down(ffc_t *c, int bot, int down) { if (bot >= 0 && bot < FFB_BOTS) c->bot_down[bot] = down != 0; }
static inline void ffc_set_bots(ffc_t *c, unsigned count) { c->bots_present = (uint8_t)(count > FFB_BOTS ? FFB_BOTS : count); }
static inline void ffc_set_vehicle(ffc_t *c, int present) { c->vehicle = present != 0; }
static inline void ffc_note_activity(ffc_t *c) { c->idle_s = 0.0f; c->idle_said = 0; }

/* ---- the clock ---- */
static inline void ffc_tick(ffc_t *c, float dt) {
    c->clock += dt;
    if (c->global_cool > 0.0f) c->global_cool -= dt;
    for (int s = 0; s < FFC_S_EVENTS; s++) if (c->cool[s] > 0.0f) c->cool[s] -= dt;
    const int shown_limit = c->log_count;
    for (int i = 0; i < shown_limit; i++) c->log[(c->log_head + FFC_LOG - 1u - (unsigned)i) % FFC_LOG].age += dt;
    for (unsigned i = 0; i < c->pending_count;) {
        c->pending[i].delay -= dt;
        if (c->pending[i].delay > 0.0f) { i++; continue; }
        if (c->pending[i].situation >= FFC_S_EVENTS || ffc_bot_ready(c, c->pending[i].bot) || c->pending[i].situation == FFC_S_BOT_DOWN) {   /* a reply or a cry still stands, an event needs the bot still up */
            ffc_say(c, c->pending[i].bot, c->pending[i].situation);
            c->global_cool = FFC_GLOBAL_GAP_S;
        }
        c->pending[i] = c->pending[--c->pending_count];
    }
    c->idle_s += dt;
    if (c->idle_s >= FFC_IDLE_S && !c->idle_said) { c->idle_said = 1; ffc_event(c, FFC_S_IDLE, FFC_NO_BOT); }
}

/* ---- what the player says: normalise, match, order, answer ---- */
/* Lower case, letters and digits only, apostrophes dropped, one space between words and one at each end: " get close ". */
static inline void ffc_normalise(const char *in, char *out, size_t cap) {
    size_t n = 0;
    if (cap < 3) { if (cap) out[0] = 0; return; }
    out[n++] = ' ';
    for (; in && *in && n + 2 < cap; in++) {
        unsigned char ch = (unsigned char)*in;
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch + 32);
        if (ch == '\'') continue;
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out[n++] = (char)ch;
        else if (out[n - 1] != ' ') out[n++] = ' ';
    }
    if (out[n - 1] != ' ') out[n++] = ' ';
    out[n] = 0;
}
/* the longest phrase of a '|' list found in the normalised text as whole words: its length, 0 none */
static inline int ffc_best_phrase(const char *text, const char *list) {
    int best = 0;
    char phrase[64];
    for (const char *p = list; *p; ) {
        size_t n = 0;
        phrase[n++] = ' ';
        while (*p && *p != '|' && n + 2 < sizeof(phrase)) phrase[n++] = *p++;
        phrase[n++] = ' ';
        phrase[n] = 0;
        if (n > 2 && strstr(text, phrase) && (int)n - 2 > best) best = (int)n - 2;
        if (*p == '|') p++;
    }
    return best;
}
/* ---- the names a bot answers to ---- */
/* The forms of one bot's name, lower case: ffc_names_make fills it from the bible, a test fills it by hand. */
typedef struct {
    char call[16], colour[16], first[16], sur[16]; const char *nicks;
    /* a friend's imported bot only (the Friend ID, Halo: DCE DEPARTURE): the dash-free TAG ("xk7q") and the counter word ("b", "b0"), and the order of its counter (0 none, 1 "0" .. 36 "z"): two imports of one TAG
     * are told apart by "xk7q b0"; the bare TAG names the lowest counter (ffc_named_in). Empty tag: not an import. */
    char tag[8], ctr[4], nick[8]; uint8_t rank;
} ffc_names_t;
static inline void ffc_lower_copy(char *out, size_t cap, const char *in, size_t n) {
    size_t i = 0;
    for (; i < n && i + 1 < cap && in[i]; i++) out[i] = (char)(in[i] >= 'A' && in[i] <= 'Z' ? in[i] + 32 : in[i]);
    out[i] = 0;
}
static inline void ffc_names_make(int bot, ffc_names_t *n) {
    const int pe = ffc_persona(bot);
    dce_memset(n, 0, sizeof(*n));   /* every branch starts clean: the companion path read stale tag/ctr bytes in ffc_resolve_shared_tag */
    if (pe >= FFB_BOTS && ffa_id_is_import(pe)) {   /* a friend's imported bot, "XK7Q-B0": dash free forms (the typed line loses its dashes: "xk7q-b0" is "xk7q" "b0"), see ffc_names_t */
        dce_memset(n, 0, sizeof(*n));
        const char *s = ffa_slot_callsign[bot];
        const char *dash = strrchr(s, '-');
        const size_t tl = dash ? (size_t)(dash - s) : strlen(s);
        size_t k = 0;
        for (size_t i = 0; i < tl && k + 1 < sizeof(n->tag); i++) if (s[i] != '-') { const char c = s[i]; n->tag[k++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); }
        n->tag[k] = 0;
        for (size_t i = 0; dash && dash[1 + i] && i + 1 < sizeof(n->ctr); i++) { const char c = dash[1 + i]; n->ctr[i] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); n->ctr[i + 1] = 0; }
        { const char c = n->ctr[0] && n->ctr[1] ? n->ctr[1] : 0; n->rank = (uint8_t)(c >= '0' && c <= '9' ? 1 + (c - '0') : c >= 'a' && c <= 'z' ? 11 + (c - 'a') : 0); }
        { size_t m = 0; for (size_t i = 0; s[i] && m + 1 < sizeof(n->call); i++) if (s[i] != '-') { const char c = s[i]; n->call[m++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); } n->call[m] = 0; }   /* "xk7qb0" */
        if (k >= 3) dce_memcpy(n->first, n->tag, k + 1);   /* a TAG of 3 or 4 characters names the bot like a first name (with prefixes) */
        else { dce_memcpy(n->nick, n->tag, k + 1); n->nicks = n->nick; return; }   /* 1 or 2 characters: only with a comma or colon after it, as any short nickname ("a" and "k7" are ordinary words) */
        n->nicks = "";
        return;
    }
    if (pe >= FFB_BOTS) {   /* a roster bot: its callsign, and its full name's first and last word when the team gave one */
        dce_memset(n, 0, sizeof(*n));
        ffc_lower_copy(n->call, sizeof(n->call), ffa_slot_callsign[bot], 15);
        const char *full = ffa_slot_full[bot];
        if (full) {
            const char *space = strchr(full, ' '), *last = strrchr(full, ' ');
            ffc_lower_copy(n->first, sizeof(n->first), full, space ? (size_t)(space - full) : 15);
            ffc_lower_copy(n->sur, sizeof(n->sur), last ? last + 1 : full, 15);
        }
        n->nicks = "";
        return;
    }
    const ffb_person_t *p = &ffb_people[pe];
    const char *space = strchr(p->full, ' '), *last = strrchr(p->full, ' ');
    ffc_lower_copy(n->call, sizeof(n->call), p->name, 15);
    ffc_lower_copy(n->colour, sizeof(n->colour), p->colour, 15);
    ffc_lower_copy(n->first, sizeof(n->first), p->full, space ? (size_t)(space - p->full) : 15);
    ffc_lower_copy(n->sur, sizeof(n->sur), last ? last + 1 : p->full, 15);
    n->nicks = ffc_nicknames[pe];
}
/* every run of one letter shortened to that letter once ("reeeef" and "reef" are both "ref"); has3: the word has a run of 3 or more */
static inline int ffc_collapse(const char *w, char *out, size_t cap) {
    size_t n = 0;
    int run = 0, has3 = 0;
    for (size_t i = 0; w[i]; i++) {
        run = i && w[i] == w[i - 1] ? run + 1 : 1;
        if (run >= 3) has3 = 1;
        if (run == 1 && n + 1 < cap) out[n++] = w[i];
    }
    out[n] = 0;
    return has3;
}
static inline int ffc_squash_eq(const char *w_collapsed, const char *form) {
    char f[24];
    ffc_collapse(form, f, sizeof(f));
    return strcmp(f, w_collapsed) == 0;
}
/* Does the typed word (lower case, apostrophes dropped) name this bot? sep: a comma or colon follows it. Whole words only: "sorry" is not "sor" and "tamper" is not "tam".
 * Full forms: the callsign, colour, first name, surname, a nickname of 3+ letters; prefixes of 3+ letters of the callsign, first name and surname; a nickname of 1-2 letters only with sep.
 * A word with a run of 3+ of one letter ("REEEF", "kilnnn") matches a full form or nickname of 3+ letters when both are the same once every run is one letter (never a prefix, never a nickname of 1-2 letters). */
static inline int ffc_word_names(const ffc_names_t *n, const char *w, int sep) {
    const size_t wl = strlen(w);
    if (wl == 0) return 0;
    const char *full[4] = { n->call, n->colour, n->first, n->sur };
    char sq[24];
    const int squashed = ffc_collapse(w, sq, sizeof(sq));
    for (int i = 0; i < 4; i++) {
        if (!full[i][0]) continue;
        if (strcmp(w, full[i]) == 0) return 1;
        if (squashed && ffc_squash_eq(sq, full[i])) return 1;
    }
    if (wl >= 3) for (int i = 0; i < 4; i++) {
        if (i == 1) continue;   /* the colour has no prefixes */
        if (strlen(full[i]) > wl && strncmp(full[i], w, wl) == 0) return 1;
    }
    for (const char *p = n->nicks; p && *p; ) {
        char nick[16];
        size_t k = 0;
        while (*p && *p != '|' && k + 1 < sizeof(nick)) nick[k++] = *p++;
        nick[k] = 0;
        while (*p && *p != '|') p++;
        if (*p == '|') p++;
        if (!k) continue;
        if (k < 3) { if (sep && strcmp(w, nick) == 0) return 1; }
        else if (strcmp(w, nick) == 0 || (squashed && ffc_squash_eq(sq, nick))) return 1;
    }
    return 0;
}
/* The next word after position p (the first character past a delimiter): letters and digits, lower case, apostrophes ignored; "" when there is none. */
static inline void ffc_peek_word(const char *p, char *w, size_t cap) {
    size_t n = 0;
    while (*p && !((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))) p++;
    for (; *p && n + 1 < cap; p++) {
        const char c = *p;
        if (c >= 'A' && c <= 'Z') w[n++] = (char)(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) w[n++] = c;
        else break;
    }
    w[n] = 0;
}
/* A word that several bots answer to is dropped (named_in), except two or more imports that share one TAG and are all named by that bare TAG word (the Friend ID, Halo: DCE DEPARTURE): the next word picks
 * the one whose counter word it is ("xk7q b0": XK7Q-B0), else the bare TAG names the lowest counter (XK7Q-B before XK7Q-B0 before XK7Q-B1). -> the single bot, or 0 when the ambiguity stays. */
static inline unsigned ffc_resolve_shared_tag(const ffc_names_t *names, int count, unsigned hit, const char *w, const char *next) {
    int best = -1;
    unsigned exact = 0;
    for (int b = 0; b < count; b++) {   /* only imports take part; the whole joined name ("xk7qb") beats being the prefix of another's ("xk7qb0") */
        if (!(hit >> b & 1u)) continue;
        if (!names[b].tag[0]) return 0;
        if (strcmp(names[b].call, w) == 0) exact |= 1u << b;
    }
    if (exact && !(exact & (exact - 1u))) return exact;
    for (int b = 0; b < count; b++) {
        if (!(hit >> b & 1u)) continue;
        if (strcmp(names[b].tag, w) != 0) return 0;   /* named by something else: stays ambiguous */
        if (next[0] && names[b].ctr[0] && strcmp(names[b].ctr, next) == 0) return 1u << b;
        if (best < 0 || names[b].rank < names[best].rank) best = b;
    }
    return best >= 0 ? 1u << best : 0u;
}
/* The bots a typed line names (a bit each) among `count` name tables. A word that names two bots names neither. */
static inline unsigned ffc_named_in(const char *typed, const ffc_names_t *names, int count) {
    unsigned named = 0;
    if (!typed) return 0;
    char w[24];
    size_t n = 0;
    int over = 0;
    for (const char *p = typed; ; p++) {
        const unsigned char ch = (unsigned char)*p;
        const int letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
        if (letter) {
            if (n + 1 < sizeof(w)) w[n++] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
            else over = 1;
        } else if (ch != '\'' || !ch) {
            if (n && !over) {
                w[n] = 0;
                unsigned hit = 0;
                for (int b = 0; b < count; b++) if (ffc_word_names(&names[b], w, ch == ',' || ch == ':')) hit |= 1u << b;
                if (hit & (hit - 1u)) { char next[8]; ffc_peek_word(ch ? p + 1 : p, next, sizeof(next)); hit = ffc_resolve_shared_tag(names, count, hit, w, next); }   /* two imports of one TAG */
                if (hit && !(hit & (hit - 1u))) named |= hit;
            }
            n = 0; over = 0;
        }
        if (!ch) break;
    }
    return named;
}
static inline unsigned ffc_named(const char *typed) {
    ffc_names_t names[FFB_BOTS];
    for (int b = 0; b < FFB_BOTS; b++) ffc_names_make(b, &names[b]);
    return ffc_named_in(typed, names, FFB_BOTS);
}
typedef struct { int rule, intent, reply; unsigned bot_mask; int addressed; } ffc_parse_t;   /* rule -1: unknown; bot_mask: bit per bot; addressed: a bot was named */
static inline void ffc_parse(const char *typed, ffc_parse_t *out) {
    char text[FFC_TEXT_MAX * 2 + 8];
    ffc_normalise(typed, text, sizeof(text));
    out->rule = -1; out->intent = FFI_UNKNOWN; out->reply = FFC_S_R_UNKNOWN; out->bot_mask = (1u << FFB_BOTS) - 1u; out->addressed = 0;
    int best = 0;
    for (int r = 0; r < FFC_RULES; r++) {
        const int score = ffc_best_phrase(text, ffc_rules[r].phrases);
        if (score > best) { best = score; out->rule = r; out->intent = ffc_rules[r].intent; out->reply = ffc_rules[r].reply; }
    }
    const unsigned named = ffc_named(typed);
    if (named && !ffc_best_phrase(text, ffc_address_all)) { out->bot_mask = named; out->addressed = 1; }
}

/* An intent given to some bots (a bit each): the orders change, the answers are queued. */
static inline void ffc_command(ffc_t *c, int rule, unsigned mask, int addressed) {
    if (rule < 0) {   /* unknown: a shrug from one bot */
        const int who = ffc_speaker(c);
        if (who >= 0) ffc_queue(c, who, FFC_S_R_UNKNOWN, 0.5f);
        return;
    }
    const ffc_rule_t *r = &ffc_rules[rule];
    int answered = 0;
    for (int b = 0; b < FFB_BOTS; b++) {
        if (!(mask >> b & 1u) || b >= c->bots_present) continue;
        ffb_orders_t *o = &c->orders[b];
        if (r->orders.follow >= 0) o->follow = (uint8_t)r->orders.follow;
        if (r->orders.stance >= 0) o->stance = (uint8_t)r->orders.stance;
        if (r->orders.vehicle >= 0) o->vehicle = (uint8_t)r->orders.vehicle;
        if (r->orders.revive_first) o->revive_first_until = c->clock + FFC_REVIVE_FIRST_S;
        if (r->intent == FFI_FOLLOW || r->intent == FFI_FOLLOW_TIGHT) c->regroup_until[b] = c->clock + FFC_REGROUP_S;   /* C01 boot: "come with me" and he stayed */
        if (c->bot_down[b]) continue;   /* a downed bot obeys when it is up, but does not answer */
        /* an addressed bot always answers; a general command is answered by the two most talkative bots up */
        if (addressed || answered < 2) { ffc_queue(c, b, r->reply, 0.4f + 0.7f * (float)answered); answered++; }
    }
}
/* The player's typed line (or a wheel command's text): shown, parsed, obeyed. Returns the rule index, -1 unknown. */
static inline int ffc_player_text(ffc_t *c, const char *typed) {
    char clean[FFC_TEXT_MAX + 1];
    ffc_copy_clean(clean, sizeof(clean), typed);
    if (!clean[0]) return -1;
    ffc_push(c, 0, clean);
    ffc_note_activity(c);
    ffc_parse_t p;
    ffc_parse(clean, &p);
    ffc_command(c, p.rule, p.bot_mask, p.addressed);
    return p.rule;
}
/* An intent by number (the wheel): its rule index, -1 when the table has none */
static inline int ffc_rule_of_intent(int intent) {
    for (int r = 0; r < FFC_RULES; r++) if (ffc_rules[r].intent == intent) return r;
    return -1;
}

/* ---- typing: HID usages to characters (the US layout), the line, send, cancel ---- */
/* The character of a HID usage (0 when it prints nothing): a-z, 0-9, space and - = [ ] \ ; ' ` , . / with Shift. */
static inline char ffc_hid_char(unsigned usage, int shift) {
    static const char plain[] = "-=[]\\#;'`,./";   /* usages 0x2d .. 0x38, 0x32 (non US hash) printed as '#' is never used */
    static const char shifted[] = "_+{}|~:\"~<>?";
    if (usage >= 0x04 && usage <= 0x1d) return (char)((shift ? 'A' : 'a') + (usage - 0x04));
    if (usage >= 0x1e && usage <= 0x27) {
        static const char digits[] = "1234567890", marks[] = "!@#$%^&*()";
        return (shift ? marks : digits)[usage - 0x1e];
    }
    if (usage == 0x2c) return ' ';
    if (usage >= 0x2d && usage <= 0x31) return (shift ? shifted : plain)[usage - 0x2d];
    if (usage >= 0x33 && usage <= 0x38) return (shift ? shifted : plain)[usage - 0x2d];
    return 0;
}
static inline int ffc_key(const uint8_t keys[32], unsigned usage) { return usage < 256 && (keys[usage >> 3] >> (usage & 7) & 1u); }

enum { FFC_TYPE_IDLE, FFC_TYPE_OPEN, FFC_TYPE_TYPING, FFC_TYPE_SENT, FFC_TYPE_CANCELLED };   /* all but IDLE: the keys are the chat's this frame (the caller zeroes the game's input) */
/* keys: the frame's HID key bitmap (controls_input_t.keys). allow: the chat may open now (no report screen, no pause). A key is acted on at its press (an edge), Backspace repeats. */
static inline int ffc_type_update(ffc_t *c, const uint8_t keys[32], int allow, float dt) {
    uint8_t edges[32];
    for (int i = 0; i < 32; i++) edges[i] = (uint8_t)(keys[i] & ~c->keys_prev[i]);
    dce_memcpy(c->keys_prev, keys, 32);
    if (!c->typing) {
        if (allow && (ffc_key(edges, KEY_ENTER) || ffc_key(edges, FFC_HID_T))) {
            c->typing = 1; c->len = 0; c->text[0] = 0; c->repeat_s = 0.0f;
            return FFC_TYPE_OPEN;
        }
        return FFC_TYPE_IDLE;
    }
    if (ffc_key(edges, KEY_ESCAPE)) { c->typing = 0; c->len = 0; c->text[0] = 0; return FFC_TYPE_CANCELLED; }
    if (ffc_key(edges, KEY_ENTER)) {
        c->typing = 0;
        char line[FFC_TEXT_MAX + 1];
        dce_memcpy(line, c->text, sizeof(line));
        c->len = 0; c->text[0] = 0;
        if (line[0]) { ffc_player_text(c, line); return FFC_TYPE_SENT; }
        return FFC_TYPE_CANCELLED;   /* Enter on an empty line closes it */
    }
    const int shift = ffc_key(keys, KEY_LSHIFT) || ffc_key(keys, KEY_RSHIFT);
    for (unsigned u = 0x04; u <= 0x38; u++) {
        if (!ffc_key(edges, u)) continue;
        const char ch = ffc_hid_char(u, shift);
        if (ch >= 0x20 && ch < 0x7f && c->len < FFC_TEXT_MAX) { c->text[c->len++] = ch; c->text[c->len] = 0; }
    }
    if (ffc_key(keys, FFC_HID_BACKSPACE)) {
        int erase = 0;
        if (ffc_key(edges, FFC_HID_BACKSPACE)) { erase = 1; c->repeat_s = 0.4f; }
        else { c->repeat_s -= dt; if (c->repeat_s <= 0.0f) { erase = 1; c->repeat_s = 0.05f; } }
        if (erase && c->len) c->text[--c->len] = 0;
    }
    return FFC_TYPE_TYPING;
}

/* ---- the command wheel ---- */
enum { FFC_WHEEL_NONE, FFC_WHEEL_OPEN, FFC_WHEEL_OPENED, FFC_WHEEL_SENT, FFC_WHEEL_CANCELLED };
/* The wedge text and intent at a position, the vehicle commands replacing the last two while a vehicle is in the arena. */
static inline const ffc_wedge_t *ffc_wedge(const ffc_t *c, int i) {
    if (i < 0 || i >= FFC_WEDGES) return NULL;
    if (c->vehicle && i >= FFC_WEDGES - 2) return &ffc_wedges_vehicle[i - (FFC_WEDGES - 2)];
    return &ffc_wedges[i];
}
/* The wedge a stick points at: 0 up, then clockwise in 45 degree steps; -1 inside the dead zone (30 %). x right, y up, -1..1. */
static inline int ffc_sector(float x, float y) {
    if (shz_vec2_magnitude_sqr(shz_vec2_init(x, y)) < 0.09f) return -1;
    const float ax = shz_fabsf(x), ay = shz_fabsf(y);
    if (ay > 2.4142f * ax) return y > 0 ? 0 : 4;
    if (ax > 2.4142f * ay) return x > 0 ? 2 : 6;
    return y > 0 ? (x > 0 ? 1 : 7) : (x > 0 ? 3 : 5);
}
/* One frame of the wheel. hold: the wheel input is held; x, y: the selecting stick; left / right: D-pad edges (cycle who gets it); cancel: B or Esc edge. Returns FFC_WHEEL_*;
 * FFC_WHEEL_OPENED the frame it opens, SENT when released on a wedge (the command is given and echoed), CANCELLED on release in the middle or B. While it is not NONE the caller
 * zeroes the game's sticks and D-pad (the wheel owns them). */
static inline int ffc_wheel_update(ffc_t *c, int hold, float x, float y, int left, int right, int cancel) {
    if (!c->wheel_open) {
        if (!hold || c->typing || !c->bots_present) return FFC_WHEEL_NONE;
        c->wheel_open = 1; c->wheel_sel = -1; c->wheel_target = 0; c->wheel_x = c->wheel_y = 0.0f;
        return FFC_WHEEL_OPENED;
    }
    c->wheel_x = x; c->wheel_y = y;
    c->wheel_sel = (int8_t)ffc_sector(x, y);
    const unsigned who = (unsigned)c->bots_present + 1u;
    if (right) c->wheel_target = (uint8_t)((c->wheel_target + 1u) % who);
    if (left) c->wheel_target = (uint8_t)((c->wheel_target + who - 1u) % who);
    if (cancel) { c->wheel_open = 0; return FFC_WHEEL_CANCELLED; }
    if (hold) return FFC_WHEEL_OPEN;
    c->wheel_open = 0;
    const ffc_wedge_t *w = c->wheel_sel >= 0 ? ffc_wedge(c, c->wheel_sel) : NULL;
    if (!w) return FFC_WHEEL_CANCELLED;
    const int rule = ffc_rule_of_intent(w->intent);
    char echo[24];
    snprintf(echo, sizeof(echo), "%s", LB(w->label));   /* the player's line is the wedge's words in sentence case (F2: in the player's language) */
    for (size_t i = 1; echo[i]; i++) echo[i] = ffc_lower(echo[i]);
    if (c->wheel_target) {
        char to[32];
        snprintf(to, sizeof(to), "%s, %s", ffc_who_name(c->wheel_target), echo);
        ffc_push(c, 0, to);
    } else ffc_push(c, 0, echo);
    ffc_note_activity(c);
    ffc_command(c, rule, c->wheel_target ? 1u << (c->wheel_target - 1u) : (1u << FFB_BOTS) - 1u, c->wheel_target != 0);
    return FFC_WHEEL_SENT;
}

/* The pad input that opens the wheel, from the live map (a remap follows): the first D-pad direction no action is bound to (DUAL STICK: left is free, #578), else -1 = hold START
 * (a tap of START is the pause menu; the hold opens the wheel). Returns a PAD_D* number or -1. */
static inline int ffc_wheel_pad(const controls_map_t *map) {
    static const int candidates[4] = { PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT };
    for (int k = 0; k < 4; k++) {
        int used = 0;
        for (int a = 0; a < ACT_COUNT && !used; a++)
            for (int s = 0; s < CONTROLS_SLOTS && !used; s++)
                if (controls_bind_input(map->slot[a][s].input) == IN_PAD + candidates[k] || map->slot[a][s].modifier == IN_PAD + candidates[k]) used = 1;
        if (!used) return candidates[k];
    }
    return -1;
}
/* HOLD B (her second playtest: "holding up and using the left stick is hard... hold B instead"): when the pad's B button is only the MELEE button of the live map (DUAL STICK; CLASSIC
 * looks with B and SOUTHPAW walks with it, #578, so there it is not offered), a HOLD of B opens the wheel and a TAP of B is still the melee (ffc_bhold_update below). Returns 1 when B can be the wheel button. */
static inline int ffc_wheel_b(const controls_map_t *map) {
    int melee = 0;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int s = 0; s < CONTROLS_SLOTS; s++)
            if (controls_bind_input(map->slot[a][s].input) == IN_PAD + PAD_B) { if (a != ACT_MELEE || controls_bind_is_hold(&map->slot[a][s])) return 0; melee = 1; }   /* #516: a HOLD on B is not free for the wheel */
    return melee;
}
/* The B button as the wheel's: B is held back from the game until it is known whether it is a tap or a hold. A press of B alone (no L or R held: those make the grenade chords) is "undecided" and
 * is taken out of the pad bits the game reads; released before `thr` seconds it is a TAP: B is given to the game for two frames (the melee comes a tap's length late); held to `thr` it is the WHEEL
 * (the function returns 1 while it is held, B stays out of the game). A B that began as a chord, or while `allowed` was 0 (typing, the overlay, the report), is left alone. pad is the frame's
 * pad bits and is edited. Portable and host tested. */
typedef struct { float held; uint8_t state, inject, prev_down; } ffc_bhold_t;   /* state 0 idle, 1 undecided, 2 wheel, 3 left alone */
static inline int ffc_bhold_update(ffc_bhold_t *h, uint32_t *pad, int allowed, float dt, float thr) {
    const int down = (int)((*pad >> PAD_B) & 1u);
    const int chord = (int)(((*pad >> PAD_L) | (*pad >> PAD_R)) & 1u);
    if (!allowed) {
        h->state = 0; h->inject = 0; h->held = 0.0f; h->prev_down = (uint8_t)down;
        return 0;
    }
    switch (h->state) {
    case 0:
        if (down && !h->prev_down) { if (chord) h->state = 3; else { h->state = 1; h->held = 0.0f; } }
        break;
    case 1:
        if (chord) h->state = 3;                                      /* L or R came down: it is the grenade chord after all */
        else if (down) { h->held += dt; if (h->held >= thr) h->state = 2; }
        else { h->state = 0; h->inject = 2; }                         /* a tap: B goes to the game now */
        break;
    case 2:
    case 3:
        if (!down) h->state = 0;
        break;
    }
    h->prev_down = (uint8_t)down;
    if (h->state == 1 || h->state == 2) *pad &= ~(1u << PAD_B);
    else if (h->inject) { *pad |= 1u << PAD_B; h->inject--; }
    return h->state == 2;
}

/* "HOLD B" / "HOLD D-PAD UP" / "HOLD START": what the hint under the wheel and the controls page say. */
static inline void ffc_wheel_hint_text(const controls_map_t *map, char *out, size_t size) {
    if (ffc_wheel_b(map)) { snprintf(out, size, "HOLD B"); return; }
    const int pad = ffc_wheel_pad(map);
    snprintf(out, size, LB("HOLD %s"), LB(pad == PAD_DUP ? "D-PAD UP" : pad == PAD_DDOWN ? "D-PAD DOWN" : pad == PAD_DLEFT ? "D-PAD LEFT" : pad == PAD_DRIGHT ? "D-PAD RIGHT" : "START"));
}

/* How to chat on this input, for the one line shown the first waves of a run and for the overlay's CONTROLS tab (her first playtest: she HELD START, the quick tap opened the menu, and she never found the
 * wheel). keyboard_only: the scheme is KEYBOARD + MOUSE (no pad to hold). The wheel input is the live map's (ffc_wheel_pad): a D-pad direction no action uses, else START held. */
static inline void ffc_chat_hint_line(const controls_map_t *map, int keyboard_only, char *out, size_t size) {
    if (keyboard_only) { snprintf(out, size, "T OR ENTER: CHAT"); return; }
    if (ffc_wheel_b(map)) { snprintf(out, size, "HOLD B: CHAT WHEEL   (A QUICK TAP: MELEE)"); return; }
    const int pad = ffc_wheel_pad(map);
    if (pad < 0) { snprintf(out, size, "HOLD START: CHAT WHEEL   (A QUICK TAP: MENU)"); return; }
    snprintf(out, size, LB("HOLD %s: CHAT WHEEL   (START: MENU)"), LB(pad == PAD_DUP ? "D-PAD UP" : pad == PAD_DDOWN ? "D-PAD DOWN" : pad == PAD_DLEFT ? "D-PAD LEFT" : "D-PAD RIGHT"));
}
/* The keyboard's line for a pad scheme: a keyboard was found (her second playtest: a keyboard beside the pad on DUAL STICK and "not sure how" to type). port: 0..3 = A..D, negative none (empty). */
static inline void ffc_chat_keyboard_line(int port, char *out, size_t size) {
    if (port < 0 || port > 3) { if (size) out[0] = 0; return; }
    snprintf(out, size, LB("KEYBOARD ON PORT %c: PRESS T TO CHAT"), 'A' + port);
}
/* The overlay's sentence about the wheel: the exact input, what the stick does, and what a tap of START does. */
static inline void ffc_chat_help_line(const controls_map_t *map, char *out, size_t size) {
    if (ffc_wheel_b(map)) { snprintf(out, size, "CHAT WHEEL: HOLD B, STICK PICKS, RELEASE SENDS. A TAP OF B IS STILL THE MELEE"); return; }
    const int pad = ffc_wheel_pad(map);
    if (pad < 0) { snprintf(out, size, "CHAT WHEEL: HOLD START 1/3 S, STICK PICKS, RELEASE SENDS. A TAP OPENS THIS MENU"); return; }
    snprintf(out, size, LB("CHAT WHEEL: HOLD %s, STICK PICKS, RELEASE SENDS. START OPENS THIS MENU"), LB(pad == PAD_DUP ? "D-PAD UP" : pad == PAD_DDOWN ? "D-PAD DOWN" : pad == PAD_DLEFT ? "D-PAD LEFT" : "D-PAD RIGHT"));
}

/* ---- drawing (flat quads and the menu's text; 640 x 480) ---- */
#define FFC_PANEL_X 24
#define FFC_PANEL_W 340
#define FFC_PANEL_BOTTOM 372   /* the last line's baseline: above the HUD's bottom block */
#define FFC_PITCH 16

static inline uint32_t ffc_alpha(uint32_t argb, float a) {
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    return (uint32_t)((float)(argb >> 24) * a) << 24 | (argb & 0xffffffu);
}
static inline float ffc_line_alpha(float age) { return age <= FFC_SHOW_S ? 1.0f : 1.0f - (age - FFC_SHOW_S) / FFC_FADE_S; }

static inline void ffc_draw_wheel(const mw_sink_t *s, const ffc_t *c, const char *hint) {
    static const int dx[8] = { 0, 707, 1000, 707, 0, -707, -1000, -707 }, dy[8] = { -1000, -707, 0, 707, 1000, 707, 0, -707 };
    const int cx = 320, cy = 232, rx = 150, ry = 96, bw = 116, bh = 24;
    s->rect(s->user, 0, 0, 640, 480, 0x66040c18u);
    for (int i = 0; i < FFC_WEDGES; i++) {
        const ffc_wedge_t *w = ffc_wedge(c, i);
        const int x = cx + rx * dx[i] / 1000 - bw / 2, y = cy + ry * dy[i] / 1000 - bh / 2, on = i == c->wheel_sel;
        s->rect(s->user, x, y, bw, bh, on ? MW_ACCENT : 0x99324858u);
        const int tw_ = s->width(s->user, MW_FONT_SMALL, w->label, 100);
        s->text(s->user, MW_FONT_SMALL, x + (bw - tw_) / 2, mw_text_centre_y(MW_FONT_SMALL, 100, y, bh), w->label, on ? 0xff061020u : MW_ITEM, 100);
    }
    const float len2 = shz_vec2_magnitude_sqr(shz_vec2_init(c->wheel_x, c->wheel_y));
    if (len2 > 0.04f) {   /* the pointer: dots along the stick */
        const float inv = 1.0f / shz_sqrtf(len2);
        for (int k = 1; k <= 3; k++) {
            const int px = cx + (int)(c->wheel_x * inv * (float)(16 * k)), py = cy - (int)(c->wheel_y * inv * (float)(11 * k));
            s->rect(s->user, px - 2, py - 2, 5, 5, MW_VALUE);
        }
    }
    const char *to = c->wheel_target ? ffc_who_name(c->wheel_target) : "ALL";
    char line[32];
    snprintf(line, sizeof(line), LB("TO: %s"), LB(to));
    s->rect(s->user, cx - 54, cy - 18, 108, 36, MW_CARD);
    s->rect(s->user, cx - 54, cy - 18, 108, 2, 0xe678cdf5u);
    if (c->wheel_target) s->rect(s->user, cx - 48, cy - 8, 6, 14, ffc_who_argb(c->wheel_target));
    mw_text_fit(s, MW_FONT_SMALL, cx - 38, cy + 4, line, MW_WHITE, 88, 100, 70, 0);
    char footer[96];
    snprintf(footer, sizeof(footer), LB("%s   RELEASE: SEND   B: CANCEL   LEFT / RIGHT: WHO"), hint ? hint : LB("HOLD"));
    mw_text_fit(s, MW_FONT_SMALL, 40, 402, footer, MW_BODY, 560, 100, 70, 0);
}

/* The chat: the last lines with their fade, the typing box, the wheel. hint: the wheel input's words (ffc_wheel_hint_text). Draws nothing when there is nothing to show. */
static inline void ffc_draw(const mw_sink_t *s, const ffc_t *c, const char *hint) {
    if (c->wheel_open) { ffc_draw_wheel(s, c, hint); return; }   /* the wheel owns the screen: no panel under it */
    int shown[FFC_SHOWN], n = 0;
    for (int i = 0; i < c->log_count && n < FFC_SHOWN; i++) {   /* newest first */
        const ffc_line_t *l = &c->log[(c->log_head + FFC_LOG - 1u - (unsigned)i) % FFC_LOG];
        if (l->age >= FFC_SHOW_S + FFC_FADE_S && !c->typing) break;
        if (l->age < FFC_SHOW_S + FFC_FADE_S || c->typing) shown[n++] = (int)((c->log_head + FFC_LOG - 1u - (unsigned)i) % FFC_LOG);
    }
    if (!n && !c->typing) return;
    const int top = FFC_PANEL_BOTTOM - (n ? (n - 1) * FFC_PITCH : 0);
    if (n) s->rect(s->user, FFC_PANEL_X - 6, top - 14, FFC_PANEL_W, n * FFC_PITCH + 6, 0x55040c18u);
    for (int k = n - 1, row = 0; k >= 0; k--, row++) {   /* oldest at the top */
        const ffc_line_t *l = &c->log[shown[k]];
        const float a = c->typing ? 1.0f : ffc_line_alpha(l->age);
        char head[16];
        snprintf(head, sizeof(head), "%s:", ffc_who_name_c(c, l->who));
        const int y = top + row * FFC_PITCH, hw = s->width(s->user, MW_FONT_SMALL, head, 100);
        s->text(s->user, MW_FONT_SMALL, FFC_PANEL_X, y, head, ffc_alpha(ffc_who_argb(l->who), a), 100);
        s->text(s->user, MW_FONT_SMALL, FFC_PANEL_X + hw + 6, y, l->text, ffc_alpha(0xfff0faffu, a), 100);
    }
    if (c->typing) {
        const int y = FFC_PANEL_BOTTOM + 22;
        char box[FFC_TEXT_MAX + 8];
        snprintf(box, sizeof(box), "> %s%s", c->text, ((int)(c->clock * 2.0f) & 1) ? "_" : " ");
        s->rect(s->user, FFC_PANEL_X - 6, y - 14, FFC_PANEL_W, 20, 0x99061020u);
        s->rect(s->user, FFC_PANEL_X - 6, y - 14, FFC_PANEL_W, 2, MW_ACCENT);
        s->text(s->user, MW_FONT_SMALL, FFC_PANEL_X, y, box, MW_WHITE, 100);
    }
}

#endif
