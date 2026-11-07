# Overnight queue: finish wiring the campaign by our documentation (automated mode)

Written for: dc-halo-lead (rules the order, final say), dc-halo-powervr (implements), parity (arguer and OpenCE authority), the review agent.
Status: FIRST VERSION 2026-10-31 (parity, read-only). Charter: OpenCE is the bible; no new visible look without her say-so; 1:1 gameplay, our additions degrade first; branch `feature/campaign-wiring` only; no deletions, no pushes, no emulator boots. Every item names its OpenCE source. Tracker: a FEATURE_GAPS.md row per change (append, never overwrite).

## 1. Evidence (regenerated in scratch, docs untouched)

`tools/assets/cinematic_table.py --map X` run again for every map into a scratch folder. The tables rebuilt so far (a10 x10 / x20 / x20_handover, a30, b40, c10, c20, c40 and the ones still running when this was written) have the SAME CONFIRMED / HYPOTHESIS / MISSING counts as the checked-in tables, so the checked-in counts are current (the emotion and sound-class work is already in them). Totals of the checked-in tables, 30 scenes: CONFIRMED 4,965, DEPARTURE 515, HYPOTHESIS 140, MISSING 133.

MISSING by kind (all 30 scenes):

| kind | rows | notes |
|---|---:|---|
| `cinematic_screen_effect_*` (start, stop, set_filter, set_convolution, set_video, desaturation tint) | about 100 | a10 x10 / x20 / x30, a50 energy lift, c10 x50 (about 20), c40 insertion, d20 lift, d40 bridge / lose / x70 (19 + 19); VISIBLE look |
| `unit_set_emotion` (a10 x10, x20, the explosion scene) | 14 in the checked-in a10 tables | the port's animation overlay layer exists since the emotion work: recount after the a10 regeneration |
| `sound_class_set_gain` | 3 | a10 x10 (device_machinery 0.0 and 1.0), a10 x20 (music 1.0); a10 is frozen |
| `render_lights` | 2 | a10 x10 hangar; frozen |
| `vehicle_hover` | 2 | b30 extraction exit (false), c10 x50 (true) |
| `unit_enter_vehicle` | 2 | b40 insertion, players into the pelican seats |
| `game_won` | 1 | b40 cutscene_extraction |
| `object_pvs_set_object` | 1 | c40 insertion |
| `cinematic_suppress_bsp_object_creation` | 2 | d40 x70 finale (both x70 variants) |
| d20 outro ending banshees: `list_count`, `unit`, `vehicle_load_magic`, `vehicle_test_seat_list` | 4 | d20_outro |
| `wake the_horror / door_open / control_infection` | 3 | c10 x50 lab |

HYPOTHESIS: 140 rows, concentrated in a10 x10 (68), c10 x50 (33), a50 rescue (9), a30 in-level audio (6), c40 insertion (6): each is "played, not verified against OpenCE": verification needs a boot, so none of them is an overnight item.

## 2. Ranked queue

Columns: gameplay impact (H / M / L), effort (S small, M, L), risk, REBAKE = needs a rebake of generated outputs (named) or SOURCE-ONLY, VISIBLE = adds a new visible look (yes means PARK), verdict.

