# Player inventory and first person: spec for adding all 8 player weapons

Everything below was read-only: no edits and no builds. Tag values come from `halotags.load_map` on b30, a50, c40 and a10. Pak sizes come from the built `assets_build/{a10,b30}`.

## 1. How OpenCE does it

**Inventory size**
- The array holds 4 (`units/units.h:29` `MAXIMUM_WEAPONS_PER_UNIT = 4`), but the player carries 2: `game/players.c:3807` `unit_should_autopick_weapon` stops at `weapon_count < 2`.
- `unit_get_weapon_count` (`units/units.c:1888`) skips weapons flagged `_weapon_doesnt_count_toward_maximum_bit` (bit 4).
- None of the 8 player weapons has bit 3 (must_be_readied) or bit 4. In practice that means exactly 2 slots.

**Proximity scan, every tick**
- `player_examine_nearby_objects` (`players.c:4595`): `objects_in_sphere` using the unit's bounding sphere, at most 16 objects.
- `player_examine_nearby_item` (`players.c:4276`) does three things in order:
  1. **Ammo is automatic, no button.** `weapon_handle_potential_inventory_item` (`items/weapons.c:1092`):
     - A ground weapon of the same kind gives up its `rounds_total` up to the room you have. Its magazine is decremented, and it is deleted only when it reaches 0.
     - A magazine item gives its `ammunition_objects[].rounds`.
     - No ammo is taken from battery weapons (those have no magazine).
  2. **Grenades are automatic.** `unit_add_grenade_to_inventory` (`units.c:2145`) adds one item at a time, up to matg `maximum count` = 4 per type.
  3. **Weapons:**
     - The scan is skipped if the item is parented, or if `item.ignore_object_index == player unit` (this is the weapon you just dropped, see item 8).
     - If `unit_should_autopick_weapon` is true (you have 0 weapons, or fewer than 2 and the kind is not already carried, per `unit_approve_weapon_pickup` `units.c:1914`), the weapon is added immediately: `unit_add_weapon_to_inventory(..., TRUE)`, then `hud_picked_up_weapon`, then `player_control_unzoom`.
     - Otherwise, if `unit_approve_weapon_swap` (`units.c:1943`) passes, it calls `player_set_action_result(_player_action_result_swap_for_weapon, item)`. That function (`players.c:4134`) keeps the higher-priority result, and for equal priority the closer object.
     - `unit_approve_weapon_swap` rejects a weapon of the same definition as any carried weapon. The one exception is the weapon in hand, if it is a battery weapon whose age is higher than the ground one's (a fresher plasma weapon of the kind you are holding).

**Action results** (`players.h:27`, priority order): reload 0 < pickup_powerup < pickup_weapon < exit_vehicle < swap_for_grenades < swap_for_powerup < **swap_for_weapon 6** < add_weapon_to_inventory 7 < enter_vehicle < … The result is reset to reload every tick (`players.c:3857`).

**Button (Xbox X = `_button_action_reload`)**, in `game/player_control.c`:
- `:1441` sets `_unit_control_action_bit` while X is held.
- `:1457` sets `_unit_control_swap_weapons_bit` when X has been held for at least `minimum_weapon_swap_ticks`.
- Real value: matg `player control` `minimum weapon swap ticks = 7`, which is 0.233 s at 30 Hz.

Then in `players.c:4991`:
- The action bit calls `player_handle_action`. That returns FALSE for swap_for_weapon, so **reload is also requested.** Tapping X next to a weapon reloads.
- The swap bit calls `player_handle_weapon_swap` once per hold, latched by `player->swapped_weapons` (`:4870-4877`).

**The swap itself**, `player_handle_weapon_swap` (`players.c:3869`): `unit_drop_selected_weapon` (`units.c:7779`), then `unit_add_weapon_to_inventory(…, TRUE)`, then the HUD "picked up" message, then `player_control_unzoom`.

