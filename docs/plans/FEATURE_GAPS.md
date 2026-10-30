# Campaign feature gaps: census of 2026-10-29 (standing updated 2026-10-30)

Twelve read-only census agents, one topic each, traced OpenCE and our code. Nothing was booted. The sections below are their findings, condensed. Status per item: coded = in the repo; gap = missing; departure = needs a Dreamcast reason per AGENTS.md.

## How to update this file (HARD RULE: this is the one living tracker)

- Every session that opens, changes or closes a campaign gap edits THIS file in the same change: set the status word, the date, where (file/function/test), the bake need and what a boot must confirm. Do not leave the news only in b10block.md, a plan, or chat.
- Status words: DONE (verified by test or boot), CODED (in the tree, host tested, not booted), PARTLY, OPEN (nothing yet), DEPARTURE (deliberate, with the Dreamcast reason), PARKED (decided not now, with why).
- One row per item with an ID (F1..F15 are the 2026-10-29 census numbers; F16-F20 were added by vehicles and graphics, F21 and up by the 2026-10-30 merge). Edit the row; do not add a second one. When an item is booted OK, move it to DONE with the date; when a boot disproves it, say so in the row.
- Add new rows to the matching table; add bake/restage needs to "Needs for the next image" and boot checks to "Boot confirmations wanted"; strike them when done. The older census sections further down stay as written; resolved rows get a "DONE date" prefix.
- Last full verification of this standing section against the repo: 2026-10-30 (doc pass by a read-only agent: code read and git log, nothing booted).

## Standing 2026-10-30 (image v0.5.0 b1 plus the uncommitted tree)

Everything is code and host tests; nothing is booted. "Needs bake" means the tree is ahead of the staged assets. Owners: V = dc-halo-vehicles, G = dc-halo-graphics, C = dc-halo-gameplaycutscenes, contributor, unassigned.

### Census gaps F1-F15

| # | Gap | Status | Where / tests | Owner | Bake and boot need |
|---|---|---|---|---|---|
| F1 | Seat damage clip | DONE 10-29 (host test) | gameplay.c classify_ping | V | boot: Warthog passenger hit keeps the seat pose |
| F2 | Holo displays | PARTLY. Root cause found: OpenCE multiplies readout x face and face x band; the PVR cannot. Game draws the face only (band and readout layers off). Offline merge script and test renders exist (holo_merge.py, holo_renders); form and look wait for her pick (comparison chart requested). Tuners CODED 2026-10-30 (graphics): HOLO / READ / LAMPS (lens flare size and level, vehicle light halo size and level, placement halo level) and every glow tab show in the ONI DATABASE of the gallery-only image AND of the game while DEBUG INFO is on; with DEBUG INFO on, the values set there stay live in the game (level.c tuners_live, holo_knob, lamp_knob, sh4der_knobs); defaults = the game's values. gallery-13: the HOLO sliders changed only the numbers (her report): gallery.pak renumbers tag ids, so the viewer's holo model never took the holo path (shader_is_holo / shader_unlit_screen found no class); FIXED 2026-10-30: holo_entry marks the viewer's holo entry, its translucent parts take the holo path, the holo colour is applied before the viewer's meter tint, BASE hides the face only (never the layer passes), the readout ends in `layers N`. Gallery-only image out/gallery-14.cdi (verify --gallery-only ok). Tests: test_gallery 49, test_particle_fill 8, test_lens_flares 7. Boot must confirm: tabs visible, sliders change the look, OFF = unchanged game. | b10block holo; DREAMCAST_MAGIC.md HOLO tab | G | see status |
| F3 | Sentinel beam | CODED 10-30: draw_sentinel_beams runs before draw_fx, failed fx sheet upload retried | level.c; b10block piece 13 | V | boot: beam visible (d40, c10, a50) |
| F4 | Pelican troop sounds | CODED 10-30 (rider enter/exit clip sound trailer, DCVS kind 1); scripted vehicle_unload plays the exit clip | tests/test_rider_seat_sound.py; piece 17 | V | NEEDS anims.pak rebake of every map plus campaign rebake; boot: troop voices from the Pelican |
| F5 | Blood | PARTLY: spatter decals exist (blood pass in draw_decals); OpenCE flesh impact effects (matfx) not done | level.c draw_decals | unassigned | none yet |
| F6 | Trails | OPEN: one short streak per projectile; Banshee wingtip contrails and frag smoke missing | Trails section below | unassigned | - |
| F7 | Looping sfx (fire, steam, sparks, shield gens) | CODED 10-30: scenery lsnd attachments are emitters in the ambient census | ambient_bank.py census; piece 16 | V | NEEDS ambient bake; boot: AICA budget on the first boot |
| F8 | AI gates | DONE 10-30 (host): a50 traitor_bitch reads the betrayal state, game_lost fixed, d20/b40/c40 gates | pieces 12, 18-21, 34-35; tests/test_campaign_flow.py | V | boot: a50 brig and betrayal |
| F9 | ai_maneuver and friends | PARTLY: ai_maneuver, ai_follow_distance (op 29) and ai_detach for player0 are mapped; ai_berserk is still a logged no-op | convert_campaign.py (no-op list near "ai_berserk") | unassigned | campaign rebake when mapped |
| F10 | Dialogue triggers / variants | CODED + baked 2026-10-30 (graphics), boot pending. ai_dialogue_triggers: CAMP_PLAYER_DIALOGUE_TRIGGERS, cinematic start / stop off / on, src/aivox.c gates idle chatter and communication lines. Variant pick: convert_campaign line_variants + CAMP_P_CONV_VARIANT (seed in conv_status bits 3..7, drawn at conversation begin). Tests: aivox_test, campaign_test (variant predicate, status mask), test_campaign* family. Bake: campaign-runtime + dialogue, all ten maps (variant sounds already in the dialog paks). Departure: speaker's own idle voice not matched. Boot must confirm: a30 first_welcome / rubble alerts speak bisenti, fitzgerald or mendoza across runs, no chatter during in-engine scenes. | b10block; this file Dialogue | G | see status |
| F11 | Disc 2 voices | CODED 10-30: every campaign map is in DIALOGUE_MAPS | b10block static pieces (c20, c40, d20, d40) | C | boot: voices, lip sync, no AUDIO: failure lines on disc 2 maps |
| F12 | Ghost seat from scripts | OPEN (not re-verified; piece 4 covers boarding by data only) | vehicle_ride_load | V | - |
| F13 | Player Banshee flight | CODED 10-30 (player_fighter_pass, OpenCE fly_step law) | piece 13 | V | boot: feel, leaving mid-air, re-board |
| F14 | Simulator | PARTLY: c40 route harness, flow audit (test_campaign_flow), elevator and strafe harnesses; the all-maps playthrough driver does not exist | tests/c40_route_test.c | V | - |
| F15 | Multiplayer | NOT STARTED (a contributor is assigned; docs say not built, which is correct) | plans/NETPLAY.md | contributor | - |

### New items (F21 and up, merged 2026-10-30 from the scattered lists)

