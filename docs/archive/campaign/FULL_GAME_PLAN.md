# Halo: DCE next phase: real combat, full campaign on 2 discs, multiplayer

Status: approved 2026-10-15. Live progress is in [docs/ROADMAP.md](../../ROADMAP.md), not here. User changed order: M7 ran before M3, and the weapon expansion ([weapons/SPEC.md](../feature/WEAPONS_SPEC.md)) runs before the rest of M3.

## Context

The a10 slice phases 1-12 all have code, but the game is not real Halo yet. User reports and 8 read-only audits (2026-10-15) found these root causes:

- **No one holds a weapon.**
  - `convert_models.py:190-204` drops the model-level markers ("right hand"), so `models.json` has 0 markers.
  - The actor variant weapon is never exported (`convert_campaign.py:462` spawn row).
  - `gameplay_actor_t` (`gameplay.h:35`) has no inventory.
  - Only cutscene actors can attach anything (`cinematic_mount`, `level.c:4224`).
- **Weapons are missing.**
  - `weapon.h:15` has only `WPN_PISTOL, WPN_RIFLE`, with hard-coded stats (`weapon.c:5-10`).
  - Plasma pistol (2747) and plasma rifle (2512) tags, FP models and FP anims are already in the a10 data but not wired.
- **Grenades don't show up.**
  - They draw as a 6x6 2D rect (`level.c:3404`), never as model 2113.
  - No FP throw state, no bounce, no sound, no plasma grenade.
- **Ammo effects are wrong.**
  - Every enemy shot plays the pistol sound 2190 (`level.c:3583`) and draws an orange rect.
  - `fx_muzzle(...,0)` is always the non-plasma flash.
  - Only one generic spark impact; effects come from fixed sheets (`fx.c:7`).
  - Dead enemies drop pistol ammo.
- **No death animation.**
  - `sync_actor_models` (`level.c:3616`) rebuilds placements every tick with a global clip phase.
  - A dead actor is its idle clip rolled 90°, and it vanishes after 1 s.
  - The death, ping and fire clips are already in `anims.pak`.
- **No enemy or soldier sounds.**
  - Nothing hooks hurt or death.
  - The AI voices sit in streamed `dialog.bin` (marines 27 MB, grunt 7.9 MB...).
  - `sfx_areas.py` excludes that pak.
- **HUD meter is wrong.**
  - `export_hud_sprites.py:169` thresholds on byte 1 (AA coverage) instead of byte 0 (per-round threshold). The result: no single bullet disappears, and the whole meter fades. Shield and health meters have the same bug.
  - `draw_pips` (`hud_game.c:177`) lerps the gradient by x; OpenCE lerps by threshold.
- **No VMU campaign save.** Checkpoints live in RAM only, and the title has no Continue.
- **Only a10 exists.** a10 is hard-coded across the tools and `/cd/a10/` literals throughout `src/`.

**User decisions:**
- Everything above gets fixed.
- NPC weapons are drawn as sprites.
- All maps get wired up with vehicles; non-a10 maps carry an "Alpha" warning.
- Multiplayer is not built (M12-13 todo; design only in [docs/archive/multiplayer/NETPLAY.md](../multiplayer/NETPLAY.md)).
- 2 discs:
  - Disc 1: a10, a30, a50, b30, b40, plus MP.
  - Disc 2: c10, c20, c40, d20, d40, plus the same MP.
- **All dialogue goes to 11025 Hz** (it is already mono).
- A shared tag pack is vital.
- The VMU save is written on quit-to-menu (OpenCE) and on map won (needed for the disc swap).

**Rules for every milestone** (AGENTS.md):
- Trace OpenCE before coding, and record source paths in docs.
- Departures only for DC limits, labelled.
- SH4ZAM for all math.
- Each milestone builds to `out/halo-dce-dev.cdi` and the user boots it. Never promote on my own judgment.

**Step 0:** the uncommitted map-editor work (rename, cull, gameplay layers) gets committed before M0 starts. I will ask for the commit at that point.

## Milestones (each one dev-image build + user boot)