**Dropping a weapon**
- `unit_drop_current_weapon` (`units.c:7743`) and `unit_drop_item` (`units.c:12103`):
  - The weapon is attached at the `"left hand"` marker and then detached.
  - Velocity is a random direction within a 22.5° (0.3927 rad) cone around the aim vector, at 0.0267–0.040 wu/tick (0.8–1.2 wu/s), plus the unit's velocity.
  - `ignore_object_index = unit`, cleared when the item lands on structure (`items/items.c:753`).
  - The dropped weapon object keeps its magazine state (rounds loaded and total) and its age.
- If `!weapon_can_be_fired` (empty, or battery dead), the weapon is deleted instead of dropped (`units.c:7766`, `:7763`).

**Adding a weapon**, `unit_add_weapon_to_inventory` (`units.c:8455`): first free slot. Mode TRUE ("starting") readies the new weapon: `desired_weapon_index = slot`.

**Switching weapons**
- `player_control.c:709` `unit_inventory_next_weapon` on `_player_control_rotate_weapons_bit` (Y), and it sets `zoom_level = NONE`.
- The unit update (`units.c:5778`) calls `unit_ready_desired_weapon(unit, TRUE)` (`units.c:7675`):
  - `weapon_put_away(current, immediate=TRUE)` (`weapons.c:683`). This is instant: the put-away animation is never waited on.
  - Then `weapon_ready` (`weapons.c:665`) sets `state_timer` to the **ready animation's frame count**, not the tag's `ready time`. The weapon cannot fire until that runs out, and the first-person view gets a `ready` message.
  - Ends with `unit_unzoom` (`units.c:7727`).

**Grenade selection**
- `player_control.c:731-748`: `unit_inventory_next_grenade(unit, desired, +1)` (`units.c:2056`) runs on the rotate_grenades bit, **and automatically when the selected type's count is 0.**
- `unit_add_grenade_type_to_inventory` (`units.c:2114`) also sets `desired_grenade_index` to the added type (starting profile only).

**Zoom**
- `weapon_rotate_zoom_level` (`weapons.c:1212`): NONE → 0 → … → count−1 → NONE. Unchanged while reloading.
- Magnification is `min·(max/min)^(lvl/(n−1))` (`weapons.c:1230`). Field of view is divided by the magnification (`weapons.c:1253`).
- Look sensitivity is scaled by 1/magnification (`player_control.c:1246`, `:1344`).
- **Unzoom triggers:**
  - any body or shield damage (`units.c:7242`)
  - throwing a grenade (`units.c:4607`)
  - reload, via the first-person message (`interface/first_person_weapons.c:1518`)
  - weapon change (`units.c:7727`)
  - pickup or swap (`players.c:3896`, `:4336`)
  - entering a vehicle (`units.c:3180`)
  - also, unzooming kills night vision (`units.c:5821`)

**First person** (`interface/first_person_weapons.c`)
- `first_person_weapon_switch_weapons` (`:1591`) rebuilds the hands→graph and gun→graph remap tables for the new weapon's antr. Each weapon has its own graph, and the hands are re-mapped onto every weapon graph.
- Animation-type mapping is at `:2278`. Enum is `items/weapons.h:120`: ready = 10, put_away = 11, shotgun_enter/exit = 23–25.

**HUD prompt**
- `interface/hud.c:473`: swap_for_weapon shows state message `_hud_message_swap_weapon` (4) plus the weapon's wphi `messaging_icon`, or its item name as text.
- `:514`: add_weapon_to_inventory shows `_hud_message_pickup` (0).
- These are entries in hudg's hmt **`ui\hud\hud messages`**, looked up by index (`hud_messaging.c:1029`). Names: 0 `pickup`, 4 `swap_weapon`, 5 `remind_to_switch_weapons`.

## 2. Real tag values