| # | item | OpenCE source | impact | effort | risk | rebake | visible | verdict |
|---|---|---|---|---|---|---|---|---|
| 1 | **Enemy perception from the actor tags** (F21, docs/archive/feature/PERCEPTION.md): 40 wu look distance, central / peripheral cone, hearing distances and factors, acquisition delay, instead of today's flat 18 wu sense (`gameplay.c sense()`) | `ai/actor_perception.c`: `actor_visibility_at_point` :2398, `actor_get_vision_distances` :1348, `actor_audibility_at_point` :2582 | H (the largest 1:1 gameplay gap: how far and from where enemies notice her) | L | medium to high: changes difficulty everywhere, no boot data; every `actr` carries the same block | SOURCE-ONLY | no | IMPLEMENT in stages, stage 1 behind a runtime flag default OFF until she judges (distances + cone + hearing factors, host simulation tests), stage 2 lighting / fog / camo. Lead decides the default |
| 2 | **T&R collision cost** (F62): clip each ring trace to the best fraction found so far, skip the side-pull retry beyond it | `physics/collision_bsp.c:2127-2200` (near side first, far side skipped once `result->t <= t`) | M (frame time on the heaviest map: collision + physics 36.5 ms) | S | low: result must be bit-identical (host test compares every trace) | SOURCE-ONLY | no | IMPLEMENT |
| 3 | **Mover load priority on RAM-tight maps** (a30a: the OpenCE mover declines when free RAM is short, the old movement returns; the same class as F68's arms) | n/a (port RAM policy; OpenCE movement is the target) | H (movement and stun revert) | S | low | SOURCE-ONLY | no | IMPLEMENT on `feature/a30-regressions` (the lead has that diagnosis); here only the same rule for F68 |
| 4 | **`game_won` in b40 `cutscene_extraction`** | `hs/hs.c:10271 main_won_map_evaluate` | M (ends the level at the scene end; the b40 `game_win_script` track may already do it: verify first) | S | low | cinematics rebake (b40, generated) if the compile needs it | no | IMPLEMENT after a source check that the track does not already emit the win |
| 5 | **`vehicle_hover`** (b30 exit false, c10 x50 true) | `hs/hs.c:5299` evaluator, `units/vehicles.c:371 vehicle_hover` | L to M (the pelican's hover state: pose and jets in the scene) | M | low | cinematics rebake (b30, c10, generated) | the pose is OpenCE's own state, not a new look | IMPLEMENT if the vehicle state already exists in `vehicle.c`; else DEPARTURE |
| 6 | **`cinematic_suppress_bsp_object_creation`** (d40 x70 finale, both variants) | `hs/hs.c:10245` | L to M (the port draws the placed objects of every BSP the scene loads; OpenCE creates none while suppressed) | S | low | SOURCE-ONLY, or a d40 cinematics rebake | removes extra drawn objects; matches OpenCE | IMPLEMENT |
| 7 | **Alternate-swap music crossfade** (F25) | the looping sound alternate rules in `sound/` (cite on pickup) | L (audible polish) | M | low | SOURCE-ONLY | no (audio) | IMPLEMENT after the cite is found; low priority |
| 8 | **Charged / overcharged first-person states** (F42, minor) | `weapons/` plasma pistol trigger tags | L | S | low | SOURCE-ONLY | no | IMPLEMENT if time allows |
| 9 | **Vehicle enter / exit review remainder** (F47) | `units/units.c` 2998-3006, 4885-4947, 10437 | M | M | low | SOURCE-ONLY | no | CONTINUE the review per the row; no new item |
| 10 | **F68 a50 arms RAM** (retry pass, FP reserve) | n/a (port RAM policy) | H on T&R (no first person arms) | M | medium (RAM) | SOURCE-ONLY | no | IMPLEMENT with item 3's rule: optional additions decline before the arms and the mover |
| 11 | `unit_enter_vehicle` b40 insertion | `hs/hs.c:7081` | L | S | n/a | n/a | no | DEPARTURE: baked scenes have no player units, the Chief is a scene actor |
| 12 | `object_pvs_set_object` c40 insertion | `hs/hs.c:6730` | L | n/a | n/a | n/a | no | SKIP: documented departure, the port draws every scene actor whatever the PVS |
| 13 | d20 outro ending banshees (`list_count`, `unit`, `vehicle_load_magic`, `vehicle_test_seat_list`) | `hs/hs.c:6158 / 5393 / 7218 / 7091` | L (credits-end scene, players are not in a baked scene) | M | n/a | n/a | no | DEPARTURE (no player units in baked scenes) |
| 14 | c10 x50 lab `wake` of the_horror / door_open / control_infection | `hs/hs.c:5797` | M (the lab infection sequence) | L | high (free actors in a scene) | cinematics rebake | no | SKIP overnight: needs scene AI; listed for her |
| 15 | a10 items: `sound_class_set_gain` x3, `render_lights` x2, the 68 a10 x10 HYPOTHESIS rows | `hs/hs.c:10696`, `6781` | L | S | a10 is frozen (lighting was the only exception) | n/a | no | SKIP (frozen) |
| 16 | **Screen filters** (`cinematic_screen_effect_*`, about 100 rows) | `hs/hs.c` cinematic_screen_effect_* family | L (visual) | L | medium | n/a | YES | PARK: write-up only, default-off flag at most, for her: the convolution blur and the desaturation filter need a fullscreen pass the PVR does not have cheaply; the graphics note on the heat-haze trick (docs/archive/graphics/WORLD_LOOK.md) applies |
| 17 | F23 speech arbitration, F24 AICA ladder, F27 / F28 perf budgets | n/a | L to M | M | tied to the sound-quality ladder | n/a | no | SKIP (a budget question, not wiring) |
| 18 | F41 zoom on every gun | `weapons/` zoom levels | n/a | n/a | n/a | n/a | no | SKIP: OpenCE gives zoom only to weapons with zoom levels; the request contradicts OpenCE |
| 19 | F15 multiplayer, F34 / F36 boot verification, F37 cosmetic, F38 | n/a | n/a | n/a | n/a | n/a | n/a | SKIP overnight |

## 3. Suggested order for the night

1 (stage 1 flag OFF), 2, 3 + 10 (the RAM priority rule, one change), then 4, 6, 5, 7, 8, 9. Each piece: OpenCE cite in the comment, a host test, an SH-4 compile, a FEATURE_GAPS row, review by parity then the review agent, the lead commits. Items 14 to 19 stay documented; 16 is the one for her morning.

## 4. What parity checks on every piece (the arguer's list)

The change cites the OpenCE function and line; it changes behaviour only where OpenCE does; a departure has a concrete Dreamcast reason; no new visible effect; our additions degrade before gameplay does; the host test compares against the OpenCE rule, not against the old port; no local paths in committed text.
