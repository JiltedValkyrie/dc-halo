/* The decisions of the conversation gates (FEATURE_GAPS F26), portable and host tested by tests/conv_gate_test.c (tests/test_conv_gate.py); src/level.c conv_gate_frame feeds them.
 * OpenCE: ai/ai_communication.c :4155-4172 (a conversation with `keep trying to play` and a trigger distance cannot begin while the nearest participant is farther from the player),
 * ai/action_converse.c :80-130 action_converse_perform (a participant runs to the player: in range when the prop is fully visible and closer than the run distance, or closer than 0.7 wu;
 * failed when it cannot get there), ai_communication.c :5337-5375 (a line flagged wait_until_speaker_nearby / wait_until_everyone_nearby waits while a participant it names is
 * still running and not in range).
 * Halo: DCE ADAPTATIONS (each so a conversation can never hang): a run that is not in range after CONV_RUN_TICKS has failed; a begin hold ends after CONV_BEGIN_TICKS (OpenCE keeps
 * trying for ever); the compiled waits have their own hard timeouts (convert_campaign.py CONVERSATION_*_TIMEOUT). */
#ifndef DCE_CONV_GATE_H
#define DCE_CONV_GATE_H

#include <stdint.h>

#define CONV_RUN_TICKS (12 * 30)      /* a participant that is not in range after 12 s has failed */
#define CONV_BEGIN_TICKS (45 * 30)    /* the begin hold ends after 45 s */
#define CONV_NEAR_WU 0.7f             /* action_converse.c: in range at once under this distance */
enum { CONV_RUNNING = 0, CONV_IN_RANGE = 1, CONV_FAILED = 2 };

/* action_converse_perform's in_range test: `visible` = the prop's visibility is full (a clear line to the player). */
static inline int conv_in_range(float distance, float run_to, int visible) {
    return distance < CONV_NEAR_WU || (distance < run_to && visible);
}

/* One game tick of one running participant: failed when the unit is gone or dead, the player is dead, or CONV_RUN_TICKS passed; in range as above. `ticks` counts the ticks run so far. */
static inline int conv_run_step(int alive, int player_dead, int in_range, uint16_t *ticks) {
    if (!alive || player_dead || *ticks >= CONV_RUN_TICKS) return CONV_FAILED;
    if (in_range) return CONV_IN_RANGE;
    if (*ticks < 0xffff) (*ticks)++;
    return CONV_RUNNING;
}

/* The begin hold: keep trying and a trigger distance, a participant exists, and the nearest is outside it, for at most CONV_BEGIN_TICKS from the begin. */
static inline int conv_begin_hold(int keep_trying, float trigger_distance, int participants, float nearest, uint32_t elapsed_ticks, int player_dead) {
    return keep_trying && trigger_distance > 0.0f && participants > 0 && !player_dead && elapsed_ticks < CONV_BEGIN_TICKS && nearest > trigger_distance;
}

/* A flagged line holds while a participant it names is still running: kind 1 the speaker's, kind 2 everyone's. `state` per participant (CONV_*), `participant` their index. */
static inline int conv_line_hold(int kind, int speaker, int count, const uint8_t *state, const uint8_t *participant) {
    for (int k = 0; k < count; k++)
        if (state[k] == CONV_RUNNING && (kind == 2 || participant[k] == speaker)) return 1;
    return 0;
}

#endif
