/* OUTPOST's TALK page engine: see outpost_talk.h. Halo: DCE DEPARTURE, not OpenCE. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outpost_talk.h"
#include "outpost_team.h"
#include "outpost_files.h"
#include "lang.h"
#include "dce_mem.h"

static void *talk_data;
static oct_img_t talk_img;
static oct_state_t talk_state;
static oct_mem_t talk_mem;
static oaf_run_t talk_run;
static uint8_t talk_base[OAF_BOTS];
static int talk_run_ready;

void outpost_talk_close(void) {
    dce_memset(&talk_img, 0, sizeof(talk_img));
    free(talk_data);
    talk_data = NULL;
}
void outpost_talk_new_run(void) { talk_run_ready = 0; }

static void log_push(menu_t *m, int who, const char *text) {
    if (m->talk_log_n == MENU_TALK_LOG) {
        dce_memmove(m->talk_log[0], m->talk_log[1], sizeof(m->talk_log[0]) * (MENU_TALK_LOG - 1));
        dce_memmove(m->talk_who, m->talk_who + 1, MENU_TALK_LOG - 1);
        m->talk_log_n--;
    }
    snprintf(m->talk_log[m->talk_log_n], sizeof(m->talk_log[0]), "%s", text);
    m->talk_who[m->talk_log_n++] = (uint8_t)who;
}
static void wheel(menu_t *m) {
    m->talk_topic_n = talk_img.d ? oct_wheel(&talk_img, &talk_mem, m->talk_id, m->talk_topics, MENU_TALK_MAX) : 0;
    if (m->talk_sel >= m->talk_topic_n) m->talk_sel = 0;
}
static void run_begin(const menu_t *m) {
    uint16_t interests[OAF_BOTS];
    for (int b = 0; b < OAF_BOTS; b++) { interests[b] = opx_people[b].interests; talk_base[b] = m->op.bot[b].affinity; }
    oaf_run_begin(&talk_run, m->op.interests, interests);
    talk_run_ready = 1;
}

int outpost_talk_open(menu_t *m, int id) {
    outpost_talk_close();
    m->talk_id = id >= 0 && id < OPS_ROSTER ? id : 0;
    m->talk_stage = 0; m->talk_sel = 0; m->talk_log_n = 0; m->talk_topic_n = 0; m->talk_choice_n = 0;
    if (!talk_run_ready) run_begin(m);
    size_t n = 0;
    talk_data = outpost_file_load("outpost_lines.bin", &n);
    if (!talk_data || !oct_img_open(&talk_img, talk_data, n)) {
        outpost_talk_close();
        log_push(m, 1, "NO LINES ON THIS DISC.");
        return 0;
    }
    dce_memset(&talk_state, 0, sizeof(talk_state));
    talk_state.rng = ((uint32_t)(m->op.runs * 2654435761u) ^ (uint32_t)(m->op.earned * 40503u) ^ ((uint32_t)id << 9)) | 1u;
    ot_mem(&m->op, &talk_mem);
    wheel(m);
    return 1;
}

/* the answer to one question: the log, the memory flags, the trust it earns */
static void reply(menu_t *m, int topic, int other, int interest, int arena, const char *what) {
    char out[MENU_TALK_LINE], ask[MENU_TALK_LINE];
    snprintf(ask, sizeof(ask), "%s", what);
    log_push(m, 0, ask);
    const oct_ask_t a = { topic, other, interest, arena };
    oct_reply(&talk_img, &talk_state, &talk_mem, m->talk_id, &a, out, sizeof(out));
    log_push(m, 1, out);
    if (oaf_chat_topic(&talk_run, m->talk_id, (unsigned)(topic - OCT_T_GREETING))) {   /* +1 trust the first time this run, three topics a bot at most */
        const unsigned before = m->op.bot[m->talk_id].affinity, after = oaf_commit(&talk_run, m->talk_id, talk_base[m->talk_id], 0);
        if (after > before) m->op.bot[m->talk_id].affinity = (uint8_t)after;
        talk_mem.affinity[m->talk_id] = m->op.bot[m->talk_id].affinity;
        if (oaf_tier_up(before, after) >= 0) {
            snprintf(ask, sizeof(ask), LB("%s IS NOW %s"), opr_rows[m->talk_id].callsign, LB(oaf_tier_name[oaf_tier(after)]));
            log_push(m, 2, ask);
        }
    }
    ot_mem_store(&m->op, &talk_mem);
    m->op_dirty = 1;
    wheel(m);
}

int outpost_talk_pick(menu_t *m) {
    if (!talk_img.d) return 0;
    if (m->talk_stage == 0) {
        if (m->talk_sel < 0 || m->talk_sel >= m->talk_topic_n) return 0;
        const int topic = m->talk_topics[m->talk_sel], kind = oct_slot_kind(topic);
        const char *label = oct_topic_label[topic - OCT_T_GREETING];
        if (kind == OCT_SLOT_NONE) { reply(m, topic, -1, -1, -1, label); return 1; }
        int n = 0;
        if (kind == OCT_SLOT_BOT) { for (int b = 0; b < OPX_SIM && n < MENU_TALK_MAX; b++) if (b != m->talk_id && m->op.bot[b].state != OPS_BOT_LOCKED) m->talk_choice[n++] = (uint8_t)b; }
        else if (kind == OCT_SLOT_INTEREST) { for (int i = 0; i < OPX_INTERESTS && n < MENU_TALK_MAX; i++) m->talk_choice[n++] = (uint8_t)i; }
        else { for (int a = 0; a < 8; a++) m->talk_choice[n++] = (uint8_t)a; }
        if (!n) { reply(m, topic, -1, -1, -1, label); return 1; }   /* nobody to ask about: the bot answers without */
        m->talk_choice_n = n; m->talk_choice_kind = kind; m->talk_pending = topic; m->talk_stage = 1; m->talk_sel = 0;
        return 1;
    }
    if (m->talk_sel < 0 || m->talk_sel >= m->talk_choice_n) return 0;
    const int v = m->talk_choice[m->talk_sel], kind = m->talk_choice_kind, topic = m->talk_pending;
    char what[MENU_TALK_LINE];
    const char *name = kind == OCT_SLOT_BOT ? opr_rows[v].callsign : kind == OCT_SLOT_INTEREST ? opx_interest_name[v] : opr_arena_names[v];
    snprintf(what, sizeof(what), "%s: %s", oct_topic_label[topic - OCT_T_GREETING], name);
    m->talk_stage = 0; m->talk_sel = 0;
    reply(m, topic, kind == OCT_SLOT_BOT ? v : -1, kind == OCT_SLOT_INTEREST ? v : -1, kind == OCT_SLOT_MISSION ? v : -1, what);
    return 1;
}