| Weapon | weapon flags | zoom levels / magnification | first-person ready frames (lockout) | first-person model: nodes / verts / tri idx | antr: anims / nodes | built pak bytes (model / graph) |
|---|---|---|---|---|---|---|
| pistol `hp` | 0 | 1 / 2.0–2.0 | 35 | 7 / 1728 / 2537 | 10 / 44 | 35,696 / 120,920 |
| assault rifle `ar` | 0 | 0 | 29 (put-away 11, the only weapon with one) | 5 / 1713 / 3100 | 13 / 42 | 27,898 / 104,852 |
| plasma pistol `pp` | 0x800 (cannot fire at max age) | 0 | 14 | 4 / 982 / 1497 | 18 / 41 | ~21 K* / ~110 K* |
| plasma rifle `pr` | 0x800 | 0 | 29 | 5 / 1957 / 3545 | 14 / 42 | ~41 K* / ~110 K* |
| sniper `sr` | 0x4020 (aim assist only zoomed, enables night vision) | **2 / 2.0–8.0** | 29 | 4 / 2274 / 3505 | 10 / 41 | ~48 K* / ~105 K* |
| shotgun `sg` | 0 | 0 | 23 | 4 / 1392 / 2494 | 12 / 41 | ~29 K* / ~110 K* |
| rocket `rl` | 0 | **1 / 2.0–2.0** | 22 | 5 / 3080 / 4559 | 10 / 42 | 65,048 / 110,704 |
| needler `ne` | 0 | 0 | 23 | **17** / 2366 / 3896 | 10 / **54** | ~50 K* / ~130 K* |
| hands `characters\cyborg\fp\fp` | n/a | n/a | n/a | 37 / 1440 / 2707 | n/a | 32,980 (+52 B DCAR map per weapon) |

\* Estimates. Built models run about 21 B per vertex; graph sizes are scaled from the three that were built.

**Ready-time check**
- The tag's `ready time` field is 1.3 s on the AR and 0 on the others. It is not what gates firing; the ready animation frame count above is.
- The port's `weapon_select` uses a flat `cooldown = 0.25 s` (`src/weapon.c:256`). That is wrong: the lockout should be `fp_ticks[WFP_READY]`/30 s.

**Which weapons each map has** (from `assets_build/*/tagindex.bin`)

| Map | Weapon tags present |
|---|---|
| a10 | 4 (pistol, AR, plasma pistol, plasma rifle) |
| a30, a50 | those 4 + sniper + needler |
| b30 | those 4 + rocket + needler |
| b40 | those 4 + sniper + rocket + needler |
| c40 | palette: rocket, shotgun, pistol, AR, sniper, plasma rifle |
| c10–d40 | not built locally, so not checked |

**The shotgun is only in the C/D maps.**

## 3. What the port has now

**`src/weapon.h` / `src/weapon.c`**
- `weapon_t.slots[WPN_TYPES]` with an `owned` flag, so there is no cap on how many weapons you hold.
- `weapon_switch` (`weapon.c:260`) cycles through every owned kind.
- `weapon_give` (`:289`) adds a new kind with no swap.
- `weapon_init` (`:305`) owns the pistol by default.

**`src/level.c` input** (`4286-4320`)
- `ACT_SWITCH_WEAPON` → `weapon_switch`, then `viewmodel_init()` and `zoom_level = -1`.
- `ACT_ZOOM` → `aim_zoom_rotate`. `aim_tags` already loads zoom data per weapon kind from weapons.bin (`aim_tags.c:9,48`), so it scales to 8 kinds on its own.
- The only unzoom sites are `4172`, `4289` (death) and `4292` (switch). None of the damage, grenade, reload or pickup triggers listed in section 1 exist.

**Pickup collection** (`level.c:4524-4540`)
- Everything is automatic and within 0.55 radius (`gameplay.c:562` `gameplay_collect_inventory`).
- Weapon room comes from `weapon_pickup_room`.
- There is no prompt and no drop.

**`gameplay_pickup_t`** (`gameplay.h:65`)
- Only a single `uint16 amount`. There is nowhere to store a dropped weapon's loaded/reserve split or a battery weapon's age.
- `GP_MAX_PICKUPS 40` (32 until the a30 spawn audit: the crash site has 20 placed pickups within 3 wu of one spot), `GP_MAX_DROP_RESIDENT 16`, `GP_MAX_PERSISTENT 512`.

