# FIREFIGHT (c5): a wave arena for Halo: DCE

**DEPARTURE, not OpenCE.** OpenCE has no Firefight (it is a Halo 3: ODST mode). The user asked for it (2026-10-24); the lead approved it as an extras mode of the
MAIN MENU, the second row (the row after DREAMCAST MAGIC until the 2026-10-24 reorder, docs/MENU_LAYOUT.md "MAIN MENU order"). It never reads or writes a campaign save and changes no setting. Dreamcast only. Status: **pieces A (the arena) and B (the
waves, the units, the drops, the style and score, the FIGHT page) and C (the record, the HALOFIRE VMU file, the HIGH SCORES page) coded, compiled, host tested; boot pending.** D (menu rows MODE
/ ARENA), third person, F (TEST DRIVE DUMMY) follow; the full plan and her changes are in the session plan files (c5_firefight_plan.md, _plan_B.md: score formula, PURGATORY, drops,
waves, Dummy).

## Piece C: the record (`src/firefight_record.h`, `src/firefight_vmu.c`, host tested by `tests/firefight_record_test.c`)

- **Table**: the best sixteen runs by score (`ffr_insert`: a tie ranks below the older run, wave 0 is never kept, the worst falls off the end). Entry 30 bytes: score u32, wave, side, won, endless, seconds u16, kills u16, shots
  per weapon kind u16 x 8, humans u8, bots u8 (the match as it started: the PLAYERS bits of the HALOFIRE flags decide the bots, `level_firefight` fixes 1 human and the bots really stood up, 1 and 0 for a solo match; shown as `1H 1B` by `ffr_players_text`). The favourite weapon is the kind with the most shots (a tie to the later kind; `ffr_favourite`). Score is her formula summed over the waves (piece B).
- **File HALOFIRE**: "FFR2", count, crc32 of the entries, then the entries, 12 + 16 x 30 = 492 bytes at most, field by field little endian, wrapped in a `vmu_pkg` like HALOCFG (`firefight_vmu.c`,
  `vmufs_write` overwrite). A wrong magic, size or checksum reads as an empty table and the next write replaces it; entries are re-sorted on read. HALOCFG (v38) and HALOSAV are untouched.
  With the 128 byte package header 620 bytes: two blocks on the card, always (it was ten runs, 292 bytes; FFR1 files read as an empty table, nothing had shipped); no card = the table lives in RAM for the session and the page says so.
- **When a run is recorded** (`firefight_record_run`, once a run): at death, at B on the victory screen, or when the pause menu quits in a wave (the wave in progress counts with the health
  he has, as at a death); main.c compares the table before and after `level_firefight` and writes the file when it changed. Loaded at start (`menu.ff_table`).
- **DIFFICULTY** (M1 of docs/plans/OUTPOST_MISSIONS.md, 2026-10-25, no version step): entry byte 6 bit 0 won, bits 1-7 the contract (0 free play); byte 7 bit 0 endless, bits 1-3 step + 1, bits 4-6 level + 1
  (`ffr_entry_step` / `ffr_entry_level`: 0 in both, every row from before, reads step 3 and NORMAL). Byte 5 stays side | ARENA pick << 4. The FILE flags byte keeps the page's DIFFICULTY in bits 4-6 as
  level + 1 (`ffd_level_from_flags`), beside FRAME RATE (bit 0) and PLAYERS (bits 1-3). The list shows the word's first letter (E N H L), the card the word. `ffr_entry_set_difficulty` writes step 3 at NORMAL
  as 0 / 0, so a NORMAL free-play row is byte for byte an old row. KNOWN downgrade gap: an older build (which reads bytes 6 and 7 whole) shows every other new row as endless, and a contract row as won.
- **Not recorded**: names (no keyboard: the list is by rank), the seed.

## TP2, third person polish (77, 2026-10-25; plan <patches>/77_tp2_plan.md)

TP2a (code): `src/firefight_tp.h` (spring, convergence, turn machine, move slot; `tests/firefight_tp_test.c`). Camera: `FF_TP_*` in one block in `firefight_tp.h` (explore 1.6 back / 0.45 right / 0.22 up, aim 0.95 / 0.50 / 0.15 while a zoom level is on,
0.15 s blends; 77_tp_camera (her playtest, "extreme camera lag"): only the PIVOT (the eye) trails on the 0.12 s critically damped spring, clamped to 0.6 wu, and the shoulder offset is rigid in the aim's frame, so a turn
moves the view at once (the old rule sprang the whole position: 0.6 wu off the shoulder spot in every turn, 0.23-0.25 s to recover); a 3 wu/s run trails 0.30-0.33 wu, a stop settles in 0.20 s; the 0.06 s look-ahead is gone; sphere 0.12 pull-in at once, auto shoulder swap when the side is blocked within half the offset; `ff_tp_swap_shoulder` for a
future binding). Aim: `ff_tp_aim` traces the camera ray (world + `gameplay_ray_actors`) to P and fires from the eye toward it (`fftp_converge`); `aim_find_c` runs on the camera ray (the red reticle), shots, melee and the
grenade use the converged direction; first person and the campaign keep the eye ray. Body (`firefight_player_body`, gated by `ff_tp_active`, no frame of lag): weapon class stance clips, directional moves by the stick,
turn-left / turn-right on a standing turn faster than 1.2 rad/s (fallback the walk clip), one-shot melee (`stand <class> <label> melee`, cosmetic, OpenCE bipeds.c:4373) and throw (`stand rifle throw-grenade`); the grenade leaves at
the player's one throw (`src/grenade_throw.h`, T + 7 as OpenCE units.c:10319-10324; FF_TP_GRENADE_KEY's own T + 8 timer is gone). Hands: the muzzle flash and the tracer start 0.30 below and 0.16 right of the eye. The campaign's and first person's throw follow OpenCE's key frame too since 77_grenade_keyframe (`src/grenade_throw.h`).
TP2b (data): `tools/assets/convert_anims.py firefight_body_extra` bakes the Chief's clips the lean body graph leaves out (melee "stand <class> <label> melee" for the map's weapon labels, "stand rifle|pistol|missile
turn-left|right") into `assets_build/<map>/ffbody.bin` ('DCFB' | antr | DCN2 of the same tree) for d40 and b30 (FIREFIGHT_BODY_MAPS); `stage_map` and ffmaw (FIREFIGHT_HOST_FILES) stage it. `level.c ff_body_merge`
appends it to his graph at FIREFIGHT load (`anim.c anim_set_append`, base clips keep their indices; `tests/anim_append_test.c`). The campaign never reads it: its headroom is unchanged. Census: +31.3 KB d40, +27.8 KB b30 (disc only).
Data to rebuild: `convert_anims.py --map d40` / `--map b30` (anims step), then restage d40, b30 and disc 1's ffmaw.

### TP pose: crouch, slow strafe, jump (03, 2026-10-25; her first playtest; `src/firefight_tp.h fftp_pose`, `tests/firefight_tp_test.c`, `tests/test_firefight_tp_pose.py`)

OpenCE (confirmed): `bipeds.c biped_update_turning / moving / airborne / landing` (:4329-4346) each overwrite `animation->state_desired` in that order, so an airborne body is airborne whatever the throttle and a landing
beats both. `biped_update_moving` (:3601-3634) picks the move state from the THROTTLE alone: any non-zero throttle, front when |i| >= |j| and i >= 0, back when i < 0, else left / right. There is NO walk clip and no
speed switch: a gentle push plays the same move clip as a hard one. `units.c unit_animation_set_state` (:10225-10620) takes the clip from the unit's base seat (`crouch` when crouching, else `stand`) and the weapon
class slot of the state (idle, turning_left / right, moving_front / back / left / right, airborne, land_soft, land_hard ...). A jump is `biped_jump` (physics) then the airborne state, a landing `biped_start_landing`
(:893, soft / hard from the landing velocity, recovery time) then `land_soft` / `land_hard` for the recovery.

Why the three things failed (old `firefight_player_body`): it never read the crouch (so the crouch seat did not exist for the body); a move needed the eye to have moved 0.02 wu in a tick AND the stick past a 0.2 dead
zone (a slow strafe is neither); it never read the air (a jump was the run while the eye kept moving, or the idle).

The Chief's graph (antr `characters\cyborg\cyborg`, 191 distinct clip names) has, per weapon class: stand rifle / pistol / missile: idle, move-front / back / left / right, turn-left / right, airborne, land-soft, land-hard, aim-move; stand unarmed:
move x4, airborne; crouch rifle / pistol / missile / unarmed: idle, move x4, turn-left / right, aim-still; crouch rifle also airborne, land-soft, land-hard. There is no walk, no run, no jump-start, no crouch-from-stand
transition and no strafe-run: the "slow strafe" is move-left / move-right at the playback rate of the run. Support class (needler / plasma rifle labels): no locomotion clips (melee only).

What the FIREFIGHT hosts (d40, b30, ffmaw) bake (`--body-trim-safe` + ffbody.bin): stand idle, move x4, airborne per class, the crouch idle per class, the stand turns and melee (ffbody). NEW in ffbody (TP pose): the crouch
move x4 of rifle and pistol (+30.6 KB, 8 clips) and their landings (+30.7 KB, 6 clips; ffbody.bin is 92.7 KB on d40 and ffmaw, 89.3 KB on b30, was 31.4 / 28.0). NOT baked (stand-ins): crouch moves of the missile class and the unarmed column (the crouch idle holds the low pose, the legs slide), crouch turns (the stand turn), the
landings of the missile class and the unarmed column (the legs go on; the rifle and pistol landings, stand and crouch, ARE baked: `FFBODY_LAND_CLASSES = ("rifle", "pistol")`, +30.7 KB), crouch airborne (the stand's), aim-move (no aim pose in third person).

Pose rules (fftp_pose): crouch seat while `gameplay.player.crouched`; the stick alone moves (dead zone 0.05, the controls' own dead zone is already out); a standing turn steps; airborne after 4 ticks off the floor (a ramp or
stair edge is not a jump) shows the class's airborne clip, no clip -> the idle, never the run; a landing is `footstep_player_landing` (footstep.c already runs OpenCE's biped_start_landing for the sounds: soft / hard and the
recovery ticks) and plays the land clip as a one-shot from the touchdown, its last frame held, when the graph has it. A melee or throw one-shot still replaces the pose to its end. The Chief bots keep their own selection
(`firefight_bot_bodies`: the displacement of the actor, their crouch idle) and are not changed here.

## START overlay (77, 2026-10-25; plan <patches>/77_ff_pause_plan.md)

START no longer runs `resident_pause` in FIREFIGHT: `firefight_overlay_start` toggles `ff_overlay` (`src/firefight_overlay.h`). OpenCE's solo pause stops the game (`ui_widget.c:3809-3819` game_time_set_paused + sound_pause,
`game_time.c:379-384`); its multiplayer pause widgets pause nothing (`ui_widget.c:3758-3759`, `8268-8293`) and the menu's player gets zeroed input (`player_control.c:606-621`, `655-659`): FIREFIGHT follows the multiplayer rule
(the user: replication later can never stop the other players). While open: `memset(&co, 0, ...)` after `controls_eval`, firefight_tick gets no A / B, everything else of the frame runs (no `continue`, `pause_active` 0,
no silenced sound, no pvr_wait_ready / render_drain / texture free / settings_save). SETTINGS: the pause menu's pages, then `video_apply_options`, `shadow_proxy_sync`, `dialogue_set_volumes` (no bump free: a map switched
off stops drawing, its textures stay to the run's end); the dirty flag is saved by main.c on the main menu. QUIT RUN: `paused = 6`, recorded as the old QUIT. Hooks for the tabs: `ff_overlay_allies` (d2's `ff_allies`),
`ff_overlay_chat` (83's `level_firefight_chat`), `ff_overlay_report` (83's `level_firefight_report_now`): NULL / 0 until those land. Host test `tests/firefight_overlay_test.c`; boot checks: START mid-wave, enemies keep
coming and hitting you, the music and HUD clock go on, no stall opening or closing, SETTINGS changes apply and are saved only on the main menu, QUIT RUN records the run.

## The Maw on disc 1 (77, 2026-10-25; plan <patches>/77_ff_maw_disc1_plan.md)

Disc 1 hosts FLOOD on `ffmaw`, a FIREFIGHT-only copy of d40's runtime files (`build_map.py` `FIREFIGHT_HOST_FILES` / `stage_firefight_host`, called by `stage_discs.py` for disc 1 and by
`build_map.py --stage --disc 1`): tagindex, map.bin, models (+ tier paks), bitmaps, weapons, bodymesh, anims, impostors, shadow_proxy, hud_sprites, tags (sbsp stripped), shield, sfx/, audio/dialogue_index.bin +
music.bin (the arena songs). Never bsp/, campaign/, the vehicle files, the dialogue or cutscene streams: a run opens none of them (load_assets_firefight builds one empty cluster, campaign_synth is in memory).
About 41 MB, 51 MB with the arena songs (staged sizes of 2026-10-25). The folder is no map id, so the CAMPAIGN list, the disc prompt and DREAMCAST MAGIC (`gallery_disc_maps`) never see a d40 on disc 1.
`level.c ff_hosts[]`: per side, the hosts tried in order: FLOOD d40, ffmaw; COVENANT d40, b30, ffmaw (the lead's pick: disc 1 Covenant on b30, 8 units against the Maw's 5; swap the last two for the Maw).
`map_select_folder` (map.c) points map_root() at `/cd/ffmaw`; `level_set_map(entry_map)` on the way out puts the menu's map and folder back. Disc 2 and the dev image: unchanged (d40 itself).
Still disc 2 only: the Flood models of DREAMCAST MAGIC (gallery.h map masks of disc 2 maps).

## FRAME RATE 30 / 60 (77, 2026-10-25; plan <patches>/c5_firefight_60fps.md)

