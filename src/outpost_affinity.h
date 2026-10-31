#ifndef OUTPOST_AFFINITY_H
#define OUTPOST_AFFINITY_H
/* OUTPOST affinity: how well a bot knows the player (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no roster, no affinity;
 * docs/archive/outpost/OUTPOST.md 3.2). Portable C (no KOS, no float), host tested by tests/outpost_affinity_test.c.
 *
 * One byte per bot lives in HALOPOST (d2's outpost_save.h): 0 to 100. This header holds the rules and no state of its own beyond the per run tracker:
 *   tiers      0 STRANGER, 1 ACQUAINTED (20), 2 TRUSTED (45), 3 CLOSE (70), 4 BONDED (90).
 *   gains      +1 per wave won together, +2 per revive either way (the bot revives the player or the player revives the bot), +1 per chat topic used once
 *              per run (at most 3 topics a bot a run), a TAG point (the bot's kill within 2 s of the player's hit on the same target) is half a point.
 *              Every gain is x1.5 when the player's interests overlap the bot's by one or more. Counted in HALF points so x1.5 stays exact.
 *              A run adds at most +8 to one bot (OAF_RUN_CAP_HALF 16 half points): it cannot be ground in one sitting. The byte only moves at oaf_commit.
 *   benefits   see oaf_perks(): each is small and every affinity perk is at most 10 % of its stat (OAF_PERK_CAP_PM); the plan's T4 "revive -20 %" is
 *              10 % here because docs/archive/outpost/OUTPOST.md 3.7 (later, her rule: no stat gains more than 10 % from OUTPOST sources) wins; outpost_caps.h (03) sums
 *              these with the armour and the base and clamps again.
 *   romance    a profile switch (default ON). A flirt line needs the switch, tier CLOSE or more, the bot's flirt flag and the player's gender in the
 *              bot's interested_in mask. Text only: nothing here changes a stat or the story.
 *   walk-ins   field recruits (docs/archive/outpost/OUTPOST.md 8.2) stop at TRUSTED (69): no deep topics, no flirt.
 *   CHIEF (SIM) the reward entry starts at TRUSTED (OAF_SIM_START) and has no chat of his own.
 * Call sites (level.c, once the slot -> roster id indirection of d2 exists; the bot is the roster id): oaf_run_begin at the run's start; oaf_wave_won(run, mask of
 * the bots in the match) when a wave is cleared; oaf_revived where firefight_revive.h finishes a revive; oaf_player_hit / oaf_bot_kill from the damage path (the
 * tag-team); oaf_chat_topic from the TALK page and the in-match chat; oaf_commit for every bot at the report screen; oaf_tag_score into the score. */
#include <stdint.h>

#define OAF_BOTS 21                /* the 20 recruitable bots (roster ids 0..19) and the reserved reward entry (id 20) */
#define OAF_SIM 20                 /* the reward entry CHIEF (SIM) */
#define OAF_MAX 100
#define OAF_WALKIN_MAX 69          /* a walk-in recruit stops at TRUSTED */
#define OAF_SIM_START 45           /* the reward entry starts TRUSTED */
#define OAF_RUN_CAP_HALF 16u       /* +8 points a run, in half points */
#define OAF_TOPICS_PER_RUN 3u      /* chat topics that pay +1 a bot a run */
#define OAF_TAG_WINDOW_S 2.0f      /* the bot's kill within this long of the player's hit on the same target is a TAG point */
#define OAF_PERK_CAP_PM 100        /* no affinity perk is more than 10 % (permille) */
#define OAF_LAST_STAND_PAUSE_S 3.0f

enum { OAF_STRANGER, OAF_ACQUAINTED, OAF_TRUSTED, OAF_CLOSE, OAF_BONDED, OAF_TIERS };
static const uint8_t oaf_tier_min[OAF_TIERS] = { 0, 20, 45, 70, 90 };
static const char *const oaf_tier_name[OAF_TIERS] = { "STRANGER", "ACQUAINTED", "TRUSTED", "CLOSE", "BONDED" };

static inline int oaf_tier(unsigned affinity) {
    int t = 0;
    for (int i = 1; i < OAF_TIERS; i++) if (affinity >= oaf_tier_min[i]) t = i;
    return t;
}
/* points still needed for the next tier, 0 at BONDED (the roster card shows it) */
static inline unsigned oaf_to_next(unsigned affinity) {
    const int t = oaf_tier(affinity);
    return t + 1 < OAF_TIERS ? oaf_tier_min[t + 1] - affinity : 0u;
}