**Drops (model_tag = 0) are invisible**
- The actor ammo drop is `level.c:3905`.
- `populate_pickups` (`level.c:3989`) only spawns pickups from placements. Nothing draws a pickup whose model_tag is 0.

**Starting profile and debug helpers**
- `give_starting_profile` (`level.c:5024`) skips kinds the port doesn't know.
- God mode (`level.c:4476-4480`) and `level.c:4986-4993` call `weapon_give(PISTOL)` and `weapon_give(RIFLE)` every frame. With a 2-slot inventory this would force-replace the player's weapons; it must become "refill the carried slots".

**Controls**
- There is no `ACT_ACTION`.
- `ACT_RELOAD` is the X equivalent: CLASSIC and FACE MOVE use D-pad left, DUAL uses `PAD_X`, keyboard uses R.
- The HUD expands the "action" glyph to `ACT_RELOAD` (`hud_game.c:436`).
- Hold timing is already tracked in `controls_state_t.hold[]` (`controls.c:255-271`).
- `ACT_SWITCH_GRENADE` is bound (`controls.c:80`, `:133`) but never read in `level.c`.
- `gameplay_throw_grenade` (`gameplay.c:592`) only throws frag grenades.

**Viewmodel loading**
- `FP_KINDS 2` and `MODEL_EXTRA (2*FP_KINDS)` at `level.c:1230-1231`.
- `load_viewmodel` (`level.c:1583`) loads a gun model plus **a separate copy of the hands model per weapon**: `load_slot(..., hands, ARMS_KEY|gun)` re-reads the 33 KB mesh every time.
- It is called on every BSP load (`level.c:1829`), and `unload_models` frees it all.
- Graphs are shared by antr through `load_graph` (`level.c:1377`). **`MAX_GRAPHS 12`** (`level.c:1221`) is shared with the biped graphs.

**`fp_weapon.c` states**
- Only IDLE, POSING, FIRE, RELOAD_EMPTY, RELOAD_FULL and READY.
- No put_away, no shotgun enter/exit (needed for the shotgun reload, slots 23–25), no overheated or charged states, no melee or throw-grenade animations.

**Tools**
- `convert_anims.py:46`: `WEAPONS` lists only pistol and AR. The palette is added at `:160`, which is why b30's anims.pak already contains the rocket graph.
- `build_a10.py:292`: `fp_paths` lists pistol, AR and hands, and **raises an error if any is missing**. It budgets one extra hands copy and only `fp_paths[:2]` arm maps (`:323-327`). It is a10-only.
- `export_weapons.py:65`: `ORDER` has 4 kinds, and `m.tag("weap", path)` at `:209` and `:386` **raises KeyError on maps that lack a weapon** (e.g. no shotgun in A/B, no rocket in a10/a30/a50).

## 4. Port spec (decisions)

**A. `weapon.h` / `weapon.c`: a real 2-slot inventory**
- Replace `slots[WPN_TYPES]` and `owned` with `weapon_slot_t inv[2] { uint8 kind (0xFF = empty); mag, reserve, heat, age, overheated }` plus `uint8 cur`. The active weapon's state stays in the top-level fields, as now. The struct must stay pointer-free: checkpoints copy it by value (`level.c:3834`, `:3844`).
- `WPN_TYPES = 8`. Order is the 4 existing kinds, then sniper, shotgun, rocket, needler (the same order as `export_weapons.ORDER`). `GP_WEAPON_KINDS = 8`, kept in check by the `_Static_assert` at `level.c:1233`.
- New API:
  - `weapon_has(w, kind)`
  - `weapon_count(w)`
  - `weapon_can_autopick(w, kind)`: the kind is not carried and count < 2
  - `weapon_can_swap(w, kind, age)`: mirrors `unit_approve_weapon_swap`, including the fresher-battery-of-the-held-kind exception
  - `weapon_take(w, kind, loaded, reserve, age)`: fills an empty slot, otherwise replaces `inv[cur]`, then readies the new weapon
  - `weapon_drop_current(w, out_kind, out_loaded, out_reserve, out_age)`: returns 0 if `!can_be_fired` (empty magazine and reserve, or battery age ≥ 1), in which case the weapon is deleted, not dropped
