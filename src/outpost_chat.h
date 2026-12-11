#ifndef OUTPOST_CHAT_H
#define OUTPOST_CHAT_H
/* OUTPOST's bio chat: the TALK page's engine and the shared lines' picker (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat; docs/archive/outpost/OUTPOST.md 3.5).
 * Rules and intents, no LLM, no network. Portable C (no KOS), host tested by tests/outpost_chat_test.c; the lines are the text files under tools/assets/outpost_lines/ packed by
 * tools/assets/outpost_lines.py into outpost_lines.bin, which the caller loads (the disc) and hands to oct_img_open: nothing here is resident but the picker's small state.
 *
 * Pieces:
 *   parser    oct_parse(typed, &p): the topic (28 chat topics), the old orders of src/firefight_chat_data.h (a mission still obeys "cover me"), and the slots: a bot (callsign, first name
 *             or surname), an interest (a word of the 16; weapons fold into SNIPING / SHOTGUNS / ROCKETS / TURRETS), an arena. Longest matching phrase wins, as in firefight_chat.h.
 *   memory    oct_mem_t: what a bot "knows", all of it data the game already has: the profile (TAG, gender, interests, five backstory bytes, romance), the contract mask, the last mission,
 *             the global flag word, 16 flags per bot, the affinity bytes. oct_facts() turns it into one 64 bit word the lines are gated on.
 *   picker    oct_pick: the lines of the bot, then of its voice (six shared registers); filtered by affinity tier, facts, gender, the romance gate, the relation and the target; the deepest
 *             tier first, a more specific line before a general one, the bot's own before the voice's; never the same line twice in a row for a bot and topic.
 *   relations a list of pairs (friend, rival, mentor, kin ...): ABOUT <BOT> reads the relation, a pair may have a line of its own.
 *   wheel     oct_wheel: the topics a bot can answer now, in priority order, for the pad (the TALK page paginates 8 at a time).
 * Call sites (menu.c is d2's; the mission hook is the lead's): the TALK page calls oct_parse or oct_wheel, then oct_reply and draws the string; a mission draws the bot's event lines with
 * oct_event_line(roster id, situation) where firefight_chat.h's ffc_pick would use ffb_say (roster ids 0..2 keep their own ffb_say lines). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "firefight_chat.h"
#include "outpost_affinity.h"
#include "outpost_codex.h"
#include "dce_mem.h"

/* O2: a roster word in lower case for a chat line: A-Z, and the capitals of the language's code page (Latin-1 0xC0-0xDE but the sign 0xD7; CP1251 0xC0-0xDF
 * and 0xA8). English names are A-Z: as before. */
static inline char oct_lower(char ch) {
    const unsigned u = (unsigned char)ch;
    const int ru = lang_get() == LANG_RU;
    if (u >= 'A' && u <= 'Z') return (char)(u + 32);
    if (u >= 0xC0 && u <= (ru ? 0xDFu : 0xDEu) && (ru || u != 0xD7)) return (char)(u + 32);
    if (ru && u == 0xA8) return (char)0xB8;
    return ch;
}

/* The TALK page's text area is at least this wide (layout pixels, SMALL face at 100 %): a speaker's name, then the line. A mission's lines (the situations) fit firefight_chat.h's panel. */
#define OCT_TALK_PANEL_W 400

/* ---- topics: the situations of firefight_bots.h, then the chat topics ---- */
enum {
    OCT_T_GREETING = FFC_S_COUNT, OCT_T_HOW_ARE_YOU, OCT_T_WHO_ARE_YOU, OCT_T_BACKSTORY, OCT_T_FAMILY, OCT_T_WHY_JOIN, OCT_T_FAV_WEAPON, OCT_T_DRIVING, OCT_T_FEARS, OCT_T_INTERESTS,
    OCT_T_LIKE_X, OCT_T_ABOUT_BOT, OCT_T_PLATOON, OCT_T_LAST_MISSION, OCT_T_MAP_HISTORY, OCT_T_ADVICE, OCT_T_SKILL, OCT_T_YOU, OCT_T_THANKS, OCT_T_SORRY, OCT_T_JOKE, OCT_T_MUSIC,
    OCT_T_COMPLIMENT, OCT_T_FLIRT, OCT_T_GOODBYE, OCT_T_HELP, OCT_T_UNKNOWN, OCT_T_SMALL_TALK, OCT_T_END
};
#define OCT_TOPICS (OCT_T_END - OCT_T_GREETING)   /* 28 */
#define OCT_ALL_TOPICS OCT_T_END
static const char *const oct_topic_label[OCT_TOPICS] = {   /* the wheel's words, 14 characters at most */
    "HELLO", "HOW ARE YOU", "WHO ARE YOU", "BACKSTORY", "FAMILY", "WHY JOIN", "FAV WEAPON", "DRIVING", "FEARS", "INTERESTS", "LIKE...?", "TEAMMATES?", "THE PLATOON", "LAST MISSION",
    "THIS PLACE", "ADVICE", "SKILL", "ABOUT ME", "THANKS", "SORRY", "A JOKE", "MUSIC", "COMPLIMENT", "FLIRT", "GOODBYE", "HELP", "?", "SMALL TALK",
};
enum { OCT_SLOT_NONE, OCT_SLOT_BOT, OCT_SLOT_INTEREST, OCT_SLOT_MISSION };
static inline int oct_slot_kind(int topic) { return topic == OCT_T_ABOUT_BOT ? OCT_SLOT_BOT : topic == OCT_T_LIKE_X ? OCT_SLOT_INTEREST : topic == OCT_T_MAP_HISTORY ? OCT_SLOT_MISSION : OCT_SLOT_NONE; }