| ID | Item | Status | Source | Owner | Next step / bake / boot |
|---|---|---|---|---|---|
| F16 | Elevator carry (c10 lift_a bounce, fall-through) | CODED + host tested 10-30. Bodies on a machine with the is-elevator tag flag ride it (OpenCE bipeds.c elevator_object_index, device_machines.c machine_update); new src/elevator.h, level.c lift_contact / lift_carry; flag exported in the door row tag_flags bits 8..15. Needs campaign-runtime rebake (done). A boot must confirm: ride c10 lift_a / lift_b / lift_d, the falling lift, b40 lifts, d40 elevator, c20 platforms down AND up, no bounce, no fall damage. Tests: test_elevator, elevator_test.c (real tag speeds and travels). | vehicles pieces 35-36 | V | see status |
| F17 | Lift / machine after switch_bsp | CODED + host tested 10-30. A lift is in the .pl of every BSP its platform travel reaches (convert_placements.py elevator_travels); c10 lift_a, lift_a_falling, lift_b, lift_d and d40 elevator gain rows. Needs a placements restage (c10, d40). A boot must confirm: ride lift_a down, the lift is there in interiora, call it back up. Tests: test_elevator_bsps, elevator_test.c. | vehicles piece 36 | V | see status |
| F18 | Machine collision by tag data (c10 energy bridge walk-through) | CODED + host tested 10-30. Every machine with a model and a coll tag collides (convert_campaign.machine_tag_collides; a10, Alpha maps, cinematic effects and NOT_COLLIDING_MACHINES excluded). New colliders: c10 bridge x5, c20 platform x4, d40 engine piston / louvre / signal light / alert_light. The bridge deck is solid only extended (8.3 wu hole retracted). Needs door-collision + campaign-runtime rebake (done) and a restage of c10, c20, d40. A boot must confirm: walk the c10 bridge extended, fall through retracted, deck visual fades with the position, no stuck points at the d40 engine room lights. Tests: test_machine_collision, machine_bridge_test.c, test_door_collision. Audit table: docs/CAMPAIGN_RUNTIME.md "Machine collision audit". | vehicles piece 35 | V | see status |
| F19 | Player faction and ai_allegiance incident counter | DONE 10-30 (host): GP_PLAYER own team, ai_allegiance / _remove of player+human real, incident counter (accident +1, betrayal +3, threshold 5, decay by difficulty) breaks the marines' friendship, ai_allegiance_broken real predicate, save version 8. DEPARTURE kept: player and human start as friends. Not modelled: damage category nuances, witness talk test. A boot must confirm: a50 traitor_bitch after killing marines. Tests: allegiance_test.c, gameplay_test.c, savegame_test.c, test_campaign_allegiance. | vehicles pieces 34, incident counter | V | see status |
| F20 | Strafing jerk outdoors (low fps) | CODED + host tested 10-30, diagnosis not proven. The mover is now stepped in pieces of at most one 30 Hz tick (level.c player_walk_bip); the old long step left the ground 2 to 4 times as often at 50 to 100 ms frames (strafe_test.c on the real c10 floor). No strafe-specific cause was found in the host harness. A boot must confirm on c10 outdoors; if it persists test the yaw-while-strafing case (STRAFE_YAWRATE). Tests: test_strafe. | vehicles piece 37 | V | see status |
| F21 | Perception from actor tags (40 wu look, cone, hearing, acquisition delay) | OPEN, design only; waits for the AI boots | plans/PERCEPTION.md | unassigned | decide after the a30 boot; host harness plan is in the doc |
| F22 | Vehicle knock-back, rocket first-person offset | OPEN | b10block piece notes | V | - |
| F23 | Speech arbitration beyond friend-died / killed-by-player (those two are off on a30, b30, b40, c10, c40 because they cost sound quality steps) | OPEN | AUDIO.md | G | tied to F24 |
| F24 | AICA quality ladder (a30, b40, c40 at 9 of 22 steps, c10 13); phased residency | PARKED: phased AICA residency (plans/AUDIO_RESIDENCY.md) is NOT built; its own decision says not built, the alternatives with no loss are footsteps, vehicle loops and ambient loops per BSP. Cuts of rarely heard permutations allowed by her | AUDIO_RESIDENCY.md sections 1-2 | G | boot: audible quality on a30, b40, c40 |
| F25 | Alternate-swap music crossfade | OPEN | b10block | G | - |
| F26 | wait_until_everyone_nearby and trigger_distance for conversations | OPEN | b10block | unassigned | - |
| F27 | a50 outdoor frame rate (chunk visibility on validated BSPs; DYNAMIC steps do nothing there; lift halos fill; placement halos have no distance cap; cross-quads reach the far clip) | PARTLY: chunk-vis code is in; the sprite-audit proposals are not applied | SPRITE_AUDIT.md findings 1-3, b10block "a50 choppy" | G | boot with VERBOSE XFAR and ENERGY FILL rows and DEBUG COMPARE CROSS-QUADS OFF (BOOT_CHECKLIST far sprites section) |
| F28 | c10 interior triangle budget (hand cuts of door small, point lights, light_ground, wall fixture; her approval per object) | PARTLY, in progress | b10block | G | her approval per object |
| F29 | Saves invalidated by every rebake: the save key is now a LAYOUT id (four bytes after the hashed .dccp body, hash of the package with sound-clip durations as 0; a duration only ever fills the float operand of a sound_time test or a sleep_until timeout) | CODED 2026-10-30, host tested, all ten campaign packages rebaked (exit 0), not booted. Departure from "any rebake refuses saves"; no SAVE_VERSION bump (an old save carries the file hash, which cannot equal a layout id, so it reads as stale and shows the banner) | tools/assets/convert_campaign.py Dur / layout_trailer, src/campaign.c campaign_load (stderr line "Campaign: layout id .. package hash .."), tests/test_layout_id.py | C | NEEDS campaign-runtime bake (done); boot: an old save shows the stale banner, a new save loads after an audio-only rebake, the layout id line on the serial log |
| F30 | Loading banner fit and seat cameras | CODED 2026-10-30, host tested, not booted. Banner: lines wider than 480 px are squeezed (floor 60 %), wording "SAVE FROM ANOTHER BUILD: STARTING THE LEVEL FROM THE BEGINNING". Seats: first person unless the seat has the third person flag (director.c:328), eye at the seat camera marker, yaw arc of the seat (player_control.c:1981), exit prompt and action press only when input is on and no scripted camera. Pelican riders 0x420 first person, Warthog passenger 0x60 first person once seated | src/loading_fit.h, src/seat_view.h, level.c vehicle_player_frame / vehicle_seated_input / chase_camera_frame / vehicle_view_position, tests/test_loading_banner.py, tests/test_seat_view.py | C | none; boot: banner fits the screen, c10 opening ride view turns with the Pelican and cannot look past the seat arc, no "press to exit" until input is back, Warthog passenger view |
| F31 | Skipped script ops left on purpose: turret flashlights, oven damage_object with a player material modifier, c10 cinematic_set_title in test-flag scripts, d40 grunt clip, a50/b30 dummy actors for unit_set_seat. Total about 100 nodes (was 391); table per map in CAMPAIGN_RUNTIME.md | DEPARTURE / PARKED | b10block pieces 26-33 | V | none |
| F32 | In-gameplay scripted sequences (detail plans/GAMEPLAY_CUTSCENES.md): gun and HUD gate FIXED (only camera_control true hides them, hud.c:1433, first_person_weapons.c:657); projectiles_delete_all on cinematic_start FIXED (gameplay_projectiles_delete_all); camera tick rounding is NOT a gap (OpenCE integer division); a50 camera_set_dead on game_lost and b30 cutscene_map (rejected custom_animation_at_frame) still open | PARTLY 2026-10-30: gun/HUD gate and projectile purge CODED, host tested, not booted; camera_set_dead OPEN; b30 cutscene_map OPEN | level.c draw_viewmodel / hud frame / CAMP_CAMERA, gameplay.c, tests/test_seat_view.py, test_player_death.py | C | b30 cutscene_map needs a scene bake like a30 cutscene_bridge; boot: c10 after x50 shows gun and HUD per show_hud |
| F33 | c10 cutscene: linear camera instead of OpenCE's quintic observer outside the a30 intro; 118 MISSING rows in docs/cutscenes/c10_x50.md | OPEN | b10block section 3 | C | her order pending |
| F34 | d40 trench Banshees: recorded approach flight baked in piece 6, to verify; d20's two dropships not simulated; 13 not-automatic vehicles no script creates | PARTLY | b10block pieces 6, 7 | V | boot d40 trench |
| F35 | Marine unique-leader variants (initial_variant 100+); starting locations are used in order, not randomly | OPEN, known difference | b10block piece 15 | V | - |
| F36 | b30 cutscene_ledge rock animation and b30ledge clip not looked at | CODED, unverified | b10block piece 11 | V | boot b30 |
| F37 | Prison door energy fade (a50 brig), scripted-effect scorch probing, a50_rock_large UV stretch, convert_models.py line 193 escape warning | OPEN (cosmetic; line 193 only after the rebake wave, editing it marks the models step stale) | b10block section 3 | G | - |
| F38 | LANDFALL arena name shared by two arenas | PARKED (cosmetic; the de-dup already drops one) | b10block section 3 | unassigned | - |
| F39 | BSP "no contiguous block" (a50, c20, d20) and the Chief missing on b30/b40; 27,152 B persistent heap chunks unidentified | CODED fix (placeholder block before the small tables, real largest hole for the body), unconfirmed | b10block section 3, plans/BSP_SWITCH_FRAGMENTATION.md | unassigned | boot a50, c20, d20, b30, b40 and send the serial rows |
| F40 | Lifts, elevators and doors collide (machine_collides covers lift/elevator, doorcoll rebaked); d20 grav lift has no push mechanic in OpenCE (closed as a reachability question) | CODED / closed | CAMPAIGN_RUNTIME.md | - | boot d20 button room |
| F41 | HUD parity: batches 1-3 landed; zoom on every gun requested, not done (OpenCE gives zoom only to weapons with zoom levels) | PARTLY | docs/HUD.md departures list | G | boot the HUD parity checks in BOOT_CHECKLIST |
| F42 | Weapons: FIREFIGHT flat streak keeps the forced vertical normal; charged / overcharged first-person states; D5 per-BSP fallback not done | OPEN (minor) | docs/WEAPON_AUDIT.md | unassigned | - |
| F43 | Disc 2 script gaps (DISC2_GAPS.md, counted 2026-10-22) | DONE except F31; the table there is history | docs/DISC2_GAPS.md | - | - |
| F44 | Disc 2 over CD-R by 1,983 sectors | CODED: impostors dropped, about 23,000 sectors freed by file sizes; not measured with mkdcdisc | b10block section 1 | lead | measure at the next stage |
| F45 | TODO_BOOT items 1-9: 1 powerups, 2 and 6 device sound law, 7 grenade drops, 8(b) b40 pit: CODED 10-30 (tests gameplay_test, test_fall_damage, test_boot_todo_block); 3 far props on every map: CODED; 4 b40 Chief and UPFAIL: see F39; 5 glass/floor z bias: OPEN, unverified; 8(a) "<unknown>" prompt: CODED (hud_game.c); 9 d20 lift: see F40 | CODED, 5 OPEN | TODO_BOOT_2026_10_29.md | G | boot all |
| F46 | TODO_BOOT b10 items: 2 d40 floor (START_PLACED_OBJECTS elevator_blocker, NEEDS d40 campaign rebake), 3 corpse fade (CODED; still pops when more than 15 bodies die within about 4 s), 4 Warthog halos (CODED), B a50 choppy (F27), D c10 plants (PLANT_CUT_ON False until she sees it in Blender), E ladder fall (OPEN, mission not named), G d40 path question, H/K cards and impostors (DONE, deprecated), I c40 vehicles (CODED) | mixed | TODO_BOOT_2026_10_29.md | mixed | boot |