/* The interests (a 16 bit mask, docs/archive/outpost/OUTPOST.md 3.3): do the player's and the bot's share one? */
static inline int oaf_overlap(uint16_t player_interests, uint16_t bot_interests) { return (player_interests & bot_interests) != 0; }

/* ---- the benefits ---- */
typedef struct {
    uint8_t uses_tag;          /* T1: the bot says the player's TAG */
    uint8_t tag_team_x100;     /* T2: the score of TAG points x1.25 (100 = x1.00) */
    int16_t accuracy_pm;       /* T3: +5 % accuracy (permille) */
    uint8_t follow_once;       /* T3: follows on TIGHT without being asked twice */
    int16_t revive_pm;         /* T4: this bot's revive time (permille, negative = faster), stacks with MEDIC (oaf_revive_scale_pm) */
    uint8_t deep_topics;       /* T4: the deeper chat topics open */
    uint8_t last_stand;        /* T5: once a run the bot reaches a downed player first and the wave timer pauses OAF_LAST_STAND_PAUSE_S */
} oaf_perks_t;

/* The plan's T1..T5 are the five tiers in order (T5 = BONDED); each tier keeps the perks of the tiers below it. */
static const oaf_perks_t oaf_perks_table[OAF_TIERS] = {
    { 1, 100,   0, 0,    0, 0, 0 },   /* STRANGER: the bot already says the TAG */
    { 1, 125,   0, 0,    0, 0, 0 },   /* ACQUAINTED: TAG points are worth x1.25 */
    { 1, 125,  50, 1,    0, 0, 0 },   /* TRUSTED: +5 % accuracy, follows on TIGHT at once */
    { 1, 125,  50, 1, -100, 1, 0 },   /* CLOSE: revive time -10 % (the plan said -20 %, see the cap), deeper chat topics, flirt lines (romance on) */
    { 1, 125,  50, 1, -100, 1, 1 },   /* BONDED: the last stand */
};
static inline oaf_perks_t oaf_perks(unsigned affinity) { return oaf_perks_table[oaf_tier(affinity)]; }

/* ---- the per run tracker ---- */
typedef struct {
    uint8_t half[OAF_BOTS];          /* half points gained this run, <= OAF_RUN_CAP_HALF */
    uint8_t topics[OAF_BOTS];        /* how many topics have paid this run */
    uint32_t topic_seen[OAF_BOTS];   /* topic bits already paid this run (topic ids below 32) */
    uint32_t last_stand_used;        /* bit per bot: the last stand was used this run */
    uint8_t overlap[OAF_BOTS];       /* 1: x1.5 on this bot's gains (set by oaf_run_begin from the interests) */
    uint16_t tag_points[OAF_BOTS];   /* TAG points banked this run */
    int32_t hit_target;              /* the player's last hit: the target id and when (seconds on the caller's clock) */
    float hit_time;
} oaf_run_t;

/* player_interests and bot_interests[id] decide the x1.5; bot_interests may be NULL (no bonus). */
static inline void oaf_run_begin(oaf_run_t *r, uint16_t player_interests, const uint16_t *bot_interests) {
    *r = (oaf_run_t){ 0 };
    r->hit_target = -1;
    r->hit_time = -1000.0f;
    if (bot_interests) for (int b = 0; b < OAF_BOTS; b++) r->overlap[b] = (uint8_t)oaf_overlap(player_interests, bot_interests[b]);
}

/* base half points (2 = one point) with the x1.5 and the run cap applied -> half points actually banked */
static inline unsigned oaf_gain_half(oaf_run_t *r, int bot, unsigned base_half) {
    if (bot < 0 || bot >= OAF_BOTS || bot == OAF_SIM) return 0;
    unsigned h = r->overlap[bot] ? (base_half * 3u + 1u) / 2u : base_half;
    if (r->half[bot] + h > OAF_RUN_CAP_HALF) h = OAF_RUN_CAP_HALF - r->half[bot];
    r->half[bot] = (uint8_t)(r->half[bot] + h);
    return h;
}
/* a wave cleared with these bots in the match (a bit per roster id < 32): +1 each */
static inline void oaf_wave_won(oaf_run_t *r, uint32_t present_mask) {
    for (int b = 0; b < OAF_BOTS && b < 32; b++) if (present_mask >> b & 1u) oaf_gain_half(r, b, 2u);
}
/* a revive finished, either way: the bot is the one revived or the one reviving: +2 */
static inline void oaf_revived(oaf_run_t *r, int bot) { oaf_gain_half(r, bot, 4u); }
/* a chat topic used with the bot (topic id < 32): +1 the first time this run, for at most OAF_TOPICS_PER_RUN topics. -> 1 when it paid */
static inline int oaf_chat_topic(oaf_run_t *r, int bot, unsigned topic) {
    if (bot < 0 || bot >= OAF_BOTS || topic >= 32u || bot == OAF_SIM) return 0;
    if (r->topic_seen[bot] >> topic & 1u) return 0;
    r->topic_seen[bot] |= 1u << topic;
    if (r->topics[bot] >= OAF_TOPICS_PER_RUN) return 0;
    r->topics[bot]++;
    oaf_gain_half(r, bot, 2u);
    return 1;
}

