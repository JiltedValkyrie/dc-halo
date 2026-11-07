/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Actual controls -> native completed-tick inputs, OpenCE899219cc:
 * source/game/player_queues_new.c:709-715,1183-1201;
 * source/units/units.h:103-145; port/linux/game/network_distributed.c:2766.
 * No local spawn, clock advancement, inventory simulation or socket ownership.
 * State belongs to the match arena; no new static/heap storage. */
#ifndef DCE_OPENCE_CONTROL_H
#define DCE_OPENCE_CONTROL_H
#include "opence_player_state.h"
#include "../../controls.h"

typedef struct {
    uint32_t generation; /* actual connection generation, never zero/reused */
    int32_t observed_host_tick; /* latest accepted distributed sender tick, -1 before one */
    float yaw, pitch;
    int16_t weapon, grenade, zoom; /* actual native desired selectors, or -1 */
    uint8_t bsp, crouch, blocked, pickup_swap, clock_held;
    /* pickup_swap compares actual observed controller hold ticks with loaded
     * minimum_weapon_swap_ticks, not completed simulation ticks. Native input
     * first down frame=1, subsequent=clamp(1+held_ms*30/1000,2,255), release or
     * inhibition=0 (input_xbox.c391-423, player_control.c1380-1477). Caller owns
     * real button-down timestamp; zero-simulation frames still update input. */
} opence_control_sample_t;

typedef struct {
    opence_player_input_t sampled, completed;
    uint32_t generation, revision;
    int32_t sample_tick, next_tick;
    float edge_trigger;
    uint16_t edges, latched;
    uint8_t valid, clock, ready, blocked, fresh, next_valid, slot, padding;
} opence_control_t;
_Static_assert(sizeof(opence_control_t) <= 160, "native input arena budget");

void opence_control_reset(opence_control_t *s);
/* Sample real controls every render, including zero-simulation-tick frames.
 * Requires the accepted immutable local PLAYER roster, not a living unit.
 * Death, missing unit, and respawn preserve player input/button histories.
 * Connection/content/player changes reset histories; malformed arguments
 * return-1 after reset, absent session returns0. Selectors are caller-validated
 * native inventory/control facts (also while dead); this does
 * not implement weapon/grenade selection, zoom or weapon timing.
 * DCE's melee tap/chord has already been resolved by controls_eval: its pressed
 * action is the melee event. Combined reload/action uses native controller use
 * with host fallback reload, not a simultaneous forced keyboard reload.
 * blocked is real input inhibition: release pending actions immediately, but
 * retain historical completed ticks. clock_held resets pending frame flags as
 * native queue_push642-658 does. Every held flag/max trigger survives zero-tick
 * frames; after a tick, the next sample begins a new frame accumulation. */
int opence_control_sample(opence_control_t *s, const opence_player_state_t *players,
                          const controls_out_t *co, const opence_control_sample_t *sample);
/* Read-only action for the NEXT actual simulation tick. The native one-shot
 * latch is applied here; completed history retains RAW flags. A catch-up frame
 * reuses its raw sampled action, with action/melee/reload/light latched after
 * the first tick. Returns1,0 without a fresh sample, or-1 for bad arguments.
 * Does not advance time, consume edges, append history or grant a send. */
int opence_control_action(const opence_control_t *s, opence_player_input_t *out);
/* Real forward host-clock correction only. Establishes the next actual tick
 * after the jump, preserving completed4buttons and the native latch. Discards
 * pending frame accumulation and unsent bookkeeping, requiring a fresh sample.
 * No synthetic history/completion/send. Session/content changes use reset. */
int opence_control_rebase(opence_control_t *s, int32_t next_actual_tick);
/* Call ONCE for EACH actual completed client simulation tick, even catch-up.
 * client_tick is the pre-increment game_tick time, 0..INT32_MAX-1: the native
 * outer send header needs the subsequent clock value. INT32_MAX is rejected.
 * No invented missing ticks. A duplicate/gap/backward clock returns -1 without
 * changing state; a genuine forward clock correction requires rebase. No wall-time
 * extrapolation and no host tick substituted for the client's completed tick.
 * Returns1 for a recorded tick,0 without a fresh accepted player sample. */
int opence_control_complete(opence_control_t *s, int32_t client_tick);
/* One native UDP frame (60 B) for the newest completed tick, at most once.
 * Embedded action/history is stamped T; outer header is T+1, matching
 * game_time.c:510-517 and network_distributed.c:2785,2795,1013,1133.
 * Caller sends with the retained native transport; a failed UDP attempt is
 * covered only by the next four actual button-history ticks, not fake retries.
 * Short capacity leaves the pending frame available. Never sends from sample
 * alone. No native readiness or gameplay capability is granted by this API. */
size_t opence_control_take(opence_control_t *s, void *frame, size_t capacity);
#endif