New gaps found and closed this wave: movement from the OpenCE tags (run, jump, accel, landing freeze), stun, camo loss, friendly fire, AI grenades, major upgrades, knock-back for the player and actors, backstab kill, over shield, fall damage, powerups, device sound distance law, per-permutation sound gain, squad lines from the speaker, music fades, underwater sounds, elevator carry across BSP switches, chunk visibility, Warthog headlight spot, lens flares, HUD parity batches 1-3, seat cameras and exit prompt, c10 chapter titles, player faction and betrayal counter.

### Needs for the next image (bakes, restages, rebuilds)

1. Models rebake for maps with holo controls (F2); the xfar / cross-quad step for a30, a50, b30, b40, c10, c40, d20.
2. anims.pak rebake of every map (F4); ambient bank census (F7); campaign packages (F29 layout_id, F9, d40 elevator_blocker, the skipped-op fixes); doorcoll/doorfeat for b40, c10, c40, d40 if not staged.
3. Full `build_map.py --map d20` (vehicles); all maps simultaneously with the Numba build Python; a10 last and alone; restage all ten maps into a fresh folder, then `stage_discs.py`.
4. Clean committed tree, numbered image, BUILDS row; measure disc 2 against CD-R with mkdcdisc (F44).

### Boot confirmations wanted

Full per-map list: [BOOT_CHECKLIST.md](BOOT_CHECKLIST.md). Serial lines to keep: `Campaign failure:`, `Actor model unavailable:`, `Player body:`, `HEAPFRAG`, `DEVFX:`, `XFAR:`, `Chunk visibility:`, `UPFAIL`, `Vehicle: no baked path`. Highest value: Chief present on b30/b40 (F39), b40 opening and door sounds (F45), a50 frame rate and rescue (F27), c40/d20 Banshee flight and ending (F13), disc 2 voices (F11), holo (F2), sentinel beam (F3), Pelican troop sounds (F4), looping sfx AICA budget (F7), old save refused (F29).

### Doc drift still open

Fixed 2026-10-30: ROADMAP M14-16 and player-Banshee lines. Already correct when checked: MAPS.md disc 2 text, CAMPAIGN_RUNTIME.md Flood/sentinel text (line 824), ROADMAP multiplayer lines. Not verified or still stale: FULL_GAME_PLAN.md:43, CE_FIDELITY_PLAN.md:37, GHOST_DESIGN.md header, campaign_maps/b40.py:43 (source, not touched), VEHICLES.md item 7, ROADMAP dialogue Hz line, STAGING_NOTES grenades.

## Summary: what to fix, smallest first

| # | Gap | Cause (short) | Fix size | Section |
|---|---|---|---|---|
| 1 | **DONE 2026-10-29** (gameplay.c classify_ping returns on GP_AI_SEATED) Warthog passenger/gunner play standing take-damage anim | no seated check on hard ping (OpenCE units.c returns early) | S: one early return + host test | Seat damage |
| 2 | Holo displays wrong (a30 bridge control, b30/c10/a50/d20 same shader) | sotr shader: we draw only map0 (blue band), face + readout never exported | S-M: generator only (texanim.py, convert_bsp.py) | Holo |
| 3 | **CODED 2026-10-30** Sentinel beam not visible | likely drawn last and starved of vertices; or flash sheet never retried after a failed upload | S: draw order + retry; VERBOSE row to confirm | Sentinel |
| 4 | Pelican drop: no troop sounds | animation sound events never exported/played; scripted unload skips the exit clip | M: export sound per clip + play at clip start; unload plays clip | Pelican |
| 5 | Blood never drawn | material responses exported as sound only | S (approx. red burst, departure) or M (OpenCE flesh effects via matfx) | Blood |
| 6 | Trails too short / missing | one 0.9 wu streak per projectile; Banshee wingtip contrails dropped; frag smoke missing | S (uncapped tail) to M (ribbon history) | Trails |
| 7 | Looping sfx missing (fire, steam, sparks, smoke, shield gens, uplinks) | scenery-palette lsnd has no path | S-M: add to ambient census | Looping sfx |
| 8 | **DONE 2026-10-30** AI gates pass at once (a50 traitor_bitch; a50 game_lost_script fixed: SKIP_VALUES unit_get_health 1.0, it waits) | skipped predicates take "true" | S per predicate; trace a50 first | AI |
| 9 | **ai_maneuver DONE** (AI_OPS ai_maneuver -> 12, AI_OP_RETREAT); the rest open: ai_maneuver, ai_berserk, ai_detach, follow distance | not mapped though the port has equivalents | S each | AI |
| 10 | **ai_dialogue_triggers DONE 2026-10-30** (CAMP_PLAYER_DIALOGUE_TRIGGERS; cinematic_start / _stop turn it off / on; src/aivox.c gates idle chatter and the communication lines); conversations always variant 1 still open | ai_dialogue_triggers no-op; no variant pick | S-M; M | Dialogue |
| 11 | **DONE 2026-10-30** (every map in DIALOGUE_MAPS, docs/b10block.md) Disc 2 maps have no voices | not in DIALOGUE_MAPS; disc fit | M build, L disc fit | Dialogue |
| 12 | Ghost: scripts cannot seat a unit in the driver seat | vehicle_ride_load only for fighters | S-M | Vehicles |
| 13 | **CODED 2026-10-30** Player cannot fly the Banshee | fighter moves only from AI commands | L | Vehicles |
| 14 | Campaign simulator: existing test loads a10 data for every map | harness ignores the path | M: new playthrough driver | Simulator |
| 15 | Multiplayer: no code at all; docs say "built" (stale) | not started | phased, weeks | Multiplayer |