/* ---- the facts the lines are gated on (the same order as tools/assets/outpost_lines.py FACTS) ---- */
enum {
    /* 0..15: this bot */
    OCT_F_TOLD_WHO, OCT_F_TOLD_BACKSTORY, OCT_F_TOLD_FAMILY, OCT_F_TOLD_JOIN, OCT_F_TOLD_FEARS, OCT_F_ASKED_INTEREST, OCT_F_TOLD_FAV, OCT_F_TOLD_SKILL, OCT_F_SECRET, OCT_F_FLIRTED,
    OCT_F_JOKED, OCT_F_THANKED, OCT_F_TALKED_MISSION, OCT_F_TALKED_PLATOON, OCT_F_GREETED, OCT_F_BF_SPARE,
    /* 16..31: the whole game (the low 16 bits of the global word) */
    OCT_F_FIRST_REVIVE, OCT_F_FIRST_LOSS, OCT_F_FIRST_TERMINUS_TRY, OCT_F_BOT_DOWNED, OCT_F_SIM_ONLINE, OCT_F_WON_RUN, OCT_F_LOST_RUN, OCT_F_WON_TERMINUS,
    OCT_F_GF_SPARE0, OCT_F_GF_SPARE1, OCT_F_GF_SPARE2, OCT_F_GF_SPARE3, OCT_F_GF_SPARE4, OCT_F_GF_SPARE5, OCT_F_GF_SPARE6, OCT_F_GF_SPARE7,
    /* 32..: derived by oct_facts */
    OCT_F_LOSS_REAL, OCT_F_SERVICE_RING, OCT_F_WHY_CHIEF, OCT_F_WHY_STORY, OCT_F_LAST_WIN, OCT_F_LAST_LOSS, OCT_F_LAST_NONE, OCT_F_SIDE_FLOOD, OCT_F_SIDE_COVENANT, OCT_F_SIDE_FORERUNNER,
    OCT_F_SHARED_INTEREST, OCT_F_CLEARED_ANY, OCT_F_WALKIN,
    /* 45..52: the arena the question is about (the slot, or the last mission's), set by oct_query_for */
    OCT_F_ARENA0, OCT_F_ARENA1, OCT_F_ARENA2, OCT_F_ARENA3, OCT_F_ARENA4, OCT_F_ARENA5, OCT_F_ARENA6, OCT_F_ARENA7, OCT_F_COUNT
};
/* the line record flags */
enum { OCT_L_FACT = 1, OCT_L_NOT = 2, OCT_L_FLIRT = 4, OCT_L_PM = 8, OCT_L_PF = 16, OCT_L_REL = 32, OCT_L_TARGET = 64 };

/* ---- relations ---- */
enum { OCT_R_NEUTRAL, OCT_R_FRIEND, OCT_R_RIVAL, OCT_R_MENTOR, OCT_R_STUDENT, OCT_R_KIN, OCT_R_PARTNER, OCT_R_ESTRANGED, OCT_R_COUNT };
/* a: the first, b: the second; MENTOR means a mentors b (b sees a STUDENT). Symmetric otherwise. */
typedef struct { uint8_t a, b, rel; } oct_pair_t;
static const oct_pair_t oct_pairs[] = {
    { 0, 1, OCT_R_FRIEND }, { 0, 2, OCT_R_KIN }, { 0, 5, OCT_R_FRIEND }, { 0, 14, OCT_R_MENTOR }, { 0, 10, OCT_R_FRIEND }, { 0, 12, OCT_R_FRIEND },       /* REEF */
    { 1, 11, OCT_R_FRIEND }, { 1, 16, OCT_R_FRIEND }, { 1, 15, OCT_R_FRIEND }, { 1, 2, OCT_R_MENTOR },                                                   /* KILN */
    { 2, 17, OCT_R_FRIEND }, { 2, 8, OCT_R_FRIEND }, { 2, 3, OCT_R_FRIEND },                                                                             /* QUILL */
    { 15, 3, OCT_R_MENTOR }, { 3, 8, OCT_R_FRIEND },                                                                                                     /* FLINT, MOTHBALL */
    { 4, 17, OCT_R_FRIEND }, { 4, 7, OCT_R_FRIEND },                                                                                                     /* SALVE */
    { 5, 14, OCT_R_MENTOR }, { 5, 13, OCT_R_RIVAL }, { 5, 10, OCT_R_FRIEND },                                                                            /* TORQUE */
    { 6, 18, OCT_R_RIVAL }, { 6, 19, OCT_R_FRIEND },                                                                                                     /* SLOE */
    { 7, 12, OCT_R_FRIEND }, { 7, 9, OCT_R_FRIEND }, { 7, 16, OCT_R_RIVAL },                                                                             /* HASP */
    { 9, 19, OCT_R_FRIEND }, { 9, 11, OCT_R_RIVAL }, { 9, 15, OCT_R_ESTRANGED },                                                                         /* BRIGAND */
    { 11, 13, OCT_R_MENTOR }, { 10, 17, OCT_R_FRIEND }, { 10, 8, OCT_R_FRIEND }, { 12, 14, OCT_R_KIN }, { 12, 17, OCT_R_FRIEND }, { 16, 19, OCT_R_FRIEND },
    { 18, 8, OCT_R_FRIEND }, { 18, 14, OCT_R_FRIEND },
};
#define OCT_PAIRS ((int)(sizeof(oct_pairs) / sizeof(oct_pairs[0])))
static const char *const oct_rel_name[OCT_R_COUNT] = { "NEUTRAL", "FRIEND", "RIVAL", "MENTOR", "STUDENT", "KIN", "PARTNER", "ESTRANGED" };
/* how bot a stands to bot b */
static inline int oct_relation(int a, int b) {
    if (a == b || a < 0 || b < 0) return OCT_R_NEUTRAL;
    for (int i = 0; i < OCT_PAIRS; i++) {
        if (oct_pairs[i].a == a && oct_pairs[i].b == b) return oct_pairs[i].rel;
        if (oct_pairs[i].a == b && oct_pairs[i].b == a) return oct_pairs[i].rel == OCT_R_MENTOR ? OCT_R_STUDENT : oct_pairs[i].rel;
    }
    return OCT_R_NEUTRAL;
}