### M0 HUD meter fix (~1 d)
- First check the premise: decode bitmap 1220 seq 1 (`build/hud_test --dump rifle`). Byte 0 should hold 60 thresholds (4·n) for the rifle and 12 for the pistol.
- Change `export_hud_sprites.py meter_pips` to threshold on byte 0, masked by byte 1 > 0.
- Change `draw_pips` to lerp `min->max` by the pip threshold.
- Apply OpenCE `fade` (dim behind lit texels to 0.75) as darker lit colours.
- OpenCE references: `hud_weapon.c render_weapon_hud` 1356/1749, `hud_draw.c hud_draw_meter` 1863, combiner `rasterizer_xbox_dynavobgeom.c:422-481`.
- Rewrite `docs/archive/feature/HUD.md` adaptation 2. It is wrong about the shield.
- Tests: `tests/test_hud.py`. Tighten `test_pip_budget`, and assert that one round costs exactly one pip group for the rifle and the pistol.

### M1 data foundation (~3 d)
- **Markers:** `convert_models.py` emits the gbxmodel model-level markers (instance 0) into the existing 68 B DCMD marker record. Copy the lookup from `cinematic_markers.Markers.marker`. Verify that the DCMD node order equals the tag node order before using it.
- **Per-weapon table:** a new build step writes `weapons.bin` by walking weap → triggers → projectile → damage, firing effects and their snd!, and material responses. Extend the walk in `rumble.c:102 damage_tag_for_variant` (offsets `WEAPON_TRIGGERS=1276`, `TRIGGER_PROJECTILE=148`) on the tool side. Fields:
  - rate, error, projectiles per shot, magazine, heat/battery, overcharge;
  - FP model and anims;
  - fire, reload and empty sounds.
- **Variant table:** a new DCAM section keyed by `variant_tag` → weapon, hand marker name (from the antr class), weapon label, grenade type and count range, and dialogue (udlg) tag. Source: OpenCE `actors.c:2388 actor_customize_unit`.
- **Runtime:**
  - `weapon_t` generalised to N kinds loaded from `weapons.bin`.
  - `aim_tags.c` loads all weapons.
  - Pickups are matched by tag id instead of substring (`populate_pickups`, `level.c:3644`).
- Tests:
  - marker round trip;
  - `weapons.bin` golden values for the pistol, rifle and plasma pistol/rifle;
  - variant table for all a10 actv tags.

### M2 NPCs hold weapons as sprites (~3 d)
- **Attach helper:**
  - Factor `node_world()` out of `cinematic_mount`.
  - Capture the hand node matrix from the `skin[]` that `draw_models` already computes.
  - Beyond `MODEL_ANIM_FAR`, use the bind-pose hand.
- **Weapon cards:**
  - The weapon card's basis is the hand's world matrix; draw it with `draw_cards`.
  - Bias 0 (the default `CARD_BIAS` would pull the gun in front of the body).
  - Pin the weapon atlases whenever armed actors are resident.
  - Re-bake the weapon atlases at 64 px cells; 32 px is blurry up close.
- **Stance and crew:**
  - Idle and move clips are chosen by weapon class (rifle or pistol) from the weapon label. OpenCE `units.c:7675 unit_ready_desired_weapon`, `:8151`.
  - Crew carrying pistols may fire. Remove the `GP_CREW` gate at `gameplay.c:377` when the variant has a weapon.
- **Departure:** OpenCE attaches a mesh (`objects.c:4126 object_attach_to_marker`). The sprite saves about 650 tris per armed actor against `OBJECT_VERTEX_BUDGET` at 16 fps. It is labelled in `docs/archive/graphics/IMPOSTORS.md`.

### M3 weapons, grenades, projectiles, effects (~2 wk)
- **Player weapons:**
  - Plasma pistol: heat, battery, trigger-2 overcharge.
  - Plasma rifle.
  - Load all FP rigs.
  - Only the held weapon plus the swap target stay resident in RAM.