- `weapon_switch` toggles between the 2 slots.
- Readying sets a lockout of `fp_ticks[WFP_READY]/30` s (pistol 35 ticks, rocket 22, plasma pistol 14, …) instead of 0.25 s, and fires the first-person ready message.
- `weapon_pickup_room` and `weapon_ammo_room` are only non-zero for carried kinds. `tests/weapon_test.c:60-91` needs updating (it assumes slots are owned per kind).

**B. Pickups: `gameplay.h` / `gameplay.c` and `level.c:4524`**
- Extend `gameplay_pickup_t` and `gameplay_pickup_save_t` with `uint16 loaded; uint8 age_q` (age × 255), or reuse `amount` as the reserve. Persistence grows by about 3 B × 512 (about 1.5 KB).
- Split collection in two:
  1. `gameplay_collect_inventory` stays automatic for health, shield, grenades, ammo items **and same-kind weapons drained for ammo** (weapons.c:1092 semantics). Don't delete the weapon pickup until its rounds reach 0; it stays visible.
  2. New `gameplay_nearest_weapon(g, pos, &slot)`: the closest weapon pickup in range that isn't ignored. In `level.c`:
     - if `weapon_can_autopick`, take it immediately (unzoom, `hud_game_item`)
     - else if `weapon_can_swap`, store `action_pickup = slot` and show the prompt
- **Button:** no new ACT (adding one would change the `settings.c` save layout, which is VERSION 2 and loops over `ACT_COUNT` at `:23`/`:53`).
  - When `ACT_RELOAD` has been held for at least 7 ticks (0.233 s), add a getter for `controls_state_t.hold[ACT_RELOAD]` and swap once per hold, with a latch like `swapped_weapons`.
  - A tap still reloads, as in OpenCE.
  - Optionally add keyboard E as the second binding of `ACT_RELOAD`.
- **Drop:** `weapon_drop_current` → `gameplay_spawn_pickup(id = 0x20000000 | serial, model_tag = wpn_def(kind)->model_tag, GP_PICKUP_WEAPON + kind, …)`.
  - Position: camera-forward × 0.3 wu, then traced down to the ground with `coll_ground`. Skip the ballistic arc; the 0.8–1.2 wu/s velocity barely moves it.
  - `ignore_id = dropped` until the player leaves the pickup radius (OpenCE clears it on landing).
  - Use `model_tag` (non-zero) so residency and persistence treat it like a placement. **Drawing it needs a new dynamic pickup draw path** using `held_models[kind]` or a resident third-person model, because procedural drops are not drawn today.
- Unzoom and `hud_game_item(pickup_message)` on swap or autopick.

**C. HUD prompt**
- Add `hud_game_state(int hmt_index, unsigned weapon_kind)`, drawn from the already-loaded `hmt_default_tag` (`hud_game.c:281`). Index 4 is `swap_weapon`.
- The `%action` glyph already expands to `ACT_RELOAD`.
- The icon is wphi `messaging_icon`. Fall back to text from `wpn_def.pickup_message`.
- Clear it every tick, the same way `action_result` resets.

**D. Grenade selection**
- Add `gameplay.player.grenade_type` (0 frag, 1 plasma).
- `ACT_SWITCH_GRENADE` → next type with count > 0, as `unit_inventory_next_grenade` does. Also switch automatically when the selected type's count reaches 0.
- `gameplay_throw_grenade` takes the type (it is frag-only now). Grenade pickups don't change the selection; only the starting profile does.

**E. Zoom**
- Add the missing unzoom calls:
  - on player damage: `gameplay` event `GP_EVENT_PLAYER_HURT` → `zoom_level = -1`
  - on grenade throw
  - on reload start (`WPN_EV_RELOAD`)
  - on pickup or swap
  - on switch (already there)
- Sniper: 2 levels, 2× then 8×. Pistol and rocket: 1 level, 2×.
- The sniper flag 0x4000 implies night vision while zoomed. Out of scope; note it.