Doc drift found by several censuses (fix with the next docs pass): ROADMAP.md (multiplayer "built", Ghost/Scorpion "todo", dialogue Hz), FULL_GAME_PLAN.md:43, CE_FIDELITY_PLAN.md:37, GHOST_DESIGN.md header, MAPS.md disc 2 "no AI", CAMPAIGN_RUNTIME.md "no Flood or Sentinels", campaign_maps/b40.py:43.

## Seat damage


Verdict: OpenCE never plays a HARD ping on a seated unit (units/units.c:6716-6722 returns early when parent_object_index != NONE). Soft ping (overlay, units.c:6676, applied 11368-11374) still plays. OpenCE has no seat-specific damage clip (models/model_animation_definitions.c:389-421). Port has no seated check on hard ping path, so rider gets the standing hard-ping clip replacing the seat pose.

Port path: src/gameplay.c:658-684 classify_ping (no GP_AI_SEATED check) -> level.c:21211-21233 actor_ping_start (standing clip, animator_start at 21232). actor_seat_animate (21239-21256) returns 0 with no seat transition, so it does not override. GP_AI_SEATED = gameplay.h:47, set level.c:22644, 22745, 22828.

Smallest fix: in classify_ping, after the force-hard override (gameplay.c ~666-668):
    if (hard && (a->ai_flags & GP_AI_SEATED)) return;  /* units.c:6716-6722 */
Return before ping_kind / hard_age are set. Soft verdict untouched. Do NOT add a seat damage clip.

Confidence: OpenCE behaviour HIGH; port root cause HIGH on code path; visual fix MEDIUM (soft overlay may still move legs, faithful to OpenCE).
Not verified: seat flag cleared on exit (level.c:25703, 26379 vehicle_exit_actor); death of a seated unit; player driver ping path.

Host test: extend seated() in tests/gameplay_test.c:2148. Spawn seated grunt, hard-threshold hit (pattern :935) -> zero GP_PING_HARD events, ping_kind stays NONE; soft-only hit -> one GP_PING_SOFT; non-seated control -> HARD ping.

## Holo


Root cause (mechanism ~90%, look unverified, no boot): a30 bridge_control model tag 1947 `levels\b30\devices\interior tech objects\holo control\holo control`, shader tag 1948 is `sotr` (shader_transparent_generic), blend add, flags 4, 3 maps, 2 stages: map0 `static blue band vert` (u slide), map1 `holo control` (static face), map2 `holo readout` (v slide). Same family: b30 2190/2201/2263/2200 + holo display tall/wide/square/panel/equipment, c10 1570/2631/2634/2636, a50/d20 2051/2055/2056/2067/2084/2090/2092 (~11 tags). OpenCE binds all three maps (rasterizer_xbox_transparent_geometry.c:1975-1995, 2065-2104, 2308-2320).

Port draws ONE map, map0 (the band): convert_models.py:1146-1153 -> convert_bsp.base_map :418, sotr branch :441-447 index 0; texanim.py:84-100 drawn_map index 0 (must stay equal to base_map), :123-170 shader_record. layer_rows (texanim.py:258-288) only takes schi/scex (:267) and requires `color function == add`, so no extra layers (census-device a30: model 1947 device-driven, extra layers 0). Runtime already supports extra layers: level.c:8509 texanim_device_driven, :8557 ta_layers_on, :11616-11625 extra additive pass, texanim.h:66-70 texanim_layer_t. Gap is generator-side only.

Fix:
A (smallest): texanim.py layer_rows accept "sotr" at :267, skip color-function test for sotr. Adds map2 readout as additive layer; base still band; partial.
B (recommended): for additive sotr with >=2 maps where map0 animates and map1 is static, drawn/base map = map1 (face), in BOTH texanim.py drawn_map (:84-100) and convert_bsp.py base_map (:441-447) (parity test tests/test_texanim.py); layers band + readout via layer_rows with sotr fix. Additive, not the true multiply/alpha mask.
Check: layer bitmaps in models pak (level.c load_model_texanim); extra pass is small fill on a 64-tri model. Gate to holo shaders if the general rule is unwanted (would also touch other sotr add shaders).

Tests: synthetic sotr node copying tag 1948 in tests/test_texanim.py (drawn_map == 1, layer row for readout with v slide source a out, parity); real-disc test gated on HALO_XISO; tests/test_no_local_paths.py.
STATUS (dc-halo-hologram): fix A + B coded, tests green, not baked; see docs/b10block.md HOLOGRAPHIC DISPLAYS. Gaps: bitmaps not viewed; per-channel stage math not worked out; b30 holo control room display likely same problem.

## Sentinel


Root cause NOT proven by reading; gameplay-to-draw chain checks out on paper and in host test. Nothing booted.

OpenCE: ai/actor_type_sentinel.c:29 sentinel_decide_action; contrail render render/render.c:396-398, render/render_contrails.c:456-500, contrail_fade :94. Beam numbers (weap 145, proj 146, cont 147: 40 wu/tick, 1500 pts/s, 0.095 to 0.002 wu over 0.2 s) from tags; docs/CAMPAIGN_RUNTIME.md:1849-1856, src/sentinel_beam.h:1-18.

Port gameplay side OK: hitscan gate gameplay.c:1806, emit :1818-1824, trigger lookup :1963, campaign sets ai_trigger level.c:24364, variant trigger 9 (tests/test_weapons.py:658-661), export marks hitscan velocity >= 4.0 (export_weapons.py:209), host test gameplay_test.c:2739.
Draw side: event level.c:23484-23486 (sbm_add), draw_sentinel_beams level.c:14871-14886 called at :16642 in translucent part of draw_list(1) (:19575). Gates: :14872 returns if verts_left <= SBM_VERTS (400) or !walk_mode or cinema_mode; :14877 loop gate; draw_streak :14669 returns on verts_left <= 12 or !fx_sheet_ready(FLASH).

Candidates:
A (medium contribution): vertex starvation. Translucent world takes all but FX_VERTEX_RESERVE 1800 (level.c:512, :16563-16565); beam is drawn last after draw_models(1), cards, draw_fx (up to 256 x 4 verts, :15416-15419), shadows, decals, projectiles; heavy fights drop it. Fix: move draw_sentinel_beams above draw_fx (level.c:16637), optionally lower gate to 12.
B (medium-low): flash-sheet latch. fx_sheet_ready sets fx_hdr_state = 2 before trying (level.c:14533-14534); if texture_for returns NULL (lazy upload failed) it stays 2 until reset_fx_headers (:14498, :2766); texture_for_scope retries (:1631-1632) but this bypasses it. Flash sheet not preloaded (resolve_fx_sheets :20524-20535). Failure silences beam + all flash-sheet draws that map. Fix: keep state 0 on NULL texture so next call retries; latch only when entry < 0. Check VERBOSE upfail note for effects\particles\flash\bitmaps\flash h generic muzzle.
C (low): thin. Body half-width 0.0475 wu; streak_min_px 1.6 (level.c:14875) clamps body+core beyond ~14 wu; reads as thin orange line.

Ruled out: emit filter/bitmask, early returns, tick/age logic (sentinel_beam.h:48-53), far plane, flash UV (fx.c:15), bitmap names, PROFILE_JOB/FX_TIMED, memset in gameplay_hitscan_def (:2572), HEAD vs working tree.

Tests: source-order test draw_sentinel_beams before draw_fx; pure helper for fx-sheet state (NULL does not latch); VERBOSE diagnostic row counting beam events, drawn, drops by reason.

