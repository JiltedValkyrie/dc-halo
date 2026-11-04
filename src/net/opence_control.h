/* Actual controls -> native completed-tick inputs, OpenCE899219cc:
 * source/game/player_queues_new.c:709-715,1183-1201;
 * source/units/units.h:103-145; port/linux/game/network_distributed.c:2766.
 * No local spawn, clock advancement, inventory simulation or socket ownership.
 * State belongs to the match arena; no new static/heap storage. */
#ifndef DCE_OPENCE_CONTROL_H
#define DCE_OPENCE_CONTROL_H
#include "opence_player_state.h"
#include "../controls.h"

typedef struct {
    uint32_t generation; /* actual connection generation, never zero/reused */
    float yaw, pitch;
    int16_t weapon, grenade, zoom; /* actual native desired selectors, or -1 */
    uint8_t bsp, crouch, blocked, pickup_swap;
    /* pickup_swap is an actual completed native action-hold result from the
     * caller, using the loaded minimum_weapon_swap_ticks; never a guessed timer. */
} opence_control_sample_t;

typedef struct {
    opence_player_input_t sampled, completed;
    uint32_t generation, revision, local_generation;
    int32_t unit_id;
    float edge_trigger;
    uint16_t edges;
    uint8_t valid, clock, ready, blocked;
} opence_control_t;
_Static_assert(sizeof(opence_control_t) <= 160, "native input arena budget");

void opence_control_reset(opence_control_t *s);
/* Sample real controls every render, including zero-simulation-tick frames.
 * Requires the accepted, bound, alive, placed local on-foot inbox. Absent/dead
 * input resets the state and returns 0; malformed arguments return -1 after
 * reset. Player/full object/local generation/content/connection changes reset
 * histories. Selectors are caller-validated native inventory facts; this does
 * not implement weapon/grenade selection, zoom or weapon timing.
 * DCE's melee tap/chord has already been resolved by controls_eval: its pressed
 * action is the melee event. Combined reload/action uses native controller use
 * with host fallback reload, not a simultaneous forced keyboard reload.
 * blocked is the real pause/controller/input-inhibition state: release all
 * actions and pending edges immediately, never replay presses on return. */
int opence_control_sample(opence_control_t *s, const opence_player_state_t *players,
                          const controls_out_t *co, const opence_control_sample_t *sample);
/* Call ONCE for EACH actual completed client simulation tick, even catch-up.
 * client_tick is the pre-increment game_tick time, 0..INT32_MAX-1: the native
 * outer send header needs the subsequent clock value. INT32_MAX is rejected.
 * No invented missing ticks. A duplicate/gap/backward clock returns -1 without
 * changing state; a genuine clock discontinuity requires reset. No wall-time
 * extrapolation and no host tick substituted for the client's completed tick.
 * Returns 1 for a recorded tick, 0 without a current accepted local life. */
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