**DEPARTURE, not OpenCE.** OpenCE ticks at 30 (`TICKS_PER_SECOND`, `main.c:2054`) and throttles the frame to a vblank interval of 60 / 30 = 2 (`main.c:2500-2506`, wait `main.c:2735-2770`);
it has no 60 mode. The row: page rows FIGHT, ARENA, FRAME RATE, START, HIGH SCORES (`MENU_FF_ROWS` 5). **60** (default: no HALOFIRE, an old or bad file): `video_firefight_profile` (menu.c, pure) = the saved
set, `video_apply_preset(PERFORMANCE)`, `frame_rate` UNCAPPED (`frame_pace_interval` 1: a present every vblank). Widescreen, HUD margin, AGE stay. **30**: the saved set as is.
- **In memory only.** `pause_menu` is main.c's menu: the pause VIDEO page edits `pause_menu->video` and the resume applies it and saves when `dirty`. `level_firefight` packs HALOCFG's bytes
  (`settings_pack`), puts the profile in `pause_menu->video` (`ff_profile_held`: the resume skips `settings_save`), runs, puts the saved set back, packs again: the same bytes keep the old `dirty`,
  different ones (music, controls, debug info changed in the pause menu) set it and main.c saves on the main menu, with the saved video. `tests/firefight_fps_test.c`, `test_firefight.py`.
- **Remembered** in HALOFIRE byte 5 (a pad byte of the header: `ffr_table_t.flags`, FFR_FLAG_FPS30). main.c writes the file when the table or that byte changed (`ff_flags_card`).
- **Time.** Nothing to scale: the level loop already runs from real `dt` (UNCAPPED exists since HALOCFG v34); game logic and AI step in fixed 30 Hz ticks (`gameplay_update`, `GP_MAX_STEPS`),
  so at 60 one frame in two has no tick (actors and physics stay 30 Hz, no interpolation); camera, aim, view model, particles and the HUD follow the frame. The director's clocks (30 s pre-wave,
  spawn intervals, the wave's safety cap, style window) and the HUD clock are real seconds.