- **FP states:** throw-grenade, melee, overheat, put-away (`fp_weapon.c` `state_slot`/`set_state`). OpenCE `first_person_weapons.c:2289`.
- **Projectile pool:** generalise `gameplay_grenade_t`, capped at 16 live projectiles.
  - Plasma bolts are real projectiles. OpenCE `projectiles.c projectile_update` 665 / `projectile_collision` 1501.
  - The rifle and pistol stay hitscan, with a cosmetic tracer.
  - Grenades:
    - drawn as models 2113/3042;
    - bounce;
    - fuse from the tag;
    - the plasma grenade sticks;
    - throw origin is the hand marker.
  - OpenCE `units.c unit_throw_grenade_begin` 4482 → `_release` 11837.
- **Effects:**
  - A build-time effe/part → `fx` preset baker replaces the hard-coded `fx_muzzle`/`fx_impact`/`fx_explosion`.
  - Muzzle flash at the weapon "primary trigger" marker.
  - Impact chosen by material.
  - Contrail 1232 as a tracer sprite.
  - A small decal ring.
- **Drops:** dead actors drop their real weapon with randomised rounds (OpenCE `actors.c:3282 actor_died`, `units.c:2707`).
- **Enemy fire:** actors fire their variant weapon (projectile or hitscan per tag) and play its fire sound and muzzle effect.

### M4 death, ping, overlays (~5 d)
- **Persistent per-actor animator:** stop clobbering it in `sync_actor_models`, and add a 3-tick blend.
- **Damage context:** pass hit direction and body part (head or gut sphere) from `gameplay.c:248`.
- **Death selection:**
  - Bake the `unit_damage_animations` index table in `convert_anims.py` and select death and ping clips the OpenCE way. OpenCE `units.c:6545 unit_ping_animation`, `model_animations.c:365`.
  - Hold the last frame; play the airborne death when airborne.
- **Corpse pool:**
  - 16 entries, separate from the 32 actors.
  - Skin frozen after the clip ends.
  - Garbage-collect only off-screen bodies (OpenCE `objects.c:4261` keeps bodies unless memory pressure).