/* ---- the image ---- */
typedef struct { const uint8_t *d; size_t n; unsigned count; size_t pool; } oct_img_t;
#define OCT_VOICE_BASE 32
static inline unsigned oct_u24(const uint8_t *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16; }
/* -> 1 when the image is well formed: the magic, the sizes, the records sorted by (owner, topic), every text offset inside the pool */
static inline int oct_img_open(oct_img_t *im, const void *data, size_t n) {
    const uint8_t *d = (const uint8_t *)data;
    dce_memset(im, 0, sizeof(*im));
    if (!d || n < 12 || memcmp(d, "OLN1", 4) || d[n - 1]) return 0;   /* the pool ends in a NUL (the bake NUL ends every text): a file cut mid-string cannot make a text run past the buffer, as ost_open */
    const unsigned count = (unsigned)d[4] | (unsigned)d[5] << 8;
    const size_t pool = (size_t)d[8] | (size_t)d[9] << 8 | (size_t)d[10] << 16 | (size_t)d[11] << 24;
    if (pool != 12 + 8 * (size_t)count || pool > n) return 0;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *r = d + 12 + 8 * i;
        if (pool + oct_u24(r + 5) >= n) return 0;
        if (i && ((unsigned)r[0] << 8 | r[1]) < ((unsigned)r[-8] << 8 | r[-7])) return 0;
    }
    im->d = d; im->n = n; im->count = count; im->pool = pool;
    return 1;
}
static inline const uint8_t *oct_rec(const oct_img_t *im, unsigned i) { return im->d + 12 + 8 * (size_t)i; }
static inline const char *oct_rec_text(const oct_img_t *im, unsigned i) { return (const char *)(im->d + im->pool + oct_u24(oct_rec(im, i) + 5)); }
static inline unsigned oct_lower_bound(const oct_img_t *im, unsigned owner, unsigned topic) {
    unsigned lo = 0, hi = im->count;
    const unsigned key = owner << 8 | topic;
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        const uint8_t *r = oct_rec(im, mid);
        if (((unsigned)r[0] << 8 | r[1]) < key) lo = mid + 1; else hi = mid;
    }
    return lo;
}

/* ---- memory ---- */
typedef struct {
    char tag[5];
    uint8_t gender, romance;               /* OAF_GENDER_*; the profile switch (default ON) */
    uint8_t backstory[OPX_BACKSTORY];      /* the five choices */
    uint16_t interests;                    /* the player's, a bit each */
    uint32_t cleared;                      /* 24 bit contract mask: bit arena * 3 + side */
    uint8_t last_arena, last_side, last_result;   /* the last mission: arena 0..7, OPX_SIDE_*, 0 none / 1 won / 2 lost */
    uint64_t global;                       /* the global flag word (the low 16 bits are OCT_F_FIRST_REVIVE ..) */
    uint16_t bot_flags[OAF_BOTS];          /* 16 flags a bot */
    uint8_t affinity[OAF_BOTS];
    uint8_t walkin[OAF_BOTS];
} oct_mem_t;

static inline uint64_t oct_facts(const oct_mem_t *m, int bot) {
    uint64_t f = 0;
    if (bot >= 0 && bot < OAF_BOTS) f |= m->bot_flags[bot];
    f |= (uint64_t)(m->global & 0xffffu) << 16;
    if (m->backstory[OPX_B_LOSS] != 5) f |= 1ull << OCT_F_LOSS_REAL;
    if (m->backstory[OPX_B_SERVICE] == 5) f |= 1ull << OCT_F_SERVICE_RING;
    if (m->backstory[OPX_B_WHY] == 4) f |= 1ull << OCT_F_WHY_CHIEF;
    if (m->backstory[OPX_B_WHY] == 5) f |= 1ull << OCT_F_WHY_STORY;
    f |= 1ull << (m->last_result == 1 ? OCT_F_LAST_WIN : m->last_result == 2 ? OCT_F_LAST_LOSS : OCT_F_LAST_NONE);
    if (m->last_result) f |= 1ull << (m->last_side == OPX_SIDE_FLOOD ? OCT_F_SIDE_FLOOD : m->last_side == OPX_SIDE_COVENANT ? OCT_F_SIDE_COVENANT : OCT_F_SIDE_FORERUNNER);
    if (bot >= 0 && bot < OAF_BOTS && (m->interests & opx_people[bot].interests)) f |= 1ull << OCT_F_SHARED_INTEREST;
    if (m->cleared) f |= 1ull << OCT_F_CLEARED_ANY;
    if (bot >= 0 && bot < OAF_BOTS && m->walkin[bot]) f |= 1ull << OCT_F_WALKIN;
    return f;
}
/* the flag a topic sets (oct_mark), -1 none: a topic already said goes to the back of the wheel */
static inline int oct_topic_flag(int topic) {
    switch (topic) {
    case OCT_T_GREETING: return OCT_F_GREETED;       case OCT_T_WHO_ARE_YOU: return OCT_F_TOLD_WHO;   case OCT_T_BACKSTORY: return OCT_F_TOLD_BACKSTORY;
    case OCT_T_FAMILY: return OCT_F_TOLD_FAMILY;     case OCT_T_WHY_JOIN: return OCT_F_TOLD_JOIN;     case OCT_T_FAV_WEAPON: return OCT_F_TOLD_FAV;
    case OCT_T_FEARS: return OCT_F_TOLD_FEARS;       case OCT_T_INTERESTS: return OCT_F_ASKED_INTEREST; case OCT_T_PLATOON: return OCT_F_TALKED_PLATOON;
    case OCT_T_LAST_MISSION: case OCT_T_MAP_HISTORY: return OCT_F_TALKED_MISSION; case OCT_T_SKILL: return OCT_F_TOLD_SKILL; case OCT_T_THANKS: return OCT_F_THANKED;
    case OCT_T_JOKE: return OCT_F_JOKED;             case OCT_T_FLIRT: return OCT_F_FLIRTED;          default: return -1;
    }
}
/* a bot's own flag after it said something about a topic (so a later line can say "as I told you") */
static inline void oct_mark(oct_mem_t *m, int bot, int topic) {
    if (bot < 0 || bot >= OAF_BOTS) return;
    const int f = oct_topic_flag(topic);
    if (f >= 0) m->bot_flags[bot] = (uint16_t)(m->bot_flags[bot] | 1u << f);
}