**F. Which first-person rigs stay resident, and preloading**
- **Recommendation:** at each BSP load, in `load_viewmodel`, load the rigs for the union of:
  - the 2 carried kinds,
  - the kinds of weapon pickups placed in this BSP (`placements` kind 3 → `weapon_item(...)->weapon_kind`),
  - the weapon kinds of actor variants that drop weapons in this BSP, if actor weapon drops land (the gameplay agent's call).
- In practice that is 4–8 kinds; the simplest choice is "all kinds whose `fp_model != WPN_NONE` in this map's weapons.bin".
- Change `gun_models[]` and `hand_models[]` to be indexed by kind (already true) and drop the FP_KINDS loop bound.
- **Load the hands mesh once** and only create a per-weapon rig/DCAR map. That needs a `model_t` that shares `data` and has its own `rig`, plus a no-double-free path in `free_model`/`unload_models`.
- If a kind isn't resident when picked up (shouldn't happen given the union), use a fallback: `viewmodel_init` already copes with NULL (`fp_ready = 0`), so show no viewmodel until the next BSP load. **No synchronous GD-ROM read during gameplay.**
- **`MAX_GRAPHS 12` must grow.** It currently holds the biped graphs (cyborg, marine, grunt, elite, jackal, hunter, cinematic characters) plus the first-person graphs. Raise it to about 20, or give the first-person graphs their own array.

**G. RAM (main RAM, models and graphs only; first-person textures are in VRAM and counted separately)**

| Setup | Contents | Total |
|---|---|---|
| Now (2 kinds) | 36 + 28 KB models + 33 × 2 hands + 121 + 105 KB graphs | ≈ 356 KB |
| All 8, hands duplicated (current scheme) | about 318 KB guns + 264 KB hands (8 × 33) + about 900 KB graphs | ≈ **1.48 MB** |
| All 8, hands shared | 318 + 33 + 900 | ≈ **1.25 MB** |
| Typical BSP (5 kinds, shared hands) | | ≈ 0.8 MB |
| Carried pair only, worst case (rocket + needler) | | ≈ 0.4 MB |

- `MODEL_EXTRA` becomes `WPN_TYPES + 1` with shared hands, or `2 * WPN_TYPES = 16` without. It sets `model_capacity` (`level.c:1697`).

**H. Tools**
- `export_weapons.py`:
  - `ORDER` gets all 8 kinds.
  - Write a zeroed or `NONE` record when `m.tag` is missing: wrap `:209` and `:386` in try/except KeyError and emit `tag = NONE`.
  - The runtime `weapon_kind_for_tag` already returns −1 for absent ones.
  - Bump `VERSION` to 3. `weapon.c` size-checks the record counts.
- `convert_anims.py:46` `WEAPONS`: list all 8 paths. The `t.path in WEAPONS` filter at `:160` already skips weapons a map lacks.
- `build_a10.py:292` `fp_paths`:
  - Derive the list from the weapons present in tagindex instead of hard-coding it.
  - Don't raise on missing optional weapons.
  - Count the hands once (with shared hands) and include an ARMS map key for every first-person weapon (`:327`).

**I. Other gotchas**
- The shotgun's first-person "reload-empty" slot is only 12 frames: it reloads through `shotgun_enter` / `shotgun_exit_*` (slots 23–25), which `fp_weapon.c` doesn't implement.
- The plasma pistol's slot 7 is `overheated` (9 frames).
- The AR is the only weapon with a put-away animation. OpenCE readies immediately anyway, so put-away isn't needed.
- The needler's first-person model has 17 nodes. Check against the `ANIM_MAX_NODES` / `rig_t` limits; its graph has 54 nodes.
- The god-mode and debug `weapon_give(PISTOL/RIFLE)` calls at `level.c:4479-4480` and `4992-4993` must become "refill the carried slots" or they will overwrite the inventory every frame.
- `give_starting_profile` (`level.c:5024`): a50 (sniper + AR) and c40 (plasma pistol + shotgun) become fully supported once these kinds exist. Primary goes in slot 0 and is readied; secondary goes in slot 1 (`players.c:4726-4751`).