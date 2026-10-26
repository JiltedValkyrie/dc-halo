# MAP_STARTS: campaign map starts and checkpoints vs OpenCE

Base: HEAD 3c59fa3. Evidence (host scratch, per map, with file:line and numbers): `D:/dc-halo-tmp/missionstarts/evidence/<map>.md`
(b40 c10 c20 c40 d20 d40 a30 a50 b30). Labels: C = confirmed (decoded data or read source), H = hypothesis (needs boot or trace).
OpenCE root: `D:/Workspace-Claude/game-decomps/xbox/OpenCE/source`. Boots are the user's; no prompt below boots anything.

## Step 1 summary

Start position, facing and profile: all nine maps MATCH loc0 of the scenario (C, evidence/*.md section 4). OpenCE picks one of two
starting locations at random (`game/players.c:1275-1329`, `game_engine.c:3591/7528`); ours always loc0. Distance between the two:
a30 0.93, c40 <1, c10 0.7, b40 1.5, c20 1.67, a50 1.99, b30 5.08 wu (b30 also 13.3 deg). Not a visible bug except b30.
The real defects are in script and checkpoint compilation:

| Map | Start | Defect (C unless H) | Impact |
|---|---|---|---|
| b40 | MATCH | `wake general_save` / `cont_crev_save` emit no event (`convert_campaign.py:1813-1818`): 3 CHECKPOINT events instead of ~50; 24 `(sleep N <script>)` kills dropped (:1229) so 15 continuous scripts run from tick 0; 3 chapter titles skipped; double BSP load (H) | every death past a1 reverts to the a1 start |
| c20 | MATCH (post intro) | `game_difficulty_get_real` constant 0: easy branch on all difficulties (grenades 2 not 4, spawn x0.75); no tick-0 skip save (intro unskippable, early death replays it) | wrong loadout/difficulty, intro replay |
| c10 | MATCH | no Pelican/insertion (VEHICLES False), no title, 25 swamp corpses (69 placed-dead bipeds) missing; partial safe-to-save | opening scene wrong, bodies missing |
| c40 | MATCH | vehicles unsupported (banshee/force saves), `ban_spawn_2` health predicate skipped | later saves missing |
| d20 | MATCH | titles skipped, banshees/dropship/gun turret unsupported, `certain_save -> save_loop` chain unverified | later saves, vehicles |
| d40 | MATCH | `asspain_9`, `nipple_flood` startup objects cannot be created, `unit_suspended` unsupported, titles skipped | intro freeze missing |
| a30 | MATCH | none new; pilot draw skipped; 39 saves present | low |
| a50 | MATCH | `object_set_facing(player0/1)` x2 and `units_set_desired_flashlight_state` skipped in opening; continuous/kill behaviour untraced | opening facing |
| b30 | MATCH | boarding pelican at tick 0 unverified (H); `sound_class_set_gain` x2 skipped | boot check |

Stale docs: `docs/CHECKPOINT_AUDIT.md:30-37` (says all three save modes are one immediate event; `src/autosave.c` implements the three).

## Order (risk / impact) and status 2026-10-26

| # | Package | Maps | Patch | Status |
|---|---|---|---|---|
| P1 | Thread `wake` events (general_save etc.) | b40, a50, d20 | mapstart_wake | committed 041f056 |
| P2 | `game_difficulty_get_real` real, `game_difficulty_get` clamped to normal | c20, b40, c10, d40 + every user of get | mapstart_difficulty | committed 323aa22 |
| P2b | easy_start profile table in map.bin so CAMP_EQUIPMENT gives the named profile (c20 easy: shotgun 12/48 + pistol + 4 frags; ours pistol + 2 grenades) | c20, a10 | not started | open |
| P3 | c20 skippable intro + tick-0 save | c20 | mapstart_c20_skip | committed 2dd9354 |
| P4 | Thread sleep/kill (`(sleep N <script>)`) | b40 and others | not started | open, asks the lead: snapshot format |
| P5a | c10 placed-dead bodies (67 rows) | c10 | mapstart_c10_bodies | v4 sent: a placed body takes only a free slot beyond CORPSE_ACTOR_RESERVE (6), so at most 9 of the 24 resident stand; one try per body per pool emptying; the ordered pass (nearest to the eye first) runs once the recycler's object events are quiet (3 frames) or at a BSP load / checkpoint restore; host harness over the real level.c block + corpse.c |
| P5b | c10 Pelican insertion, title, recording | c10 | not started | open, needs vehicle assets + a boot |
| P6 | Chapter titles (own bounds, up time, shadow) | b40 c20 d20 d40 c40 b30 a30 | mapstart_titles | committed da42a85 (value = up_time | no_shadow << 12) |
| P7 | a50 `object_set_facing` | a50 | mapstart_a50 | committed f98e04d; flashlight state open (needs her call) |
| P8 | d40 `unit_suspended` | d40 | mapstart_d40 | committed a4ac542; asspain_9 / nipple_flood open |
| P9 | Random start pick (her answer: match OpenCE) | all but a10 | mapstart_randstart | committed ff6db32 |
| P10 | Doc fixes | docs | mapstart_docs | patch sent |

Common constraints for every prompt: work in a `git archive` of the lead's base under D:\dc-halo-tmp\<session>\ (TEMP/TMP there), never the shared tree,
never commit, never delete; trace OpenCE first and cite function + file:line in the code comment and the .msg.txt; departures only for Dreamcast limits and labelled;
SH4ZAM first for math; no wu or triangle counts in player text; deliver `D:/tmp/patches/mapstart_<x>.patch` + `.base` `.files` `.msg.txt`, `git apply --check` on a fresh
archive, host tests green; say tested vs unproven (boots are hers). Map package changes alter the package id: saves of that map become stale (state it in the msg).

---

## P1 prompt: thread wake events (checkpoints)

Read: evidence/b40.md sections 2, 3, 6; `tools/assets/convert_campaign.py:1805-1830` (wake) and `:564` (sleep_forever), `src/campaign.c:895-920` (CAMP_WAKE),
`tests/test_campaign_b40.py`, `docs/CHECKPOINT_AUDIT.md`. Trace OpenCE: `hs/hs_runtime.c` hs_wake (:1468), hs_evaluate_sleep (:2570-2645), `hs/hs.c:10337-10380`
game_save_no_timeout, `main/main.c:1624`.
Problem (C): `wake` of an automatic-entry (thread-name) script emits nothing, so b40 `general_save` (`(if (= mission_start false) (sleep -1)) (game_save_no_timeout) (sleep -1)`)
parks forever at instr 1; only CHECKPOINT events at instr 3/480/734 exist; 31 wake sites + 16 save volumes produce none. Death after a1 reverts to the a1 start.
Task: emit CAMP_WAKE for a wake of a thread-name track that is parked (WAIT -1 / sleep -1); a running unparked track stays a no-op (OpenCE hs_wake only ends a sleep).
Before coding, audit every map's `.dccp` for the same note ("Woken script is already a running track"): list per map which woken tracks park. Fix all that park.
Acceptance (host): decode b40.dccp and pin: CAMP_WAKE targets include tracks general_save and cont_crev_save; number of wake events targeting track 0 equals the 31 wake sites (+ save_script volumes) from scripts.json; simulate the VM: waking track 0 once yields exactly one CHECKPOINT event and re-parks (second CHECKPOINT only after a second wake). Same pin for each other affected map. Existing campaign tests stay green. She checks on boot: b40 die after a_bridge, a2 top, crevasse: respawn at the last volume, not at a1.
Constraint: track table (b40 170/192) must not grow; sizes of dccp/snapshot reported.

## P2 prompt: game_difficulty_get_real

Read: evidence/c20.md sections 3, 4, 6 (F3); `convert_campaign.py` (~1046, the `difficulty` token used for `game_difficulty_get`), `src/level.c:22921`, `src/campaign.h`.
Trace OpenCE: `hs/hs.c` game_difficulty_get_real definition, `game/players.c:4593` player_add_equipment, the c20 script `diff_control`.
Problem (C): predicate compiled as constant 0, so c20 `diff_control` takes the easy branch on every difficulty (grenades 2 instead of 4, spawn scale x0.75). b40 `insertion_turrets` (Legendary only) never wakes for the same reason.
Task: compile `game_difficulty_get_real` from the real difficulty (note OpenCE `get` vs `get_real` difference, trace it); CAMP_EQUIPMENT gives the grenade count the event names.
Acceptance (host): per difficulty 0..3 the c20 VM takes branch easy/normal/hard/impossible (pinned); grenade count at c20 start = OpenCE per difficulty; b40 insertion_turrets wake only at difficulty 3. Other maps using the predicate listed. She checks: c20 start grenades on Normal = 4.

## P3 prompt: c20 skippable intro and tick-0 save

Read: evidence/c20.md (1c, 2, 6 F1, F4); `convert_campaign.py:1165-1170` (`skippable_body`), `campaign_maps/c20.py`, `src/level.c` skip window code (`skip_window`, `skip_saved`, status 5), `docs/CAMPAIGN_RUNTIME.md` skip section.
Trace: `cutscene/cinematics.c:163/171` cinematic_skip_start/stop_internal, `main/main.c:1960-2035`, `saved games/game_state.c:351`.
Problem (C): OpenCE saves at tick 0 (`cinematic_skip_start`, body `begin (set cinematic_ran true)(wake intro_cutscene_aux)(cinematic_intro)`), so Accept skips the intro and an early death restores without replaying it. Ours: unskippable, early death replays the intro. `skippable_body` matches only a script name; the c20 body is a `begin`.
Task: compile that body as a real skip window (camera aux 3, checkpoint aux 2). Level select sections 1-3 for c20 are overridden by the intro: either skip the intro when start_section>0 or hide them (OpenCE has none: label as departure).
Acceptance (host): the c20 package has CAMP_CAMERA_SKIP open/close around the intro and one CHECKPOINT aux 2 at tick 0; simulate skip -> state equals intro-complete state (player at chief_teleport_base -24.213,15.753,-4.599 yaw 0.121 f0.121 rad); no leaked audio test (see tests/test_campaign_integration.py). She checks: Accept skips intro; die before cp1: no intro replay. Watch c20 save size (CAMPAIGN_RUNTIME.md).

## P4 prompt: thread sleep/kill

Read: evidence/b40.md 3 (`:1229-1231`, 24 sites), `campaign.c` track/dormant bits (`dormant[]`, CAMPAIGN_TRACK_DORMANT), snapshot format. Trace: `hs_runtime.c` hs_evaluate_sleep :2570-2645, b40 `kill_all_continuous`.
Problem (C): `(sleep N <script>)` emits nothing; 15 continuous scripts run from tick 0 instead of sleeping until woken; dialogue clears do nothing.
Task: needs P1. Add a "park/sleep target" op or reuse CAMP_WAKE aux; sleep -1 parks, sleep N delays. Snapshot bit for parked state if not already covered. Audit all maps for the dropped-kill note and list them.
Acceptance (host): after kill_all_continuous the 16 tracks are parked at tick 0 (pinned set); woken ones resume; checkpoint save/restore round trip keeps parked state. Risk medium-high: ask lead before changing the snapshot layout. She checks: b40 first area has no early ext_a migration/dialogue.

## P5 prompt: c10 opening and corpses

Read: evidence/c10.md (all); `campaign_maps/c10.py`, `docs/VEHICLES.md`, `docs/plans/vehicles/SPEC.md`, how `PLACED_DEAD_OBJECTS` works in other maps (grep). Trace: c10 script `insertion` (fade, cinematic, insertion_pelican, 3 camera points, chapter title, game_save_totally_unsafe at hover exit), scenario bipeds with dead flag (69), `game/game.c:533` game_safe_to_save.
Problem (C): ours has no Pelican/title/recording ops in c10; 25 swamp-A placed-dead bodies missing.
Task: split in two patches if large: (a) placed-dead bodies via bodies.bin (reuse the other maps' path, mapstart_c10_bodies); (b) the insertion cutscene: first check whether the Pelican vehicle support (docs/VEHICLES.md) can host it; else a labelled Dreamcast adaptation (camera shots only) and report. Complete game_safe_to_save checks (sight, projectile, item) if cheap.
Acceptance (host): bodies count pinned 69 placed, 25 in swamp A; start state of `insertion` events listed; test_campaign for c10 green. She checks: c10 opening plays, bodies lie in swamp A.

## P6 prompt: chapter titles

Read: runtime_audit.json `skipped` entries `cinematic_set_title` for b40 (3), c20 (6), d20 (3), d40; the title tag layout in inventory.json 'cutscene titles' (b40: bounds 425,0,444,597 right-justified, 30/120/30 ticks per evidence). Trace `cutscene/cinematics.c` cinematic_set_title and the title drawing. Check `docs/HUD.md`, existing a10/a30 title code.
Task: support the layout of those titles with the existing title drawer; no new fonts. Acceptance (host): converter no longer lists them as skipped; title timing pinned; text and bounds read from the tag. She checks: title card at insertion.

## P7 prompt: a50 opening

Read: evidence/a50.md; runtime_audit.json REQUIRED skipped ops. Trace `objects/objects.c` object_set_facing, `units_set_desired_flashlight_state`, the a50 `cutscene_insertion`. Task: implement `object_set_facing` for the player (arg 26 unresolved: find what it is) and flashlight state; also trace a50 continuous scripts at tick 0 and `kill_all_continuous`. Acceptance (host): opening events include the facing set; yaw after insertion pinned to the OpenCE flag facing. She checks a50 facing after the insertion.

## P8 prompt: d40 startup objects and intro freeze

Read: evidence/d40.md. Trace `asspain_9`, `nipple_flood` startup creation, `unit_suspended`. Task: make the objects creatable (or label the Dreamcast limit) and support unit_suspended for the intro freeze. Acceptance: the two objects present at start in the host object list; skipped-ops list shrinks accordingly.

## P9 prompt: random start pick (her yes first)

Gameplay change: OpenCE picks one of two starting locations. Ours always loc0. Differences 0.7 to 5.08 wu (b30 also 13.3 deg). Needs her yes. Trace `players.c:1275-1329`, `game_engine.c:3591/7528`; deterministic seed from the campaign seed. Acceptance: both starts valid on the floor (host collision query), pick reproducible per seed.

## P10 prompt: docs

Fix docs/CHECKPOINT_AUDIT.md:30-37 (autosave.c has the three modes), CAMPAIGN_RUNTIME.md b40 track count, level select note (START POINT > 0 on b40/c40/c20 ends in the intro: OpenCE has no such feature). No code.

## Open items (boot / unknown)

- b40 first load may be BSP 0 then BSP 3 (H): ask her for a VERBOSE LOADTIME row before changing (RAM/load time).
- Pelican exit pose at the first checkpoint (b40, c10): UNKNOWN until a boot.
- Respawn after death uses the checkpoint state in both; per-checkpoint revert contents not enumerated per map (UNKNOWN).
- d20 `certain_save -> save_loop` chain, d40 manifold saves: UNVERIFIED in ours (P1 audit covers them).
- OpenCE's single-player first-spawn call site not pinned (players.c spawn paths traced).

## REBAKE (for the build session): the .dccp packages are generated, the patches only change the converter

Every MAP_STARTS converter patch (P1 wake events, P2 difficulty predicates, later P3/P4/P6..) changes `assets_build/<map>/campaign/<map>.dccp`; the package id changes, so
VMU saves of those maps are stale (the game starts that map anew and says so). Run from the repo root with the Windows Python (numpy), after the patches are applied:

    python tools/assets/build_map.py --map b40 --only campaign-runtime      (repeat for a30 a50 b30 c10 c20 c40 d20 d40)
    python tools/assets/build_a10.py --only campaign-runtime                (a10)
    tools/build-game.ps1 (or the usual restage + `make disc`), dev image first (CDI_OUT=out/halo-dce-dev.cdi)

Needed after P1: b40, a50, d20. After P2 (game_difficulty_get is clamped to normal, game_difficulty_get_real is real): every map with the predicate: a10 a30 a50 b40 c10 c20 c40 d20 d40
(b30 has none). P3 c20; P5a c10 (also writes campaign/bodies.bin: stage it); P6 titles: every map with chapter titles (a30 a50 b30 b40 c10 c20 c40 d20 d40); P7 a50; P8 d40; P9 every map
except a10 (a `__startalt_<bsp>` point). In practice: rebake all ten once, after the last converter patch of the batch; then `python -m unittest discover -s tests -p "test_campaign*.py"` (needs the assets) must be green.
A map whose package did not change is byte-identical after the rebake: compare `.dccp` sizes before and after if in doubt.

## Open work (not patched)

- **P2b** profile table: OpenCE `players.c:4593 player_add_equipment` gives the profile the script names (c20 `easy_start`); `CAMP_EQUIPMENT` ignores the index and gives pistol + 2 grenades (a10's cryo case).
  Needs the scenario's profiles in map.bin (3 for c20) and the weapon-kind mapping; trace `player_add_equipment` (weapon, ammo, grenades, shield/health modifiers).
- **P4** `(sleep N <script>)`: 24 sites in b40 (16 in `kill_all_continuous`): 15 continuous scripts run from tick 0 instead of sleeping. Needs a park op and the parked bit in the snapshot: ask the lead first.
- **P5b** c10 `insertion`: `VEHICLES False` for c10. Needs: `c10.py` VEHICLES + SIMULATED_VEHICLES (pelican), the vehicle asset steps for c10 (`build_map.py` vehicles, `vehpaths.bin` for `insertion_pelican`, Pelican model, anims, collision),
  `VEHICLE_PATH_OBJECTS`, then the cutscene ops (`unit_enter_vehicle player0`, `recording_play_and_hover`, `vehicle_hover`, `unit_exit_vehicle`, `cinematic_set_title`) as b40 does (`campaign_maps/b40.py` is the model).
  The retail map is needed for the bake; the first checkpoint (`game_save_totally_unsafe` at hover exit) needs the exit pose (UNKNOWN until a boot).
- **P7b** `units_set_desired_flashlight_state` (a50: 4 calls, player and marines): the Dreamcast flashlight is an automatic-brightness switch (`flashlight.h`, no scripted state). Her call.
- **P8b** `asspain_9` (`mission`: `object_create_containing "asspain"`) and `nipple_flood_1a` (`food_nipple_test`, a startup script): named bipeds outside every encounter. Find out what they are (flood test
  props or real set dressing) before deciding between a FREE_ACTORS row and a body; `unit_set_seat` of the latter is also unsupported.
- **game_safe_to_save** completeness (`game/game.c:533`): enemy-sees-player, dangerous projectile/item/effect checks are missing in `src/level.c`.
- **Level select** START POINT on b40/c40/d20/c20 ends in the opening script (documented in MAPS.md): hide the entries or accept; OpenCE has no start point.
- **Boot checks** (hers): b40 first load (BSP 0 then 3?), Pelican exit pose, b30 boarding at tick 0, c10 swamp A VRAM and frame rate with 9 bodies (15 actor slots - 6 reserved for kills).

## Gate

`tests/test_campaign_load.py` + `tests/campaign_load_test.c` compile all ten campaign packages with the current converter and load each with the REAL `campaign_load` validator.
Every converter patch that writes a new event aux, field or range must keep it green: `python -m unittest tests.test_campaign_load` (gcc on PATH, `C:/msys64/mingw64/bin`).
The review that found the a50 (`CAMP_PLAYER_FACING`) and titles (arg > 65535) refusals ran exactly this; the Python census tests alone never reach `validate()`.

The gate (`tests/test_campaign_load.py`) was committed as 4ae3cc6; it names the maps it could not check on stderr and FAILS when no package compiled.

## P2b: starting profiles (done)

`player_add_equipment` (players.c:4593) gives the profile the script names: `campaign/profiles.bin` (convert_campaign.py `profile_blob`), `level.c give_start_profile`. c20 Easy: `easy_start` with reset (shotgun 12/48, pistol 12/60, 4 frags).
a10 `bridge0_profile` (no reset): pistol 6/48 = 54 rounds, no grenades, as OpenCE (it was 60 rounds + 2 grenades). Small departures: `weapon_give` fills the magazine to its cap (6/48 -> 12/42, same total); grenades clamp at `GP_GRENADE_MAX` 4.
A call with no reset on an unarmed player clears weapon_init's hidden pistol first (keeps grenades); on an armed player it adds ammo and never switches the weapon in hand (OpenCE readies the primary only with reset_equipment).
a10's equipment event is in `mission_shoot`, after the x20 movie: the old end-of-x20 gift (`weapon_give pistol 60`, `level.c` movie branch) is removed so a watched x20 and a skipped one (cinematic_skip_start save, unarmed) both reach the event unarmed and get the same 54 rounds.
Further departure: OpenCE's reset also zeroes the unit's shield and body vitality and then adds the profile's modifier (players.c:4618-4620, :4654-4657); the port keeps the player's health and shield (c20 Easy).
Test: tests/test_start_profiles.py (real level.c block, weapon.c and weapons.bin, a10 and c20 profiles).

## Rebake list (live, 2026-10-26)

Every map needs its campaign package rebaked at the next image build (`build_map.py --map <m> --only campaign-runtime`, a10 through `build_a10.py --only campaign-runtime`, then restage): the title encoding, the random start point (`__startalt_`),
the difficulty predicates and `profiles.bin` (every map, a10 included) reach all ten. Per map on top of that:
- **b40**: thread wake events (P1) and thread parks (P4: 24 `(sleep -1 <script>)`, `PARK_THREADS`).
- **c10**: placed-dead bodies (`bodies.bin`, 67 rows). **c20**: the skippable intro (P3). **d40**: `unit_suspended` (P8) and placed-dead bodies (`bodies.bin`, 32 rows; asspain_9 / asspain_10 / nipple_flood_* are Flood bodies placed dead, P8b).
- **a50**: `object_set_facing` (P7), the general_save wakes. **d20**: the enc1_1_exploration wake.
- **models.pak, all ten** (`build_map.py --map <m> --only models`, then restage): the first person assault rifle is the 920 triangle hand cut from
  `import/3d/[<map>/]weapons/assault_rifle_fp/` (one model for every OBJECT DETAIL, Halo's own map; `tests/test_fp_weapon_cut.py` checks the built rows).

P8b done: `d40.py PLACED_DEAD_OBJECTS = True`; the 32 dead bipeds of d40 (all 'automatic' ones too) now lie where the scenario puts them. `nipple_grunt` (alive, a Grunt Specops) is not matched by the script's `nipple_flood` substring and stays as before.