/* ---- the picker ---- */
typedef struct {
    int bot;            /* roster id, or -1 for a walk-in (voice only) */
    int voice;          /* OPX_V_*, -1: the bot's own */
    int topic;
    int tier;           /* affinity tier */
    int player_female;
    int flirt_ok;
    uint64_t facts;
    int rel, other;     /* relation to `other` (a roster id), -1 none */
} oct_query_t;
typedef struct { uint16_t last[OAF_BOTS + 1][OCT_ALL_TOPICS]; uint32_t rng; } oct_state_t;   /* the line picked last for a bot and topic (record index + 1) */

static inline uint32_t oct_rand(oct_state_t *st) {
    uint32_t x = st->rng ? st->rng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    st->rng = x;
    return x;
}
static inline int oct_voice_of(const oct_query_t *q) { return q->voice >= 0 ? q->voice : q->bot >= 0 && q->bot < OAF_BOTS ? opx_people[q->bot].voice : -1; }

/* one record's rank for this query, or -1 when it does not apply: tier << 5 | specificity << 1 | the bot's own */
static inline int oct_rank(const uint8_t *r, const oct_query_t *q, int own) {
    const unsigned flags = r[3], id = r[4];
    if (r[2] > (unsigned)q->tier) return -1;
    int spec = 0;
    if (flags & OCT_L_FACT) { if (!(q->facts >> id & 1u)) return -1; spec = 1; }
    if (flags & OCT_L_NOT) { if (q->facts >> id & 1u) return -1; spec = 1; }
    if (flags & OCT_L_FLIRT) { if (!q->flirt_ok) return -1; spec = 1; }
    if (flags & OCT_L_PM) { if (q->player_female) return -1; spec = 1; }
    if (flags & OCT_L_PF) { if (!q->player_female) return -1; spec = 1; }
    if (flags & OCT_L_REL) { if (q->rel != -2 && q->rel != (int)id) return -1; spec = 2; }
    if (flags & OCT_L_TARGET) { if (q->other != -2 && q->other != (int)id) return -1; spec = 3; }
    return (int)r[2] << 5 | spec << 1 | (own ? 1 : 0);
}
/* -> the picked record index, or -1 when nothing applies. The deepest rank wins; among equals a random one that is not the last picked; a lone best line that was just said gives way to the next rank. */
static inline int oct_pick_index(const oct_img_t *im, oct_state_t *st, const oct_query_t *q) {
    enum { MAXC = 96 };
    int cand[MAXC], rank[MAXC], n = 0;
    const int voice = oct_voice_of(q);
    for (int pass = 0; pass < 2; pass++) {
        const int owner = pass == 0 ? q->bot : voice >= 0 ? OCT_VOICE_BASE + voice : -1;
        if (owner < 0 || q->topic < 0 || q->topic >= OCT_ALL_TOPICS) continue;
        for (unsigned i = oct_lower_bound(im, (unsigned)owner, (unsigned)q->topic); i < im->count && n < MAXC; i++) {
            const uint8_t *r = oct_rec(im, i);
            if (r[0] != owner || r[1] != q->topic) break;
            const int k = oct_rank(r, q, pass == 0);
            if (k >= 0) { cand[n] = (int)i; rank[n] = k; n++; }
        }
    }
    if (!n) return -1;
    const int slot = q->bot >= 0 && q->bot < OAF_BOTS ? q->bot : OAF_BOTS;
    const int last = (int)st->last[slot][q->topic] - 1;
    int limit = 1 << 30, fallback = -1;
    for (;;) {
        int top = -1;
        for (int i = 0; i < n; i++) if (rank[i] < limit && rank[i] > top) top = rank[i];
        if (top < 0) break;
        int pool[MAXC], pn = 0, first = -1;
        for (int i = 0; i < n; i++) {
            if (rank[i] != top) continue;
            if (first < 0) first = cand[i];
            if (cand[i] != last) pool[pn++] = cand[i];
        }
        if (pn) {
            const int pick = pool[oct_rand(st) % (uint32_t)pn];
            st->last[slot][q->topic] = (uint16_t)(pick + 1);
            return pick;
        }
        if (fallback < 0) fallback = first;
        limit = top;
    }
    if (fallback >= 0) st->last[slot][q->topic] = (uint16_t)(fallback + 1);
    return fallback;
}
static inline const char *oct_pick(const oct_img_t *im, oct_state_t *st, const oct_query_t *q) {
    const int i = oct_pick_index(im, st, q);
    return i < 0 ? NULL : oct_rec_text(im, (unsigned)i);
}
/* does any line apply to this query (a relation or target of -2 matches any)? the wheel asks before it offers a topic */
static inline int oct_any(const oct_img_t *im, const oct_query_t *q) {
    const int voice = oct_voice_of(q);
    for (int pass = 0; pass < 2; pass++) {
        const int owner = pass == 0 ? q->bot : voice >= 0 ? OCT_VOICE_BASE + voice : -1;
        if (owner < 0 || q->topic < 0 || q->topic >= OCT_ALL_TOPICS) continue;
        for (unsigned i = oct_lower_bound(im, (unsigned)owner, (unsigned)q->topic); i < im->count; i++) {
            const uint8_t *r = oct_rec(im, i);
            if (r[0] != owner || r[1] != q->topic) break;
            if (oct_rank(r, q, pass == 0) >= 0) return 1;
        }
    }
    return 0;
}

