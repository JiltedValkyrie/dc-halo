/* Main RAM policy of the optional load stages, pure so the host can pin it (tests/ram_policy_test.c, tests/test_ram_ladder.py).
 *
 * The Chief's body (level.c player_body_load) is the player's death body AND, on a map with vehicles.bin, the seated driver: sync_vehicle_placements draws the
 * seated Chief from it and vehicle_seats_setup reads the seat clips from its graph. Without it no Chief is drawn in the Warthog (a30, 2026-10-24, 06db5b1's guard
 * declined it when free RAM < body + render buffers + 256 KB). So: a map with vehicles asks only for the render buffers beyond the body (the one allocation that
 * must still succeed after it); the cushion stays for a map without vehicles, where the body is cosmetic. The RAM a vehicle map needs comes from the ladder steps
 * (docs/archive/campaign/RAM_DEGRADE_LADDER.md, tools/assets/ram_ladder.json) that are optional BY DATA, never from this reserve. */
#ifndef RAM_POLICY_H
#define RAM_POLICY_H

#include <stddef.h>

static inline size_t player_body_reserve(int vehicle_map, size_t render_bytes, size_t cushion) {
    return render_bytes + (vehicle_map ? 0u : cushion);
}

/* 1: the body loads. A vehicle map is declined only when the heap cannot hold the body and the render buffers at all. */
static inline int player_body_fits(int vehicle_map, size_t free_ram, size_t body_bytes, size_t render_bytes, size_t cushion) {
    return free_ram >= body_bytes + player_body_reserve(vehicle_map, render_bytes, cushion);
}

#endif