## Pelican


Verdict: two port-side gaps. Troop foley is an animation sound event the port never plays.
1 ROOT CAUSE (high): animation sound events are not exported/never fired. OpenCE rider exit clips carry an impulse at frame 0 (sound\sfx\impulse\animations\marine\p_rider_lb_exit etc.) played on the biped. Port DCN2 clips have no sound field and no runtime reader.
2 GAP (high): scripted vehicle_unload (CAMP_VEH_UNLOAD) skips the exit clip: riders removed then dropped at once, so neither clip nor sound plays.

OpenCE: models/model_animations.c animation_update_internal :481-521 (sound at private_sound_frame_index); units/units.c unit_animation_update :10137-10158 object_impulse_sound_new(unit, sound, 0, origin, fwd, 1.f); unit_try_and_exit_seat :4855-4910 (biped exit = seat animations[8], state exiting_seat; vehicles exit at once via unit_exit_seat_end :3175-3240); vehicle_scripting_unload :4912-4953; state end :10400-10413; sound/game_sound.c object_impulse_sound_new :419.
Data (a30 via halotags.py): marine seat exit sounds (animations[8]) for P-riderLF/LM/LB/RF/RM/RB, LB01/RB01, LB02/RB02, W-passenger, W-gunner, GT-gunner all at frame 0; enter (animations[7]) too except LB02/RB02. W-driver, G-driver none. Cyborg P-rider seats have sounds. Elite/grunt CD-passenger* (dropship covenant) NO sounds => a30 dropship drops silent in OpenCE too. Pelican and c_dropship vehicle antr: zero sound refs; no door clip. SFX present in a30 sfx_areas.json groups.common (136/138 p_rider_lb_exit/lb01_exit), a30 runtime 1,665,237 B vs budget 1,769,472 B; sfx_areas.py not the cause.

Port: convert_anims.py:286 DCN2 entry has no sound; anim_lib.py:137 reads a.sound/a.sound_frame, only melee uses it (export_weapons.py:383-384, 406-408). src/anim.h anim_set_t :28-35, anim.c :20, :34-59 48-byte layout, :210-221 foot frames only. level.c rider_exit_clip :12044-12053 (no world_sound), vehicle_actor_try_exit :25712-25722, rider_phase_tick :12034-12042, vehicle_riders_tick :25760-25761, rider_enter_start :12070. CAMP_VEH_UNLOAD level.c:26481-26493: vehicle_ride_unload (vehicle.c:1917-1930 calls vehicle_exit_actor at once) then vehicle_actor_place_at_seat(...,1): instant pop, no clip, no sound. Stale comment level.c:25682-25684. Docs: ROADMAP.md:264,:327 "animation sounds (step 9) not done"; AUDIO.md:970 row R10.

Hit drops: a50 vehicle_unload in pelican_area4_a/_b/area5_a (CAMP_VEH_UNLOAD silent); unit_exit_vehicle in pelican_area5_b (7) and cutscene_insertion (9) (clip plays, no sound); b30 cutscene_insertion (2); b40 cutscene_insertion_b (1), pelican (2); a30 96 vehicle_unload all CD-passenger covenant (silent in OpenCE too).

Fix: A) export exit/enter sound per DCN2 clip: new keyed block next to DCMA/DCWC (convert_anims.py key list :18-23), u32 sound tag index + u16 frame via anim_lib.py:137; do NOT widen the 48-byte entry. B) runtime: anim.h/anim.c anim_sound_at(set, clip, frame); level.c rider_exit_clip (:12044) and rider_enter_start (:12070) call world_sound (:21571) at clip start. C) unload plays clip: level.c:26481-26493 start rider_exit_clip per rider, keep seated until clip ends, then place (vehicle.c:1917 must not exit early); departure note (hover). Smaller first step: sound at unload placement, no clip.
Do not touch: sfx_areas.py, vehicle_audio.py, vehsound.c/.h, build_map.py:166.
Tests: tests/test_rider_exit_sound.py (marine P-riderLB exit -> p_rider_lb_exit frame 0; elite CD-passenger none); anim_test.c anim_sound_at cases; move the decision into anim.c; vehicle_test.c/dropship_route_test.c for fix C.

## Blood


Bottom line: blood is never drawn (bullets, melee, plasma on flesh); only sounds play. Port exports material responses as SOUND only; OpenCE blood is a per-material impact EFFECT (effe tag: particles + decal), dropped at export.

OpenCE (confirmed): items/projectiles.c ~1505-1800 projectile_collision; material from objects/damage.c:1742-1761; response row projectile material_responses[material] ~1575-1625; effect played ~1761-1782 projectile_effect_new when impact_velocity > 1/120. Melee localized effect objects/damage.c:1382-1388, set only for melee (units/units.c:12180).
Ours: src/weapon.h:196-202 wpn_response_t has no effect field; tools/assets/export_weapons.py:510-514 writes effect_sound() only. Hitscan body hit: gameplay.c:2567-2620 gameplay_hitscan_def, sound only (2559-2565), no GP_EVENT_PROJECTILE_IMPACT; fx_impact_ex only on hit_world (level.c:24845, 26080). Projectile impact: gameplay.c:3077 + level.c:23466-23481 projectile_impact_fx (plasma flash+5 sparks, bullet orange sparks, src/fx.c:193-208), never red. Melee level.c:23879-23894 sound only. matfx (src/matfx.c, export_matfx.py) exports foot, vehicle, water only. Known gap in docs: VEHICLES.md:1356, CAMPAIGN_PRESENTATION.md:1076, plans/DC_GPU_FREE_WINS_AUDIT.md:241-243.

Data that exists (a10 tag_manifest): weapons\<weapon>\effects\impact grunt / h skin / elite armored skin / floodcombat elite / floodcarrier / hunter skin / engineer sack / cyborg armor; particles effects\particles\solid\blood *; decals effects\decals\blood splats\*.

Fix options:
1 CHEAP: fx_blood(fx,pos,normal) in src/fx.c: 3-4 dark-red (0.5,0.02,0.02) non-additive particles, gravity, short life; call on body hit. Needs a body-hit flag on the hit event/info. Files: fx.c/.h, gameplay.c hitscan 2600-2620, level.c 23466, 24845, 26080. Cost 0 VRAM/RAM, ~4 pool slots (FX_MAX 256, tier caps 32..128, keep 4/frame cap). DEPARTURE (approximate look), document per AGENTS.md.
2 FAITHFUL: export flesh impact effects via matfx (projectile-flesh table like projectile_water), new matfx.bin version; melee via localized_damage_effect (not exported). +20-60 recipes/map (<254), VRAM for blood sheets unverified.
3 LATER: blood decals (not exported; decal pool 128).

Not verified: which parts each flesh effe uses, blood sheet residency in VRAM, AI melee fx, death blood (docs say not spawned). Nothing booted.

## Trails


OpenCE: trail = contrail (cont tag) on projectile/object; emits points at a rate, each point walks states (width, colour, physics), ribbon persists. Attach items/projectiles.c:575-580, contrail_new objects/objects.c:3360-3361; only tracer rounds keep trail items/weapons.c:2525-2529, :2579-2581, projectiles.c:365-372, :683-689; effects/contrails.c:367 contrails_update, :587 contrail_update_points; fields effects/contrail_definitions.h:83-100.

Verified tag values: plasma rifle bolt (2552) 30 pt/s, ~1.2 s, w 0.10->0.035; charged bolt (2810) 10 pt/s, ~1.2 s, w 0.5->0.2; fuel rod tail (1710) 60 pt/s ~2 s; needler (2605) 30 pt/s 0.5-0.65 s; rocket exhaust (2134) 15 pt/s ~1-2.3 s; Scorpion shell (1612) 250 pt/s ~1.0 s w0.05->0.15; sniper (1800) 250 pt/s ~1.0 s; AR (1232) ~0.02 s; Banshee wingtip 30 pt/s 2-3.4 s smoke; holo bracket b40/c40 2.5 s.

