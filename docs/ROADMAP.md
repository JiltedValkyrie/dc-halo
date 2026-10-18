# Roadmap and status

Start here after a context reset. This file is the live status of the full-game plan; update it at the end of every milestone or
sub-phase (status, date, what the user verified on boot, what comes next).

- Full plan (approved 2026-10-15, background and per-milestone design): [plans/FULL_GAME_PLAN.md](plans/FULL_GAME_PLAN.md)
- Current specs in progress: [plans/weapons/SPEC.md](plans/weapons/SPEC.md), [plans/doors/SPEC.md](plans/doors/SPEC.md)
- Rules: [../AGENTS.md](../AGENTS.md) (OpenCE authoritative, SH4ZAM math, dev image only, never boot the emulator)

Status words: **todo**, **next**, **wip**, **coded** (host tests pass, in dev image), **booted** (user booted the dev image and
accepted it), **promoted** (copied to `out/halo-dce.cdi`, only on the user's word), **skipped**.

## Milestones

| M | What | Status | Doc |
|---|---|---|---|
| M0 | HUD meter: per-round thresholds from byte 0, OpenCE combiner colours | coded, in dev image | [HUD.md](HUD.md) adaptation 2 |
| M1 | Model markers, weapons.bin (DCWP v2), variant table, per-weapon sounds, pickups by tag | coded, in dev image | [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M1 |
| M2 | NPCs hold weapons as cards at the hand marker; stance clips by weapon class | booted 2026-10-15 ("fine") | [IMPOSTORS.md](IMPOSTORS.md) Held weapons, [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M2 |
| M7 | All 10 maps, level select, Alpha banner, map.bin v2, generic sky, DCAM v3, sbsp strip, dialogue 11025 Hz, PC-only files kept off disc | booted 2026-10-16 (user booted the dev image) | [MAPS.md](MAPS.md), [AUDIO.md](AUDIO.md) |
| D | Doors and device machines as OpenCE: groups, tag speeds, script events, animated panels, collision follows the panels. A10 and all ten maps (same converter) | **coded** (host tested, in dev image out/halo-dce-dev.cdi) | [plans/doors/SPEC.md](plans/doors/SPEC.md), [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Devices |
| W | All 8 player weapons (sniper, shotgun, rocket, needler + the 4 a10 ones), 2-slot inventory, projectile pool. Pulled forward from M3 by the user | W1-W9 coded 2026-10-16, in dev image, **waiting for the user's boot test** | [plans/weapons/SPEC.md](plans/weapons/SPEC.md) |
| M3 | Rest of M3: FP throw/melee/overheat states, grenade models + bounce, tag-driven fx baker, material impacts, enemy fire effects | todo (after W) | plan M3 |
| M4 | Death, hard/soft ping, fire overlay, persistent per-actor animator, corpse pool, player death (Chief body, dead camera, 92-tick revert) | **coded** 2026-10-16 (host tested); in the dev image after the next rebuild, **waiting for the user's boot test** | [WEAPON_AUDIT.md](WEAPON_AUDIT.md) M4, [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Actor and player death |
| M5 | AI vocals and combat sound (`ai_vox.c`, positional sfx) | todo | plan M5 |
| M6 | VMU campaign save (quit-to-menu + map won), CAMPAIGN page Continue; the disc swap rides on the won save (Continue starts the next map) | **coded** (host tested, in dev image out/halo-dce-dev.cdi, not booted) | [SAVEGAME.md](SAVEGAME.md) |
| M8 | Perf gate (16 fps now, target stable 30 or a measured floor); outdoor map perf | todo | plan M8 |
| M9 | HSC census + generic campaign compiler; **shared tag pack per disc** (deferred here from M7) | todo | plan M9 |
| M10-11 | Vehicles: Warthog core, then gunner, Ghost, Scorpion, Banshee | todo | plan M10-11 |
| M12-13 | Multiplayer: 2P Slayer on Blood Gulch, then game types + 13 MP maps | todo | plan M12-13 |
| M14-16 | AI pathfinding/vehicle AI, new actor types (Jackal, Hunter, Flood, Sentinel), dropships/recordings | todo | plan M14-16 |
| M17+ | One Alpha map at a time to full campaign: a30, b30, a50, b40, then disc 2 | todo | plan M17+ |

The user skipped M3 once ("Just skip m3. Make all maps available and with level select. Then do M3."), so M7 ran before M3, and
then asked for the extra weapons first ("Add those weapons first").

## a10 mission gaps (2026-10-16, coded, in the dev image, not booted)

The scripted gaps of a10 are filled; every row has its OpenCE trace and its remaining difference in [CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)
("a10 script gaps filled", "AI orders...", "The opening"), [HUD.md](HUD.md), [CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md), [SAVEGAME.md](SAVEGAME.md).

* Done: waypoint nav points; the collision flank-bump fix; `effect_new`, actor staging flags, `wake`, NPC volume tests, `objects_can_see_*`, `game_all_quiet`;
  help text, objectives, the PAGE_HELP screen, checkpoints as requests (`autosave.c`); `object_create/destroy` (`objects.bin`); AI (`ai.c`, `ai_nav.c`, `ai.bin`:
  command lists, squads, firing positions, migration, A* over the cluster graph); conversations bound to actors; chapter titles, fades, the letterbox;
  camera shake; music alternates; ambient flavor scripts; the real `tutorial_setup` / `fast_setup` (input lock, vitality, the zapper flash, look and accept tests,
  the scripted camera, `cameras.bin`); recorded biped movement in x10 (`recorded_paths.py`, `cinematic_paths.bin`); the VMU save and CONTINUE (M6).
* Not done, and why: the cryo tube and the cyborg's `CT-driver exit` clip are not drawn (campaign mode has no vehicle placements and the cyborg model is not
  resident in a level; the opening shows the room with the scripted camera moving); vehicle recordings (bombers, pelicans, the scorpion: 23 plays) hold a pose
  (vehicle simulation is M10-11 / M14-16); the screen filters of `cinematic_screen_effect_*`; actor speech is placed nowhere; seated bridge crew
  (`vehicle_load_magic`); `ai_conversation` actors do not walk to the player.
* To check on the boot: the Normal opening (voice lines, prompts, HUD pieces appearing one by one, the zap flash, the camera move and fades at the
  tube exit), the marines walking their command lists, the x10 crew and Keyes walking, camera shake in the airlocks, Continue after quitting to the title.

## Weapon expansion (W) phases

Spec: [plans/weapons/SPEC.md](plans/weapons/SPEC.md). Decisions D1-D6 there are settled (8 kinds in order pistol, AR, plasma
pistol, plasma rifle, sniper, shotgun, rocket, needler; hitscan below 4.0 wu/tick; one 64-slot projectile pool; 2-slot inventory,
hold reload 7+ ticks to swap; FP rigs resident per BSP; AI projectiles last).

| Phase | What | Status |
|---|---|---|
| W1 | weapons.bin v3 (v4 since 2026-10-17, v3 is refused by the loader): 8 kinds, projectile + response tables, FP slots 11/23-25, zoom fields, header 48 B | **coded** 2026-10-16 (host tested, all 10 maps re-exported, in dev image out/halo-dce-dev.cdi, not booted); see [WEAPON_AUDIT.md](WEAPON_AUDIT.md) W1 |
| W2 | Two-slot inventory, swap, ready lockout, shotgun shell reload | **coded** 2026-10-16 (host tested, in dev image, not booted) |
| W3 | Pickups, swap prompt, drops (player and actor death), dropped-weapon drawing, grenade type switch | **coded** (same) |
| W4 | Projectile pool replacing grenades: homing, attach, area damage, needler super-combine | **coded** (same) |
| W5 | Player firing: error cone, pellets, distance damage, overpenetration, zoom, charged bolt | **coded** (same) |
| W6 | FP rigs for all kinds (shared hands), convert_anims WEAPONS, per-map FP budget | **coded** (same; per-BSP fallback not built) |
| W7 | Projectile/tracer rendering, per-map fx sheets | **coded** (same) |
| W8 | AI projectiles behind `GP_AI_PROJECTILES` | **coded** (same); reworked 2026-10-17: OpenCE burst aim model, 8 in flight, damage through the OpenCE chain (see "Difficulty, enemy fire and headshots") |
| W9 | Tests, docs (departures into WEAPON_AUDIT.md) | **coded**: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) W2-W8; waits for the user's bulk boot test |

## Doors and device machines (D)

Spec: [plans/doors/SPEC.md](plans/doors/SPEC.md) (OpenCE evidence table, as-built differences). Done in code: DCAM v4, OpenCE group
model in `devices.c`, six script events, `DCDV` + machine graphs, `pose_device` drawing, `DCD2` collision with live pose. Not done:
rebuild every map, stage, dev image, user boot. Do not build the dev image before the maps are rebuilt (`campaign_load` rejects v3).

Rebuild: `python tools/assets/build_a10.py --only campaign-runtime,door-collision,anims`, then
`python tools/assets/build_map.py --all --only campaign-runtime,door-collision,anims`, then `build_a10.py --stage-only`.

To check on boot: small doors open when approached (0.8 s) and close about 1.5 s after the player leaves; blast doors stay as
scripts leave them and take 14 s when scripted; the half gate stays half and is crouchable; a closed door blocks, an open one does
not, a moving one blocks where its panels are; doors behind the player stay shut after `mission_bsp`; a `space_battle` machine
must not open from far away (radius 100 rule unchecked); doors really animate (the baked clip must be an overlay, unverified).

Follow-ups (out of scope for D):

- F1 controls (`ctrl`): action key, `device_frontfacing`, `device_can_change_position`, `control_toggle` on the position group.
  Maps a30, a50, b30, b40, c10, c40, d40 (a10 has none).
- F2 elevators (`mach` flag bit2): carry bipeds by the elevator node delta (`units/bipeds.c:3003-3030`).
- F3 door effects: open/close/opened/closed/depowered/repowered effects via positional `sfx_play`; the `locked` cue.
- F4 `objcoll` wiring is separate work; do not break it.
- F5 `device_group_change_only_once_more_set`, `device_one_sided_set`, `device_set_never_appears_locked` events when a map's
  scripts need them (a10 does not); non-door machine collision.

## Death, pings and corpses (M4)

Evidence, departures and tests: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "M4 (2026-10-16)"; runtime state and lifetimes:
[CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Actor and player death (M4)"; checkpoint behaviour: [CHECKPOINT_AUDIT.md](CHECKPOINT_AUDIT.md);
assets `DCDA`, `DCFA` and the Chief's body: [ASSETS.md](ASSETS.md). Coded and host tested, not claimed built into an image, not booted.

Rebuild before the dev image (the other maps' `anims.pak` have no `DCDA` / `DCFA` rows yet): `python tools/assets/build_a10.py --only anims`,
`python tools/assets/build_map.py --all --only anims` (prints the player body budget line per map and fails if a piece is missing),
`python tools/assets/build_a10.py --stage-only`, then `.\tools\build-game.ps1` (writes `out/halo-dce-dev.cdi` only).

To check on boot: bodies fall in the direction of the shot (shoot one from behind, from the front, in the head) and **stay** on the floor, they
do not vanish after a second; marines flinch on any hit to the body, elites on shield hits and when the shield breaks, grunts only after a
quarter of their health; a killed actor's weapon drops a moment after the fall starts and can be picked up; idle and walking actors blend
instead of snapping; autosave waits until a falling body has finished; kill more than 15 actors and the oldest bodies are the ones that go;
shooting actors show the recoil overlay (and keep it while walking and shooting). When the player dies: the weapon and HUD panels go at once, the Chief's body falls in third person, the camera snaps to the body
and pulls back for about 3 s with the world still running, there is no "YOU DIED" text and no red rectangle, and the checkpoint loads about
3 s after the death (92 game ticks; pausing extends it); with no checkpoint (every Alpha map) the map restarts at its start point. Read the
VERBOSE PEAK on a10b: the Chief's body costs 824 KB of RAM and 7.5 KB of VRAM (fallback if too much: the camera-only dead camera).

Known differences (all in WEAPON_AUDIT.md): the hit part comes from the hit height, not the collision node (a better table exists in the cache, not
used); no limp-noodle physics; no airborne death; no root motion for a hard ping; the 16-body ring evicts the oldest when all were seen;
bodies are not checkpointed and cannot be hit; `DCDA` rows only exist in the maps rebuilt with `--only anims`.

## Difficulty, enemy fire and headshots (2026-10-17)

User report: Normal feels like Legendary, enemy aim is too good, headshots do no extra damage. Root cause, OpenCE trace, the matg table, the
per-difficulty numbers and every departure: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Difficulty, enemy fire and headshots (2026-10-17)". In short:
`weapons.bin` is DCWP v4 (difficulty rows, per-variant firing and vitality data, jpt! material modifiers, per-unit bodies with height bands, the
cyborg 75 / 75); `gameplay.c` runs one OpenCE damage chain and the OpenCE burst aim model (`src/ai_fire.h`); the invented `0.65 + 0.25 d`
enemy scale, the `40 + 12 d` accuracy roll and the 100 / 100 player are gone. Coded and host tested; not in an image, not booted, not
play-tested.

Rebuild before the dev image: the staged `assets_build/disc/<map>/weapons.bin` files are still v3 and the v4 loader refuses them (the game would
fall back to the built-in pistol and rifle with no variant tables). Re-export is done for `assets_build/<map>/`; run
`python tools/assets/build_a10.py --stage-only` (or `build_map.py --stage`), then `.	oolsuild-game.ps1` (writes `out/halo-dce-dev.cdi` only).

To check on boot (HYPOTHESES until played):

- Normal enemies hit about half as hard as before and miss at range: a Normal elite does about 22 dps on a shield and 5 on the body (it was 27 on
  both and never missed), a Normal grunt about 3 (was 13), a hostile marine about 9 (was 6.5, but it now misses at range). Bursts, not a steady
  stream: a first-burst delay, then a pause.
- Easy, Normal and Legendary feel distinct (Normal about 11-19% of Legendary's damage per second; Easy about a fifth of Normal): enemies
  have more or less health and shield (elite 60 / 100 / 120 / 140), shoot faster and straighter on Legendary.
- A pistol (or sniper) head shot kills: on an elite only once the shield is down (about six pistol shots); a marine dies to one head shot through its
  shield; a grunt dies to a head shot from the FRONT only (from behind or the side the methane tank covers the head); jackals are the suspect case
  (the head band is the very top of the capsule, and their shield takes nothing from the pistol). The assault rifle, shotgun and plasma never headshot.
- Marines and elites flinch less: they have real shields now (marine 45, elite 100), so the first hits are soft pings or nothing.
- The player's shield takes 6 s after the last hit to start recharging, then 4 s to fill on Normal (8 / 2.7 / 2 s on Easy / Hard / Legendary);
  player pools are 60 / 75 / 90 / 105 (so Easy enemies hit 0.3x a smaller pool, Legendary 1.8x a bigger one).
- The tutorial (a10, Normal) still shows 100 health and 75 shield; every other map starts at the cyborg's 75 / 75.
- Player weapon balance shifted (OpenCE's material modifiers): plasma rifle bolts hurt elite shields twice as much, the pistol is weaker
  against them (0.8), the pistol and sniper do nothing to a jackal shield.
- Open decision: jackal head shots (GP_HEADSHOT_EXTENT 1 or a wider band), see WEAPON_AUDIT.md.

## Open items carried forward

- Start points for non-start BSPs on Alpha maps are not floor-snapped.
- Outdoor map performance not measured; sky parts use the base map only.
- Detail pass ([DETAIL_MAPS.md](DETAIL_MAPS.md), coded 2026-10-16, not booted; a30/b30 not rebuilt as DCBS v5 yet): fill-rate unmeasured,
  blended ground single layer, tree boughs none. Far ground ~3.5% dark from 565 grey (unverified).
- Detail slider + fade and object detail (DCMD v2, coded, not booted): needs models.pak v2 and a card rebake. Check on a30/b30
  boulders and pine trunks for z-fighting or floating detail, and the fade band at several DETAIL DISTANCE values.
- Resolution and quality presets (2026-10-16, booted and approved, promoted): the render-to-texture scaler is removed (it ran slower than 640x480: 26 fps at 100%,
  21 at 25%). VIDEO > RESOLUTION is now 640x480 or the real 320x240 video mode ([CONTROLS.md](CONTROLS.md), `level_pvr_start`). Check on
  hardware and in the emulator: the switch at level and cutscene start, HUD/text/pause menu/loading screens at 320x240, fps, HALOCFG v4
  migration. Option on the table: more modes (768x480 interlaced exists in KOS; 800x600 does not on real hardware).
- VIDEO MORE options and HALOCFG v3 ([CONTROLS.md](CONTROLS.md)): check they apply after resume and survive a VMU save and reload.
  Draw distance 60% may show the background colour sooner on fog-matched maps.
- Object collision ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md), coded, not booted): build and stage `objcoll.pak` (v2) for every
  map. Check blocked by rocks and trees, standing on boulders, walking through shrubs, a10 barricades and doorways. Perm 0 instead
  of OpenCE's random permutation; script-created placements never become solid.
- Culling pass ([CULLING.md](CULLING.md) 2026-10-16, booted and approved 2026-10-16, promoted to halo-dce.cdi): objects take OpenCE's portal-flood
  cluster list and a portal-rectangle test; BSP chunks split per sbsp subcluster cell (a10a 218 -> 642 chunks). User: cutscenes
  at 100% resolution and max settings now beat the old 50% with lower settings. Approved in play 2026-10-16 (was to check: actors no longer drawn
  through walls, Tris facing a wall, no popping of objects at doorways or of world pieces at room edges).
- Footsteps ([AUDIO.md](AUDIO.md) "Footsteps", coded, not booted): listen for cadence (3 steps/s stand, 2/s crouch), the materials on a10 (metal), a30 (dirt)
  and b30 (water), the stop scuff, jump and ledge landing, actors' steps on a10, silent scenery floors (crates, bridges), and that real ground is not NONE.
- Vocals ([AUDIO.md](AUDIO.md) "Vocals", coded, not booted, a10 only): listen for the first-contact shout (108/109) and the 6 s re-sight
  line (110), pain on hits (not on every hit: minor pain has a 15 tick cooldown and 3-sound limit), the one major-pain cry, death
  quiet/violent/flying/instant, a plasma grenade stuck on a grunt or jackal (scream), idle chatter of grunts and elites (3-7 s), lines
  dropped while a scripted line plays, and that marines have 2 voices per BSP. Not done: animation sounds (step 9), flood.
- Release build: two CDIs (Makefile `DISC=1/2`), `mkdcdisc -N` to drop padding, fail if a disc payload > 680 MB.
- All work since commit `f8c265a` is uncommitted. Commit only when the user asks.

## User decisions (standing)

- NPC weapons are sprite cards (vertex budget departure).
- All maps get vehicles; every map except a10 shows the "Alpha" warning.
- Two discs. Disc 1: a10, a30, a50, b30, b40 + MP. Disc 2: c10, c20, c40, d20, d40 + same MP. Dev image is ONE CDI with all 10 maps.
- All dialogue 11025 Hz mono. A shared tag pack per disc is vital (M9).
- VMU save on quit-to-menu and on map won.
- Multiplayer is built (2P cap on vehicle/outdoor maps).
- The map editor and every file of it (json, reports, previews) stay on the PC; the disc holds runtime binaries only.
- Autopilot: make executive decisions from these choices, build the dev image, the user boots it.

## How to build and test

- Host tests (Bash): `PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests`
  (editor suites need `QT_QPA_PLATFORM=offscreen`). 609 tests green on 2026-10-16.
- Rebuild one Alpha map: `python tools/assets/build_map.py --map a30` (`--all`, `--only step,step`, `--skip-audio`).
- a10 + staging: `python tools/assets/build_a10.py` (`--stage-only` restages every built map into `assets_build/disc`).
- Dev image (PowerShell, repo root): `.\tools\build-game.ps1` writes `out/halo-dce-dev.cdi`. If make says nothing to do after a
  restage, delete `out/halo-dce-dev.cdi` (never `halo-dce.cdi`). Use `-SkipProfileBake` when the map editor is open.
- Harness tests regex-copy functions from `src/level.c`; when level.c gains a symbol they use, add a stub in the fixture.

## Log

- 2026-10-15: plan approved; M0, M1, M2 coded; M2 booted "fine".
- 2026-10-16: M7 coded (all 10 maps, 574 MB staged); PC-only files removed from the disc; weapon spec approved; this file added. All 24 hand-written docs
  audited against the code and brought up to date (none obsolete enough to delete). Detail map pass coded (VIS-08, DCBS v5,
  128 px faded detail maps, TR multiply layers); not booted. Later: pipelined RTT and wait accounting, default 100%, VIDEO MORE
  page (HALOCFG v3), detail distance slider with fade, object detail (DCMD v2), scenery collision (objcoll.pak, DCOC v2) and the
  door collision region fix. All coded and host tested, ELF links, assets not rebuilt, not booted.
- 2026-10-16: doors pass (D) coded: DCAM v4, OpenCE device model, `DCDV` animation, DCD2 collision. Host tests green except one
  pre-existing editor texture test; dev image built 2026-10-16, not booted.
- 2026-10-16: audio pass (footsteps, ambient, AI vocals), steps 1-2 coded: the sound core (`src/sfx.c`: runtime budget, 24 groups,
  index v2 with loop flag and block table, `sfx_preload_block`, loop voices, per-tag no-repeat) and the index builder
  (`tools/assets/sfx_areas.py`: one group per tag, side files, 'play' group, per-BSP budget gate). Details, OpenCE traces and
  departures in [AUDIO.md](AUDIO.md) "Sound core". No feature uses it yet (footsteps, ambient, vocals are steps 3-8); host tests
  green (`tests/test_sfx.py`, `tests/sfx_test.c`); not in an image, not booted.
- 2026-10-16: audio pass, steps 5-6 (ambient) coded: `tools/assets/ambient_bank.py` (build step `ambient`, before `sfx`, in
  `build_map.py` and `build_a10.py`; all ten maps built: bed loops, ssce loops, details, PAS tables as `sfx/ambient.bin` + play
  blocks) and `src/ambient.c` (bed per OpenCE `game_sound_update`, nearest-2 scenery loops by PAS and distance, details, ducking,
  pause; hooks in `level.c` after the sfx preloads, per frame, in the pauses and before every `sfx_shutdown`). Trace, departures and
  the by-ear list in [AUDIO.md](AUDIO.md) "Ambient". Host tests green (`tests/test_ambient.py`, `tests/ambient_test.c`); `level.c` and
  `ambient.c` compile for the SH4; not in an image, not booted, not heard.
- 2026-10-16: audio pass, steps 3-4 (footsteps) coded: DCCB v4 plane/sheet materials (`convert_collision.py`, `collision.c`
  `coll_trace_t.material`), the antr foot frames in the DCN2 rows (`anim_foot_frames`), `tools/assets/export_footsteps.py` (build step
  `footsteps`, before `sfx`, in `build_map.py` and `build_a10.py`: `sfx/footsteps.bin` DCFS + the `footsteps` play block, all ten maps
  exported, 34-205 KB per map at 3 permutations) and `src/footstep.c` (OpenCE foot events on a 30 Hz clock: player on all maps with
  walk/run/shuffle/jump/land, actors on a10; 10 wu cull before the probe, probe 0.15/0.3, 4 per sound with the 200 ms preemption, 6 live;
  hooks in `level.c`). Trace, departures and open points in [AUDIO.md](AUDIO.md) "Footsteps". Host tests green
  (`tests/test_footsteps.py`, `tests/footstep_test.c`, `tests/collision_test.c`); `level.c` and `footstep.c` compile for the SH4; not in an
  image, not booted, not heard. Needs `convert_collision.py` and `convert_anims.py` re-run per map. A flat jump never plays the land
  sound (port jump 1.4 wu/s < OpenCE soft landing 1.5): raising it is a gameplay change for the user to decide.
- 2026-10-16: audio pass, steps 7-8 (vocals, a10) coded: sound class 19 (844 unit dialog tags) moved out of `dialog.bin` into a PC-only
  `aivox.bin` pak (`convert_audio.py category`, `aivox.py split_dialog`: dialog.bin 33.8 -> 3.7 MB, `dialogue_index.bin` rebuilt; the audit
  proves no script, conversation or cutscene plays a class 19 sound), `tools/assets/aivox.py` (build step `aivox`, after `cinematics`
  in `build_a10.py` (it needs `runtime_audit.json` and `cinematics.bin`) and after `audio` in `build_map.py`; LEAN plan `aivox_plan.json`: 7 voices, 84 slots, 411 KB of clips, 155-311 KB resident
  per a10 BSP, one `play` block per voice, `sfx/aivox.bin` DCAV 992 bytes; `sfx_areas.py` reads one side file per exporter) and
  `src/aivox.c` (the OpenCE unit speech machine: priorities, override and queue tables, the pain timers, death/scream/sighted/idle
  speech, team clocks and repeat delays, player rating, scripted-dialogue gate, 3 live voices; `gameplay.c` raises
  `GP_EVENT_ACTOR_HURT/SIGHTED/SCREAM`; hooks in `level.c`). Trace, departures and the by-ear list in [AUDIO.md](AUDIO.md) "Vocals".
  Step 9 (animation sounds, flood) is not done. Host tests green (`tests/test_aivox.py`, `tests/aivox_test.c`, `tests/gameplay_test.c`);
  `aivox.c`, `gameplay.c`, `level.c` compile for the SH4; not in an image, not booted, not heard. Needs `build_a10.py --only aivox,sfx`
  (then `--stage-only`) before the dev image; the a10 audio files were already split in place.
- 2026-10-16: audio pass, OpenCE fidelity review of footsteps, ambient and vocals (re-traced `bipeds.c`, `material_effects.c`,
  `game_sound.c`, `sound_manager.c`, `unit_dialogue.c`, `ai_communication.c`). Fixed in code: AI vocals are mono clips on OpenCE's 3D
  channel, so volume is `min(1, 3 / d)` (cut past 20 wu) and the pan is the `dsound_sdl.c` spatialize formula, not the linear 2D ramp
  and `128 + 90 x side`; a unit's new line stops its own earlier clip (`sound_find_channel` takes over the channel); the player takes no
  steps or stopping scuff during the landing recovery (land state); ambient pan shrinks by d / minimum distance inside the minimum
  distance. Documented as departures: footstep preemption rule, cull centre, one tick animation state lag, no dialogue ducking outside
  the ambient loops, ambient PAS exit/re-entry fades, vocals' encounter based enemy status, missing PVS test in the player rating,
  idle chatter gate (alert mode, dormant) and combat flag proxy ([AUDIO.md](AUDIO.md) Footsteps 8-11, Ambient 8-10, Vocals "Review
  additions"). Host tests green; `aivox.c`, `footstep.c`, `ambient.c` compile for the SH4 without warnings. Not heard.
- 2026-10-16: audio pass, C code review (memory safety, channel leaks, tick logic, KOS use of `sfx.c`, `footstep.c`, `ambient.c`, `aivox.c`, the
  `level.c` hooks, `gameplay.c` events, `collision.c`). Fixed: `ambient_set_paused` now runs out the ramp of loops it already stopped (they hung
  at their volume over the pause menu); `sfx_init` adds its table sizes in 64 bits (a corrupt count could wrap the SH4's 32 bit `size_t`);
  `ambient_init` rejects misaligned bank sections. Regression tests in `tests/ambient_test.c` and `tests/sfx_test.c`. No leak found on the level
  cleanup, cutscene, `level_set_map`, pause and missing-controller paths. Known and left: footstep and vocal clip lengths come from `sfx_duration_ms`, the tag's first
  permutation only. A playing permutation shorter than that one counts as live after it ended, so a later preemption `sfx_stop` could hit a
  reused channel (needs about 32 sounds started in between); a longer one counts as ended early and `aivox_silence` leaves its tail playing
  over the pause menu. Neither seen.
- 2026-10-16: M4 (death, ping, fire overlay, corpses, player death) coded. Bake: `DCDA` (the 176 `unit damage` table, permutation weights, root
  motion, per-biped thresholds; key `0xA0000000 | antr`) and `DCFA` (fire / chamber overlay clips per weapon label; key `0xE0000000 | antr`) in
  `anims.pak`; `tools/assets/player_body.py` checks the Chief's body (824 KB RAM, 7.5 KB VRAM). Code: hit context and damage fractions in
  `gameplay.c`, persistent animators in `gameplay_actor_t` (+3328 B in the checkpoint), `src/corpse.c` (16-body ring), `src/deadcam.c`
  (OpenCE dead camera), pings, deaths, deferred weapon drops and root motion in `level.c`. Corrections found while tracing: idle <-> move blends 6
  ticks (3 is only for a ping or kill), a dying biped holds frame count - 2, the damage direction is the travel direction. A collision node ->
  damage part table exists in the cache but is not used (no per-region collision on the DC). Host tests green except two known failures outside M4;
  `level.c` compiles for the SH4 (`-fsyntax-only`). Not in an image, not booted. Details, OpenCE trace and departures in
  [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "M4 (2026-10-16)". The player's death is the full OpenCE sequence (the Chief's body from the cyborg graph, the dead camera of `src/deadcam.c`, the 92-tick clock of
  `src/death_timer.h`); "YOU DIED" and the red rectangle are gone.
- 2026-10-17: difficulty, enemy fire and headshots coded. Stage 1: `weapons.bin` v4 (`export_weapons.py`, `weapon.h`/`weapon.c`: the 20 matg difficulty
  rows, per-variant actv firing and vitality data resolved through the weapon's firing parameters, jpt! material modifiers, per-unit bodies and
  height bands, the cyborg 75 / 75; the loader refuses v2, v3, v5 and malformed v4; all ten maps re-exported). Stage 2: `gameplay.c` one OpenCE damage
  chain (actv weapon damage modifier, enemy damage by attacker team, shield step, body step, material modifiers, friend divide, headshot instant
  kill of pistol and sniper), vitality scaling by enemy and friend rows, the OpenCE burst aim model (`src/ai_fire.h`), the player's 60 / 75 / 90 / 105
  pools and 6 s shield stun, `GP_AI_MAX_IN_FLIGHT` 3 -> 8. Removed: the `0.65 + 0.25 d` scale, the `40 + 12 d` accuracy roll, flat 8 / 12 / 45
  damage for linked actors. Host tests green (gameplay 50,412 B state, weapon_test 320 checks, test_weapons 32, 913-test suite with the 2 known
  unrelated failures); `gameplay.c` compiles for the SH4 to assembly, no ICE. Not in an image (staged `weapons.bin` is still v3), not booted, not
  play-tested. Details: [WEAPON_AUDIT.md](WEAPON_AUDIT.md) "Difficulty, enemy fire and headshots (2026-10-17)".