/* ---- the words a line is filled with ---- */
/* the five backstory choices as short phrases (a line reads "from %H", "after %J", "on %S", "for %W", "lost %L"), 18 characters at most */
static const char *const oct_phrase[OPX_BACKSTORY][OPX_B_OPTIONS] = {
    { "the Earth coast", "an inland town", "a Mars dome city", "Reach", "an outer farm", "a family ship" },
    { "farming", "dock work", "a medic's aide", "flight school", "teaching", "hauling" },
    { "the rifle line", "the hull crews", "the corps", "the cockpit", "logistics", "the ring" },
    { "duty", "a debt", "someone's safety", "revenge", "the Chief", "the story" },
    { "a ship", "a squad", "a home", "a sibling", "a mentor", "nobody" },
};
static const char *const oct_arena_name[8] = { "Landfall", "Salt Pan", "Kestrel Yard", "Varga Ring", "Low Cairn", "Dead Light", "Purgatory", "Terminus" };
/* A bot's name as a word in a line: "Reef", "the sim". */
static inline void oct_bot_word(int bot, char *out, size_t cap) {
    if (!cap) return;
    if (bot < 0 || bot >= OAF_BOTS) { snprintf(out, cap, "%s", LB("someone")); return; }
    if (bot == OAF_SIM) { snprintf(out, cap, "%s", LB("the sim")); return; }
    size_t n = 0;
    for (const char *p = opx_people[bot].callsign; *p && n + 1 < cap; p++, n++) out[n] = (char)(n == 0 ? *p : (*p >= 'A' && *p <= 'Z' ? *p + 32 : *p));
    out[n] = 0;
}
/* %T the TAG (or "Spartan"), %B the other bot, %M an arena, %I an interest in lower case, %H %J %S %W %L the backstory phrases; "%%" is a percent sign. m may be NULL.
 * F-LANG-RU-OCT (#419): every filled word is the player's language (LB, the OUTPOST table), as %I was; the TAG she typed and the callsigns stay as they are. English: the same text. */
static inline void oct_fill(const oct_mem_t *m, const char *in, int other, int interest, int arena, char *out, size_t cap) {
    size_t n = 0;
    if (!cap) return;
    for (size_t i = 0; in[i] && n + 1 < cap; i++) {
        if (in[i] != '%' || !in[i + 1]) { out[n++] = in[i]; continue; }
        char word[32];
        const char *w = word;
        const char c = in[++i];
        word[0] = 0;
        if (c == 'T') w = m && m->tag[0] ? m->tag : LB("Spartan");
        else if (c == 'B') oct_bot_word(other, word, sizeof(word));
        else if (c == 'M') w = LB(arena >= 0 && arena < 8 ? oct_arena_name[arena] : "the site");
        else if (c == 'I') {
            if (interest >= 0 && interest < OPX_INTERESTS) {
                size_t k = 0;
                for (const char *p = LB(opx_interest_name[interest]); *p && k + 1 < sizeof(word); p++, k++) word[k] = oct_lower(*p);   /* O2: the player's language */
                word[k] = 0;
            } else w = LB("that");
        } else if (c == 'H' || c == 'J' || c == 'S' || c == 'W' || c == 'L') {
            const int b = c == 'H' ? OPX_B_HOME : c == 'J' ? OPX_B_JOB : c == 'S' ? OPX_B_SERVICE : c == 'W' ? OPX_B_WHY : OPX_B_LOSS;
            w = LB(m && m->backstory[b] < OPX_B_OPTIONS ? oct_phrase[b][m->backstory[b]] : "somewhere");
        } else if (c == '%') w = "%";
        else { out[n++] = '%'; if (n + 1 < cap) out[n++] = c; continue; }
        for (size_t k = 0; w[k] && n + 1 < cap; k++) out[n++] = w[k];
    }
    out[n] = 0;
}