Port draws one head-to-tail streak per projectile per frame (level.c:14960 draw_projectiles; tail = ffb_campaign_tail(speed)/speed capped 0.9 wu, src/ff_bullets.h:31, level.c:14981), bolt :14987-14990, grenade :14991-14998, tracer pool MAX_TRACERS 24 :14565, add_sniper_trail :14580 (OK), hitscan tracers level.c:24847-24855, :26082-26086, rocket smoke level.c:27876 -> fx.c:210 fx_trail (life 0.6 s), needle :15006-15010, sentinel beam level.c:14867. export_attachments.py:539 keeps only pctl/effe; cont rows listed :510 but never emitted.

Gaps (cost: streak quad = 4 TA verts; all gated by verts_left):
A plasma/charged/fuel rod/Banshee/Ghost bolts + needle: port tail <=0.9 wu vs OpenCE ~2-50 wu. A1 smallest: tail = speed x ribbon life uncapped for BOLT+needle (level.c:14981, drop cap ff_bullets.h:31), 4 verts, 0 VRAM, straight no taper. A2 faithful: 8 past head positions per projectile slot in a static level.c array (not gameplay_projectile_t; fx.h:4 says cosmetic), stride 4 ticks plasma / 2 needle, 7 quads taper, 28 verts/bolt, ~364 worst case. Lead's call A1 vs A2.
B Scorpion shell: 0.9 wu vs ~100 wu. A2 stride 4 (~28 verts/shell) or sniper-style segments with own pool (24-pool would evict hitscan tracers).
C Rocket exhaust: puff rate matches (15/s) but life 0.6 s vs 0.75-2.0 s: fx.c:211 life -> ~1.2 s (+~36 verts/rocket, +9 slots of FX_MAX 256).
D Banshee wingtip contrails (a30/b30/b40/c40/d20/d40): nothing drawn; exporter drops cont rows (export_attachments.py:539). Emit FX_SHEET_SMOKE puffs ~6/s life 2.5 s (~120 verts per airborne Banshee); need wingtip marker positions; `c out` gate not decoded.
E Frag grenade smoke: OpenCE looping smoke effe at marker `smoke`; port draws dark ball, level.c:27876 excludes GRENADE. ~6 puffs/s, 24 verts.
F Holo ring brackets b40/c40: decorative, skip.
OK/approximate: sniper ribbon, sentinel beam, rocket puff line, vehicle tracers. Survey doc stale: docs/plans/weapons/projectile_survey.md:196 (rocket puff every other tick, 9 live).
Not resolved: Banshee bolt 1503, Ghost bolt 1575 names; contrail bitmap VRAM unmeasured (all figures assume reuse of resident sheets); frag smoke particle type. Look unverified, check on boot.

## Looping sfx


Wired paths: P1 ambient sound scenery (ambient_bank.py:359-363, skips not-placed rows :361; src/ambient.c; all 10 maps); P2 machines/controls with lsnd (vehicle_audio.py:126 MACHINE_KINDS, :469-531; level.c:19915 vehicle_sound_frame, devices_bind level.c:7390,:8356; all 10 maps); P3 vehicles gated by VEHICLES=True (vehicle_audio.py:690,:705; off on c10,c20,d20,a10). Anything with an lsnd outside these palettes has no path (sfx_areas.py:71-74).

G1 scenery emitters/devices with lsnd, no path (high confidence). fire, steam, sparks, heavysmoke, covy_shield, covy_uplink loops appear in no map's ambient loops (all in the sfx pak, so not the usage filter at ambient_bank.py:412).
a10 burning_flame 21 (15 sm), nondynamic 1, steam jets 14, tubewire 3, c_field_generator 7. a50 c_field_gen 2. b30 c_field_gen 2, c_uplink 4. b40 c_field_gen 10, sparks 2, steam 3. c10 burning_flame 10, c_field_gen 14, c_uplink 8, sparks 4, mri lightning 1. c20 heavysmoke 45, sparks 5. c40 c_field_gen 29, sparks 2, steam 3. d20 burning_flame 17, c_field_gen 28, heavysmoke 42, sparks 53. d40 burning_flame 68, c_field_gen 7, heavysmoke 5, sparks 18. a30 none.
G2 vehicle-palette loops on maps without P3: a10 pelican_astral 3, scorpion_cinematic 6, warthog 9; c10 c_turret 5, pelican 2; d20 banshee_oldplayback 6, c turret 3, c_dropship 2.
G3 monitor loops excluded on purpose (vehicle_audio.py:130; periodic functions not evaluated): c10,c20,c40,d40.
G4 plasma pistol charging loop placed on floor c10 9, d20 3 (not traced, low).
G5 extra looping tracks dropped (only first baked; vehicle_audio.py:403,:526): a30 warthog,c_dropship; a50 c_dropship,turret; b30 warthog,c_dropship; b40 warthog,turret,c_dropship,wraith,lifts; c10 lift; c40 turret,wraith,warthog,lifts; d40 warthog,turret,c_dropship,elevator.
Ambient gaps (docs/AUDIO.md:293): lsnd start/stop/alternate sounds not baked (ambient_bank.py:328); fog/underwater beds b30 water, d20 coolant, d40 water_dirty; music-class lsnd c10 spooky3; scripted ssce skipped (:361), count unmeasured.
a30 spires: no "spire" name anywhere; hypothesis (low): the a30 beam emitters (3 placements, lsnd emitters\beam_emitter via P2) + ssce loop a30_beam_lp (P1). Wired on paper; a30 has no unwired type.

Fixes: G1 emitters: extend ambient_bank.py census (:359-363) to scenery-palette placements whose lsnd has no incoming function, add as ssce rows; needs sfx_areas.py budget gate, tests/test_ambient.py census rules, per-BSP residency check (high fit, medium budget). c_field_generator/c_uplink need P2 with scenery palette + static device frame (medium, larger). G2: enable vehicle census for those maps (more than a flag; needs vehicles.bin; a10 cutscene vehicles via cinematic_vehicles.py). G3 keep excluded. G5 second loop voice per attachment (voice + residency cost).

## AI


Sources: assets_build/<map>/campaign/ (runtime_audit.json, scripts.json, ai.bin); tools/assets/convert_campaign.py (AI_OPS :139, no-op set ~1918, STAGING_NOTES ~83); src/ai.c/.h; docs/CAMPAIGN_RUNTIME.md; OpenCE hs/hs.c, ai/ai_script.c, ai/ai.c, ai/encounters.c.

Per map (enc / squads / spawn rows; skipped ai_/unit_/vehicle sites):
a10 39/144/233, strict, 0 skipped, no-op dialog 7 / berserk 4 / grenades 5. a30 22/179/230, skipped 1/0/0 (ai_allegiance). a50 33/530/498, skipped 21/11/2 (pre-J2 census, not recounted), 2 gates (traitor_bitch passes at once; game_lost_script waits, fixed). b30 32/115/230, 1/3/1. b40 75/985/630, 7/40/6, 1 gate. c10 39/255/1249, 7/10/4, unit_impervious (6) has no source. c20 81/169/854, 9/1/0. c40 67/247/781, 7/3/0, ai_prefer_target 7. d20 62/172/607, 13/0/27, 2 gates. d40 56/192/991, 11/33/13. All ten packages exist.

