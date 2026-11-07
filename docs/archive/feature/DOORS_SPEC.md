# Doors and device machines: OpenCE behaviour on the Dreamcast (spec)

Status: **wip** (2026-10-16). Coded and host tested, dev image not yet built or booted. Build to `out/halo-dce-dev.cdi` only.
Never promote, never boot the emulator (user does). Roadmap row D: [../../ROADMAP.md](../../ROADMAP.md).

The plan text below is the approved plan. The "As built" section right after this note lists where the code differs; where the
plan and the as-built list disagree, the as-built list wins and the user-facing description is in
[../../CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) (Devices).

## As built (differences from the plan text)

1. `campaign_door_t` is 128 B, not 132: `DOOR_ROW = "<4I8f6I7fI5fI"` is 12 + 6 + 7 + 1 + 5 + 1 = 32 fields, and `check_door_size`
   in `campaign.c` asserts 128. (The plan's 132 was an arithmetic slip.)
2. `DEVICE_GROUPS = CAMPAIGN_MAX_GROUPS + 2 * DEVICE_NAMES`: OpenCE makes a runtime power group AND a runtime position group for
   every ungrouped device (`create_initial_device_groups`).
3. Every valid device runs `device_tick` and the gear spin each tick, bound or not (closer to OpenCE; a script waiting on a door
   in another BSP still finishes). Only the door auto-open rule needs a bound device (`bound` = placed in the loaded BSP).
4. Door small 0 -> 1 takes 23 ticks (0.77 s) with the call-site (A, V) order, not the plan's "about 27"; airlock 149 ticks.
   `tests/devices_test.c` accepts 20-30 for the small door.
5. `devices_add_model(d, id, pos, rot, model, to_node_bind, node, lo, hi)`: argument order differs from the plan list.
6. Actor enemy flag for the one-sided rule is `faction >= GP_COVENANT` (neutral counts as not enemy), not "not the player's faction".
7. `devices_set_power` clamps device power to 0..1; OpenCE stores it raw.
8. `devices_test.c` stubs `coll_model_trace` (a plane at node x = 0) instead of linking `collision.c`; no sh4zam software backend.
9. `devices_refresh_poses` (level.c) inverts the skin with the `rig_init` rigid inverse (transpose + `-R^T t`); SH4ZAM has only
   `shz_mat4x4_inverse`, so no SH4ZAM equivalent was used. No other hand-written vector math.
10. `device_posed` counts `power != 1` only when the model has a power animation (a depowered closed door without a power overlay
    looks identical to the card, so it keeps the card).
11. `load_models` sets `placement_mesh = 1` for kind 5 placements so a card-rep (2) door keeps its mesh textures resident;
    the translucent pass skips the may-card shortcut for a posed device so glass parts draw as mesh.
12. `device_posable` also requires the graph node count to equal the model's node count (and <= 64 nodes); a model failing
    that stays in bind pose silently.
13. A posed door in the band between `MODEL_FAR` and `CARD_FAR` still draws as the near mesh (locked bypasses `beyond_mesh`);
    this only affects doors the editor marked as card. Not capped.
14. The route-test driver (`tests/campaign_test.c` `simulate_frame`) now owns the door-position approximation; `campaign.c`
    only writes certain values at ack time (power, snaps).
15. Cutscene mode keeps `p->device = -1`; devices bind only in `campaign_mode && !cinema_mode`.
16. `door_coll_part_t` is 88 B; `door_collision_load` accepts only `DCD2`. A door model without a graph keeps bind collision.
17. Not verified in game: that the baked door position clip is an overlay (`anim_is_overlay`); otherwise `pose_device` leaves the
    bind pose silently. See ROADMAP open items.

`src/level.c` is being edited concurrently (uncommitted RTT/detail work; functions moved ~50 lines between reads). Anchor
every edit on function names and quoted strings, never on line numbers. Do not touch `src/collision.c`, `src/objcoll.*`,
`tools/assets/convert_object_collision.py`, `tools/assets/convert_models.py` (other uncommitted work) beyond what is listed.

## Context

User report: doors and barriers in a10 do not open. Going forward every door that should open or be triggered (a10 now,
the other nine maps later) must behave as Halo does.

What exists today (verified):

- `src/devices.c` is a stub. `devices_update` opens ANY door flagged automatic when the player eye is within 1.5 wu of the
  door origin (target 1, else 0) at 2.0/s times power; the position step runs once per collision box (a 4 part blast door
  moves 4x too fast). `devices_trace` ignores a door at position >= 0.9. `level.c draw_models` hides a door at position
  >= 0.9, otherwise draws its closed bind pose, usually as an impostor card (`prop_requires_card` matches
  `\devices\doors\`). Nothing animates a door.
- `tools/assets/convert_campaign.py` doors table (rows `<4I8f`; `package()` and the Alpha copy `alpha_package()`) never
  reads the machine tag type, device groups or tag velocities; it applies the group initial value then overrides it with
  placement flags (OpenCE does the opposite). `device_set_position` and `_immediate` both compile to `event door` aux 0
  and `level.c campaign_events` applies both immediately; `device_group_set` is not compiled (a10's live threads do not use
  it; c20 uses it 68 times).

Root causes of shut doors (data from `assets_build/a10/campaign/inventory.json` and `tags.pak`):

1. Only `door small`, `door jeff tube`, `door jeff tube burnt` are machine type 0 (door). `door blast` (73 placed),
   `door small no glass` (47), `door airlock` (20), `door cryo chamber` (8), `door blast closed` (24), `door blast half`
   (2), the bashed door are type 1 (platform). OpenCE never auto-opens a platform; scripts and groups move it. The port
   treats all 196 doors as proximity doors with its own 1.5 wu rule: about 89 doors that start open are slammed shut on
   load, a script-opened platform is closed again next tick unless the eye is within 1.5 wu, and big doors (blast
   bounding radius 1.6, centre z +0.6) may never satisfy that rule.
2. No shared groups. `ship_power` (group 4, initial 1.0) is shared by 44 machines; `mission_bsp`'s
   `device_set_power bsp0_door 0` should depower all 44 (locks the ship behind the player). The port depowers one door.
3. Tag speeds ignored: small doors 0.8 s, airlock 5 s, blast 14 s, with acceleration; depowered speed 0 everywhere (power
   0 freezes a door, which is OpenCE's only "lock"). Scripted partial positions (0.3, 0.1) draw fully closed and solid.
4. 79 door rows start with power 0; 3 `ship_power` doors are wrongly depowered by the flag override.

Outcome: doors open, close, lock and animate as OpenCE does; collision follows the panels; scripts drive groups; the same
code serves the other nine maps (same converter).

## OpenCE evidence (record in the change description)

All under `<OpenCE checkout>/source/`.

| Source | Establishes |
|---|---|
| `devices/device_definitions.h` (:74-80 runtime fields) | `devi` tag: flags bit0 position loops, bit1 animation not interpolated; times; `automatic_activation_radius`; runtime velocities baked by tool and read from the cache. Invader names, in OpenCE order: `inverse power acceleration time` = A_pow, `inverse power transition time` = V_pow, `inverse depowered position acceleration time` = A_dep, `inverse depowered position transition time` = V_dep, `inverse position acceleration time` = A_pos, `inverse position transition time` = V_pos, `delay time ticks`. `mach` tag: `machine type` 0 door, 1 platform, 2 gear; flags bit0 pathfinding obstacle, bit1 not obstacle when open, bit2 elevator; `door open time ticks`. `collision_response` is never read. |
| `devices/devices.h` | `_device_datum { flags; power_group_index; power; power_velocity; position_group_index; position; position_velocity; delay_ticks }`, flags bit0 position reversed, bit1 not usable, bit2 position changed. `_machine_datum { flags; door_open_ticks; elevator_position }`, flags bit0 does not operate automatically, bit1 one sided, bit2 never appears locked, bit3 opened by melee. |
| `devices/devices.c` `device_group_datum`, `device_group_change` (:756-801), `device_group_set_actual_value` (:592-628) | A group has ONE value, `actual_value`, plus flags bit0 can_change_only_once, bit1 changed_once. `device_group_change` (the "desired" path) clamps and stores the value, returns FALSE if unchanged or change-once already changed, sets changed_once; members then ease toward it in `device_update`. `device_group_set_actual_value` stores the value AND snaps every member (`position = value; velocity = 0`, same for power members), no flag check. |
| `devices/devices.c` `device_set_power` (:1012-1026), `device_set_desired_position` (:993), `device_set_actual_position` (:974); `hs/hs.c` :7594-7648 | `device_set_power` sets `device.power` immediately AND the power group value. `device_set_position` -> group change (boolean); `device_set_position_immediate` -> group snap; `device_group_set` -> change; `device_group_set_immediate` -> snap; `device_operates_automatically_set` toggles machine flag bit0. `device_closes_automatically_set` does not exist in CE. |
| `devices/devices.c` `device_add_scenario_information` (:1028-1073), `create_initial_device_groups` | Group index from the scenario when != NONE, else a new runtime group with initial 1.0/0.0 from placement bit0 initially open (position) or bit1 initially off (power 0), plus change-once from bit2. Then `device.power/position = group.actual_value`: the group wins, placement flags matter only for ungrouped devices. bit3 position reversed and bit4 not usable copy to device flags. Scenario group i is runtime group i. |
| `devices/devices.c` `device_update` (:426-540) | Power: `if (group != power \|\| power_velocity != 0) accelerate(power, power_vel, group, A_pow, V_pow)`. Position: `if (group != position \|\| position_velocity != 0)`: `A = lerp(A_dep, A_pos, power)`, `V = lerp(V_dep, V_pos, power)`; delay: `if (delay_ticks < runtime_delay_ticks && position == 0 && !(group < position)) ++delay_ticks` and no motion, else clamp `fabs(v) <= V` and `accelerate(position, vel, group, A, V, 0, 1, loops)`; `delay_ticks = 0` when at rest. Any change sets position_changed. Start/stop/delay effects on sign changes and arrival. |
| `math/real_math.c:3051-3141` `accelerate_to_position` | Called as `(pos, vel, target, A, V, 0, 1, periodic)` although its parameters are NAMED `maximum_velocity, acceleration` in that order. With the call-site meaning: `d = target - pos` (wrapped to +-0.5 when periodic); `if (fabs(d - v) <= min(A, V)) { pos = clamp(target); v = 0; return TRUE; }` `speed = (2*A*fabs(d) >= V*V) ? V : sqrt(2*A*fabs(d))` with the sign of d; `dv = clamp(speed - v, -A, A)`; `v += dv`; `pos += v + dv*0.5`; wrap or clamp to [0, 1]. Units per 30 Hz tick. |
| `devices/device_machines.c` `machine_update` (:184-358) | Gear (type 2): `position += (1-power)*V_dep + power*V_pos`, subtract 1 at >= 1, velocity 0, `group.actual_value = position`. Door auto-open: `!does_not_operate_automatically && type == door && ((game_time + machine_index) & 3) == 0`; radius = `automatic_activation_radius` or the object's `bounding_sphere_radius` when below epsilon; `objects_in_sphere(_object_mask_biped)` (objects.c:2335-2386) = sphere overlap `dist(door_centre, biped_centre) < door_radius + biped_bounding_radius`, root bipeds only, dead ones and `_unit_cannot_open_doors_automatically_bit` excluded; one-sided: skip a unit when `one_sided && position == 0 && !enemy_of_player(unit) && dot(unit_centre - door_centre, door.forward) > 0`. A hit: group value 1.0, `door_open_ticks = -3`. Then for EVERY type-door machine: `if (position == 1.0f) { if (++door_open_ticks > runtime_door_open_ticks) group value 0.0 } else door_open_ticks = 0`. Elevator carry (flag bit2). position_changed relinks the object. Bounding centre = root node matrix applied to the tag `bounding offset` (objects.c:3085). |
| `objects/objects.c` `object_compute_node_matrices` (:2537-2542), `devices/devices.c` `device_preprocess_node_orientations` (:352-424), `models/model_animations.c:1297-1337` `overlay_animation_apply_continuous` | Pose = model DEFAULT node orientations (no base animation), then the device overlay. antr `devices[0].animations`: [0] position, [1] power, overlay type. `frame = (reversed ? 1 - position : position) * (loops ? N : N - 1)`; not-interpolated flag -> `overlay_animation_apply((short)frame)`, else continuous: lerp frame i to i+1 (wrap to 0 after the last), `frame >= N` clamps to N-1 with fraction 1. Power overlay at `N * power`. Overlays multiply rotations, add translations, multiply scale. Machines never interpolate between ticks. |
| `physics/collision_models.c`, `physics/collisions.c:1785` `object_get_features_in_sphere` | Each coll node's BSP is tested in that node's CURRENT matrix space, so panels collide where they are drawn. Bipeds collide with machines; doors never push bipeds; no crush logic. |
| `devices/devices.c` `device_export_function_values` (:306-327) | `locked` shader function (power 0, does-not-operate-automatically, one-sided, change-once used; cleared at position 1 or never-appears-locked). Presentation only. |
| `game/players.c` `player_examine_nearby_device`, `devices/device_controls.c` `control_toggle` | Controls toggle their position group on the action key. a10 has 0 controls (other maps 1-22): follow-up F1, done 2026-10-19 ([../../CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) "Controls (F1)"). |
| `scenario/scenario_definitions.h` | Machine placement: `power_group_index`, `position_group_index`, device flags bit0 initially open, bit1 initially off, bit2 can change only once, bit3 position reversed, bit4 not usable from any side; machine flags byte = runtime machine flags. `scenario_device_group { name[32]; initial_value; flags bit0 can change only once }`, max 128 groups, 400 machines. |
| `game/game.c:358-392` `game_tick` | Order: units, ai, players, effects, `hs_update` (scripts set groups), then `objects_update` (device_update, machine_update, node matrices). |

Not in OpenCE: a10 scripts. The port's compiled data is `assets_build/a10/campaign/scripts.json` / `events.json`
(live threads: set_position 41, set_position_immediate 17, set_power 25, get_position 20, operates_automatically_set 2).

a10 tag values (from `tags.pak`, verify with the converter's report): door small V_pos 0.0417 A_pos 0.1667 open 45 ticks
r 0.9 off z 0.55; jeff tube V 0.0417 A 0.1667 open 18 r 0.6 off z 0.45; airlock V 0.00667 A 0.0111 r 0.8 off z 0.45; blast V
0.00238 A 0.0111 r 1.6 off z 0.6; depowered V/A 0 and activation radius 0 on every tag; `door blast closed`/`half` have no
graph and zero velocities. Bipeds: cyborg bounding radius 0.45 offset (-0.02,0,0), elite 0.44 (-0.05,0,0), grunt 0.48
(0.15,0,0), captain 0.40 (-0.06,0,0).

## Dreamcast adaptations (each with its constraint; copy into docs/archive/campaign/CAMPAIGN_RUNTIME.md)

1. Biped spheres for auto-open: centre = biped origin (feet), radius `DEVICE_BIPED_RADIUS 0.45f` (tag values above in the
   comment; their x offsets <= 0.15 ignored). Only the player and the 32 resident `gameplay.actors[]` can open doors
   (OpenCE: every root biped in the door's clusters). Constraint: actors are slots without tag data; non-resident actors
   do not exist.
2. Every bound machine of the loaded BSP ticks at 30 Hz; OpenCE ticks only PVS-active objects. A far scripted door
   finishes moving sooner here. Constraint: no object activity model.
3. No `locked` shader function, no door effects/sounds (F3), no elevator riding (F2). Controls (F1) exist since 2026-10-19.
4. A door model draws as a card only at rest and closed (position 0, velocity 0, power 1); otherwise it is a mesh within
   `MODEL_FAR`. Constraint: PVR vertex budget (`LIST_VERTEX_BUDGET`); door meshes 888-2016 triangles near.
5. DCN2 has rotation and translation only; the d40 bashed door's scale channel is dropped (one melee door).
6. Node collision is refreshed only on ticks where a device's position changed (OpenCE relinks the same way).
7. Script events apply at the next 30 Hz device tick (one tick later than OpenCE's hs_update -> objects_update order).
8. Non-door machines get no collision (`doorcoll.pak` bakes the models of `convert_campaign.machine_collides`: a \doors\ folder, a tag name with "door" (since 2026-10-29: a50, d20, b40, c10 doors), the map's COLLIDING_MACHINES); OpenCE collides every machine's coll
   tag. a10's non-door machines are lights, displays, cryotubes, lifepod device (vehicles/scenery own the cryo bay floor).

## Design

### D1. Campaign package DCAM v4 (`tools/assets/convert_campaign.py`, `src/campaign.h/.c`)

- Every machine placement gets a row (today unnamed non-door machines are skipped). Ids: named machine = object name
  index; unnamed = `len(object names)` upward. `CAMPAIGN_MAX_OBJECTS` and `DEVICE_NAMES` -> 640 (a10 needs 522; b40 491,
  c20 409, others less). Add `_Static_assert(DEVICE_NAMES == CAMPAIGN_MAX_OBJECTS)` in level.c. Keep the `>= limit: raise`.
- `campaign_door_t`: keep the first 12 fields (editor unpacks `row[:12]`), append in this order:
  `uint32_t type, machine_flags, device_flags, tag_flags, power_group, position_group;` (groups NONE when ungrouped)
  `float v_pow, a_pow, v_pos, a_pos, v_dep, a_dep, delay_ticks; uint32_t door_open_ticks;`
  `float bound_offset[3], bound_radius, activation_radius; uint32_t graph_tag;` -> 128 bytes, `check_door_size` 128.
  `machine_flags` = placement machine flags byte (bit0 does_not_operate_automatically, bit1 one_sided, bit2
  never_appears_locked, bit3 opened_by_melee), `device_flags` = placement device flags (bit0 initially_open, bit1
  initially_off, bit2 changes_only_once, bit3 position_reversed, bit4 not_usable), `tag_flags` = `devi` flags (bit0 loops,
  bit1 not interpolated). The old `flags` word stays (bit0 door collider = `convert_campaign.machine_collides`, see item 8 of the runtime notes, bit1 = not machine bit0).
  Python row: `DOOR_ROW = "<4I8f6I7fI5fI"` with a field-order comment; `GROUP_ROW = "<32sfI"`.
- Initial state (fix): `position = groups[position_group].initial` if grouped else (bit0 ? 1.0 : 0.0); `power =
  groups[power_group].initial` if grouped else (bit1 ? 0.0 : 1.0). Delete the two flag overrides in `package()` and
  `alpha_package()`. Mirror this in `campaign_start` (seeds `state.door_position/power`).
- New table: `campaign_group_t { char name[32]; float initial; uint32_t flags; }` (40 B, `check_group_size`), index =
  scenario index, `CAMPAIGN_MAX_GROUPS 32` (a50 has 26). Writer: header `*[len(s) for s in parts], FLAG, len(groups), 0`
  (`reserved[0]` = group count), table appended after globals. `campaign_load`: `VERSION 4`, add the group bytes to the
  size loop, hand-written `TABLE` for groups after globals, `h.reserved[0] <= CAMPAIGN_MAX_GROUPS`. `validate`: `type <=
  2`, group indices `< group_count || == NONE`, V/A/delay finite >= 0, `bound_radius > 0`, offsets finite, group names
  NUL-terminated, initial in [0, 1]. `read_package` accepts v1-4 (door format per version, `out["groups"]`).
- Events (`CAMP_DOOR`, `aux`): 0 `device_set_position` (group change), 1 `device_set_power`, 2
  `device_operates_automatically_set`, 3 `device_set_position_immediate` (group snap), 4 `device_group_set` (arg = group
  index), 5 `device_group_set_immediate`. Compiler: map the six names (remove `device_operates_automatically_set` from
  the `optional` set since it is handled); `validate`: `in->c > 5` rejects, `c == 4 || 5` requires `in->b < group_count`.
  `campaign_ack` CAMP_DOOR: aux 1 writes `door_power`; aux 3 writes `door_position`; aux 5 writes `door_position` of every
  door whose `position_group == arg`; aux 0/2/4 write nothing (actual positions come from the runtime write-back every
  frame; the route-test driver supplies them, see P5). The `mission_containment_1` fold stays.
- Converter report: per-type counts, rows without a graph, rows with no `.pl` placement. Known: 15 a10 door rows (ids
  413-427, 462-465) have `bsps: []` in `placements.json` (inside no BSP's chunk bounds, so no `.pl` row; x -66..-83, y
  13..38). Leave them unbound; note it in the report.

### D2. Runtime devices (`src/devices.h`, `src/devices.c`) rewritten to the OpenCE model

`devices.c` must keep compiling standalone with `collision.h`, `campaign.h` and the sh4zam header inlines only (the
harness `tests/test_campaign_integration.py` compiles it with `-Werror` and no sh4zam software backend): no `anim.h`.

```c
#define DEVICE_NAMES 640
#define DEVICE_MAX 512                                  /* boxes per BSP: door placements x parts (blast = 4) */
#define DEVICE_GROUPS (CAMPAIGN_MAX_GROUPS + 2 * DEVICE_NAMES)   /* scenario groups, then runtime groups */
#define DEVICE_TICK (1.0f / 30.0f)
#define DEVICE_BIPED_RADIUS 0.45f                       /* characters\cyborg\cyborg bounding radius; elite .44 grunt .48 captain .40 */
typedef struct { float value; uint8_t flags; } device_group_t;           /* bit0 can_change_only_once, bit1 changed_once */
typedef struct {
    float position, position_velocity, power, power_velocity;
    float v_pow, a_pow, v_pos, a_pos, v_dep, a_dep, delay_max, activation_radius, bound_radius, bound_offset[3];
    int32_t door_open_ticks, open_max; int16_t delay_ticks, power_group, position_group;
    uint8_t type, mflags, dflags /* bit0 reversed, bit1 not usable, bit2 loops, bit3 not interpolated */, valid, bound, changed;
    float centre[3], forward[3];                          /* world, set by devices_bind */
    uint32_t graph_tag;
} device_t;
typedef struct { uint16_t id; int16_t node; float pos[3], rotation[9], lo[3], hi[3], world_lo[3], world_hi[3];
                 const coll_model_t *model; float to_node_bind[12], to_node[12]; } device_box_t;
typedef struct { device_t dev[DEVICE_NAMES]; device_group_t groups[DEVICE_GROUPS]; unsigned group_count;
                 device_box_t boxes[DEVICE_MAX]; unsigned count; float accumulator; uint32_t tick; } devices_t;
typedef struct { float centre[3], radius; uint8_t enemy; } device_biped_t;
```

API (the old `devices_set_position(..., immediate)`, `known[]`, `target[]`, `automatic[]` go away; fix every user listed in
"Files"):

- `devices_init`, `devices_clear_area` (boxes only; state persists across BSPs).
- `devices_load_scenario(d, const campaign_door_t *rows, n, const campaign_group_t *groups, ngroups)`: scenario groups
  first (flags bit0 from the scenario), then per row: grouped -> index, else a runtime group (initial from device_flags,
  change-once from bit2); `position/power = group.value`, velocities 0, tag constants copied. Called from
  `campaign_begin_state` right after `devices_init`. Must tolerate rows whose model never loads (Alpha maps).
- `devices_bind(d, id, pos[3], rot[9])`: `centre = pos + R * bound_offset`, `forward = R column 0 = {rot[0], rot[3],
  rot[6]}`, `bound = 1`. `devices_add_model(d, id, pos, rot, model, to_node_bind, node, lo, hi)` and `devices_add` (whole
  bounds fallback, node 0) return -1 and `printf` when `DEVICE_MAX` is hit (today it fails silently).
- `devices_set_power(d, id, v)` (device power immediate + group change), `int devices_set_desired_position(d, id, v)`
  (group change boolean), `devices_set_actual_position(d, id, v)` (group snap), `devices_group_set(d, g, v)`,
  `devices_group_set_immediate(d, g, v)`, `devices_set_automatic(d, id, on)`, `float devices_group_get(d, g)`.
- `devices_update(d, dt, const device_biped_t *bipeds, unsigned n)`: `accumulator += dt`; up to 4 ticks of `DEVICE_TICK`
  per call (mirror `gameplay_update`'s `GP_STEP` loop). Per tick, for every `valid && bound` device once (iterate `dev[]`,
  not boxes): `device_tick` (power, A/V lerp, delay, `accelerate_to_position`), then `machine_tick` (gear spin; door
  auto-open when `type == 0 && !(mflags & 1) && ((tick + id) & 3) == 0` with `shz_vec3_distance_sqr(centre, biped.centre)
  < (r + biped.radius)^2`, `r = activation_radius > 1e-6 ? activation_radius : bound_radius`; one-sided via
  `shz_vec3_dot`; `door_open_ticks` close), then `changed = 1` when position moved. `tick++`.
- `accelerate_to_position` ported in `devices.c` with `shz_sqrtf`; comment the (A, V) call-site order so nobody "fixes" it.
- `devices_box_pose(d, box_index, const float inv_skin[12] /* row major 3x4 */, const float skin[12])`: `to_node =
  to_node_bind * inv_skin` (3x4 row-major product); `world_lo/hi` = the 8 corners of `lo/hi` through `skin`, then through
  `rotation`/`pos` as `devices_add` does today. `devices_trace`: delete the `position >= .9f` skip; otherwise unchanged
  (live `to_node`, live `world_lo/hi`).
- `checkpoint.doors = devices` keeps working (no pointers except `const coll_model_t *` into `door_coll_models`, loaded
  once per campaign as today). `restore_checkpoint` runs before `level_view` -> `load_models` rebinds boxes; after
  `load_models` pose every bound device's boxes once from the restored positions (D5).

### D3. Animation data (`tools/assets/convert_anims.py`, `anim_lib.py`, `src/anim.h/.c`)

Do NOT change the DCN2 layout: nine readers hard-code `table = 64 + ((nn*2+3)&~3)` (`src/anim.c anim_set_init`,
`bake_impostors.py graph_world`, `bake_scripted_impostors.py decode_clip`, `cinematic_anims.py`, `tools/mapeditor/formats.py`,
tests `test_cinematic.py`, `test_cutscene_baking.py`, `test_cutscene_profiles.py`, `test_mapeditor_core.py`) and
`cutscene_profiles.py` keys the scripted-impostor cache on the graph CRC.

- Side blob instead: key `DEVICE_KEY 0x20000000 | antr` (free bit; GRAPH 0x80000000, ARMS 0x40000000, STANCE 0xC0000000),
  blob `'DCDV' + int16 position_anim, int16 power_anim` as DCN2 animation indices (-1 none), from the antr
  `devices[0].animations[i].animation` block (halotags: `node["devices"][0]["animations"]`). Runtime: `int
  anim_device_find(const void *blob, size_t size, int16_t *position, int16_t *power)` like `anim_stance_find`;
  `open_anims` caps entries at 256 (a10 has 28; fine).
- `convert_anims.py`: add jobs for every `scn["machine palette"]` entry with `model` and `animation graph` (model tag ->
  DCAR map, graph, DCDV). Later maps: also `control palette`, `light fixtures palette`.
- `anim_lib.load_antr(blob, model_nodes=None)`: when the antr node list is empty and `model_nodes` is given, synthesise
  `nodes = [(name, parent)]` from the model's nodes so `nn = len(model nodes)`; keep the `a.node_count != nn -> data None`
  rule and report drops. Door graphs: one clip `device position`, 3 translation frames (blast: inner pair then outer
  pair); verify frame 0 is identity (bake_values writes frame 0 as the clip defaults; a constant non-zero offset would be
  lost). `bake_map` (by name) becomes the identity for synthesised nodes.
- `src/anim.c`: `anim_orient_bind(const uint8_t *model_nodes, int count, anim_orient_t out[])` = each node's default
  translation (+8) and quaternion (+20), same reads as `rig_init`; `anim_orient_overlay_continuous(set, anim, float
  frame, float scale, io[])` per `overlay_animation_apply_continuous`: `i = (int)frame; f = frame - i; if (i >= N) { i = N -
  1; f = 1; } next = (i + 1 == N) ? 0 : i + 1`; per flagged node rotation `shz_quat_lerp(q_i, q_next, f)` then the
  identity-scale lerp and `quat_mul` as in `anim_orient_overlay`; translation lerped and added. Share the per-node read
  code with `anim_orient_overlay`. Unit test in `tests/anim_test.c` on a synthetic 2-node overlay (frame 0 == bind, N-1 ==
  full offset, 0.5 midway, loops wrap).
- `MAX_GRAPHS 12 -> 32` in `level.c` (a10 adds up to ~12 machine graphs of a few hundred bytes).

### D4. Posing and drawing a device (`src/level.c`)

- `model_t` gains `int16_t device_position_anim, device_power_anim` filled in `load_anims` (`anim_entry(DEVICE_KEY | antr)`
  + `anim_device_find`; -1 without a blob).
- `load_models` device block (`if(campaign_mode && !cinema_mode) { devices_clear_area(&devices); ...`): replace the lazy
  `known[]` init with `devices_bind(&devices, id, p->pos, p->r)` and `add_door_boxes` only when the row has `flags & 1`
  (door collider); drop the `flags & 1` filter for the binding itself so gears and lights bind and pose. Skip the idle
  autostart (`models[p->model].idle >= 0` block) for `p->kind == 5` so a machine clip named like an idle never animates a
  door. Cutscenes keep `p->device = -1`.
- `pose_device(const model_t *m, const device_t *dev, anim_mat_t skin[])`: `anim_orient_bind(m->data + m->off[0],
  m->nodes, o)`; `frame = (dflags reversed ? 1 - pos : pos) * (loops ? N : N - 1)`; `not_interpolated ?
  anim_orient_overlay(set, idx, (int)frame, 1, o) : anim_orient_overlay_continuous(...)`; power overlay at `N_pow * power`
  when `device_power_anim >= 0`; `anim_world(set, o, &identity, world)`; `rig_skin(m->rig, world, skin)`. Requires
  `m->graph && m->rig && m->device_position_anim >= 0`; else bind pose. This one function serves drawing and collision.
- `draw_models`: delete the `devices.position[pl->device] >= .9f` skip. `posed_device = pl->device >= 0 && <pose_device
  possible> && (dev.position != 0 || dev.position_velocity != 0 || dev.power != 1)`, no `MODEL_ANIM_FAR` gate (an open door
  far away must stay open); `build_ctx(m, pl, posed ? skin : NULL)`. Cards: `impostor_choose` (impostor.c) returns CARD on
  `force_card && !locked` or distance/budget rules, so set `.locked |= posed_device` (the card is baked closed; an open or
  moving door is never a card). Budget/residency logic (`placement_card[]`, `resolve_card_requests`, `load_cards`) is
  untouched. `prop_requires_card`: drop the `\devices\doors\` clause (doors follow the `.pl` representation byte like other
  props; update `tests/test_scripted_impostors.py` ~94-95 which asserts the old rule).

### D5. Collision follows the panels (`convert_door_collision.py`, `collision_parts.py`, `src/level.c`, `src/devices.c`)

- `collision_parts.PART` stays 56 B (objcoll untouched). Add `PART_DOOR = struct.Struct("<12f2IiI6f")` = to_node, offset,
  size, node s32, pad, lo[3], hi[3] (88 B) and `pack_parts(parts, tables_end, fmt=PART)` taking `(matrix, blob, *extra)`.
- `convert_door_collision.py bake()`: magic `b"DCD2"`, rows `(matrix, blob, n, 0, *lo, *hi)` with `lo/hi =
  points_bounds(points)` (bind-space bounds of that node's collision vertices), table size `len(parts) * PART_DOOR.size`.
  Update the docstring (remove "Door animation ... is not baked").
- `level.c door_collision_load`: accept `DCD2`, `door_coll_part_t { float to_node[12]; uint32_t offset, size; int32_t
  node; uint32_t pad; float lo[3], hi[3]; }` (`_Static_assert` 88), parts at `8 + count*12`, size check with 88.
  `add_door_boxes` passes `node`, `to_node`, per-part `lo/hi`; the whole-bounds fallback keeps node 0.
- Live pose: in the frame loop after `devices_update`, for each bound device with `changed` (and once for every bound
  device right after `load_models` / restore): find its model, `pose_device(m, dev, skin)`, `inv = rigid inverse of
  skin[node]` (the code in `rig_init` that inverts bind matrices: transpose 3x3, position `-R^T t`; SH4ZAM has only
  `shz_mat4x4_inverse`, say so in the change description), convert column-major `shz_mat3x4_t` to row-major 12 floats
  (`row[r*4+c] = elem[c*3+r]`, `row[r*4+3] = elem[9+r]`), call `devices_box_pose` for each box with `box.id == id`; clear
  `changed`. Cost: only when a device moved; a few per frame.
- A door without a graph (`door blast closed`, `door blast half`) keeps its bind collision, as OpenCE.
- `move_body` and `world_trace` keep calling `devices_trace`; actors are blocked by closed doors and now open type-door
  machines through the biped list.

### D6. Scripts and per-frame order (`src/level.c`, `src/campaign.c`)

- `campaign_events` CAMP_DOOR: aux 0 `devices_set_desired_position`, 1 `devices_set_power`, 2 `devices_set_automatic`,
  3 `devices_set_actual_position`, 4 `devices_group_set`, 5 `devices_group_set_immediate`.
- Frame loop (`if(campaign_mode) { ... feet[] ...`): build `device_biped_t list[1 + GP_MAX_ACTORS]`: player `{feet,
  DEVICE_BIPED_RADIUS, enemy 0}`; each `gameplay.actors[i]` with `occupied && state != GP_DEAD` -> `{a->pos, radius, enemy
  = faction is not the player's}`; `devices_update(&devices, dt, list, n)`; then the live-pose refresh (D5); then the
  write-back `campaign.state.door_position/power[i]` for every `dev[i].valid`. Keep this before `gameplay_update` (actors
  and the player collide with this frame's pose) and keep `campaign_update`/`campaign_events` after it (adaptation 7).
- `campaign_begin_state`: `devices_init` then `devices_load_scenario(...)`. The harness copies `campaign_begin_state`,
  `campaign_events`, `save_checkpoint`, `restore_checkpoint`, `level_campaign` by regex, so these may call only
  `devices_*` and existing stubs; any new `level.c` static they call needs a stub in `tests/test_campaign_integration.py`.

### D7. Out of scope, follow-ups (list in ROADMAP under D)

- F1 controls (`ctrl`): action key, `device_frontfacing`, `device_can_change_position` (power group == 1, not changed-once,
  usable), `control_toggle` on the position group. Maps a30, a50, b30, b40, c10, c40, d40. **Done 2026-10-19** (coded, host tested, dev image, not booted): type 3 rows in the
  machine table + `campaign/controls.bin`, `devices.c device_control_*`, `level.c control_offer_update`, the a30 bridge collision; see docs/archive/campaign/CAMPAIGN_RUNTIME.md "Controls (F1)".
- F2 elevators (`mach` flag bit2): carry bipeds by the elevator node delta (`units/bipeds.c:2981-3008`).
- F3 door effects: open/close/opened/closed/depowered/repowered/delay effects via positional `sfx_play`; `locked` cue.
- F4 `objcoll` wiring into `level.c` (separate uncommitted work; do not break, do not wire here).
- F5 `device_group_change_only_once_more_set`, `device_one_sided_set`, `device_set_never_appears_locked` events when a
  map's compiled scripts need them (a10 does not). Non-door machine collision (adaptation 8).

## Phases (in order; host tests green after each; dev image after P4 and P6)

P1 data: D1, the DCD2 door pak (D5 pak side), DCDV + machine graphs (D3 pipeline side). Rebuild every map, since
`campaign_load` rejects v3 and the dev image carries all ten: `python tools/assets/build_map.py --map a10 --only
campaign-runtime,door-collision,anims` then `python tools/assets/build_map.py --all --only campaign-runtime,door-collision,anims`
then `build_map.py --map a10 --stage-only`. Tests: `test_campaign_conversion.py` (v4 round trip: row width, group table, group-over-flags
initial, aux 3-5), `test_mapeditor_core.py` (~67/75 hand-built v4 row + `len(groups)` in reserved[0]), `test_door_collision.py`
(`DCD2`, stride 88, offset at +48), editor `gameplay.py` row unpack `row[:12]` plus Type/Automatic/Groups details.
Verify the a10 report: 245 rows, 196 door colliders, graphs for 7 door models + the other machine graphs, 9 groups.

P2 runtime devices: D2 + D6 with the old rendering (doors still vanish at 0.9 until P3, so opening logic is testable
alone). `tests/devices_test.c` rewrite (gcc `-Isrc -Ithird_party/sh4zam/include tests/devices_test.c src/devices.c
src/collision.c -lm`): `accelerate_to_position` against hand-computed values (V 0.0417 A 0.1667: 0 -> exactly 1.0 in about 27
ticks; airlock about 5 s), depowered V/A 0 freezes, delay ticks, auto-open only `type 0 && !(mflags & 1)` and overlap,
stagger, close after `open_max` ticks at exactly 1.0 with no biped, biped present keeps it open, platform set by script
stays, gear wraps, shared group moves two devices, change-once blocks a second change but not a snap, snap zeroes
velocity, one-sided friendly in front ignored, `devices_trace` open door passes via a live `to_node`.
`tests/campaign_test.c` driver (`simulate_frame`): proximity rule `type == 0 && !(machine_flags & 1) && door_power > 0 &&
dist^2 < (bound_radius + 0.45)^2`; on acking CAMP_DOOR aux 0 set `door_position` (aux 4: members) to the value in the
DRIVER (the approximation moves out of `campaign.c`); keep the tunnel door 68 case (jeff tube, type 0, reopens by
proximity). `test_campaign_integration.py` main: `devices.dev[3].position = .4f` etc.

P3 animation: D3 runtime + D4. A 0.3 door is visibly ajar; an open door is drawn open, not hidden. Check the a10e vertex
budget (52 doors in the BSP; only those within `MODEL_FAR` draw).

P4 collision: D5. `tests/door_collision_test.c`: `DCD2`, 88 B parts, node + lo/hi; the half gate posed with a synthetic open
`skin` for its panel node lets the standing head pass; a closed blast door blocks; at position 0.5 the centre blocks.
Build the dev image.

P5 docs: `docs/archive/campaign/CAMPAIGN_RUNTIME.md` (lines ~35-37 and ~162-171: DCAM v4, groups, the OpenCE model, adaptations 1-8, event aux
table), `docs/archive/campaign/CAMPAIGN_VALIDATION.md` (new dated section; fix :186 "Doors use model bounds" and :360), `docs/archive/reference/ASSETS.md`
(:31 DCAM v4 and DCDV, :39 DCD2), `docs/archive/build/DCE_MAP_EDITOR.md:102`, `docs/ROADMAP.md` row D + log line.

P6 all maps: already rebuilt in P1; after P4 rebuild `--stage-only`, dev image. Alpha maps have no scripts: type-door
machines auto-open, platforms sit at their group initial values; their `.pl` rows skip script-created objects, so some
rows bind nothing (harmless).

## Files

- Pipeline: `tools/assets/convert_campaign.py`, `convert_anims.py`, `anim_lib.py`, `convert_door_collision.py`,
  `collision_parts.py` (additive only), `tools/mapeditor/gameplay.py`.
- Runtime: `src/campaign.h/.c`, `src/devices.h/.c`, `src/anim.h/.c`, `src/level.c` (`load_models`, `add_door_boxes`,
  `door_collision_load`, `draw_models`, `pose_device`, `campaign_events`, frame loop, `campaign_begin_state`, `load_anims`,
  `prop_requires_card`, `MAX_GRAPHS`).
- Tests: `tests/devices_test.c`, `campaign_test.c`, `door_collision_test.c`, `anim_test.c`, `test_door_collision.py`,
  `test_campaign_conversion.py`, `test_campaign_integration.py`, `test_mapeditor_core.py`, `test_scripted_impostors.py`.
- Docs: `docs/archive/campaign/CAMPAIGN_RUNTIME.md`, `docs/archive/campaign/CAMPAIGN_VALIDATION.md`, `docs/archive/reference/ASSETS.md`, `docs/archive/build/DCE_MAP_EDITOR.md`, `ROADMAP.md`, this spec at
  `docs/archive/feature/DOORS_SPEC.md`.

## Verification

1. Host tests: `PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests`
   (editor suites need `QT_QPA_PLATFORM=offscreen`). 609 green before this change.
2. Data checks (Python one-offs against `assets_build/disc/a10`): every bound door row links to a kind-5 `.pl` row (expect
   181 of 196 colliders; the 15 unbound are the `bsps: []` ones); group table has 9 rows; `door blast` rows have type 1
   and V_pos 0.00238; `anims.pak` has a DCDV blob with `position >= 0` for the 7 door graphs.
3. Dreamcast ELF + dev image: `.\tools\build-game.ps1` -> `out/halo-dce-dev.cdi` (delete the dev CDI first if make says
   nothing to do; `-SkipProfileBake` when the editor is open). The user boots. Expected on a10: small doors slide open
   when approached (0.8 s) and close 1.5 s after the player leaves; blast doors stay as scripts leave them and take 14 s
   when scripted; the half gate stays half and is crouchable; cryo bay exit, bridge and airlock doors open when their
   mission step fires; a closed door blocks, an open one does not, a moving one blocks where its panels are; depowered
   doors behind the player stay shut after `mission_bsp` fires.
4. Report test output faithfully; never promote.