/* ---- what she types ---- */
typedef struct { uint8_t topic; const char *phrases; } oct_rule_t;
static const oct_rule_t oct_rules[] = {
    { OCT_T_GREETING,    "hi|hello|hey|yo|sup|good morning|good evening|hiya|greetings|howdy|hello there|hey there" },
    { OCT_T_HOW_ARE_YOU, "how are you|how are you doing|how you doing|hows it going|how is it going|whats up|you ok|you okay|are you ok|are you okay|how do you feel|how have you been" },
    { OCT_T_WHO_ARE_YOU, "who are you|your name|introduce yourself|tell me about yourself|what do you do|what is your name|who r u|whats your name" },
    { OCT_T_BACKSTORY,   "backstory|your story|your past|where are you from|where do you come from|hometown|before the war|your history|tell me your story|what was your life like|where were you born" },
    { OCT_T_FAMILY,      "family|your family|any family|got family|siblings|brother|sister|parents|mother|father|kids|husband|wife|partner|girlfriend|boyfriend|married|children" },
    { OCT_T_WHY_JOIN,    "why did you join|why join|why are you here|why the program|why volunteer|what made you join|why did you volunteer|why did you enlist|why did you sign up" },
    { OCT_T_FAV_WEAPON,  "favourite weapon|favorite weapon|best weapon|which weapon|what weapon|what gun do you like|best gun|favourite gun|favorite gun|what do you shoot|your weapon" },
    { OCT_T_DRIVING,     "do you drive|can you drive|how is your driving|how do you drive|are you a good driver|who drives|your driving|ever crashed|good driver|bad driver" },
    { OCT_T_FEARS,       "afraid|scared|fear|fears|frightened|what scares you|are you afraid|worried|nervous|worry|nightmares|scary" },
    { OCT_T_INTERESTS,   "hobbies|hobby|what do you like|what do you do for fun|free time|interests|for fun|what are you into|spare time|pastime|what do you enjoy" },
    { OCT_T_LIKE_X,      "do you like|you like|are you into|do you enjoy|fan of|do you love|do you play|are you a fan|how about|what about" },
    { OCT_T_ABOUT_BOT,   "what do you think of|how do you know|what is he like|what is she like|think of|opinion of|your friend|do you know|about him|about her|are you close to" },
    { OCT_T_PLATOON,     "platoon|the squad|the team|outpost|the detachment|the others|everyone here|the crew|the unit|the program|the detail" },
    { OCT_T_LAST_MISSION,"last mission|last run|how did we do|last time|last fight|how was the last|how did it go|last contract|last op|that last fight" },
    { OCT_T_MAP_HISTORY, "this place|the site|history of|what happened here|tell me about the site|what is this place|this outpost|the platform|history|the debris|the wreck" },
    { OCT_T_ADVICE,      "advice|any tips|tips|give me a tip|what should i do|how do i win|strategy|how do i survive|any pointers|suggestion|how do i get better|teach me" },
    { OCT_T_SKILL,       "what are you good at|your skill|your specialty|specialty|what do you do best|strengths|what can you do|your job|your role|skill|your talent" },
    { OCT_T_YOU,         "what do you think of me|about me|know about me|what do you know about me|who am i|do you know me|what do you know about" },
    { OCT_T_THANKS,      "thanks|thank you|thx|ty|cheers|appreciate it|thanks a lot" },
    { OCT_T_SORRY,       "sorry|my bad|apologies|forgive me|i apologise|i apologize|i was wrong" },
    { OCT_T_JOKE,        "joke|tell me a joke|make me laugh|funny|got a joke|say something funny|know any jokes|tell a joke" },
    { OCT_T_MUSIC,       "music|song|songs|sing|hum|what do you listen to|favourite song|favorite song|band|radio|tune|humming" },
    { OCT_T_COMPLIMENT,  "nice|good job|well done|great job|you are great|youre great|youre good|you are good|thats cool|impressive|awesome|good work|youre the best|you are the best|you rock" },
    { OCT_T_FLIRT,       "flirt|date me|dinner|go out|kiss|romance|handsome|pretty|cute|beautiful|sweetheart|darling|love you|like you|be mine|i like you|you look good|marry me" },
    { OCT_T_GOODBYE,     "bye|goodbye|see you|later|gotta go|good night|farewell|take care|catch you later|im off|see ya|talk later" },
    { OCT_T_HELP,        "what can i ask|what can i say|how does this work|commands|what do you know|options|help|what can we talk about|topics" },
    { OCT_T_SMALL_TALK,  "weather|food|sleep|tired|bored|coffee|tea|lunch|weekend|rain|tonight|today|boring|quiet here|nice day|anything new" },
};
#define OCT_RULES ((int)(sizeof(oct_rules) / sizeof(oct_rules[0])))
/* the interests by their words (weapons fold into the interest they belong to) */
static const char *const oct_interest_words[OPX_INTERESTS] = {
    "vehicles|vehicle|cars|car|trucks|truck|warthog|warthogs|jeep|jeeps|engines|engine",
    "sniping|sniper|snipers|sniper rifle|rifle|rifles|marksman|marksmanship|long range|scope",
    "shotguns|shotgun|breaching|close range",
    "rockets|rocket|launcher|launchers|explosives|grenades|grenade|demolition|bombs|fireworks",
    "running|run|sprinting|sprint|jogging|racing|race",
    "turrets|turret|gun mounts|mounted guns|gunnery|mounted gun",
    "music|songs|song|singing|humming|guitar|bands|band",
    "cooking|cook|food|baking|bread|recipes|recipe|snacks|biscuits",
    "mechanics|mechanic|repairs|repair|fixing|tools|engineering|tinkering|machines",
    "sea|ships|ship|boats|boat|sailing|ocean|tides|water|harbour|harbor",
    "stars|star|astronomy|space|constellations|night sky",
    "books|book|reading|novels|writing|poetry",
    "board games|board game|cards|chess|games|dice|poker|puzzles",
    "dogs|dog|puppy|puppies|pets|pet",
    "war stories|old war stories|the old days|veterans",
    "quiet|silence|peace|calm|solitude|being alone",
};
static const char *const oct_arena_words[8] = { "landfall", "salt pan|saltpan|salt", "kestrel yard|kestrel|shipyard", "varga ring|varga|refinery", "low cairn|cairn|mining town", "dead light|deadlight", "purgatory", "terminus" };

typedef struct {
    int topic, topic_score;       /* OCT_T_*, the length of the phrase that chose it */
    int order_rule, order_score;  /* firefight_chat_data.h ffc_rules[] index (-1 none) and its phrase length: a mission still obeys these */
    int bot, interest, arena;     /* the slots: a roster id, an interest, an arena (-1 none) */
} oct_parse_t;