Gaps ranked:
2.1 GATES (do first): skipped predicates pass at once. a50 traitor_bitch (ai_allegiance_broken), a50 game_lost_script (done: unit_get_health SKIP_VALUES 1.0, the script waits while the player lives; game_lost stays skipped), b40 dialog_ext_a_c, d20 banshee_safety_net, d20 enc7_2. Fix: implement predicate or per-map SKIP_VALUES. S per predicate.
2.2 S-M with OpenCE body + port equivalent: ai_maneuver (9 sites c10 2,c20 3,d20 3,d40 1; OpenCE ai_script.c:1148; map to AI_OP_RETREAT ai.c:1248-1261 via AI_OPS convert_campaign.py:139); ai_berserk (a10 4 silent; ai_script.c:1261; gameplay.c:171,1399); ai_detach (a50 1, d40 1; :1925; AI_OP_FREE); ai_follow_distance (c20 1; :1508); ai_attach/ai_attach_free/command_list_by_unit (c10 1, c20 5; convert_campaign.py ~1770-1800); unit_get_health/impervious/vitality (c10, d40 8, c40 2, b40 4, a50 1).
2.3 Engine state M: ai_allegiance betrayal (:2778; TEAM_FACTION folds teams 1+2; needs user ruling before departure); ai_teleport_to_starting_location (a50 5, b40 1; :4178,:4158,:4104); ai_follow_target_ai (b40 4; :1556); ai_prefer_target (c40 7; :4073); ai_braindead_by_unit (a50 7; :3404); ai_link_activation (17: a50 4, d20 7, d40 6; :3732; M-L).
2.4 Vehicle AI L (defer): ai_go_to_vehicle, vehicle_encounter, unload, hover, test_seat_list, recordings: d20 27, d40 13, b40 6, c10 4, a50 2.
2.5 Silent no-ops: ai_dialogue_triggers on all ten (27 sites; ai/ai.c:566; needs ai_vox M5; L); ai_grenades (a10 5, a50 1; ai.c:576; STAGING_NOTES "actors do not throw grenades" looks stale vs AI_ATOM_GRENADE ai.c:251; verify); ai_reconnect (no-op correct); conversation voice silent where no dialogue stream (sites: a10 22, a30 56, a50 40, b30 19, b40 24, c10 3, c40 5).
2.6 Structural: only 32 units nearest player run (ai.h:10; documented departure; c10 1249 rows, d40 991, b40 985, c20 854); no cover/panic/grenade avoidance/flee (documented); Flood/sentinel/monitor actors coded, host-tested, not booted.

Order: (1) trace game_lost_script callers + traitor_bitch wake path; (2) S wins: ai_maneuver, ai_berserk, ai_detach, ai_follow_distance, unit_get_health; (3) M items (betrayal after user ruling); (4) L items.
Doc drift: MAPS.md c10/c20/c40/d20/d40 "Alpha, no AI"; ROADMAP M14-16 todo vs lane D coded; CAMPAIGN_RUNTIME.md:814 "no Flood or Sentinels"; STAGING_NOTES grenades; c40 vehicles (CAMPAIGN_RUNTIME.md:1606 vs c40.py VEHICLES=True); a50 hangar_marines drift; b30 conversations silent vs dialogue_census.

## Dialogue