- **Cost, estimated (nothing measured on the console).** 16.7 ms a frame. docs/PERF_NOTES.md: a light view 16.9 ms, campaign fights of 9-11 actors 49-66 ms with a BSP (13-30 ms of that). The arena
  has no BSP, no light grid, no mover; what is left is actors (draw, AI, physics, animation), the HUD and the weapon. Expectation: waves 1-3 (<= 6 alive) near 60; waves 4-9 (12 alive) 30-60, not locked;
  wave 10 MAYHEM on TERMINUS (16 alive, 4 giants, carriers' forms) 30 or under. A frame over 16.7 ms presents at 30, over 33.3 at 20. The boot reads it from the DEBUG INFO line in `firefight_hud`:
  `FF 60  58 fps  17.2 ms  busy 15.1  worst 41  alive 9/12  tris 8123` (fps, mean frame ms, mean minus the vblank wait, worst ms, live / cap, triangles) and the serial `FIREFIGHT enter: ..., FRAME RATE 60 (PERFORMANCE)`.
- **Boot checks.** The row (60 first, LEFT / RIGHT, the notes); a 60 run looks like Performance (no AA, 50 % draw), the debug line per wave (1, 5, 10 on both arenas); pause VIDEO changes during a run then QUIT:
  the main menu VIDEO pages show the saved set, and a power cycle too (HALOCFG unchanged); a music volume change in that pause menu is saved; the choice survives a power cycle (HALOFIRE).
- **Known limit.** QUALITY XTREME at 320x240 in the pause menu during a 60 run asks for the save-and-quit (launch 8) as in the campaign; `menu_save_failed` then puts back `video_before`, the profile.

## DIFFICULTY (88, M1 of docs/plans/OUTPOST_MISSIONS.md, 2026-10-25; coded, host tested, not booted)

**DEPARTURE, not OpenCE** (OpenCE has no Firefight; the words are the campaign's, its difficulty code is not touched). The page row DIFFICULTY sits after ARENA (`MENU_FF_ROW_DIFF` 2; the page rows are now
FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START, HIGH SCORES, CODEX, `MENU_FF_ROWS` 8): EASY / NORMAL / HEROIC / LEGENDARY, default NORMAL, kept in the HALOFIRE flags (bits 4-6). One table of seven
steps, `ffd_steps` in `src/firefight_difficulty.h`; **step 3 is today's tuning** and every `_at` function in `firefight_waves.h` takes today's untouched path there (`tests/firefight_waves_test.c` pins it bit for bit,
waves -2..30). Free play: step = 3 + offset (EASY -1 .. LEGENDARY +2), so 2..5; a contract (M3): `ff_step_of(stars, level)` = stars + offset, 0..6. `level_firefight` reads the row once a visit
(`ff_match_level` / `ff_match_step`, serial line `FIREFIGHT DIFFICULTY ...`), `ff_dir_set_step` after `ff_dir_init`. An OUTPOST contract run (`ff.mission >= 0`) plays step 3 and records NORMAL until M3
gives it `ff_step_of(stars, level)`, so the row cannot move a contract's SUPPLY, EARNED or clear before the MISSIONS page explains it. What a step moves: units a wave (`ff_wave_units_at`, rounded, at least 1),
the composer's plan (`ffm_compose_at` in `firefight_spawn`: the same count, the kinds, weapons and early-wave rule of `ff_kind_wave_at` = wave + the step's reach shift clamped to 1..10, and the threat budget
`ff_budget_at` = `ffm_budget(wave)` x the step's units, so the extra units are the wave's mix and not all grunts; the hash and the plan's cache key stay the real wave), the burst gap (`ff_wave_interval_at`), the
damage share (`ff_wave_damage_scale_at`: the step's points added, in [0.25, 1.0], so HEROIC / LEGENDARY add nothing from wave 9), the director's fallback reach (`ff_roster_reach_at`, the same shifted wave),
the live cap (`ff_dir_live_cap`: a MAYHEM wave keeps the larger of its own 16 and the step's), the enemies' body and shield (`firefight_difficulty_shape`, after MAYHEM's shape, also on a Ghost's driver; owed per
row in `ff.row_diff` and paid by `firefight_difficulty_owed` on the first tick the unit is resident, since above 12 alive a new unit can wait for an actor slot; KNOWN difference as for the shape: a unit made
again from its row after a suspension has the variant's health) and the score (`ff_step_score`, once per wave in `firefight_wave_end` and in `ff_open_wave_score`). `tests/firefight_mix_test.c` pins step 3's
plans byte for byte and that HEROIC's wave 5 can bring stealth elites and the threat of waves 7-10 rises with the step.
The armour tier, the base and affinity never change the step. MAYHEM's 12 extra units are not scaled.

## Third person (`FIREFIGHT_THIRD_PERSON`, level.c)

`chase_camera_frame`: in FIREFIGHT on foot the view is `FF_CAM_BACK` 1.5 wu behind the eye and `FF_CAM_UP` 0.3 wu above it along the aim, `coll_trace` (radius 0.12, the arena's hook and
props) pulls it in (fraction x 0.92); `render` already swaps `chase_view_pos` in for the frame, so aiming and shots stay on the eye (the crosshair is where they go, parallel to the view).
`firefight_player_body` (end of `sync_actor_models`): a placement of `player_body` (the cyborg, loaded with the campaign) at the feet facing the aim, `m->move` while he moved this tick,
`m->idle` otherwise. The first person hands are not drawn in this view. ASSET FINDING: the player body graph is baked lean on every map but a10 (`convert_anims.py body_keep`, `locomotion` off):
it keeps the stance idles, seat, damage and cryo clips and NOT the move clips, so `m->move` is -1 and the Chief slides in his idle pose. Walking needs the host's anims.pak baked with
`--body-trim-safe` (locomotion on) or `--no-body-trim`; that also feeds the campaign on that map (its RAM floor: the lean graph is 349 KB on d40, the whole one about 778 KB), so the choice is
the lead's. The code takes the move clip the moment the graph has it. The sniper's zoom overlay is off in third person (`chase_view_on` disables it). Boot pending.

## TERMINUS (the second arena; pieces T1 to T4)

`ff_arenas[]` in `firefight.h` is the one table of an arena: barrier radius, weapon ring and spawn circle radii, the prop mix and tint (unused since P70: the props are the host's models), floor / rim / barrier tints,
`gravity_scale` and `mayhem`. PURGATORY is row 0 (everything as before); TERMINUS row 1: R 14, ring 4, spawn 11 (the same share of distance from the player), mix 55 / 120 / 200 (more pillars and walls),
tint 0.55, floor slate 0.22 / 0.26 / 0.34 to near black, barrier 1.0 / 0.35 / 0.45. `ff_world_t.arena` points at the row (NULL reads as PURGATORY, so a zeroed world and the old tests are unchanged). The menu's
ARENA row (`menu_t.ff_arena`) and `level_firefight(..., side, arena, record)` carry it; the high score entry keeps it in the high nibble of `side` (old entries read PURGATORY).
Same cost as PURGATORY: 72 floor + 32 barrier triangles, fewer props (about 17 against 31). T3 wave 10 MAYHEM and T4 the music follow (plan c5_terminus_plan.md). DEPARTURE, not OpenCE.

### Half gravity (T2)
OpenCE has ONE gravity, `global_gravity = 0.0035651792` wu/tick^2 (`physics/physics.c:287`), read by the biped mover and `bipeds.c:1752`, items (`items.c:627`), projectiles times the tag's `air_gravity_scale` (`projectiles.c:875, 1863, 1911`),
point physics for particles (`point_physics.c:162`) and vehicles times `gravity_scale` (`physics.c:784, 1680`); nothing changes it at run time. The port keeps the constant as the default of five file-static scales (1.0) and an
arena sets them all from `ff_arena_t.gravity_scale` (`firefight_gravity` in level.c, back to 1.0 on the way out): `bipmove_set_gravity_scale` (`BIPMOVE_G`, the mover for the player and every actor, jump, fall and landing),
`gameplay_set_gravity_scale` (`grav_per_tick2` of projectiles and grenades, three places), `fx_set_gravity_scale` (the particle integrator: casings, sparks, debris, dust), `vehicle_set_gravity_scale` (`VEHICLE_G`: weight, the
suspension spring and a wreck's fall together), and the fallback mover's 3.2 in `level.c`. Tests: `bipmove_test.c` (a 0.8 wu fall lands sqrt(2) times later and slower at 0.5, 1.0 again gives the old tick; a bad scale reads 1.0),
`fx_test.c` (a particle gains half the fall speed), every other host test unchanged at the default. A jump of 1.4 wu/s peaks at v^2/2g: 0.31 wu at g 3.2, 0.61 wu at 1.6, in the air 0.87 s against 1.75 s.

### Wave 10 MAYHEM (T3; `firefight_waves.h`, level.c `firefight_spawn` / `firefight_mayhem_shape`)
`ff_arena_t.mayhem` (TERMINUS) turns every wave from 10 on into MAYHEM (`ff_dir_is_mayhem`): `FF_MAYHEM_EXTRA_UNITS` 12 more units (36 -> 48), the spawn interval x `FF_MAYHEM_INTERVAL_K` 0.5, bursts of `FF_MAYHEM_BURST` 3, the live cap
`FF_MAYHEM_LIVE_CAP` 16 (ONE constant; 12 in every other wave and in PURGATORY). Each order carries a wish from a hash (`ff_mayhem_wish`: 22 % giant, 15 % carrier, 20 % big, 20 % small, 23 % ordinary). level.c makes it real within caps:
a GIANT is the side's weakest unit (an infection form on the Flood, a minor grunt on the Covenant) at placement scale 5.0 (infection) or 2.4, hit pill and autoaim width x the same, health and maximum x4, walking at 0.35 of its kind's speed
(`gameplay_set_speed_scale`: a per-slot table in gameplay.c, no change to `gameplay_actor_t` or the saves); at most `FF_GIANTS_MAX` 4 alive. A CARRIER wish takes the Flood carrier row (`FF_CARRIERS_MAX` 4 alive; none on the Covenant), BIG
is x1.3 and SMALL x0.7 (health with size). A wish over its cap is an ordinary unit. The placement scale is drawn by `sync_actor_models` (and the corpse keeps it); the posed body hit test follows the placement's matrix. The callout MAYHEM! and the
HUD line "WAVE 10  MAYHEM" mark it; scoring is unchanged. Host test: wave 10 makes 48 units in 6 s against 36 in 13.6 s in PURGATORY, a player who kills nothing reaches 16 alive and never more, the earlier waves keep 12.
Cost (estimate, nothing measured): at most 16 actors (the campaign runs up to 32 resident), at most 4 giants (one placement each, about the triangle count of an infection form x1; scale costs fill rate, not triangles) and 4 carriers (24 runtime rows for their forms,
the campaign rule); no new VRAM; the actor AI/physics cost grows by 4 of 16 live units over PURGATORY's 12. KNOWN LIMITS: a giant's walk clip plays at the normal rate while it moves at 0.35 (it skates), its footstep sounds and shadow follow the
placement scale unchecked, and the mover still uses the kind's pill (a giant can clip into a prop by its extra size). Boot-check all of these.

### Music (T4; `firefight_music` in level.c, table in `discography.h`)
2026-10-27 (her ruling): `discog_fight_tag(side, terminus, wave)`: COVENANT "HOLD THE DOOR", FLOOD "THE WELD GIVES WAY", QUARANTINE the two in turn (one gapless playlist row, no copy), on every arena, free play, contracts (the contract's side) and the SHOOTING RANGE alike; TERMINUS "No God Amongst Men" from wave 8 (endless keeps it). Svet Sinteze and AnniH8tion are gone. The songs live ONCE per disc in `/cd/ffmusic` (`tools/assets/outpost_music.py`: mono 32000 Hz ADPCM, `dialogue_init("/cd/ffmusic")` first, the map's own index if it is missing), and their loop rows are gapless (`dialogue.c` LOOP_GAPLESS / LOOP_PLAYLIST: the fill reads the next pass into the running stream, no stop and no restart). A wave start asks again and the same song is never restarted. Until then: played with `dialogue_music_start` (the campaign music path: AICA ADPCM loops of the host
map's music pak with the fixed tags 0xDC00000x; the title stream of `audio.c` cannot coexist with it). A change is `dialogue_music_stop` then `dialogue_music_start` at `FF_EV_WAVE_START` (a cut: that path has no fade) and only when the wanted song changes. A pak without the arena copies
(`DIALOGUE_MISSING`) falls back to the host map's own looping music, or silence; the serial line `FIREFIGHT music: wave N, wanted tag ..., the arena copy | the host map's loop | silence` says which. Boot-check with the discs that carry 83's loops.

### Ammo (user 2026-10-25, after the first boot: "ammo was really scarce")
`firefight_pickup_amount` (level.c, used by `populate_pickups` only in FIREFIGHT): a weapon pickup's reserve = the weapon's `rounds_total_maximum` (weapons.bin magazine row [loaded max, initial, total max]: pistol 12/60/120, AR 60/240/600, shotgun 12/24/60, rocket 2/4/8, needler 20/80/80; batteries 0), an ammo
box = half of the total max (the tag's box amount if larger): pistol 60, AR 300, shotgun 30, rocket 4, needler 40 (the campaign's: AR box 240, weapon 180). `firefight_ring_rows` adds an OUTER ring (`FF_RING_OUTER` 8 slots, 1.6 wu further out, a half step round) of the host pak's ammo-box models for each gun on the
inner ring that has a magazine; the ring refill each wave (`firefight_rearm_ring`) puts them out again. Drops (`combat_event`): `loaded` = the full magazine, `reserve` = half the total maximum, a battery fresh (age 0). Loadout: pistol topped to 12 + 108 and the assault rifle given at 60 + 540. The ring now has 20 slots
(`FF_RING_ITEMS`), props keep clear of all of them. DEPARTURE, not OpenCE.

### The floor texture (user 2026-10-25, "the floor must not be white")
`load_assets_firefight` looks the host's floor bitmap up BY NAME in its bitmaps.pak (`wanted[]`: d40 "levels\d40\bitmaps\lt steel" (128x128), then "d40_terrain"; b30 "levels\b30\bitmaps\metal plate floor" (256x256), then "metal flat generic"), uploads it once (`texture_for`) and compiles
an opaque textured header with no culling (`ff_floor_header`). `firefight_draw` draws the floor fan with it, uv = world x, y / `FF_FLOOR_TILE` 3 wu (the clipper interpolates uv in view space, so the repeat is perspective correct), the vertex colour the arena's floor tint
(PURGATORY white = the picture as it is, TERMINUS slate multiplies it dark). The pak entry is the converter's own (VQ / 16 bit with mips, `pvr_format`); VRAM: 128x128 about 43 KB, 256x256 about 171 KB at 16 bits with mips, taken from a pool that
has no BSP textures in it; the serial line `FIREFIGHT floor: NAME (WxH, fmt), VRAM A KB free before, B KB after` prints the real cost. The choice of picture is by name and unseen (no PC viewer for the pak here): the look is a boot check, and the list is one line per host to change. No bitmap
found or no VRAM: the flat colour of before.

### Props (P70, user 2026-10-25: "walk through props", "one type of prop", "primitives all over the place"; Halo: DCE DEPARTURE, not OpenCE)
Every prop is a real model of the host map, solid, in several kinds; there is no flat box left. Plan: `<patches>/70_props_plan.md`.
- **Kinds** (`firefight_load_prop_models`, a table per host, models by name, loaded like the held weapons are; weight = share of a cell's pick, triangles from models.json): **d40** (also disc 1's `ffmaw` copy): `h_barricade_small` 30 / 216, `h_barricade_small_visor` 14 / 252,
  `h_barricade_large` 22 / 356, `h_barricade_large_gap` 10 / 372, `h oxy tank` 14 / 335, `h computer bank` 10 / 124, `h computer bank burnt` 6 / 124, `h gun rack` 8 / 198, `c_field_generator` 4 / 1004 (heavy). **b30**: `c_storage` 22 / 208,
  `tree_leafy_fallentrunk_short` 12 / 96, `fallentrunk` 8 / 104, `tree_leafy_stump` 10 / 104, `stump_crouch` 10 / 120, `boulder` 14 / 31, `boulder_crouch` 10 / 84, `boulder_doublewide` 8 / 98, `c_uplink` 4 / 993 (heavy), `c_field_generator` 3 / 1004 (heavy).
  A model that is not in the pak, has no collision tag in the map's `campaign/objcoll.pak` (`objcoll_find_model`) or is bigger than 3.2 wu is left out with a serial line (`FIREFIGHT prop: ...`); a host with no kind has no props (nothing draws as a primitive). Up to `FF_KINDS_MAX` 16 kinds.
- **Wrecks removed** (her 2nd playtest, item 9: "can walk through the flipped over warthogs and other vehicles. Dont use those as cover. Too many polygons"): the Warthog and Ghost wreck kinds of P70b tier 1 are out of every host table; no vehicle model is a prop. The loader keeps the generic `ff_kind_row_t.wreck` / `roll` / `ff_kind_t.box_only` path (host-tested, unused: no row sets it).
- **Unstick, b2 rewrite** (her report 2026-10-26: stuck between props; the old `ff_unstick` stopped at the FIRST overlapping prop and level.c added its push with no sweep: out of A into B, out of B into A): `ff_unstick` now looks at EVERY live prop that holds the body (`ff_prop_holds`) and takes the SHORTEST of a fixed set of ways out (every face normal of those props, both ways, and 16 compass directions) to a point no prop holds (`ff_free_along` passes through props in a row) that stays inside the barrier; its length drops by the step every tick, so the body never turns back (`tests/firefight_props_live_test.c`: 1,542 bodies inside two overlapping props, every one out in at most 6 ticks, none turned back; a body in a 0.3 wu slot between two props leaves along the slot). OpenCE's put-out is `units/bipeds.c biped_fix_position` (a fixed table of offsets, the first free of every collision; `game/players.c` 2074-2124 places a player with it). `firefight_unstick` sweeps the move against the floor, the barrier and the level (`coll_trace_body_height` / `coll_trace_body` with `ff_world.skip_props`) and is skipped while the OpenCE mover runs (`amove_on()`, a BSP arena's .dcm: `physics/collisions.c collision_move_pill` meets the props' CE tags and pushes the pill out itself). VERBOSE: the PROPS row counts the moves (`unstick N`), and 10 ticks in a row print `FF UNSTICK player N ticks at (...) swept F, inside: P<i> kind <k> (x y) floor z`; the flat arenas' fallback mover now feeds `stuck_watch_player` too (`STUCK player ...`, with an `FF<i>` line per prop within 2.5 wu).
- **Unstick** (her 2nd playtest, addendum 3 D: stuck in a prop): a body already inside a live prop's grown box uses ONE way out for both spheres (nearest side face for any height under the prop's top, the top above it; `ff_prop_trace`), with a tolerance for the float noise of a clipped move (the old 1e-7 rejected a sliding move by 5e-7 and trapped the body: `tests/firefight_test.c` reproduces it with the 972 start spots), and `firefight_unstick` (level.c, once a tick from `firefight_tick`) walks the player and every walking actor out with `ff_unstick` at 0.12 wu a tick: a prop that becomes live under a body, or a spawn inside one, frees the body in at most 7 ticks (tested over 4 shapes x 3 yaws x 81 spots, every one). Halo: DCE DEPARTURE, not OpenCE (OpenCE's mover pushes a pill out of solid itself).
- **Cover flag** (item 20, with 69): the loader sets `ff_kind_t.cover` from the model (`ff_kind_is_cover`: at most `FF_COVER_TRIS` 380 triangles, 0.5 to 1.3 wu high, not heavy, not a vehicle): the barricades, crates, stumps, small boulders. 69's cover posts (`ff_cover_place`) use only these kinds.
- **Placement** (`ff_cell_prop`, `ff_props_place`, `firefight.h`): the cell hash of the seed picks a kind by weight (about 39 % of the cells) and a free yaw; the whole arena is placed once at load, row by row, a later prop that would overlap an earlier one (circles of the turned footprints) or a third heavy one
  (`FF_HEAVY_MAX` 2) is dropped, and none stands within `FF_CLEAR_R` of the start, `FF_RING_CLEAR` of a ring item, or with its footprint past the barrier less a metre. Measured over 300 seeds with the d40 kinds: PURGATORY 31 props on average (most 41), TERMINUS 17 (most 25); `tests/firefight_test.c`.
- **All props live** (b2 fix, her report 2026-10-26 on v0.3.8 Build 2: "props pop in"): there is no live set any more. `ff_props_update` turns every placed prop on at the first frame and nothing ever goes off, so a prop is drawn and solid for the whole run, and solid exactly when it is drawn. The old live set (nearest first inside `FF_LIVE_TRIS` 3000 near-mesh triangles and `FF_PROPS_MAX` 28 placements, re-chosen every 1 wu of camera travel) was the pop-in: in third person the orbiting camera moved the edge of the set. The cost is held at placement instead: `ff_props_place` keeps the arena's DRAWN triangles (`ff_kind_t.tris` = the tier an arena draws, measured at load by `level.c ff_drawn_shape` from the loaded blob: `models_a.pak`'s <= 100 triangle cut for the organic props, the far geometry of the region's first permutation otherwise) under `FF_PROP_TRIS` 4500: the cover posts take at most `FF_COVER_TRIS_SHARE` 60 % (a post that would pass it is left out whole; the posts are visited in bit reversed order, so the ones left out are spread round the ring), then the scatter is placed and, while the sum is over, the scatter prop with the highest thinning hash goes (spread over the arena, never the last rows). `level.c` adds `FF_PROPS_ALL` 128 placement slots in a run (all props are placements every frame). Measured over 300 seeds per row with the real kinds (`tests/firefight_props_live_test.c`): b30 PURGATORY 30.8 props on average (most 42), c40 PURGATORY 37.3 (most 49), never over 4500 drawn triangles; worst before (all props drawn at the HEAD placement): 8,570 (b30 PURGATORY), 14,674 (b30 KESTREL YARD), 11,056 (c40 KESTREL YARD). What is left: a prop is skipped for a frame only when the whole vertex list is full (`verts_left <= 60`, VERBOSE PROPS `list`); the props are appended after the actors, so they are the first to go then. **Pop-in, second pass** (her report 2026-10-27 on b4: "the canisters and props and everything still POP IN"): the ring's pickups (kinds 3 / 4: weapons, ammo, health) were neither props nor on a fade: cut hard at `MODEL_FAR` (40 wu here) and, worse, dropped whenever the props had spent the list's object share (`OBJECT_VERTEX_BUDGET`, nearest first), so they appeared as the player came near and they sorted before the props. Now `level.c object_reach_rule` gives them `FF_PROP_REACH` like the props, and every `ff_lowest_tier` placement (props, pickups, vehicles the player is not aboard) is dropped only when the list is truly full; a BSP arena's prop whose origin is outside every leaf no longer takes the 20 wu `MODEL_FAR * 0.5` cut. Not reproducible without a boot: whether the share was really spent on the playtest arenas (VERBOSE PROPS `none` counts prop drops only).
- **Body gap** (b2: "stuck in props"): no two props stand closer than `FF_PROP_GAP` (2 x `FF_BODY_R` 0.2 + 0.1 = 0.5 wu, the separating axis test of the turned boxes, `ff_prop_gap`), and a footprint's corner stays that far off the barrier: a gap is wide enough for a body or there is none, so a body can never stand inside two props' grown shapes at once. The props of one cover post TOUCH (`FF_COVER_GAP` 0: one wall; the old 0.12 wu slot was narrower than a body and the two grown boxes overlapped in it); a post with a missing prop keeps the body's gap between the ones left (`ff_post_clashes`).
- **Collision**: a *body* (radius 0.1 wu or more: the player, the actors, grenades, vehicles, the camera) meets the prop's OCTAGON turned by its yaw (b2: `ff_kind_shape`, `ff_oct_sweep`, `ff_prop_trace`: the drawn mesh's extent from the bind box centre along 0, 45, .. 315 degrees, measured at load by `ff_drawn_shape`, each of the 4 slabs grown by the body radius only; heights from the prop's own floor `ff_prop_t.fz`, set at placement, so a BSP arena's floor of -0.57, 2.4, 22.3 or -8.5 wu is no longer read as z 0; a body that touches a face and moves into it is stopped at once, one already inside may only move out). The old shape was the bind box grown by 0.2 with sharp corners: a round rock was a square wall whose invisible corners stood up to 0.33 wu out on the diagonal; the octagon's grown corner stands at most 8 % of the grown radius out (0.064 wu for a 1.2 wu rock, tested). A kind with no measured octagon (host tests) uses its box's, which is the box itself with the grown corners rounded at 45 degrees; a *ray* (a bullet, a sight line, radius under 0.1)
  meets the OpenCE collision tag of the model through `objcoll_trace` (physics/collision_models.c, the tags the campaign's placed scenery uses; the barricade with a gap lets a bullet through its gap). The tags are instances of `objcoll.c` added once at load (`firefight_props_collide`, hidden until live, shown by `firefight_props_sync`) at the exact transform of the drawn model
  (`firefight_prop_transform`), so mesh, box and tag coincide by construction. DEPARTURE: OpenCE's body mover (`collision_move_pill` with the tag's features, the campaign's mover when a BSP's .dcm is loaded) is not available in this BSP-less arena; the fallback mover (`coll_slide_height`) creeps through a CE tag it has stopped a hair inside of, measured
  by `tests/firefight_props_collide_test.c` on the real `objcoll.pak` of d40 and b30 (792 head-on walks, 16 directions x 3 yaws x 19 tags): with the tags as the body's collision 40 walks (5 %, the big barricades, stumps and boulders 10 %) went on into the middle of the prop; with the boxes none (0). Once an arena is a real BSP (69's plan) the OpenCE mover reads the tags exactly and the boxes are only the other traces' shape.
- **Why she walked through**: the old analytic boxes pass the same harness (0 of 64 head-on walks per shape through the real mover) and a 4,800-walk sweep with the live set reshuffling (2 of 4,556 ended inside a prop, at a corner), so the cause was not reproduced on the player's own move; what the new code changes for certain: the box is the model's (no primitive/mesh swap, one transform
  for mesh, box and tag), a touching body is stopped instead of let in (`ff_ray_box`'s `t0 <= 0` was a miss), and the harness above is a regression test (`tests/test_firefight_props.py`). Boot-check: walk into every kind from every side, jump onto a barricade, shoot through the gap barricade, and watch for a prop appearing or vanishing near you.
- **Cost**: disc: `campaign/objcoll.pak` 18,896 B + `objfeat.pak` 16,660 B staged into `ffmaw` (disc 1's Maw copy, `FIREFIGHT_HOST_FILES`); d40 on disc 2 and b30 already carry both (b30 36,544 + 19,520 B). RAM: the pak (19 / 37 KB) and about 30 instances of 100 B; the `objfeat.pak` is not loaded here (the OpenCE mover's features, for 69's BSP). VRAM: one set of textures per kind (barricades share their bitmaps; the oxy tank, banks and rack have their own);
  the serial line prints each kind. Triangles: at most about 3,000 + the protected ones (was up to 4,272).

## BSP arenas (69 ARENA, 2026-10-25, her first playtest: "I still see primitives all over the place ... Build a world with bridges and ramps"; Halo: DCE DEPARTURE, not OpenCE; behind `FIREFIGHT_BSP_ARENA`, default 0, boot pending)

**What it is.** An arena can be a piece of a real level instead of the analytic plane: the host map's BSP, loaded by the campaign's own `load_assets`. That brings:
- the renderer's lightmaps and PVS;
- the level's collision;
- the `.dcm` mover and the light grid.

Its floor, ramps, decks and walls are the level's own meshes. The analytic world (`firefight.h`) keeps two jobs:
- the barrier, round the arena's centre;
- the props, round that centre on the level's floor.

`coll_trace` sweeps the BSP first and then `firefight_extra_trace` (collision.c), so every caller sees all three.

**Where.** The census (`tools/assets/arena_census.py`; `<patches>/69_arena_census.md`) picked one outdoor spot per host that the Warthog can use:

| Arena | Map / BSP | Spot | Centre (x, y) | Radius |
|---|---|---|---|---|
| PURGATORY | b30a | the landing beach under the Forerunner pylons | (-61.75, -13.75) | 22 |
| TERMINUS | b30a | the plateau with its structure and slopes | (28.75, -15.75) | 22 |
| PURGATORY | c40_a | the canyon | (46.84, -42.34) | 22 |
| TERMINUS | c40_a | the snow bowl | (162.84, -114.84) | 22 |

d40 has no outdoor ground: its BSPs are ship interiors, the escape lane and a backdrop.

**The bake.** `tools/assets/arena_bake.py` writes `src/firefight_arenas.h` (`ff_bsp_arena_t`, one row per host map and arena). It finds every spot against the level's collision tree (`bsp/<name>.dcc`, collision.c's point test). A spot must:
- be standable: a floor within 3 wu, flat to 0.3 wu over 0.8 wu, body room 0.75 wu high and 0.4 wu round;
- be inside radius − 1.5;
- be joined to the start on foot: 1 wu cells, steps of 0.6 wu, two floors per cell, so a deck reached by a ramp counts.

It picks:
- 4 starts nearest the centre, facing the most open way;
- the 20 ring spots nearest `ff_ring_pos`'s places round the start;
- 24 spawn spots at least 10 wu from the start, out of its sight where there are enough, spread by farthest point;
- 6 vehicle spots and 12 drive positions on open, gentle ground (9c's FFVEH reads them next).

`tests/test_firefight_arena.py` checks that the header is current against the staged BSPs.

**The run (level.c).**
- `firefight_bsp_arena_find` takes the row for the host map and arena, only when the disc has the BSP.
- The player starts on `starts[0]`; the bots on starts 1-3; the ring rows on the ring spots.
- `load_assets` takes the level path:
  - `firefight_bsp_arena_before_models`: analytic off, the arena's headers, `vehicles.bin`, objcoll + objfeat;
  - `firefight_bsp_arena_after_models`: the props' instances, the arena's hook.
- The director's circle point becomes the nearest baked spawn spot 10 wu from the player (`firefight_bsp_spawn_spot`), standing on that spot's floor.
- `ff_world.ground` is a point trace down the BSP alone (`firefight_bsp_ground`). The props stand on it, and a prop needs a walkable floor (normal z ≥ 0.8) flat to 0.35 wu under its footprint.
- No floor disc. The barrier is drawn as a band from 3 wu under the eye to 3 wu over it, because the ground rises and falls.

**Not yet:**
- The vehicles: FFVEH places round the origin, so `firefight_vehicle_spawn` makes none on a BSP arena until 9c switches it to the baked spots.
- The level's own scenery placements (`.pl` rocks and trees): A1b.
- The units' nav on the BSP (`ai_nav_path`): A2.
- The disc-1 Flood copy: ffc40.
- The FIREFIGHT RAM rows: A4.

The plane stays the default until a boot proves that this path loads and that the player can walk and shoot while the waves spawn.

### The arena model and the contract pieces (OUTPOST M2, 2026-10-25; Halo: DCE DEPARTURE)
Her words: "Keep rooms. let there be multiple rooms for some maps. Arena can be a variety of sizes. Arena is mostly useful for open maps where we want to contain players. If a map is really small already, no need to contain." For INDEX VAULT: "Fall = death, like the campaign". The plan is `docs/plans/OUTPOST_MISSIONS.md` section 12.

Each row of `firefight_arenas.h` is now an arena model:

| Field | What it does | The free-play four |
|---|---|---|
| `barrier` | 1: the barrier stands on `radius` (open ground). 0: no barrier, no barrier band drawn; the rooms' walls contain the fight, and `radius` is only the reach of the play area | 1 |
| floor source (bake only) | `raster`: the render census' floors, as before. `coll`: the collision BSP's own floors, followed cell to cell (b30b, c40_a3, d20_control, d40e) | raster |
| play area (bake only) | barrier on + raster: the largest joined piece in the circle, as before. Otherwise a flood fill from the start, nearest cells first, through doors and halls, at most 700 cells, within the reach (26 or 30 wu, barrier off) or the circle (barrier on). A barrier-off piece must be closed in by walls: the bake fails when joined floor goes on past the reach or the budget (its open frontier must be 0) | as before |
| `near_dm` | the spawn minimum (decimetres). `level.c firefight_spawn_spot` scales `ffsp_pick` by `near_dm / 100` (before, a BSP arena always used 10 wu) | 100: scale exactly 1 |
| ring (bake only) | 5 x near / 10 wu, at least 2, shrunk in 0.5 wu steps while a spot lands more than 1.5 wu from its place; every ring spot is an area cell | 5 wu, as before |
| `up_dm` | where `firefight_bsp_ground` starts its down trace: over the centre's floor (barrier on), or over the nearest baked spot's floor (barrier off, `ff_ground_ref`), so a room's roof is not its floor. A new rooms piece's lift (0.8 to 3 wu) is the one that lands on the most cells' own floor; the bake fails under 90 % (ENGINE ROOM: 85 %, see below) | 250: 25 wu |
| `nogo` | the level's kill volumes in the area and the no-go cells over them (`src/firefight_nogo.h`), NULL none | NULL |
| `contract`, `pick` | the OUTPOST MISSIONS contract; `FF_PICK_CONTRACT` (255): no ARENA row | 9, 10, 20, 21; picks 2..5 |

The four free-play rows re-bake to the same numbers (every float of the four is unchanged); their new fields reproduce today.

**The 19 contract pieces.** Baked at the section 12 spots (22 and 26 moved, 24 widened by the verify pass). They are contract-only and NOT resident: they are files (`tools/assets/outpost_arenas/<map>.bin`, staged as `<map>/arenas.bin`, `src/firefight_arena_file.h`), read one at a time into a heap block on a run's entry and freed at its exit (`level_firefight_contract_arena` / `level_firefight_contract_free`), so the ARENA row and free play do not change and RAM holds nothing of them between runs. M3 hosts them. Eight are rooms (barrier off, closed in by their walls): MESS HALL, LIFEBOAT BAY, SHUTTLE BAY, SECURITY CENTRE, THE GENERATOR, SHUTTLE BAY FLOODED, THE CONTROL DECK, ENGINE ROOM. THE STACKS and INDEX VAULT are flood-filled like rooms, but their floor runs on past the reach (the library floor to 44 wu, the Index ledge ring past 60 wu), so the barrier stands on a 27.5 wu circle. The other nine keep the barrier on the old circle. The bake prints each piece's spawn minimum, ring, floor trace and kill volumes.

**Rooms at run time.**
- No barrier: `ff_barrier_trace` returns 1, and the draw shows no band.
- The props and cover posts of a rooms piece stand only within 3 wu (`FF_ROOM_PROP_WU`) of a baked spot (`ff_bsp_near_spot`). This keeps them in the play area, not in the next room or behind a wall inside the reach circle.
- The spawns, the hunt and the spawn rotation already work on the baked spots, not on a circle. Only the plane uses the director's circle.
- A piece with no Warthog ground has no vehicle spot, so no vehicle spawns. A piece with a kill volume (INDEX VAULT) gets no vehicle or drive spot either: the vehicle code has no no-go test.
- ENGINE ROOM (29 deck cells): its floor trace lands on the cell's own floor for 86 % of the cells. On the rest it lands on another real floor of the room (a deck top over the cell, or the floor under a deck), so a prop or a downed body's glow there can sit one deck off. Accepted for M2 (`share_min` 0.85 in its row); a per-cell layer mask would cost RAM.

**Sealed doorways (SEALS, her request 2026-10-27: "Since areas are removed from the map BSP add the bolthead sealed doors or the simple energy shield style perimeter the open area waves have to block the door off. The door itself would probably be easier to use but it has more polygons than the arena shield wall."; Halo: DCE DEPARTURE, no OpenCE counterpart).** A run keeps the level's scenery but none of its machines (`firefight_bsp_scenery`), and the machines' doors are not in the collision BSP, so every doorway out of a piece was an open hole into the rest of the level (the bake's 1 wu cells step through a 1.2 wu doorway only when a cell centre lands in it, so the flood missed most of them). `arena_bake.py find_seals` puts a sealer on every render portal with an area cluster on one side only (the cluster of an area cell by the collision leaf, `.dcv` DCLF) that is upright, door sized (at most 5 x 5.5 wu), inside the barrier, has area floor within 12 wu whose height its sill is a jump (1.6 wu) over or a step (1 wu) under, and is crossed by no step between two area cells. A sealer (`firefight.h ff_seal_t`, 32 bytes) is the portal's rectangle plus 0.05 wu:
- solid both ways in `ff_barrier_trace` (`ff_seal_trace`): bodies, bullets, grenades, sight lines, the spawn lanes' sweep, the vehicles, the OpenCE mover's walk, everything the barrier stops;
- shut for the units' routes (`ai_portal_blocked`: the cluster A* goes round it, through it only when nothing else is left);
- drawn as the barrier's glow (its header and tint, 2 triangles, 4 vertices a doorway), only within 24 wu of the eye and not behind it, never fainter than 30 % (the barrier's own fade nearer).
A row's `doors` (portal indices) asks for the level's own closed door instead (the `.pl` machine row on that portal, kept by `firefight_bsp_scenery`, drawn in its bind pose; the same solid rectangle, no glow): at most 2 a piece, 650 triangles each. None is asked for today; the bake prints which door stands on each sealed portal (MESS HALL: door blast closed 424 triangles on portal 5, door blast 1008 on 6 and 9, door small no glass 568 on 27-36; ENGINE ROOM: door cryo chamber 452 on 84, 86, 88). 47 sealers on 10 contract pieces (LIFEBOAT BAY's and CRASH SITE's last ones are hand-placed shields, portal 32767: the dock shield and the river-pocket shield, `arena_bake.py` `docks`): MESS HALL 9, LIFEBOAT BAY 8, CRASH SITE 1, THE CLIFFSIDE 2, SHUTTLE BAY 4, SECURITY CENTRE 4, THE GENERATOR 4, SHUTTLE BAY FLOODED 4, THE CONTROL DECK 2, ENGINE ROOM 9. The free-play four have none (their portals are open ground past or under the barrier) and the Halo 2 war games are not sealed (`seal=False`: whole maps, nothing cut away). In the files the record's last header byte (padding before) is the sealer count and the sealers follow the kill volume; `ffaf_piece_t` grows by 768 bytes (about 6.2 KB).

**Falls (INDEX VAULT).** The campaign kills a fall in two ways (OpenCE):
- `units/bipeds.c biped_falling_damage`: the port's `actor_fall_kills` already does this, unchanged.
- The level's script: c20 `fall_killerz` tests `fall_killer1..5` and runs `damage_object` on the player.

A FIREFIGHT run has no level script. So the bake takes the kill volumes of every small script that only tests players in volumes and damages them, and `level.c firefight_kill_volumes` kills the player in one (the open box of `campaign_contains`). No wall is added. The bots keep off the shaft: the no-go cells are the cells over a volume with open air down into it (the holes, 844 cells in INDEX VAULT), grown by one cell for the lip (1039 cells). Both layers are baked, 191 bytes each. Several checks use them:
- `ffa_find_cover` and the tactics' ADVANCE, STRAFE and RETREAT (`ffa_bot_tactics`): a blocked pick fights crouched where the bot stands.
- `ffa_frame` -> `ffa_nogo_walk` -> `ff_nogo_steer`, every tick, for every walk the actor makes: a goal (follow, route waypoint, pack, revive walk to a body) and PUSH's own chase (`gameplay.c move_actor` closing on `last_target`). A goal on the lip is pulled back to clear floor (a downed body on the lip is walked to when the line meets no hole: the revive circle is 1.4 wu). A straight line over the shaft becomes a side step: 3 wu (then 2) at the smallest turn (30 to 120 degrees) whose own line is clear, the same side as last tick, so the bot goes round the shaft's edge. Only when nothing is clear does it stand and shoot. The portal route cannot do this: inside one chamber it is a straight line.
- `ff_nogo_blocks`: a bot already on the lip may walk out over lip cells, never across a hole.
- The bake puts no start, ring spot or spawn on a no-go cell.

A body that falls into a kill volume is dead for good, not downed (`ffa_player_lost`, `ffa_bot_lost`; `ff_nogo_fell`: inside the box's xy and under its top). FIREFIGHT's downed state is the port's own, and a revive down the shaft would only send a bot in after it. A BOT that falls in stays lost. The PLAYER (M3, her ruling 2026-10-26: "a fatal fall respawns the player dead, to be revived") is put back on his last safe ground (`okz_place`, as the kill floor does) and killed there, so he is downed where a friend can revive him; with no safe ground on record, or on a no-go cell (the revive walk would follow him in), he is dead for good and the run ends as a death with no bot left does.

**Barrier fix found by the M2 walk test.** A body standing on the barrier could round the crossing root just under 0, and that step went through the barrier. CRASH SITE showed it: a 0.12 wu step out. `ff_barrier_trace` stops such a step at the wall (root 0) on the contract pieces only. The free-play four keep today's arithmetic byte for byte; giving them the same fix is the lead's call.

**RAM** (measured with `kos-cc -O2` and `sh-elf-size` / `sh-elf-nm -S` on `level.o`, HEAD 8c79b0d against the patch). The contract pieces are disc files, not rows (the design above): the resident table is the free-play rows only, 12 rows of 880 bytes = 10,560 bytes (the 4 Halo CE rows and H2b's 8 Halo 2 rows; 10,512 before, `ff_bsp_arena_t` grew from 876 to 880 bytes: the new fields sit in the old padding, and the `nogo` pointer is new). A first design held all 19 contract rows in `.rodata` (23 rows, 20,240 bytes at the time, +17,675 bytes for the whole session); it was dropped, the file reader costs about 2.1 KB of code and a run's 5.4 KB heap block (`ffaf_piece_t`, freed at its exit). INDEX VAULT's two grids and its `ff_nogo_t` (426 bytes) live in `c20.bin`. `ffa_t` grows from 832 to 848 bytes (the `nogo` pointer, and each bot's side round a shaft). `level.o` text + rodata grows by 6,543 bytes in all (777,092 -> 783,635): the arena model's runtime (steering round a kill volume, cover and unstick in rooms, the barrier-off paths) and the piece reader.

Tests: `tests/firefight_arena_test.c` (the model, the free-play four's exact values, the rooms' props, the no-go cells and kill volumes, the scaled `ffsp_pick`), `tests/firefight_allies_test.c` (a blocked advance), `tests/firefight_allies_drive_test.c` (over the real gameplay.c: the follow and a revive walk go round a shaft, never over a hole; PUSH's chase becomes a side step), the arena test's `ff_nogo_steer` walks (a round shaft; every barred pair of INDEX VAULT's baked spots), `tests/firefight_cover_test.c`, `tests/firefight_vehicles_test.c`, `tests/test_firefight_arena.py` (`ArenaModelM2`, the header is current; `DCE_ASSETS_BUILD` names another staging; `campaign_floor.firefight_arena_circles` reads the 4 free-play circles from the new row layout for the FIREFIGHT RAM rows).

### The ARENA row: flat and real-level arenas (69, her 2nd playtest addendum 3 A, after she booted the arena image and liked it)
`FIREFIGHT_BSP_ARENA` is 1 by default (Makefile and level.c). ARENA (`MENU_FF_ARENAS` 6 = `FF_PICKS`) lists PURGATORY and TERMINUS on every host, then the side's host's real-level arenas from
`firefight_arenas.h` whose BSP is on the disc (`level_firefight_arenas`, one bit each per side in `menu_t.ff_arenas`). The names are LANDFALL (b30a beach), HIGH GROUND (b30a plateau), ICEFALL (c40_a canyon)
and WHITEOUT (c40_a snow bowl); the bake carries them (`ff_bsp_arena_t.name`, `.pick`).

A real-level arena takes its base arena's rules (`ff_bsp_arena_t.arena`: the ring and spawn radii are moot, MAYHEM and the music are kept) and Halo's gravity (1.0, not TERMINUS's half).
`ff.pick` is the name the overlay and the report show, and the HIGH SCORES nibble (0 and 1 as before). A pick the host does not have falls back to PURGATORY flat, with a serial line.

### Cover posts (69, her second playtest item 20: "need more cover points"; Halo: DCE DEPARTURE)
`firefight.h ff_cover_place`, run first in `ff_props_place`, builds 8 short walls before the scatter. Each wall is 2 or 3 props of one cover kind (`ff_kind_t.cover`, set by 70's loader: at most 380 triangles, 0.5-1.3 wu high, not heavy, not a vehicle), laid along the tangent with the end props 0.35 wu further out, so a body behind the middle prop is hidden from the centre and the sides.
- Placement: walls stand at 0.45-0.75 of the radius, evenly round with a seeded turn and jitter. Each prop passes the cells' rule (`ff_prop_spot_ok`: clear of the start and the ring, inside the barrier, on a BSP arena's flat walkable floor) and the overlap rule. Placement is deterministic in the seed.
- Budget: the scatter thins from 100/256 to `FF_SCATTER_SHARE` 80/256 of the cells (70) to pay for the walls. b2: every post is drawn and solid like every prop; the posts take at most 60 % of `FF_PROP_TRIS` (whole posts, spread round the ring) and a post's props touch (`FF_COVER_GAP` 0).
- Counts, with d40's kinds over 500 seeds:

| Arena | Props | Of them cover | Most props |
|---|---|---|---|
| PURGATORY | 40.8 | 17.3 | 56 |
| TERMINUS | 28.6 | 16.9 | 39 |

- `tests/firefight_cover_test.c`: 600 worlds plus the 4 BSP arenas checked. Every middle prop of a 3-prop wall hides a body 0.6 wu behind it from the centre (3637 of 3637).

### OUTPOST arena prop profiles (70, docs/plans/OUTPOST.md 3.4; Halo: DCE DEPARTURE, FIREFIGHT only, not OpenCE)
`src/outpost_props.h`: the six new OUTPOST arenas (LANDFALL, SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT) change only the MIX of the existing prop path. No new model, no new asset, no RAM. An arena's profile is found by its name (`outpost_props_profile`, so the row order of `ff_arenas` does not matter; PURGATORY, TERMINUS and the BSP names have none and keep the FIREFIGHT mix, pinned by the same props and cover counts as before: 791 / 381 on d40's table over 20 seeds).
- A profile sets the scatter share (of 256 cells, FIREFIGHT's is 80), the number of cover posts (up to 12, FIREFIGHT's is 8), and a weight multiple (x/16) per class of kind. The class is read from the model's name at load (`outpost_prop_class`): CRATE, WALL (barricades, wide metal, gun rack), PILLAR (tall metal, oxygen tank, small metal), ROCK (boulders), NATURE (trunks, stumps, bushes, pines), TECH (computers, generators, the uplink).
- A host that has none of the profile's classes keeps its own weights (the share and the posts still apply), and the cover posts fall back to the host's weights when the profile would leave them no cover kind, so no arena is ever empty.
- Measured over 40 seeds on the three hosts' tables (props including the cover posts, FIREFIGHT mix 33 to 39): LANDFALL 22 to 25, SALT PAN 7 to 9, KESTREL YARD 54, VARGA RING 36 to 47, LOW CAIRN 32 to 39, DEAD LIGHT 31 to 37. LOW CAIRN on b30 is 74 % rocks, KESTREL YARD on d40 is 90 % barricades, VARGA RING on c40 is 56 % pillars.
- `prop_tint` in the profile is what the arena row's `prop_tint` should read (DEAD LIGHT 0.35: the props go near black with the floor and barrier). The row is 77's.
- `tests/outpost_props_test.c` + `tests/test_outpost_props.py`.

## Piece B: the waves (`src/firefight_waves.h`, host tested by `tests/firefight_waves_test.c`)

- **Director**: a pure state machine (`ff_dir_step`): told the frame's seconds, how many enemies live and where the player stands, it answers with spawn orders (roster entry,
  spot on the 14 wu circle at least 10 wu from the player, yaw facing him). 30 s (`FF_PRE_WAVE_S`) before wave 1; wave w makes 2 + 2w units (since the playtest, 77 WAVES), a burst every max(1.0, 4.25 - 0.3w) s,
  two a burst from wave 6, `FF_LIVE_CAP` 12 alive at once (the cap holds the queue, nothing is lost); a wave ends when its units are all made and all dead (`FF_CLEAR_LIVE` 0), or as a safety 150 s after it
  began (units the timer left unmade carry into the next wave); 12 s of rest after a cleared wave with the ring resupplied (`firefight_wave_end`); the player takes `ff_wave_damage_scale` of the enemies' damage
  (0.40, 0.50, 0.60, 0.70, 0.80, 0.85, 0.90, 0.95, then 1.0: `gameplay_set_player_damage_scale`); in waves 1-2 the units are not told where he is (they find him by sight); wave 10 over and the rest dead is VICTORY; ENDLESS goes on with 11 and up.
- **Roster**: the side's units from weakest to strongest, by tag NAME (`ff_roster_flood`: infection, combat forms with the guns the campaign gives them, carrier; `ff_roster_covenant`:
  grunts, jackals, elites, the Hunter last). `firefight_resolve` keeps an entry only when the host's tag index has its model and its actor variant and the model is in the host's
  models.pak (read as an index): d40 gives the Flood 17 units and the Covenant 5 (specops grunts and elites, hunter), b30 the Covenant 8 (minor grunts, jackal, minor elites, stealth
  elite, commander, hunter) and no Flood. A wave draws from a growing prefix of the roster (`ff_roster_reach`), the newest weighted most (`ff_roster_pick`; since 77_ff_wavemix the director's pick is only the fallback: `src/firefight_mix.h` composes each wave from kind tiers
(cost, first wave, cap, heavy) and weapon tiers by wave within a threat budget 8 + 6w, overriding a too strong variant weapon with one the kind's graph and the host have: `ff_mix_prepare`, `ff_row_weapon`,
`ff_mix_apply_weapons`; the burst / rate stay the variant's), so the enemies, and the
  guns they carry and drop, get stronger with the wave. A Hunter is heavy: two alive at most.
- **Units are campaign rows**: the in-memory package has 64 unit rows (`FF_SPAWN_ROWS`); every roster unit is written into some row at load so `load_models` makes its model and its gun
  resident; a spawn retargets the oldest dead row (`campaign_synth_unit`: model, variant, kind, faction, spot, alive as a CAMP_SPAWN does), clears the row's old record, body and
  drop, and `populate_actors` makes the actor: the campaign's own fight, death, ping, body and weapon drop code runs unchanged. With a carrier and an infection form in the rows
  `campaign_dynamic_enable` adds the 24 runtime rows a carrier's burst uses (`synth` leaves `groups` at the end of the storage so it can). No `ai.bin`: the units do what `gameplay.c`
  does, and each new one is told where the player is (`target`, `last_target`, as a carrier's forms are).
- **Loot** (the campaign's drop code: the variant's weapon, a share of its magazine): enemy drops are procedural pickups the state remembers in `pickup_save`, oldest first;
  `firefight_drops_trim` forgets the taken ones (a row's next unit must be able to drop) and keeps at most `FF_DROPS_MAX` 8 lying; the ring's records for taken items go at each wave
  start (`firefight_rearm_ring`), which is the health, ammo and grenade resupply. Random pickups of the plan (health / ammo by chance) are not made: a pickup spawned at run time has no model
  but a weapon card, so the ring's refill stands in for them.
- **Style and score** (`ff_wave_kill`, `ff_wave_close`, `ff_wave_score`): the user's formula, wave score = wave x kills + health at the end (0..100, the mean of the health and shield
  percents) x style x 0.14, the run the sum; style per kill: headshot 3 (the part of the killing blow), melee 2, grenade 2 (an explosion of the player's that is not a rocket: a
  HYPOTHESIS), airborne 2 (the player off the ground or the enemy's vertical speed), a weapon taken from an enemy +1 (a pickup id of an enemy drop), multikill +1 each kill after the first
  of a run within 3 s, no damage in the wave +10 (`hit_serial`); roadkill 4 stays in the table and cannot score (no vehicle here). Callouts (`HEADSHOT +3` ...) rise on the screen,
  `firefight_hud` draws the wave, the clock, the enemies, the score and the end screens.
- **The FIGHT page** (`PAGE_FIREFIGHT`): FIGHT picks FLOOD or COVENANT among `level_firefight_sides` (FLOOD needs d40: disc 2, or disc 1's ffmaw; COVENANT needs d40 or b30); START is launch 9 with the side.
- **Not done in B**: the run's record (C: the table, the VMU file `HALOFIRE`, the favourite weapon's screen: the shots per weapon are counted and printed on the serial line `RUN OVER`);
  encounter AI (cover, retreat, flanking: the units rush); carriers' forms and the Hunter's weight on the frame are unmeasured; ENDLESS waves past 10 repeat the last roster. **Boot pending.**

## How the arena is built with no new map

- `src/firefight.h` (portable, `tests/firefight_test.c`): the arena is a function. A floor plane z = 0, a barrier cylinder of `FF_RADIUS` 18 wu swept from inside, and a streamed set
  of props (P70: the host's models, section "Props"). The world is cut into `FF_CELL` 3 wu cells; a cell's prop (a kind of the host, or none) is a pure hash of (seed, cell, kinds), so a seed always
  makes the same arena and nothing is stored. All are placed once, inside a drawn triangle budget (FF_PROP_TRIS 4500), and all are drawn and solid for the whole run (b2). None within 3 wu of the start or
  1 wu of a ring item.
- `ff_trace` sweeps a sphere against that function. `collision.c coll_set_analytic(1)` makes `coll_loaded()` true and `coll_set_extra(firefight_extra_trace)` makes the function the
  whole world: with no BSP loaded `coll_trace` returns the hook's answer alone. So the player's body, the actors (`actor_move`), the projectiles, the camera rays and the pickups
  all collide with the arena through the code they already use.
- The level is hosted in `level_view` as a campaign with a package built in memory (`campaign.c campaign_synth`: one start point, 64 unit rows for the waves, one finished
  track, nothing to script). `load_assets` takes the `firefight_mode` branch (`load_assets_firefight`): ONE empty cluster spanning the world carries the host map's first sky
  (as d40_space's no-surface set does), no materials, chunks, portals, PVS, light grid or `.dcm` mover; the bitmaps pak, HUD, `weapons.bin`, models, cards and render buffers are
  the normal path. `load_models` makes the weapon ring: `.pl` rows (kind 4 weapon, kind 3 equipment) built from the host pak's index, so `populate_pickups`, the pickup residency,
  the swap prompt and the drawing are the campaign's own code.
- `firefight_draw` (render_world): the white floor disc (72 triangles), the barrier (the props are models, section "Props") and the barrier (32 translucent additive
  triangles, alpha rising to 1 at the edge) through `clip_emit`: no texture, no VRAM.
- `level_firefight` (level.c) runs one pass per run: `campaign_synth`, `campaign_begin_state`, the loadout (pistol, 2 frag), the seed, the host map's music through the
  campaign's dialogue music path, `level_view("ff", ...)`. Death (status 5) is a fresh run, not a revert. Leaving frees everything and puts the menu's map back.

## Host map per disc (`firefight_host`, one table in level.c)

One host map's tables are all there is (its models.pak, weapons.bin, tag index, sky). Census of the built paks (first person gun models): d40 has pistol, assault rifle, plasma
pistol, plasma rifle, needler, shotgun, rocket launcher, **no sniper**; b30 has pistol, assault rifle, plasma pistol, plasma rifle, needler, rocket launcher, **no shotgun, no
sniper**; c40 and d20 have all eight. Default: **disc 2 c40** (Two Betrayals' sky and music, Flood and Covenant; the lead's pick 2026-10-25, it was d40, which stays the next entry for an image
without c40), **disc 1 b30** (sky, Covenant) and the FIREFIGHT-only ffmaw (Flood). c40 census of the built data (`firefight_resolve`'s rule): Flood 17 of 17, Covenant 9 of 13 (no specops grunt with a
needler, no specops elite, no stealth elite), all eight weapons; its props are its own (storage crate, b40 metal blocks, snow boulders and pines, snow bushes, field generator), its floor b30's
"metal plate floor" that c40 carries. The ring offers a weapon only when the
host pak has both its world model and its first person model (`firefight_ring_rows`). The sniper is NOT in d40's data and the shotgun and sniper are NOT in b30's: those maps' weapon
palettes do not name them, so their `weapons.json` has no such weapon (`fp_model` None) and `weapons.bin` has no definition, no projectile, no sounds, no hands for it. Adding one to
a host is therefore a cross-map import of its tags from a map that has it (c40 or d20: sniper 243 KB, shotgun 181 KB, plus the projectile and damage tables, its sounds and the
hands graph), a new tool of the `build_gallery.py` kind, not a build list edit. `make EXTRA_CFLAGS=-DFIREFIGHT_ALL_WEAPONS=1` hosts disc 2 on d20 (Keyes) instead: all eight weapons,
the Flood and a richer Covenant, but Keyes' sky, not Two Betrayals'. Flood models exist on disc 2, and on disc 1 in the FIREFIGHT-only ffmaw copy (above).

## Budgets (numbers)

Props: about 3,000 triangles of the host's models at most (P70); floor 72 triangles; barrier 32 translucent triangles; ring 12 placements (models of the host pak, 10 to 60 triangles each);
actors 0 in A (B: 12 live, a pool of 48 records, `FF_SPAWN_ROWS` 64 here); no BSP, no light grid, no mover (about a campaign BSP's worth of RAM less); music the host's own stream.
The campaign floors (`campaign_floor.py`) do not move: nothing here changes a campaign load.

## Reused unchanged, and its OpenCE trace

Player movement, weapons, HUD, pickups, the swap rule, grenades, melee, the sound: the campaign's code, unchanged. Its OpenCE sources are the ones already cited in `level.c` and
`gameplay.c`: `players.c:4261 player_examine_nearby_item` and `:3768 player_handle_weapon_swap` (the swap offer and the hold), `players.c:1491 player_add_equipment` (what a
player starts with, here replaced: the pistol and two frag grenades, a FIREFIGHT departure), `units.c:7743` (a dropped weapon), the weapon and equipment palettes of the scenario
(`.pl` kinds 3 and 4, `convert_campaign.py OBJECT_TABLES`) for the ring. The arena, the seed, the barrier and the loadout are the departure; there is no OpenCE counterpart.

## Not done in A (open, said plainly)

Third person (written, boot pending; see below); the shield flash on touching the barrier
(only the glow today); the score record (C); the viewer's own Maw song `gallery_long.dcm` (it is the title music stream, which cannot run beside the campaign's sound;
the host map's own looping music plays instead); `ai.bin` (no encounter AI: the units do what `gameplay.c` does). Ramps (non-flat analytic ground) are not in A.
**Boot pending: the whole hosted path is compiled and host tested only.**

## Test plan

Host: `tests/firefight_test.c` (props deterministic, placement, clear zones, live set with hysteresis, floor, barrier, 36 walks never leave the barrier), `tests/firefight_props_collide_test.c` (no walk through the CE tags of d40 and b30), `tests/campaign_synth_test.c`,
`tests/menu_test.c` (the row, launch 9), `tests/test_firefight.py` (source pins). Boot checklist for A: the loading screen; the serial lines `FIREFIGHT enter`, `ring: N of 12`, `arena
built`, `seed`; the sky and the white floor; walk to the barrier (blue glow, stopped, no sinking through the floor); props solid from every side; take a weapon from the ring and fire
it; the pause menu QUIT returns to the main menu with the title music back; die and see a fresh run; nothing written to the VMU.
Piece B (`tests/firefight_waves_test.c`: the numbers of a wave, the roster reach and pick, the spawn spot, a perfect run's timeline to victory at about 258 s, a standing player's 40 s
waves and the 12 cap, ENDLESS, the cap holding the queue, her score example 176 and every style rule; `tests/campaign_synth_test.c` the unit rows and the runtime rows; `menu_test.c` the
page; `menu_draw_test.c` the page in every state). Boot checklist for B: the FIGHT page (FLOOD offered on both discs since ffmaw); the serial lines `FIREFIGHT roster ... N of M units` (the names that resolved),
`wave 1 begins at 30 s`, `wave N end (...)`, `RUN OVER`; the clock then wave 1 enemies arriving at the rim and rushing; kills dropping weapons that can be taken (and +1 style looted);
the callouts; at most 12 alive and the frame rate at wave 5 to 10 with 12 alive (the unmeasured cost); the ring full again each wave; the death screen then a fresh run; victory at wave 10
(A goes on, B leaves).

## Carnage report (2026-10-24, coded and host tested, not booted)

**What OpenCE does (read).** `source/game/game_engine.c:2671 game_engine_post_rasterize_post_game` is the multiplayer postgame screen: the hud globals tag's `carnage_report_bitmap` (`source/interface/hud_definitions.h:147`,
`ui\shell\bitmaps\postgame_carnage_report`, `port/assets/titles/titles.json`: 1024 x 512 DXT5, a panel with the title POSTGAME CARNAGE REPORT) stretched over 640 x 480 (:2710-2731); text in the hud globals'
single player font (:2696) in the colours of `get_postgame_hilite_colors` (:4112: winner 0.459 / 0.729 / 1.0, the local player's row 1 / 1 / 0, the hilite = the menus' selected colour); six tab stops 50, 125, 250, 350, 410,
500 (:2689-2694), a header row on line 7 (the strings 0x43-0x47 of `ui\multiplayer_game_text` and the game type's score name, :2778-2822), then up to 12 ranked players from line 8 (`select_players_to_display`, :2824): place
(`get_place_string` :1036), name, score, `statistics.kills[0]`, `assists[0]`, `deaths` (:2864-2904), the best of a column in the hilite colour (`postgame_statistic_get_rating`); two team rows on lines 4-5 in a team game
(:2733-2776); the prompt at y 410 fades in with `postgame_progress` (:2908-2960). `struct player_statistics` (`source/game/game.h:99-115`) also keeps kills_in_a_row, multiple_kills, shots_fired, shots_hit, suicides, seconds_online;
the first two are zeroed at a death (`game_statistics.c:132-134`) and drive the kill messages (`game_engine.c:5182-5196`). Not read: the text of the string list, the bitmap's pixels, the postgame state machine near :4860. OpenCE
has no single player report and no medals.
**What this port does (DEPARTURE).** The same idea for a run: `src/firefight_report.h` draws it with flat quads and the menus' text, no bitmap (the campaign's carnage bitmaps stay dropped; zero texture KB). Rows and counters:
README "FIREFIGHT" > CARNAGE REPORT. Counters added to level.c: headshots, melee, grenade and airborne kills, multikills and the best chain in `firefight_kill` (`ffrep_on_kill`, from the flags the director already computes);
SHOTS HIT from `GP_EVENT_ACTOR_HURT` with the player as the source (gameplay.c `emit_hurt` target[2]) plus the killing blow (HYPOTHESIS: one hit per damaged actor, so a blast through several enemies counts several: ACCURACY is
capped at 100 %); DAMAGE TAKEN from the drops of (health + shield) / 2 each tick; the rank of the run from `firefight_record_run`. Kills, the shots and the kills per weapon, the score, the wave and the time are c5's existing counters.
Flow: death -> GAME OVER for 2.5 s -> the report; VICTORY then B (FINISH) -> the run is recorded -> the report; A or B (Enter, Esc) after half a second sets `ff.leave`, `level_firefight` returns, main.c shows the FIREFIGHT page. A death no longer
starts a fresh run by itself (the campaign's death clock is skipped in FIREFIGHT: `if(!firefight_mode && death_timer_expired(...))`). Boot checks: the report after a death and after a finish, the numbers against the HUD (kills, score),
SHOTS HIT and ACCURACY plausibility with the pistol, assault rifle and shotgun, DAMAGE TAKEN after a known hit, the NEW HIGH SCORE marker, A and B both leaving to the FIREFIGHT page, the pause menu QUIT unchanged.

## Allies: the Chief bots, downed and revive (Halo: DCE DEPARTURE, not OpenCE; 2026-10-25)

OpenCE has no Firefight, no downed state and no bots. What the code does (`src/firefight_allies.h`, `firefight_allies_drive.h`, `firefight_revive.h`, hooks in level.c `firefight_allies_frame` / `firefight_tick`):
- **PLAYERS** (HALOFIRE flags, default 2 = you and REEF): 1 alone, 2 REEF (Blue), 3 adds KILN (Red), 4 adds QUILL (White). A host that cannot stand a bot in for lack of a stand-in actor or the Chief body runs with fewer, said on the serial line.
- **A bot** is a marine class actor of the last three package rows (faction human, so the campaign's own sight, aim, weapon, health and death run; b30: the armoured marine with the assault rifle, d40 and the Maw: the Flood human form
  with the assault rifle / shotgun / pistol variant). It is not drawn as that actor: `firefight_bot_bodies` places the `player_body` model (the Chief and its lean graph, as the third person player) at the actor, idle or move clip.
  Not enemies: out of the live count, the wave director, the kill ledger and the drops. Frame cost: one more actor and one more Chief per bot, not measured on hardware.
- **Follow, shoot, revive** (`ffa_frame`): a bot walks to the player when farther than the order's distance (loose 8, normal 6, tight 3, far 14 wu, from 83's chat orders), stands and shoots otherwise (GP_AI_HOLD), goes to a downed
  player when no enemy is within 4 wu of the body (or revive-first is ordered) and crouches in the circle (GP_DCROUCH_HELD). No friendly fire either way. Weapon pickup by bots is not in this version.
- **Tactics, B1** (`ffa_bot_tactics`, 2026-10-25; Halo: DCE DEPARTURE, the movement borrowed from the campaign actor: it holds a firing position for a random time and picks another, `ai/action_fight.c:84-93` firing_position_timer, `:198-260` combat_position_time bounds; a hurt one leaves for a position away from the danger, `ai/action_flee.c:124,154`; the numbers are HYPOTHESES, a bot has no actor tag): with an enemy within 30 wu and the bot within its leash of the player (the follow distance + 12 wu, COVER + 4, PUSH + 30), it walks to 10 wu from the nearest enemy (not past the leash, backs off inside 4 wu), then repeats a sidestep of 2.5 wu (until it arrives, 4 s at most, the other way each time) and a crouched stand of 1.5 to 3.5 s, shooting all the while (COVER stance only crouches in place). Hurt below 40% of health + shield with an enemy within 20 wu it falls back to 2 wu behind the player and shoots crouched until 65%. HOLD, the revive plans and a bot with no enemy near are unchanged. Cost: a few 2D vector operations per bot per tick on the nearest-enemy scan the frame already made. Not yet: cover behind props (needs the arena's prop list, B3), pickups (B4).
- **Cover and routes, B3** (`ffa_find_cover`, `ffa_route_goal`; Halo: DCE DEPARTURE; the unit that leaves cover to attack is OpenCE's `ai/action_uncover.c`, timings HYPOTHESES): the level gives the bots two callbacks (`ffa_set_env`): a line of sight (`ff_bot_los`, `coll_trace`: the BSP, props and barrier) and a route (`ffa_route_fn`: waypoints through the map's portals, set by the arena piece; none yet, the bots steer straight as before). The COVER stance walks to a spot 3 or 5 wu away, inside its leash and walkable in a straight line, that the nearest enemy cannot see (up to 32 traces, once per hide), crouches there 1.5 to 3.5 s, steps back to where it stood and shoots, and repeats. A hurt bot (below 40%) takes the same hidden spot if there is one, else falls back behind the player. With a route, the bot walks to the next waypoint, then the next, then the goal, asking the route at most every 0.5 s (or when the goal moved 2 wu); route 0 or -1 means straight at the goal. With no los callback COVER only crouches in place.
- **Packs, B4** (`ffa_bot_pickup`, Halo: DCE DEPARTURE; OpenCE actors take no packs): a bot below 75% (health + shield over their maxima) with no enemy within 15 wu walks to the nearest health pack (if its health is short) or shield pack (if its shield is) within 12 wu of it and within its leash of the player, and takes what it is missing at 0.7 wu (`gameplay_actor_take_pickup`; the pack keeps the rest, in the player's 0..100 units). The player's own pickup loop shares the packs: whoever gets there first. Ammo and weapons are not taken by bots.
- **Bodies with an alternate player body, and what they call her** (2026-10-25): SETTINGS > MASTER CHIEF replaces the cyborg model row for the whole map, so a bot wearing "the Chief's own body" (KILN) wore that mesh with no colour copy (her build 463 playtest: no coloured suits). `ff_bodies_load` now gives such a bot the map's own Halo 1 cyborg row as a model of its own (rig and graph of the player body, `alt_chief_size` held at 0 while `model_row` reads the pak), so it gets its colour copy; one more low Chief model, only with that setting on. OUTPOST FIREFIGHT has no TAG yet (no creation screen): the bots say "Spartan" where a line says "Chief" and the log names her SPARTAN (`ffc_t.spartan`, set at the run start; a TAG wins once `ffc_set_player` gives one). The one line about the real Chief (Quill's "Chief's biggest fan") and the CODEX cards (they talk about the legend) stay as written.
- **Downed**: when the player dies with a bot alive, the run goes on for 30 s (the dead camera and body stay as the downed look, the waves keep coming, the countdown shows). A friend inside the 1.4 wu circle and crouched for 5 s revives
  (progress falls back over 10 s when nobody is there): half the health and half the shield, 2 s invulnerable. The countdown is paused while a friend is crouched in the ring (her playtest 2). The 30 s run out, or nobody left standing, ends the run as a death did. A bot that dies is downed the same way (its body is not
  drawn, the circle marks the spot); the player revives it by crouching in the circle. The circle is `ffv_build`: an orange-white pulsing ring (the filled arc is the progress) and a pulsing fill, flat additive triangles in the
  barrier's list, no texture, no VRAM. Sound: OpenCE's shield recharge clip (`sound\sfx\ui\shield_charge`, hud_unit.c:435-468 -> hud_sounds.c:55) while someone revives, once louder when it is done. (The health pack makes no sound in the
  port, so there is none to reuse.)
- **Colours** (2026-10-25): REEF is Blue, KILN Red, QUILL White. The Chief's armour base map is baked once more per colour from the UNTINTED map with the same gain and saturation as the player's own olive bake
  (`convert_bitmaps.py apply_tint`; `CHIEF_BOT_COLOURS`), as copies at data indices 0xC0 + 45 .. 47 of the armour bitmap (`characters\cyborg\bitmaps\cyborg`, 23.9 KB each, the first person hands
  excluded), only on the maps FIREFIGHT hosts (`CHIEF_BOT_MAPS`: b30, d40 and ffmaw, which is a copy of d40's files, and d20). The cyborg is a step 2 change colour model (`convert_models.py CC_BITMAP_MODELS`), so its
  armour shader carries the copy flag; the player's own Chief is an actor-less placement and never picks a copy. `cc_colour_prepare` gives a bot placement (`placement_t.bot`) the copy row of its slot
  (`FF_BOT_CC_ROW0`). The copies obey the existing VRAM guard (a refused copy keeps the olive base map). **Needs a rebuild of bitmaps.pak and models.pak of b30 and d40** (`convert_bitmaps.py`, `convert_models.py`, then the stage);
  until then the bots are olive.
- **Detail** (her rules 2026-10-25): a Chief bot is always Halo's low near mesh at any OBJECT DETAIL (`model_tier_rider`); the far mesh is allowed for a bot and for an enemy only at `MODEL_TIER_FAR_MIN_WU` (12.2 wu, the
  marine's own near floor) and past it, never up close unless the game has to (a full vertex list still drops a character). Enemy biped models with a far head keep their existing near floor; any other living enemy and every bot is held
  near inside the minimum (`near_guard` in draw_models). The player's own body is not asked.
- **Not done / open**: no weapon in the bots' hands, no crouch or death pose; the vehicles. First boot checks: a Blue Chief appears 2 wu from the player and follows; it shoots; die with it alive and see DOWN 30, the circle, REEF
  walking in and crouching, the revive; a downed REEF and the CROUCH BY REEF prompt; the 30 s end; PLAYERS 1 (FIREFIGHT_BOTS 0) as before; with 3 or 4 players KILN is red and QUILL white.

## Bullets (53, 2026-10-25, her first playtest: "make bullet sizes bigger so they are easier to see"; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only** (`firefight_mode`; the campaign draws every bullet as before). OpenCE draws a projectile through its own model, light and contrail at the object's size (`items/projectiles.c`, `objects/object_lights.c`, `effects/contrails.c`) and has no mode that enlarges them. On the Dreamcast's 640x480 picture at the arena's 10 to 30 wu fights a plasma bolt (0.028 wu wide), a needle (0.012), a rocket head (0.03) is one or two pixels; an actor's plain bullet is **not drawn at all** (render class 0: no model, no light, no contrail) and the player's pistol and shotgun leave no tracer (only a projectile with a contrail does), so enemy fire was unreadable.
**What changes (`src/ff_bullets.h` holds every number, host tested by `tests/ff_bullets_test.c`):**
- every flying projectile's streak (plasma bolts, rockets, needles, the tracer-class Scorpion shell and Wraith mortar) is **2.5 times wider and 2 times longer** (a tank shell's tail 1.8 wu) with a **thin white core** (0.35 of the width, additive), a minimum on-screen half width of 2.2 pixels (campaign 0.6) so a far bullet is still a line;
- **an actor's plain bullet is drawn** (it was not at all): orange-red when the shooter is hostile to the player, yellow when a friend's (a bot's, a human marine's);
- **every hitscan shot draws a tracer**: the player's, a bot's gun and a vehicle gun's (before: only a weapon whose projectile has a contrail, the assault rifle, the sniper and the Warthog bullet): 2.4 wu long (campaign 1.2), 0.035 wu wide (0.012), 0.12 s (0.07), the white core on top; an enemy vehicle gun's tracer is orange-red, the player's and the allies' yellow;
- **vertex budget**: the core is a second 4 vertex quad and is drawn only while more than 400 vertices are left in the frame's list (`FFB_CORE_VERTS`); the tracer pool (24) and the projectile pool (64) cap the streaks: at most (24 + 64) x 2 quads = 704 vertices of the 30000 list, and a busy frame loses the cores first, then (as before) the streaks at 12 left.
Not changed: the muzzle flash, the impact effects (VF2b), the sounds, the campaign, the hit points or the speed of any bullet; first person view model and the held weapons.
Tests: `tests/ff_bullets_test.c` (sizes 2 to 3 times, the tail law, the core, the minimum width, the tracer numbers, enemy and friend colours, the vertex budget), `tests/test_ff_bullets.py` (the campaign's own calls unchanged: the wrapper falls through outside FIREFIGHT, a bullet is only drawn in FIREFIGHT, the campaign tracer numbers, the minimum width reset; all 7 flying streaks go through the wrapper; every hitscan shot gets a tracer in FIREFIGHT; the core is budgeted).
**Boot checks:** fire the pistol and the shotgun (a tracer each), the plasma pistol (a fat blue-green bolt with a white core), the rocket launcher; let a marine or a Covenant grunt shoot at you from 20 wu and see the lines come; a wave 10 MAYHEM frame with 16 shooters keeps its frame rate (VERBOSE shows the vertices); the campaign's bolts and tracers look as before.

## Pickups on the ground (53, 2026-10-25, her OUTPOST boot feedback, amended twice: the real campaign models and cards lie on the ground, a colour on the floor under each, the floating icons and names kept but only within about 9 m and just above the item, the light shafts left up; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only.** This supersedes the three sections below it for what is drawn on the ground; their code and numbers stay where this says so.
- **The pickups are the campaign's own.** The ring's items (static placements of kind 3 / 4) are drawn by `draw_models` like any placement (its card, or its model when VRAM has no atlas: `placement_may_card`); the drops of the dead and of the player are drawn by `draw_held_cards`' dropped-weapon loop (the weapon's card, else its
  mesh through `draw_weapon_mesh`). The FIREFIGHT skips are gone (`draw_models`' "ring pickups are sprites", `load_cards`' "held weapon atlases are skipped"); `draw_cards` runs the dropped-weapon loop with no actor card in the list (`held_count = 0` around the call), so the pinned functions (`capture_held`, `draw_held_cards`, `draw_weapon_mesh`, tests/test_held_weapons.py digests) are not edited.
  `ff_draw_loot_sprites` is deleted.
- **Held weapons are the campaign's too** (her boot of v0.3.8 b2, 2026-10-26: "still don't see the gun, and ally/enemy use a weird sprite. If there is no socket for the weapon, make one in the hand"). The actors', the bots' and now the third person player's weapon (on foot and in a seat that lets him fire: `capture_player_held`, `player_foot_placement`) go through `draw_held_cards`: the weapon's card (4 vertices, any distance) when its atlas is resident, else its mesh within `WEAPON_MESH_NEAR` (14 wu). Only past that, with no card resident, is it the flat streak (`ff_draw_far_held_sprites`, 8 vertices, `FFS_REACH`): the far fallback, never the near look. The player's seated body in a seat that lets him fire now shows the gun too (it had none before: its hand marker was never looked up); intended, OpenCE units.c:3105-3127. An OUTPOST body whose mesh has no `right hand` marker borrows the Chief rig's (`model_hand_lazy`, Halo: DCE DEPARTURE / Dreamcast port fallback, only when the node table bytes match; `outpost_bodies.py` already copies the cyborg's markers into the bodies, so this should rarely fire). The fix for the player's empty hand is the on-foot capture. Boot check: VERBOSE `HELD` row (weapon at the hand = armed bodies drawn, no hand marker 0); a serial line `Hand marker right hand missing on model ...` WITHOUT `: the Chief rig's marker is used` names a body that still holds nothing.
- **Names and icons only close up, above the real item** (her ruling after the boot: she loves the floating text and the icons, amended: only when she is near; `FFP_FLOATING_TAGS` 1 in src/ff_pickup_tags.h, 0 hides them, no settings row). The shapes and colours are exactly the section "Readable pickups" below; what changed is WHEN and WHERE:
  **when** the player is within `FFP_ICON_REACH` = 3.0 wu (about 9 m) of the pickup on the floor plan (his feet, `ffp_collect` reads the camera's x and y), both the icon and the name fading in over the last half wu (full at 2.5, gone at 3.0: `ffp_label_alpha`, the plate uses it too, size always full); the nearest 8 as before.
  **where**: the tag starts at the TOP of the real item's model (`ffp_item_top` of the loot entry's model upper bound, clamped 0.08 to 1.2 wu, 0.25 when the model is not at hand: a rocket launcher and an ammo box each get their own gap) and is lifted `FFP_CLEAR_PX` = 16 layout pixels more, so the name (12 px under the anchor) ends just above the model, never on it;
  the icon is not the item's stand-in, the campaign card or model is drawn under it. **Cost** (the HUD path of the allies' name tags, unchanged by the anchor): per tag one border, one plate and 3 to 8 shape rectangles plus the name's glyphs twice (shadow and text); at most 8 tags, so at most about 80 rectangles and 190 glyph quads (about 1,000 vertices),
  but only inside 3 wu: normally 1 to 3 tags (under 300 vertices); the ring's items are about 1.5 wu apart, so standing in the middle of it is the crowded case.
- **A coloured glow on the floor** (`draw_floor_glow`, src/ff_beacon.h FFL_FLOOR_*): one flat square 0.72 wu wide (about 2.2 m) lying 0.02 wu above the floor under every pickup in the loot list, the flash sprite (a soft round glow) additive, in the beam colour of its kind (green health, blue shield, orange grenades, white weapons, yellow ammo),
  level 0.6. **4 vertices a glow, at most 32 glows a frame (128 of the frame's list)**, drawn only while more than 300 vertices are left; no per-frame cost beyond that (no animation, no pulse). A corner behind the near plane skips the glow (a pickup under the camera).
- **The light shafts stay up** (her ruling: "leave the spires up"): exactly as the section "Loot beacons" drew them, on every pickup until it is taken (shaft, pulsing base glow, rising spark: 3 streaks, 12 vertices, at most `FFL_MAX` = 12 beacons, 144 vertices, only while more than 300 vertices are left). **Worst case of the beacons together: 144 + 128 = 272 vertices.** (A 3 second shaft with a spawn clock was built and removed again: no `ffl_track`, no `FFL_SPIRE_*`.)
- **Assets, checked on the three hosts' own data** (`assets_build/<host>/weapons.json` items against `models.json`, 2026-10-25): every item the ring and the drops use has its real model in the host's pak; nothing is a placeholder.
  c40: all 8 weapons (world and first person model), ammo for the pistol, assault rifle, shotgun, sniper rifle and rocket launcher, the health pack, the frag and the plasma grenade. d40 (and ffmaw): 7 weapons, ammo for the assault rifle, shotgun and rocket launcher, health, both grenades, the active camouflage; **no sniper rifle (weapon or ammo) and no pistol ammo**.
  b30: pistol, assault rifle, plasma pistol, plasma rifle, needler, rocket launcher; ammo for the pistol, assault rifle and rocket launcher, health, the frag grenade, the over shield and the powerups; **no sniper rifle, no shotgun (its ammo model is there, as a powerups row), no plasma grenade**. The plasma pistol, plasma rifle and needler have no ammo box in Halo's data (batteries).
  A type a host lacks is not offered (the ring picks only what the host's pak holds, `level.c` ring tags). A DROPPED weapon whose model the host's pak lacks (a Covenant or Flood unit never carries one, but a bot or a scripted case could) is drawn as a flat default sprite of its kind (`ff_draw_missing_sprites`, `ffs_default_len`) so no pickup is empty; so is a non-weapon drop with no model of its own (the dead actor's fallback ammo box when its variant has no weapon), which `draw_held_cards` never draws.

## Loot beacons (53, 2026-10-25, her first playtest: drops and the wave-end loot are hard to find on the floor; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only** (`firefight_mode`; the campaign draws nothing new). OpenCE marks no pickup: a weapon, an ammo box or a grenade lies on the floor as its own model, and multiplayer has no loot beacon. The arena is a flat fan with props, where a 30 cm box is easy to lose.
**What it draws (`src/ff_beacon.h` holds every number, host tested by `tests/ff_beacon_test.c`; `level.c draw_loot_beacons`, called right after `draw_projectiles`):** on every occupied `gameplay.pickups[]` slot within 40 wu of the camera (the ring's items and the enemy drops: one list, no extra data) an additive light shaft 1.8 wu tall and 0.05 wu wide, a glow at its foot pulsing 75 to 100 % (4 rad/s), and a small spark rising along the shaft once every 1.5 s. Colour by kind: health green, shield blue, grenade orange, weapon white-cyan, ammo yellow. The shaft keeps a 1.4 pixel minimum half width so it stays a line far away.
**Cost:** 3 quads (12 vertices) a pickup, at most 12 beacons a frame (144 of the 30000 vertex list), drawn only while more than 300 vertices are left in the frame (the world and the fights come first). No texture of its own (the flash sheet), no sound, no hit points, no gameplay change; it shows during the fight and the break alike, since an enemy's drop lies from the moment it dies.
**Boot checks:** kill a grunt that drops a weapon and see its shaft from 30 wu; clear a wave and see the ring's resupply light up; take one and see its shaft go with it; a wave 10 MAYHEM frame with 12 beacons keeps its frame rate (VERBOSE shows the vertices); the campaign is unchanged.

## Readable pickups (53, 2026-10-25, her playtest 2 screenshot: "Idk what these are..."; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only.** OpenCE draws a pickup as the item's own model and labels nothing (items/items.c item_new; the weapon prompt of the HUD names a weapon only when the player stands on it). The sprites (grey bars), the boxes and the beams of the
arena were not readable as health, ammo or a gun. What `src/ff_pickup_tags.h` adds (flat HUD shapes through the menu sink, the allies' name tags' projection and camera, no texture, no VRAM; `tests/ff_pickup_tags_test.c`, `tests/test_ff_pickup_tags.py`):
1. **An icon** over every entry of the loot list (`ff_loot_collect`: the ring's records and the drops, once a frame) within 28 wu, the nearest 8: a plate 28 x 20 px (scale 1 to 0.55 and strength 1 to 0.55 from 6 to 28 wu) with a border in the beam colour and a shape on a 24 x 16 grid: a red cross (health), a shield
   (overshield), a grenade (frag green, plasma blue), the bullets (pistol, assault rifle), the long round (sniper), the shells (shotgun), the rocket, the battery (plasma pistol and rifle) or the needle crystals an ammo box feeds, and for a weapon its silhouette in its own colour (eight shapes, WPN_ order).
   Anchored 0.55 wu over the pickup, drawn farthest first; not occlusion tested (the tags' rule), dropped within 18 px of the screen edge.
2. **A name** (one or two words, capitals, MW_FONT_SMALL, the beam's colour over a drop shadow) under the icon within 8 wu, full to 5 wu: HEALTH, OVERSHIELD, FRAG GRENADES, PLASMA GRENADES, the weapon names (ASSAULT RIFLE, ROCKET LAUNCHER ...), PISTOL AMMO, AR AMMO, SNIPER AMMO, SHELLS, ROCKETS, PLASMA CELL, NEEDLES.
3. **The beam colour code** was already per type (`ff_beacon.h ffl_rgb`): green health, blue shield, orange grenades, white weapons, yellow ammo. The icon's border and the name use the same colour, and the pause overlay has a new **ITEMS** tab (between WAVE and CARNAGE) that draws every icon in its colour row with the one line legend
   (`GREEN HEALTH  BLUE SHIELD  ORANGE GRENADES  WHITE WEAPONS  YELLOW AMMO`); the README FIREFIGHT section says the same.
**The small yellow flecks** her screenshot shows are the bullet impact sparks (`fx.c fx_impact_ex`, OpenCE's "sparks impact": 4 additive particles, 0.18 to 0.32 s, tint 1.0 / 0.78 / 0.38) of every bullet that lands on the floor or a prop; there are no shell casings in the port (level.c). In a run they are now 60 % of the size and redder (1.0 / 0.55 / 0.22),
so they stop looking like the yellow ammo shafts (`fx_set_spark_scale(FFP_SPARK_SCALE)` at the run start, 1.0 again at its end; the campaign's sparks are untouched).
**Cost:** per icon one border, one plate and 3 to 8 shape rectangles through the sink (the CPU HUD path of the name tags), at most 8 icons and 8 names a frame. **Boot checks:** the ring at the start reads as a row of different icons; a health kit and a shotgun are not mistaken; the names appear walking up to a pickup; the ITEMS tab lists what the arena shows; the wave 10 frame rate holds.

## Loot and held weapons as sprites (53, 2026-10-25, her playtest 2 item 12: "all the weapon and ammo drops etc should be sprites, including being wielded by players/bots/enemies; too heavy littered all over the place" and item 2, nobody seen holding a weapon; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only** (`firefight_mode`; the campaign draws every pickup and held weapon as before). OpenCE: an item is an object with its own model (`source/items/items.c item_new`), and an actor's weapon is attached to its hand marker (`units.c:7639 unit_ready_desired_weapon`, `objects.c:3969 object_attach_to_marker`). Dreamcast reason: build 513's ring (up to 32 items: guns, grenades, health, an ammo box per gun) and the drops were full meshes whenever a weapon's impostor atlas was not resident (`draw_weapon_mesh`), and the held weapons' atlases took up to a few hundred KB of VRAM each; the playtest saw heavy littering and no gun in anyone's hand.
**What changes (`src/ff_sprites.h` holds every number, host tested by `tests/ff_sprites_test.c`):**
- every pickup lying in the arena is **one flat untextured streak** (the weapon's own length and height from its model's bounds, else a table; 1.35 times bigger so a 30 cm box is found) in a colour by kind (human guns dark steel, plasma weapons blue, the needler pink, ammo olive, frag grenade green, plasma grenade blue, health white with a red band) with a lighter top streak over it: 8 vertices, no atlas, no mesh. The list is the ring's static records that are not taken (`ff_loot_collect`: a ring pickup becomes a gameplay pickup only within 3 wu, so the placement is the far record) and the drops (gameplay pickups with no model tag). The ring's placements (kinds 3 and 4) are no longer drawn as models in FIREFIGHT.
- **a weapon in a hand** (the bots, marines, enemies) is the same streak from the grip along the weapon's own forward axis (x of the model, the hand matrix `capture_held` already builds), 60 wu reach. An actor whose weapon has no model in the host map's pak is not captured by `capture_held` (unchanged) and holds nothing; the ring only offers a weapon whose world model the pak holds, and `hold_weapon` loads the actors' weapon models, so this should be none.
- the **loot beacons** (above) read the same list, so the ring's far items get a shaft too (they read only the gameplay pool, which holds a ring item only within 3 wu: a bug fixed here).
- the held weapons' atlases are **not made resident** in FIREFIGHT (`load_cards`: `ff_held_weapon_model`), so their VRAM goes to the world; the thrown grenades keep theirs.
Not changed: `capture_held`, `draw_held_cards`, `draw_weapon_mesh` (pinned by `tests/test_held_weapons.py`; FIREFIGHT branches in `draw_cards`), the first person view model, pickups, ammo, the swap prompt, the campaign.
**Boot checks:** the ring's items stand as small flat grey / green / white shapes, the same colours as their beacons; a marine, a grunt and a bot each hold a visible gun in the hand along its aim; a dead enemy's weapon lies as a streak; the VERBOSE vertex count at wave 10 is lower than build 513's; the weapon atlases no longer appear in the CARDS row; if an actor holds nothing, read the log for its weapon's model.

## Sound budget (53, 2026-10-25, her playtest 2 "no vehicle sounds" and 9c's AICA replay; coded, host tested, SH4 syntax checked, not booted)

**Halo: DCE DEPARTURE, FIREFIGHT only** (the campaign's sound set stays exact: every permutation of every sound). OpenCE plays every permutation of a sound tag (`sound.c`); a FIREFIGHT run preloads every weapon, projectile, material response, grenade, melee, HUD and footstep sound of its host, and the Dreamcast's AICA holds 1,769,472 B for them (1856 KB pool, 64 KB margin, 64 KB for the music streams). Replaying the run's real preload on each host's data (the real `sfx.c`, the AICA faked; `tests` pin the code, the replay is a probe) the set is **592 KB over on c40, 418 KB over on d40, 183 KB over on b30**, and the material responses alone are 668 KB (c40 / d40), 615 KB (b30): the engine loops, the melee and HUD sounds, the footsteps and any OUTPOST voice had no room.
**What changes:** `sfx_preload_n(tag, n)` (`src/sfx.c`; `sfx_preload` is it with no limit) keeps the first n playable permutations of a tag resident; `sfx_play` already picks among the resident ones. `level.c`'s FIREFIGHT preload keeps **2 permutations (`FF_RESPONSE_PERMS`) of each material response sound** (bounce, default and detonation of every projectile's response table); every other sound keeps all of its. The same sounds with fewer variations.
**KB per host (replay, free AICA bytes after the whole run's preload; the vehicle engine loops 25,152 B on c40 and b30, 10,584 B on d40, loaded first, come out of it):**

| host | responses before | after | melee hits | HUD sounds | footsteps (342 / 355 / 223 KB block) | free before the loops | free after the loops |
|---|---|---|---|---|---|---|---|
| c40 / ffc40 | 667,873 | 293,672 | 32 KB of 152 -> 152 KB (all) | 0 -> 121 KB (all) | still no (block does not fit) | 120,268 | 95,116 |
| d40 / ffmaw | 667,873 | 293,672 | 147 KB -> 152 KB | 69 KB -> 121 KB (all) | still no | 306,747 | 296,163 |
| b30 | 614,913 | 289,224 | 147 KB -> 152 KB | 121 KB | fits (223 KB) | 138,169 | 113,017 |

(Before the engine-loop change the free space on c40 / d40 / b30 was 1,190 / 2,874 / 39,919 B.) A cap of 3 would leave c40 only 10 KB and a cap of 1 gives c40 210 KB; 2 is the first value that brings the melee and HUD sounds fully back on c40 and d40 and leaves a room (95 KB c40, 296 KB d40, 113 KB b30) for the vehicle one-shots and the OUTPOST voices. **Not solved:** the footsteps block (all or nothing, 342 KB on c40, 355 KB on d40) still does not fit on c40 and d40, so feet stay silent there as before; an 8 kHz pass on the responses or a footsteps cap is the next step if she wants them, and was not asked. **Boot check:** the serial `FIREFIGHT vehicle sound` line, the HUD sounds (shield, heartbeat) and a melee hit on c40 and d40; bullet and bolt impacts still vary but repeat after two.

**Footsteps (53, same day, lead's follow-up: "walking in silence is bad for play"; coded, host tested, SH4 syntax checked, not booted).** Halo: DCE DEPARTURE, FIREFIGHT only (the campaign still reads the whole `footsteps` block). Every FIREFIGHT floor (the disc, the props, the barrier, a BSP arena's scenery) reads one material for the footstep probe: stone, material 2 (`level.c` trace, `WPN_MAT_STONE`); water, material 28, only where the host's `.dcw` water media are loaded. The block holds every material the host map's floors use (c40: 8 materials, d40: 6, b30: 5 across four feet), 342 / 355 / 223 KB, all or nothing, and did not fit on c40 / d40. `footstep_preload_surfaces(mask, permutations)` (`src/footstep.c`) now makes only the sounds of the listed materials resident, per entry (`sfx_preload_n`), `FF_FOOT_PERMS` 2 permutations each; a sound many feet and events share loads once; the vehicle foot's blocks are as before. Serial: `FIREFIGHT footsteps: N sounds, B B (stone[ + water], 2 permutations)`.
| host | whole block (before) | stone, 2 permutations | stone + water, 2 permutations | free AICA after the engine loops, was -> now |
|---|---|---|---|---|
| c40 / ffc40 | 342,487 (did not fit) | 47,274 (5 sounds) | n/a (no water) | 95,116 -> 47,842 |
| d40 / ffmaw | 355,063 (did not fit) | 47,274 (5 sounds) | n/a (no water on the flat arenas) | 296,163 -> 248,889 |
| b30 | 222,614 | 30,592 (3 sounds) | 105,674 (11 sounds; the beach arena has water) | 113,017 -> 305,039 (stone) or 229,957 (with water) |
Walking on stone keeps its walk / run / shuffle / jump / land sounds; only the permutations drop from 3 to 2 (3 permutations would cost c40 71 KB, leaving 24 KB for the OUTPOST voices). The measure is a host replay of the real `sfx.c` over each host's `footsteps.bin` and sfx index. Loading is per sound instead of one block read (5 to 11 sounds, 2 reads each): read the LOADTIME rows on the first boot. **Boot check:** walk on c40 and d40 and hear steps; the serial line above; on b30's beach walk into water and hear the splash steps.

## FIREFIGHT reads the whole AI graphs (6f, 2026-10-27; RAM: the campaign's anims.pak is trimmed)

`convert_anims.py actor_keep` trims the AI actors' graphs of every campaign map to the clips their actors can play (a30 -597 KB ... c10 -822 KB). FIREFIGHT gives any bot any weapon and the FFVEH seats, so the hosts b30 / c40 / d40 bake a second, whole copy:
`build_map.py` step `anims-ff` writes `assets_build/<host>/anims_ff.pak` (`--no-actor-trim`, the bytes the host's anims.pak had before the trim); the campaign `anims.pak` of a host is trimmed (`--actor-trim-ff`).
`stage_map` copies both into the host's folder; the FIREFIGHT-only folders ffmaw / ffc40 get `anims_ff.pak` only. `src/level.c open_anims` opens `anims_ff.pak` in FIREFIGHT and falls back to `anims.pak`
when the file is missing (an older disc). `custom_models.apply` gives the copy the same rig rows; `build_gallery.py` reads the copy where a map has one.