- **Overlays:** the s-ping overlay and the fire overlay on shot. The aiming screen (`aiming_screen_apply`) is ported.
- **Skipped:** limp-noodle physics. That is a CPU departure, documented.
- **Status (2026-10-16): coded, host tested, goes into the dev image at the next rebuild and waits for the user's boot test.** Not
  claimed built, not booted. Evidence, adaptations and tests: [docs/archive/feature/WEAPON_AUDIT.md](../feature/WEAPON_AUDIT.md) "M4 (2026-10-16)"; runtime
  state: [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Actor and player death (M4)"; assets: [docs/archive/reference/ASSETS.md](../reference/ASSETS.md) `DCDA`, `DCFA`,
  player body.
- **Scope added by the user on 2026-10-16:** the full OpenCE player death (the Chief's body plays its death clip, dead camera, revert after 92
  ticks), death plus hard and soft ping plus the fire overlay, a cosmetic (not checkpointed) corpse pool, OpenCE `weapon_drop_delay`.
- **Corrections found while tracing (the bullets above were the first guess):**
  - The blend is **6 ticks** for an ordinary state change (idle <-> move, a hard ping's return: `units.c:10074-10097`) and **3 ticks** only for a
    ping or a kill (`units.c:6840`). The "3-tick blend" above would have been wrong for idle <-> move.
  - The `unit damage` table is 176 entries, `((type*4+dir)*11+part)`, and each entry is the head of a weighted permutation chain (0.5 / 1.0 for
    marine, elite, grunt; 1/3, 2/3, 1 for the cyborg); it is baked as `DCDA`, not a name lookup, because the data has fallbacks a name lookup
    cannot reproduce (marine h-ping back head is "h-ping back chest"; elite and grunt h-kill left / right reuse the s-kill clips; a grunt's h-kill
    right is "s-kill front gut"; grunts have no soft ping at all; the cyborg has no hard ping).
  - A dying biped holds frame **count - 2**, never the last frame (`units.c:10398-10438`), and its root motion (`frame_info`, world units per
    tick) is applied for frames 0..count-2 (`bipeds.c:biped_update_moving`).
  - The soft ping is an **overlay** (the s-ping clips are overlay clips), the hard ping replaces the base and returns to locomotion at the end of
    its clip. Marines hard ping on any body damage (threshold 0), elites at 0.3 or when the shield breaks, grunts at 0.25.
  - Hit part: OpenCE reads it from the struck collision node (`damage.c:1728`); the node -> part table is in the cache ('name thing' at node offset
    50) and is identical for marine, elite, grunt and cyborg. The Dreamcast still takes the part from the hit height (0.78 head, 0.50 chest); see
    docs/archive/feature/WEAPON_AUDIT.md.
  - The damage direction is the damage's **travel** direction (source -> target), so a shot along the unit's facing is "back".
  - The player's death is not a freeze: the world keeps running for 92 ticks (3.067 s), the dead camera is real-time and eased, and OpenCE has no
    "YOU DIED" text, fade or red rectangle. The port's old text and rectangle are removed.
  - The cyborg graph (778 KB, 195 clips) is already in every map's `anims.pak`; the body costs 824 KB RAM and 7.5 KB VRAM (docs/archive/reference/ASSETS.md). The fall back
    if it cannot fit is the camera-only dead camera.

### M5 AI vocals and combat sound (~6 d)
- **`sfx_play` changes:**
  - Distance volume and pan from the camera.
  - OpenCE permutation choice (`sound_definitions.c:227`).
- **Combat sounds:**
  - explosion 1617/2006;
  - throw and bounce 3021/3027/3034;
  - ricochet, flesh hit and shield hit;
  - bodyfall;
  - per-weapon fire.
  - All preloaded per BSP.
- **Voice packs:**
  - New `sfx_aivox` pak per voice: 1-2 permutations per slot at 11025 Hz.
  - Only voices spawned in the current BSP stay pinned; keep 1-2 marine voices.
  - Budget: 1800 KB.
- **`src/ai_vox.c`** ports:
  - `unit_make_damage_sound` (`units.c:735`);
  - `unit_scream` (:895);
  - `unit_speak` (`unit_dialogue.c:607`);
  - a subset of `ai_communication_event` (`ai_communication.c:5770`): sighted enemy, grenade throw/sighted, alert, lost contact, with team timers.
  - The voice table comes from `unit_find_dialogue_variant` (`unit_dialogue.c:1120`).

### M6 VMU campaign save (~4 d)
- **Format:** versioned, field by field (never a struct dump), plus RLE. Target 30 blocks or fewer.
  - Header: magic, version, map id, difficulty, `package_id`, CRC.
  - Body: `campaign_snapshot_t`, a compact `gameplay_t`, device values only, `weapon_t`, and tutorial state (currently missing from checkpoints).
- **File:** `HALOSAV`, with a 32x32 icon from `make_vmu_icon.py`. Messages for "card full" and "no VMU".
- **Writes:** on abandon or quit to menu (OpenCE `game_state_save_to_persistent_storage`, `game_state.c:390`, writes the last checkpoint) and on map won.
- **Continue:** a title "Continue" reads the header, loads that map, deserialises into `checkpoint`, then restores (OpenCE `game_state_try_and_load_from_persistent_storage`, `game_state.c:1004`).
- Tests: round trip, bad CRC, package mismatch, size cap.

### M7 multi-map pipeline, 2-disc layout, Alpha (~2 wk)
- **Runtime paths:**
  - A `map_root()` path helper replaces every `/cd/a10/` literal (`level.c`, `aim_tags.c`, `hud_game.c`, `rumble.c`, `sfx.c`, `cinematic.c`, `dialogue.c`, `video.c`).
  - BSP name tables (`campaign.c:480`, `level.c:4509`) are read from the data.
  - Cinematics take N scenes instead of a fixed 3 (`cinematic.c:12,296`).
- **Build:** `build_a10.py` → `build_map.py --map X`, with a per-map config (BSP list, scenes, threads). The other converters are already generic once `--map` is passed.
- **Shared tag pack:** a `common/` pak per disc, keyed by tag path (weapons, characters, FP, globals, shared sfx, models), plus a small pak per map. Measure the overlap first with a tag-path census across the 10 maps.
- **Dialogue at 11025 Hz:** dialogue and cutscene voice audio (`convert_audio.py category()`). Saves about 33 MB on a10. Departure: disc capacity, documented in `docs/archive/audio/AUDIO.md`.
- **Discs:**
  - Two staging dirs and two CDIs (`halo-dce-dev-d1.cdi`, `-d2.cdi`), with `mkdcdisc -N` to drop padding.
  - Fail the build if a disc's payload is over 680 MB.
  - Disc id file. After b40 is won: save to VMU, then "Insert Disc 2". Disc 2's title offers Continue from the VMU.
- **Menu:**
  - Map select (`menu.c:110` PAGE_CAMPAIGN, `main.c:208`).
  - An "ALPHA" banner on map select and on `loading_show` for any non-a10 map.
  - Next-map progression on win (OpenCE `main.c:2384 main_won_map_private`) replaces `campaign_thanks`.
- **Verify:** each disc's size report, and a10 output unchanged.

### M8 perf gate (~1 wk; blocks MP and outdoor maps)
- Gameplay currently measures 16 fps (PERF-01). Profile the worst a10 encounters and get a stable 30 fps, or document a measured floor. That covers the plan's phase 11 gate.
- Any split-screen budget work builds on this.

### M9 HSC census + generic campaign compiler (~1 wk)
- `hsc_census.py` (extends `inspect_campaign.py`) lists each map's script calls against OpenCE `hs.c`.
- Split `convert_campaign.py` into a generic thread compiler plus a per-map override (a10 stays byte-identical).
- Raise the track limit; dormant scripts become wakeable tracks.
- New ops:
  - Vehicles: enter, exit, `load_magic`, seat tests.
  - AI: `ai_place`, `ai_attach`, `ai_go_to_vehicle`.
  - `recording_play*`, `objects_attach`, `object_teleport`, `unit_open`/`unit_close`.
- **Alpha maps:** unsupported ops are skipped and logged in `runtime_audit.json`. For a10 they still fail closed. This is a labelled departure.

### M10 vehicle core: Warthog driver (~2 wk)
- `src/vehicle.c` (about 8 resident) runs mass-point physics.
  - OpenCE `vehicles.c vehicle_update` ~2449, `update_human_jeep_physics`, `update_suspension`.
  - `physics/physics.c physics_update_new`, `friction_evaluate`.
- Seats: `units.c unit_find_nearby_seat` 5132, `unit_enter_seat` 3050, `unit_try_and_exit_seat` 4855.
- Follow camera: `camera/following_camera.c`.
- Tools: export `phys` mass points, seats, and vehicle antr from the tags.
- Collision: a sphere-sweep for mass points in `collision.c`.

### M11 other vehicles (~2 wk)
- Warthog gunner and passenger, with the turret going through the M3 weapon path.
- Ghost (`update_alien_scout_physics`).
- Scorpion (`update_human_tank_physics`).
- Banshee (`update_alien_fighter_physics`).
- Collision damage.
- Measure the cost of 4 vehicles in view.

### M12 multiplayer 2P Slayer on Blood Gulch (~2 wk)
- Gameplay holds `players[N]`, and controls read Maple ports A-D.
- Render once per viewport, tile-aligned for the PVR (2P side-by-side split at x=320, or top/bottom with a 32 px divider).
- HUD laid out per viewport.
- `src/game_engine.c`: Slayer, spawn rating, and item and vehicle respawn.
  - OpenCE `game_engine.c` (should_spawn 9298, starting rating 7524, vehicle respawn 4722).
  - `game_engine_slayer.c`.
  - `main.c compute_window_bounds` 1362.
- MP setup menu.
- **Gate:** at least 12 fps per screen. If missed, cut the far clip.
- **Player cap:** 2 on vehicle and outdoor maps. 3-4 only on small indoor maps (Chill Out, Prisoner, Derelict, Hang 'Em High), as an experimental mode with a reduced far clip. Departure for PVR and SH4 cost (OpenCE allows 4).

### M13 MP game types + all 13 MP maps (~2 wk)
- Game types: CTF, Oddball, King, Race (`game_engine_ctf/oddball/king/race.c`).
- Maps: bloodgulch, beavercreek, sidewinder, damnation, ratrace, prisoner, hangemhigh, chillout, carousel, boardingaction, putput, longest, wizard.
- All of them go on both discs, inside each disc's budget.

### M14 AI foundation (~2 wk)
- BSP pathfinding (`ai/path.c`, `path_structure_bsp.c`, exported by `convert_bsp.py`) replaces authored waypoints on the new maps.
- Vehicle AI: `ai/action_vehicle.c`, `actor_type_mounted_weapon.c`.
- `GP_MAX_ACTORS` goes to 48 only if RAM allows after measuring.

### M15 new actor types (~3 wk)
- Jackal: shield region, `objects/damage.c`.
- Hunter: back weak point, fuel rod.
- Flood: infection swarm capped at 12, combat form reanimating from the M4 corpses, carrier.
- Sentinel and Enforcer: flight and beam.
- Monitor: scripted.
- Actor-type dispatch modelled on `ai/actor_types.c`.

### M16 dropships and recordings (~1 wk)
- Recorded animations as unit control input (OpenCE `recorded_animation_playback.c`).
- `vehicle_unload` and `ai_exit_vehicle`.
- Pelican carrying a Warthog via `objects_attach`.

### M17+ one Alpha campaign map per milestone (~1-3 wk each)
- Order:
  - Disc 1: a30, b30, a50, b40.
  - Disc 2: c10, c20, c40, d20, d40.
- Each map gets:
  - its census backlog;
  - its cinematics;
  - start-to-`game_won` on the emulator;
  - peak RAM at or below 15 MB;
  - the VMU save on map won.

## Effort
| Block | Estimate |
|---|---|
| M0-M6 (a10 becomes real Halo) | ~5-6 wk |
| M7-M9 (pipeline, discs, perf, compiler) | ~4 wk |
| M10-M13 (vehicles + MP) | ~8 wk |
| M14-M16 (AI + dropships) | ~6 wk |
| M17+ (9 maps) | ~3-5 months |

## Verification (every milestone)
- **Host suites:** `python -m unittest discover -s tests -p 'test_*.py'`, plus the C host tests (`build/*_test.exe`), using the PATH from host-test-env. The editor suites run with `QT_QPA_PLATFORM=offscreen`.
- **Dev image:** `tools/build-game.ps1` with `CDI_OUT=out/halo-dce-dev.cdi` (per disc from M7 on). The user boots it in Demul; I never boot. Promote only when the user says so.
- **Records:** each milestone records:
  - its OpenCE trace and departures in its doc (`docs/archive/feature/HUD.md`, `docs/archive/feature/WEAPON_AUDIT.md`, `docs/archive/graphics/IMPOSTORS.md`, `docs/archive/audio/AUDIO.md`, `docs/archive/campaign/CHECKPOINT_AUDIT.md`, `docs/archive/campaign/CAMPAIGN_RUNTIME.md`, and a new `docs/archive/feature/VEHICLES.md` and `MULTIPLAYER.md`);
  - budget numbers (RAM, VRAM, AICA, frame time from the debug overlay);
  - test evidence.
- **Checks the user does on each boot:**
  - **M0:** one bullet disappears per shot, and the meter doesn't fade.
  - **M2:** every marine, grunt and elite visibly holds the right gun.
  - **M3:** a thrown grenade is visible and bounces; plasma bolts glow.
  - **M4:** bodies fall and stay; pings flinch; weapons drop a moment after the fall starts; the Chief's dead camera and the revert after 92 ticks (full list in ROADMAP.md).
  - **M5:** grunts scream and marines call out.
  - **M6:** power off, then Continue.
  - **M7:** disc 1 → disc 2 swap.
  - **M12:** 2 controllers in split-screen.
