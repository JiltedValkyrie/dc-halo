/* #569 MULTIPLAYER: Zanzibar's house gate. MP ELF only (level.c mp_gate_*).
 * The gate's moving parts (two halves, two locks, four bars, two folding ramps of two pieces) are prop rows of the arena's .pl, each its own model; the keypad on
 * the gate house wall opens the gate. gate_<arena>.bin in the host folder (tools/assets/h2_gate.py) says how they move:
 *   head 100 B  'DCGT', version u32 (2), parts u32, frames u32, rate f32 (position a second), sound tag u32 (0xFFFFFFFF none), gate position f32 x3,
 *               gate yaw pitch roll f32 x3, gate centre f32 x3 (world: the sound), keypad centre f32 x3, keypad forward f32 x3 (world, unit), keypad radius f32,
 *               keypad flags u32 (MP_GATE_KEY_*), acceleration f32 (position a second squared; 0: full speed in one tick),
 *               opened sound tag u32 (0xFFFFFFFF none)
 *   parts       x 32 B { model tag u32, flags u32 (bit 0 solid until open), box lo f32 x3, box hi f32 x3 (the part's own space) }
 *   frames      parts x frames x 28 B { rotation quaternion x y z w f32 x4, position f32 x3 }: the part's space -> the gate's model space; frame 0 closed
 * Rules (OpenCE, the semantics a control and a machine have there):
 *   the keypad is a control (devices/device_controls.c :137-146, :164-190): offered while the player on foot is within its radius + the biped's 0.45
 *   (objects_in_sphere), the aim line meets its sphere (math/real_math.c fast_vector_intersects_sphere), from the front only when its model has a "front"
 *   marker (devices.c:1075-1094 device_frontfacing; Zanzibar's keypad has none: both sides), and the gate can still change (devices.c:895-927: not usable,
 *   power below 1.0 or already changed refuse); the gate's group changes only once (scenario device group flags 1, devices.c:760-790, :321-322), so it
 *   opens once and stays; a machine is an obstacle until fully open (objects.c:3288-3296; for paths ai/path_obstacles.c:217-228: position 1.0), so the parts'
 *   boxes are solid until then; the position accelerates toward 1.0 once a tick (devices.c:470-507, math/real_math.c:3051-3141 accelerate_to_position) at the
 *   machine's acceleration and rate (Zanzibar: mach +0xCC 900 a second squared, +0xC8 0.2 a second: open in 5 s), as OpenCE's runtime powered position
 *   acceleration and velocity (devices/device_definitions.h:78-79).
 * DEPARTURES: the action is the reload button HELD (SWAP_HOLD_TICKS, as a weapon take). Two reasons: Dreamcast correctness (action and reload share one button
 * here, so a tap must still reload) and Halo 2's gate (its prompt is "Hold ... to open the gate"). A round puts the gate back: every round is a fresh load
 * (OpenCE has no rounds and places a device once per map load, game.c:709). The host owns the gate: ITEMS bit MP_ITEM_SYNC_GATE_BIT (mp_damage.h).
 * The open sound plays at the gate on every machine when its gate starts to open (Halo 2: the
 * machine's positive start effect). The opened sound plays when the position reaches 1.0 (its
 * positive stop effect; OpenCE devices/devices.c 510-522, Halo 2 devices.cpp 1295-1298). A guest
 * that joins to a gate already open hears neither. */
#ifndef DCE_MP_GATE_H
#define DCE_MP_GATE_H

#define MP_GATE_HEAD_BYTES 100u
#define MP_GATE_VERSION 2u
#define MP_GATE_PART_BYTES 32u
#define MP_GATE_FRAME_BYTES 28u
#define MP_GATE_PARTS_MAX 16u
#define MP_GATE_FRAMES_MAX 64u
#define MP_GATE_PART_SOLID 1u
#define MP_GATE_ARENA "zanzibar"   /* the arena whose gate moves (mp_maps.MP_H2_GATES) */
#define MP_GATE_KEY_BOTH_SIDES 1u   /* the keypad's model has no "front" marker */
#define MP_GATE_KEY_NOT_USABLE 2u   /* scenario not usable, or its power group below 1.0 */

/* Halo 2's own line (zanzibar.map's English strings: "Hold <action button> to open the gate"); %s is the button's name. */
#define MP_GATE_PROMPT "Hold %s to open the gate"

#endif