Headlines:
1 Disc 1 voices wired and staged on a10,a30,a50,b30,b40 (every scripted dialog tag + conversation line has a clip at manifest level). Built, host tested, never booted/heard.
2 Disc 2 (c10,c20,c40,d20,d40) has NO voices: 33-85 scripted dialog tags per map, conversation lines (c10 22, c40 12) timed from source snd! length and play silent; unit vocals off (aivox.py NO_VOCALS_YET). Biggest gap by count.
3 DONE 2026-10-30: ai_dialogue_triggers compiles to CAMP_PLAYER_DIALOGUE_TRIGGERS (gameplay_t.dialogue_triggers_off, a pad byte; checkpointed with gameplay_t, set from the save's cinematic flag on load); cinematic_start / _stop set it off / on (cinematics.c:192, :247); src/aivox.c skips idle chatter (ai_communication.c:3041) and the sighted / friend-died lines (:6198) while off; pain, scream and death still speak. Was: ai_dialogue_triggers is a no-op on all 10 maps (convert_campaign.py optional list ~1918; 2-7 calls/map). OpenCE ai/ai.c:566 uses it to mute idle chatter/replies/sighted lines; cinematic_start turns it off (cutscene/cinematics.c:192). Port voice_frame (level.c ~27954) not gated by cinema_mode. HYPOTHESIS: units chatter during in-engine scenes.
4 Conversations always play variant 1; OpenCE picks by unit variant (ai/ai_communication.c :3531-3551, ai_conversation_find_participant :3247). Lines with 2nd variant: a30 13/81, a50 19/122, b30 8/55, b40 17/46.
5 Combat dialogue partial. Ported: sighted/found (108/109/110), pain, scream, death, idle. Not ported: replies/notify (:4391), friend-died, killed-by-player (96,101), vehicle entry/exit/woohoo/scared/falling, berserk, sarge/sarge2.
6 sound_class_set_gain not wired (audit skipped REQUIRED: a50 5, b30 5, b40 2, c20 6, d20 1, d40 2; source calls c10 72, d20 15, d40 12); owned by sound session (4d), DISC2_GAPS.md row 9.

Per map (voice stream / conv calls/conv/lines / scripted voiced-silent): a10 yes 22/20/23, 171/0; a30 yes 56/59/81, 37/0; a50 yes 40/44/122, 27/0; b30 yes 11/0 (19/19/55); b40 yes 24/0 (24/25/46); c10 NO 3/5/22, 0/70; c20 NO 0/33; c40 NO 5/5/12, 0/66; d20 NO 0/36; d40 NO 0/85.

Fixes: (1) disc-2 voices: build_map.py DIALOGUE_MAPS (+audio steps like A10_STEPS), map.c map_has_dialogue ids 5-9, sfx_areas.py + ambient_bank.py CAMPAIGN_MAPS (64 KB reserve), drop from aivox.py NO_VOCALS_YET, AICA budget per BSP; M to build, DISC FIT is L (disc 2 dialog+cutscene+music 158.6 MB, sfx 48.6 MB; CD-R overflow deferred). (2) ai_dialogue_triggers: campaign event sets a flag in src/aivox.c gating idle/reply/sighted, restore on cinematic start/stop; S-M; bump CAMPAIGN_VERSION if event row changes. (3) idle chatter in scenes: verify on boot, fix with #2. (4) variant pick at runtime; M; CAMPAIGN_VERSION + save bump. (5) replies/notify/friend-died/killed-by-player: aivox.c usages, hooks level.c ~21459. (6) vehicle lines: action_vehicle.c :789, action_obey.c :2125/:2131. (7) berserk/sarge: aivox usage, check class 19 pak.
Priority: disc 1 = #2 and #4. Disc 2 = #1 gated by disc fit.
Doc conflicts: MAPS.md ~215 and ROADMAP.md ~273 say dialogue 11025 Hz (code: 22050 dialog, 44100 cutscene); AUDIO.md vs CAMPAIGN_RUNTIME.md ~681 on ai_dialogue_triggers; ROADMAP ~457/~460 a30/a50 dialogue open; AUDIO.md disc 1 over CD-R ~35 MB.

## Vehicles


All status is code + host tests only, nothing booted. Seat flags from built assets_build/<map>/vehicles.json: u32 at row offset 100, bit2 driver, bit3 gunner, bit31 not enterable.
OpenCE refs: units/vehicles.c 936 alien fighter, 1492 human plane, 1877 human tank, 2065 jeep, 2105 alien scout; units/units.c 1479 unit_set_enterable_by_player, 2984 unit_can_enter_seat, 3050 unit_enter_seat, 4855 unit_try_and_exit_seat, 5132 unit_find_nearby_seat.

1. Warthog (a30,b30,c40,d40,b40): drive/passenger/gunner coded (enter/exit P-B4, solver P-B2, chase cam, gunner chaingun V1/AIM, passenger fire 9c_hog_passenger_fire, un-flip/run-over first slices). Missing: wheel hand IK (departure), OpenCE-exact passenger/gunner views, slip/crash/water/vehicle contact. Effort S boot check, M for views.
2. Ghost (b30,b40,c40): G1 solver + G2 wiring coded (controls.c:452 strafe sign, level.c:25531-25537 throttle). OPEN G5: vehicle_ride_load (vehicle.c:1869) seats driver slots only for type 5, so a script cannot load a unit into a Ghost driver seat. Camera-marker fallback + G3 sound/camera unconfirmed. Effort S-M.
3. Scorpion (b40): tank physics/treads P5b coded, cannon+MG gunner, AIM. Open: idle base animation (VEHICLES.md ~1194 item 4); b40 script ops (ai_vehicle_encounter x2, vehicle_test_seat_list x6) may still be skipped, unconfirmed. Effort S-S/M.
4. Wraith: AI only (not enterable, matches OpenCE). Missing AI mortar bombardment aim (P5a gap), optional.
5. Banshee (a30,b40,c40,d40): player can sit and fire, but player FLIGHT is missing (fighter moves only from AI pilot command list; fighter_pass/kinematic_pass). OpenCE update_alien_fighter_physics_new with player input needed. Effort L. a30 ships are script-disabled for player (unit_set_enterable_by_player false); b40/c40 enterable.
6. Pelican: player boards rider seats LF/RF; driver not enterable (matches OpenCE). Baked paths only. No work.
7. c_dropship, lifepod: scripted only, matches OpenCE.
8. Gun turret (a50,b40,c40,d40): enter/aim/fire coded, boot check only.

Gaps by effort: player-flyable Banshee L; Ghost G5 + camera check S-M; Scorpion idle anim + script ops S; Warthog views M.
Doc drift to fix: ROADMAP.md:32 (Ghost/Scorpion control is coded), CE_FIDELITY_PLAN.md:37, GHOST_DESIGN.md header, tools/assets/campaign_maps/b40.py:43 "no tank solver yet", VEHICLES.md item 7 vs un-flip section.

## Simulator


Exists: tests/test_campaign_integration.py (one test, embeds C harness regex-copied from level.c; passes ~8 s only when gcc on PATH), tests/campaign_test.c, tests/test_campaign_disc2.py (95 tests d40/d20 dry runs), tests/campaign_load_test.c + test_campaign_load.py (validator over every package). Built data: assets_build/<map>/campaign/{<id>.dccp,cinematics.bin,events.json,REPORT.md,cinematics_report.json}. Scenes: a10 4 (x10,x20,x30,x20_handover), a30 1, c10 2, c40 1, d20 4, d40 2; a50,b30,b40,c20 none. BSP switch volumes: a10 12, a30 2, a50 3, b30 2, b40 32, c10 14, c20 6, c40 31, d20 4, d40 13. Map order src/map.h matches OpenCE main/main.c:712; win -> next level matches main.c:2341.

Gaps:
G1 chain test walks ids 0..9 but loads the a10 package and a10 cinematics for every map (load_package/load_scenes ignore path; level_set_map stubbed); play_campaign_scene returns 0 when !map_has_cinematics. So a30..d40 content never exercised.
G2 test silently skips without gcc (MinGW bin not on PATH).
G3 single test function; no multi-scene order assertion (x10->x20->x30).
G4 no trigger director; test injects events by hand.
G5 no per-map check CAMP_MOVIE arg < scene count (campaign.c:578 only < 8; cinematic.c:845 runtime).
G6 duplicate truth: map.c BSP names vs campaign.c campaign_bsp_name; map_has_cinematics/dialogue vs built files; map_bsp_name hides a10 BSP >= 7 but campaign_bsp_name does not.
G7 CAMP_TUTORIAL (campaign.h:36) never emitted/handled; reserve, do not renumber.
G8 numpy missing for this Python: test_campaign_skip_mode, test_cutscene_handover import errors (env, not logic).
G9 harness regex copies of level.c functions drift.
G10 dead player with pending CAMP_MOVIE/BSP/WIN/TELEPORT unacked until revert (level.c:26728) untested.

Build:
1 tests/harness/level_prefix.inc shared stub block (old test keeps working).
2 tests/campaign_playthrough_test.c: per map 0..9 in map.h order, campaign_load THAT map's .dccp, real map_select, cinematic_load when map_has_cinematics, level_campaign(1,difficulty). Director: dt 1/30; when stalled 150 ticks, walk blocked WAIT predicates, satisfy leaves (VOLUME -> move player to volume origin; LIVING/STRENGTH -> campaign_set_dead; DEVICE/GROUP -> set device; GLOBAL -> set global; BSP -> switch). Unruled leaves (CONV_STATUS, CL_STATUS, CAN_SEE, QUIET, ACTION) assumed true and logged; unsatisfiable -> fail with map/track/predicate. CAMP_MOVIE: arg < scene count, play to end, ticks match, ack; START-skip variant on skippable scenes. CAMP_BSP: dest < bsp_count, names non-NULL, __start_<bsp> exists. CAMP_WIN: next package loads; d40 -> credits. Death injection per MOVIE/BSP/WIN. One JSON line per map; coverage: every switch volume fired, every scene played.
3 tests/test_campaign_playthrough.py builds the driver; FAIL (not skip) with CAMPAIGN_STRICT=1 when gcc missing; skip only if assets_build/<map> absent; no local paths.
4 keep test_campaign_integration.py, import shared prefix.
5 static pins: CINEMATIC_SCENES == cinematics.bin scene count; map_has_cinematics/dialogue == built files; campaign_bsp_name == map.c bsps; CAMP_TUTORIAL never in any .dccp.

Predicted first failures: unruled predicates; a30..d40 scenes reaching cinematic_load in host for the first time.
Not coverable on host: BSP geometry/collision, rendering, audio, cutscene look, boot image.

## Multiplayer


Verdict: dc-halo has ZERO MP code (no sockets in src/, one static gameplay_t at level.c:339, no MULTIPLAYER row in menu_draw.c:546). Stale docs: ROADMAP.md:275 and FULL_GAME_PLAN.md:43 say "Multiplayer is built" but ROADMAP.md:33 says M12-13 todo. Fix them.

OpenCE MP (source paths relative to the OpenCE checkout): 11 XML menus port/assets/menus/ce/main_menu.multiplayer_type_select*.xml + 17 settings_select.multiplayer_setup*.xml; modes port/linux/game/menu_functions.c:2189-2195 (browser, LAN, direct link, host internet, host LAN); Server Setup rows menu_functions.c:2832-2840; gametypes game/game_engine.h:33-46 (ctf, slayer, oddball, king, race, terminator); options struct game_engine.h:217-241; 26 playlist builders game/game_engine_playlist.h; netgame manager networking/network_game_manager.h; split-screen MAXIMUM_LOCAL_PLAYERS=4 game/players.h:23; Xbox lockstep, PC port host-authoritative port/linux/NETCODE.md; internet p2p/WebRTC/Discord = PC only, out.

Dreamcast can: local split-screen (4 maple ports; pad loop exists src/credits_play.c:234; game reads port 0 only controls_dc.c:13), LAN / Direct Link over BBA or modem (KOS stack). docs/plans/NETPLAY.md already designs the net half (N0-N6).
Limits: campaign RAM floor ~9.5-11 MiB (docs/plans/RAM_DEGRADE_LADDER.md:12), net stack 40-90 KB, split gate 12 fps/screen (FULL_GAME_PLAN M12), last fps 16 (M8).

Reuse: PLAYERS row (menu.c:1160, menu_draw.c:624-694, firefight_players.h), roster/bots as seats (firefight_allies.h, firefight_bots.h), START overlay no pause (firefight_overlay.h, level.c:27433; OpenCE player_control.c:606-621), carnage report (firefight_report.h; OpenCE game_engine.c:2671), NETPLAY.md.

Phases: P0 decide scope; P1 local 2P split-screen Slayer (~2 wk: level.c per-player state, gameplay players array, controls_dc.c pad per slot, viewport split, hud per viewport, menu MP entry, new mp_rules.c); P2 MP menus in OpenCE layout (create/join LAN+direct link, server setup, lobby; new mp_menu.c); P3 gametypes oddball/king/ctf/race (3-5 d each, 13 MP maps not extracted yet); P4 Direct Link over BBA (NETPLAY N0-N3 8-10 d, N4-N5 6-8 d); P5 postgame + drop-out.

Open points: max humans (2 split vs 4 link); NETPLAY.md "departure" wording vs OpenCE port NETCODE.md; fix stale docs; versus only vs co-op (co-op out of scope on DC for now).