/* Tag-team: the player's hit on a target (an actor id) at time t, then the bot's kill of the same target within OAF_TAG_WINDOW_S of it. -> 1 when it was a TAG point */
static inline void oaf_player_hit(oaf_run_t *r, int32_t target, float t) { r->hit_target = target; r->hit_time = t; }
static inline int oaf_bot_kill(oaf_run_t *r, int bot, int32_t target, float t) {
    if (bot < 0 || bot >= OAF_BOTS || target < 0 || target != r->hit_target) return 0;
    if (t < r->hit_time || t - r->hit_time > OAF_TAG_WINDOW_S) return 0;
    r->hit_target = -1;                                  /* one TAG per hit */
    if (r->tag_points[bot] < 0xffffu) r->tag_points[bot]++;
    oaf_gain_half(r, bot, 1u);
    return 1;
}
/* The score the TAG points are worth (base 10 each; x1.25 from ACQUAINTED: T2). `affinity` is the bot's byte before this run. */
static inline unsigned oaf_tag_score(const oaf_run_t *r, int bot, unsigned affinity) {
    if (bot < 0 || bot >= OAF_BOTS) return 0;
    const unsigned base = 10u * r->tag_points[bot];
    return base * oaf_perks(affinity).tag_team_x100 / 100u;
}

/* The byte after this run: + ceil(half / 2) (<= 8), clamped to OAF_MAX or, for a walk-in, OAF_WALKIN_MAX; the reward entry never moves. */
static inline unsigned oaf_commit(const oaf_run_t *r, int bot, unsigned affinity, int walkin) {
    if (bot < 0 || bot >= OAF_BOTS || bot == OAF_SIM) return affinity;
    unsigned a = affinity + (r->half[bot] + 1u) / 2u;
    const unsigned cap = walkin ? OAF_WALKIN_MAX : OAF_MAX;
    if (a > cap) a = affinity > cap ? affinity : cap;     /* never lowers a byte that is already over the cap */
    return a;
}
/* The tier the bot reached during this run, if it crossed one (the report shows "KILN IS NOW TRUSTED"): the new tier or -1 */
static inline int oaf_tier_up(unsigned before, unsigned after) { return oaf_tier(after) > oaf_tier(before) ? oaf_tier(after) : -1; }

/* the revive time of a bot as permille of normal (1000 = normal): the MEDIC skill (-250) plus this perk, never faster than -40 % */
static inline int oaf_revive_scale_pm(unsigned affinity, int medic) {
    int pm = 1000 + oaf_perks(affinity).revive_pm + (medic ? -250 : 0);
    return pm < 600 ? 600 : pm;
}
/* the bot's accuracy as permille of its base (1000 = base) */
static inline int oaf_accuracy_scale_pm(unsigned affinity) { return 1000 + oaf_perks(affinity).accuracy_pm; }
/* T5: may the last stand fire now? -> 1 and marks it used for the run, else 0 */
static inline int oaf_last_stand(oaf_run_t *r, int bot, unsigned affinity) {
    if (bot < 0 || bot >= OAF_BOTS || !oaf_perks(affinity).last_stand || (r->last_stand_used >> bot & 1u)) return 0;
    r->last_stand_used |= 1u << bot;
    return 1;
}

/* ---- the romance flavour (text only) ---- */
enum { OAF_GENDER_MALE, OAF_GENDER_FEMALE };
/* may this bot use a flirt line now? romance: the profile switch (default ON); interested_in: bit 0 male, bit 1 female; walkin: a field recruit never flirts */
static inline int oaf_flirt_allowed(int romance, unsigned affinity, int bot_flirts, unsigned interested_in, int player_gender, int walkin) {
    return romance && bot_flirts && !walkin && oaf_tier(affinity) >= OAF_CLOSE && (interested_in >> (player_gender ? 1 : 0) & 1u);
}
#endif