/* every name a bot answers to, lower case, '|' separated: the callsign, the first name, the surname (hyphens as spaces, as the text is normalised) */
static inline void oct_bot_names(int bot, char *out, size_t cap) {
    ocx_card_t c;
    size_t n = 0;
    if (!cap) return;
    out[0] = 0;
    if (bot < 0 || bot >= OPX_SIM || !ocx_card(bot, &c)) return;
    const char *space = strchr(c.full, ' '), *last = strrchr(c.full, ' ');
    const char *parts[3] = { opx_people[bot].callsign, c.full, last ? last + 1 : c.full };
    const size_t lens[3] = { strlen(parts[0]), space ? (size_t)(space - c.full) : strlen(c.full), strlen(parts[2]) };
    for (int k = 0; k < 3; k++) {
        if (k && n + 1 < cap) out[n++] = '|';
        for (size_t i = 0; i < lens[k] && n + 1 < cap; i++) {
            char ch = parts[k][i];
            out[n++] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch == '-' ? ' ' : ch);
        }
    }
    out[n] = 0;
}
static inline void oct_parse(const char *typed, oct_parse_t *p) {
    char text[FFC_TEXT_MAX * 2 + 8], names[96];
    ffc_normalise(typed, text, sizeof(text));
    p->topic = OCT_T_UNKNOWN; p->topic_score = 0; p->order_rule = -1; p->order_score = 0; p->bot = -1; p->interest = -1; p->arena = -1;
    for (int i = 0; i < OCT_RULES; i++) {
        const int s = ffc_best_phrase(text, oct_rules[i].phrases);
        if (s > p->topic_score) { p->topic_score = s; p->topic = oct_rules[i].topic; }
    }
    for (int r = 0; r < FFC_RULES; r++) {
        const int s = ffc_best_phrase(text, ffc_rules[r].phrases);
        if (s > p->order_score) { p->order_score = s; p->order_rule = r; }
    }
    int hits = 0;
    for (int b = 0; b < OPX_SIM; b++) {
        oct_bot_names(b, names, sizeof(names));
        if (ffc_best_phrase(text, names)) { hits++; p->bot = b; }
    }
    if (hits != 1) p->bot = -1;   /* a word that names two bots names neither */
    int best = 0;
    for (int i = 0; i < OPX_INTERESTS; i++) { const int s = ffc_best_phrase(text, oct_interest_words[i]); if (s > best) { best = s; p->interest = i; } }
    best = 0;
    for (int a = 0; a < 8; a++) { const int s = ffc_best_phrase(text, oct_arena_words[a]); if (s > best) { best = s; p->arena = a; } }
    const int open = p->topic == OCT_T_UNKNOWN || p->topic == OCT_T_SMALL_TALK;
    if (p->bot >= 0 && (open || p->topic == OCT_T_LIKE_X || p->topic == OCT_T_ABOUT_BOT || p->topic == OCT_T_PLATOON)) p->topic = OCT_T_ABOUT_BOT;
    else if (p->interest >= 0 && (open || p->topic == OCT_T_INTERESTS || p->topic == OCT_T_LIKE_X)) p->topic = OCT_T_LIKE_X;
    else if (p->arena >= 0 && (open || p->topic == OCT_T_MAP_HISTORY || p->topic == OCT_T_PLATOON)) p->topic = OCT_T_MAP_HISTORY;
}
/* in a mission: is this an order for the bots (the old rules that change an order, not the thanks and the hellos) rather than a question? */
static inline int oct_wants_order(const oct_parse_t *p) {
    if (p->order_rule < 0 || p->order_score < p->topic_score) return 0;
    const ffc_order_change_t *o = &ffc_rules[p->order_rule].orders;
    return o->follow >= 0 || o->stance >= 0 || o->vehicle >= 0 || o->revive_first;
}

/* ---- the answer ---- */
/* the situation whose lines stand in when a topic has none of its own */
static const int8_t oct_fallback_sit[OCT_TOPICS] = {
    FFC_S_R_HI, -1, FFC_S_R_WHO, -1, -1, -1, FFC_S_R_WEAPON, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, FFC_S_R_THANKS, FFC_S_R_SORRY, FFC_S_R_LOL, -1, FFC_S_R_NICE, -1, -1, -1,
    FFC_S_R_UNKNOWN, -1,
};
typedef struct { int topic, other, interest, arena; } oct_ask_t;   /* what was asked, with its slots (-1 none) */

static inline void oct_query_for(const oct_mem_t *m, int bot, const oct_ask_t *a, oct_query_t *q) {
    dce_memset(q, 0, sizeof(*q));
    q->bot = bot; q->voice = -1; q->topic = a->topic; q->other = a->other; q->rel = a->other >= 0 ? oct_relation(bot, a->other) : -1;
    q->tier = oaf_tier(bot >= 0 && bot < OAF_BOTS ? m->affinity[bot] : 0u);
    q->player_female = m->gender == OAF_GENDER_FEMALE;
    q->facts = oct_facts(m, bot);
    if (a->arena >= 0 && a->arena < 8) q->facts |= 1ull << (OCT_F_ARENA0 + a->arena);
    if (a->interest >= 0 && bot >= 0 && bot < OAF_BOTS) {   /* "do you like X": the shared-interest fact is about X */
        q->facts &= ~(1ull << OCT_F_SHARED_INTEREST);
        if (opx_people[bot].interests & OPX_I(a->interest)) q->facts |= 1ull << OCT_F_SHARED_INTEREST;
    }
    if (bot >= 0 && bot < OAF_BOTS)
        q->flirt_ok = oaf_flirt_allowed(m->romance, m->affinity[bot], opx_people[bot].flirt, opx_people[bot].interested_in, m->gender, m->walkin[bot]);
}
/* The bot's answer to one thing, filled and marked in the memory; never NULL ("..." when nothing applies). */
static inline const char *oct_reply(const oct_img_t *im, oct_state_t *st, oct_mem_t *m, int bot, const oct_ask_t *ask, char *out, size_t cap) {
    oct_ask_t a = *ask;
    if (a.topic == OCT_T_LAST_MISSION && a.arena < 0) a.arena = m->last_arena;
    oct_query_t q;
    oct_query_for(m, bot, &a, &q);
    const char *line = oct_pick(im, st, &q);
    if (!line && a.topic >= OCT_T_GREETING && a.topic < OCT_T_END && oct_fallback_sit[a.topic - OCT_T_GREETING] >= 0) {
        q.topic = oct_fallback_sit[a.topic - OCT_T_GREETING];
        line = oct_pick(im, st, &q);
        if (!line && bot >= 0 && bot < FFB_BOTS) {   /* the main companions' own lines */
            const int n = ffc_variants(bot, q.topic);
            if (n) line = ffb_say[bot][q.topic][oct_rand(st) % (uint32_t)n];
        }
    }
    oct_fill(m, line ? line : "...", a.other, a.interest, a.arena, out, cap);
    oct_mark(m, bot, a.topic);
    return out;
}
/* A situation line for a mission (the roster bot `bot`, or a walk-in: bot -1 with its voice): NULL when the image has none (the caller falls back to ffb_say). m may be NULL. */
static inline const char *oct_event_line(const oct_img_t *im, oct_state_t *st, const oct_mem_t *m, int bot, int voice, int situation, char *out, size_t cap) {
    oct_query_t q;
    dce_memset(&q, 0, sizeof(q));
    q.bot = bot; q.voice = voice; q.topic = situation; q.rel = -1; q.other = -1;
    if (m) { q.tier = oaf_tier(bot >= 0 && bot < OAF_BOTS ? m->affinity[bot] : 0u); q.player_female = m->gender == OAF_GENDER_FEMALE; q.facts = oct_facts(m, bot); }
    const char *line = oct_pick(im, st, &q);
    if (!line) return NULL;
    oct_fill(m, line, -1, -1, -1, out, cap);
    return out;
}

/* A situation line for a friend's imported bot (the Friend ID, a Halo: DCE DEPARTURE; outpost_import_bot.h): the walk-in contract. An import id (21..28) is NEVER an owner: the query has bot -1, so no record is read as "its own" (ids
 * 32.. are the voice banks, OCT_VOICE_BASE) and no bot sized array is read; the lines are its role's voice bank only, gated by its trust tier (at most TRUSTED), with the walk-in fact set. flirt_ok stays 0: an import has no
 * romance line at any tier. A voice outside 0..OPX_VOICES-1 has no lines (NULL). m may be NULL. */
static inline const char *oct_event_line_import(const oct_img_t *im, oct_state_t *st, const oct_mem_t *m, int voice, unsigned affinity, int situation, char *out, size_t cap) {
    if (voice < 0 || voice >= OPX_VOICES) return NULL;
    oct_query_t q;
    dce_memset(&q, 0, sizeof(q));
    q.bot = -1; q.voice = voice; q.topic = situation; q.rel = -1; q.other = -1;
    q.tier = oaf_tier(affinity > OAF_WALKIN_MAX ? OAF_WALKIN_MAX : affinity);
    q.flirt_ok = 0;
    if (m) { q.player_female = m->gender == OAF_GENDER_FEMALE; q.facts = oct_facts(m, -1); }
    q.facts |= 1ull << OCT_F_WALKIN;
    const char *line = oct_pick(im, st, &q);
    if (!line) return NULL;
    oct_fill(m, line, -1, -1, -1, out, cap);
    return out;
}

/* ---- the wheel ---- */
static const uint8_t oct_wheel_order[] = {
    OCT_T_GREETING, OCT_T_WHO_ARE_YOU, OCT_T_BACKSTORY, OCT_T_LAST_MISSION, OCT_T_ABOUT_BOT, OCT_T_LIKE_X, OCT_T_FAMILY, OCT_T_WHY_JOIN, OCT_T_SKILL, OCT_T_FEARS, OCT_T_ADVICE, OCT_T_YOU,
    OCT_T_MAP_HISTORY, OCT_T_PLATOON, OCT_T_MUSIC, OCT_T_JOKE, OCT_T_FLIRT, OCT_T_SMALL_TALK, OCT_T_COMPLIMENT, OCT_T_GOODBYE,
};
#define OCT_WHEEL_MAX ((int)(sizeof(oct_wheel_order) / sizeof(oct_wheel_order[0])))
/* The topics this bot can answer now, new ones first, then the ones already said; max entries at most (OCT_WHEEL_MAX holds all). -> how many. */
static inline int oct_wheel(const oct_img_t *im, const oct_mem_t *m, int bot, uint8_t *out, int max) {
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < OCT_WHEEL_MAX && n < max; i++) {
            const int topic = oct_wheel_order[i];
            const int f = oct_topic_flag(topic);
            const int said = f >= 0 && (m->bot_flags[bot < 0 || bot >= OAF_BOTS ? 0 : bot] >> f & 1u);
            if (said != pass) continue;
            if (topic == OCT_T_LAST_MISSION && !m->last_result) continue;
            oct_ask_t a = { topic, -2, -1, -1 };
            oct_query_t q;
            oct_query_for(m, bot, &a, &q);
            if (topic == OCT_T_FLIRT && !q.flirt_ok) continue;   /* the flirt topic is offered only when the romance gate is open */
            q.rel = -2;   /* any relation / any target: the slot comes after the topic is picked */
            if (!oct_any(im, &q)) {
                const int sit = oct_fallback_sit[topic - OCT_T_GREETING];
                if (sit < 0) continue;
                q.topic = sit;
                if (!oct_any(im, &q)) continue;
            }
            out[n++] = (uint8_t)topic;
        }
    return n;
}
#endif
