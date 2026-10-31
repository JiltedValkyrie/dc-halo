# Campaign steps 1 + 2: Claude handoff

Checked 2026-10-14. User authorized code changes for inspection/extraction.
Historical inspection record. Later user authorized all remaining phases.
Current implementation and validation: [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)
and [docs/archive/campaign/CAMPAIGN_IMPLEMENTATION_PLAN.md](CAMPAIGN_IMPLEMENTATION_PLAN.md). Project status: [ROADMAP.md](../../ROADMAP.md).

Follow-up review fixes: `level.c` fallback floor now reads both triangle lists and
v4 strip streams, skips invalid vertex indices, and stops on truncated strips.
Portal depth/work exhaustion now retains the original PVS and disables portal
rectangle rejection for that frame. Next frame retries normal traversal.
Confirmed full-escape scope wording reconciled below.

Validation: `tests/test_level_regressions.py` compiles actual floor/visibility
functions with host fixtures. Covers both formats, multiple/short/empty strips,
invalid indices, truncated strips, depth exhaustion, work exhaustion, and ordinary
portal culling after recovery. Host GCC required on PATH; SH4ZAM software backend
used. Dreamcast ELF build passed; emulator/hardware behavior not yet checked.

## Status and scope

Step 1 scope gate CLOSED 2026-10-14. User decisions:

- Endpoint: full a10 escape, `mission_final` -> `x30` -> `game_won` -> Thank You -> title.
- Tutorial: keep both `tutorial_setup` and `fast_setup`; difficulty branch stays as original.
- Cutscenes `x10`/`x20`/`x30`: later user instruction superseded video choice.
  They now render in-engine using source camera/object/audio timelines and
  reduced actor poses. Script handoff and skip side effects still run.

Step 2 structural extraction done. Compiled expressions, script references, event
candidates, placements, trigger geometry, encounters and BSP switches exported.
Slice closure from `mission_a10` exported to `slice.json`. Per-thread predicate/action/
completion audit still open. Static call graph is not runtime order.

## Reproduce

```powershell
python tools/assets/inspect_campaign.py --map a10
python -m unittest discover -s tests -p test_campaign.py
```

Inputs: existing `assets_build/a10/tags.pak`, `tagindex.bin`, local Invader schema
under `third_party/invader/src/tag/hek/definition`. No ISO reread required.
Run existing tag exporter first if packs absent or stale.

Outputs, local/generated/git-ignored:

- `assets_build/a10/campaign/inventory.json`: full selected scenario sections,
  named dependencies, exact trigger geometry, squad/platoon data, resolved BSP
  switches and scenario blob SHA-256.
- `assets_build/a10/campaign/scripts.json`: script/global roots, checked syntax
  graph, function calls, argument node IDs, script references, automatic entrypoints
  and conservative potentially reachable scripts.
- `assets_build/a10/campaign/events.json`: event candidates with owning script,
  node IDs and readable expression notation. Unknown operands remain typed/raw.
- `assets_build/a10/campaign/slice.json`: static closure from `mission_a10` (`--root` to
  change): scripts, opcode table with call-site counts, extra startup/continuous
  entrypoints outside closure and their extra opcodes, global-initializer-only opcodes.
- `assets_build/a10/campaign/REPORT.md`: counts, switches, script-operation table.

`build_a10.py` runs campaign inspection (step `campaign`) after tags in full builds;
`build_map.py` runs it for the other maps with `--root mission_<map> --lenient-root`
(an Alpha map without that script still gets `inventory.json`). Inspection
artifacts stay host-side; not staged into Dreamcast disc. Standalone command above
avoids existing build wrapper's full disc restaging.

## Implementation at inspection time (2026-10-14)

Snapshot before phases 3-12; every gap below has since been worked. Current state:
[docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md).

| System | Exists | Campaign gap |
| --- | --- | --- |
| Entry flow | `main.c`: intro playback, then `level_view("a10a", ...)` | No mission controller or ending/Thank You state |
| Rendering | BSP/model renderer, PVS/portal work, LOD, VQ, SH4ZAM | Measure real encounter budgets; not a campaign runtime |
| Movement | Collision, gravity, stepping, walking/jump, fly debug | Moving-device collision and scripted input ownership |
| Animation | Skeleton/rig, placed actors, first-person overlays | AI/action-driven actor transitions; cinematic coverage |
| Weapon | Pistol ammo/reload/recoil, BSP hits, effects | Actor damage, player health/shields/death, pickups, required other weapons |
| Audio | Menu music, movie stream, area SFX cache | Mission dialogue/music scheduling and script completion signals |
| Pause | Camera/yaw/pitch restored | `weapon_init()` runs on reentry; not full campaign resume |
| Assets | Scenario/scripts preserved in tags pack | No runtime HSC interpreter, encounter controller or checkpoint state |


## Extracted scenario facts

- Scenario tag 0: `levels\\a10\\a10`.
- 185 scripts; 84 globals; 17,516 syntax nodes reachable from all script/global roots.
- 195 distinct built-in function names across all roots, including test/debug paths.
- 19 startup/continuous entrypoints; conservative script-reference closure: 163 scripts.
  This overapproximates branches and is not a minimal slice dependency set.
- 126 trigger volumes, 39 encounters, 124 AI command lists, 20 conversations.
- 379 named objects, 245 machine placements, 9 device groups.
- 292 cinematic camera points, 221 cinematic flags, 3 titles.
- No embedded source files. Evidence comes from compiled syntax, not original HSC text.

## BSP route evidence

| Scenario index | BSP | Encounter examples |
| --- | --- | --- |
| 0 | a10a | cryo_tech, containment_1, first_contact |
| 1 | a10b | crossfire, bridge, shoot, cafeteria |
| 2 | a10c | airlock_1, flank |
| 3 | a10d | loop, airlock_2, knot |
| 4 | a10e | stairs, containment_2, lifepod_1 |
| 5 | a10f | tunnel_anti, cryo_search, boom_anti |
| 6 | a10g | containment_3, lifepod_2 |
| 7 | a10_space | cinematic support; inspect script switches |
| 8 | x10hangar | cinematic support; inspect script switches |

12 explicit switch records connect adjacent indices 0 through 6 in both directions.
Trigger names are `bsp0,1`, `bsp1,0`, through `bsp5,6`, `bsp6,5`.
These prove adjacency, not permission to backtrack at every mission stage.
`mission_bsp` closes/depowers doors and sets `mark_bsp0` through `mark_bsp5` as
player advances. Persist those device/global changes across loading.

## Verified campaign gates

| Owner/event | Trigger or prerequisite | Action | Completion/checkpoint evidence |
| --- | --- | --- | --- |
| `mission_a10` startup | Startup script | Cinematic skip wrapper around `x10`; wake `x10_post` | Branch to `fast_setup` or `tutorial_setup`; wait for either setup mark |
| `tutorial_setup` | Single-player difficulty branch in `mission_a10` | Cryo setup, look/action/movement/shield tutorials, first contact | Waits on individual tutorial marks; save after look-choice stage; sets `mark_tutorial_setup` |
| Initial mission group | Either setup mark true | Wake cryo explosion, burn/scare, containment, crossfire, bridge threads | Parallel threads wait on their own predicates; not sequential room script calls |
| `mission_bridge` | `bridge_trigger_1`, then bridge-area predicates | Save, bridge actors, invoke `cinematic_x20` | Sets `mark_bridge_cutscene`; mission startup waits for this |
| `cinematic_x20` | Bridge thread calls it | Skippable `x20`, switch to BSP 1, teleport players, weapon-handoff animation/dialogue | Reenable input/camera after animation and sound waits; skip still runs handoff |
| Escape mission group | `mark_bridge_cutscene` | Change objective; wake shooting through final encounter threads | Independent volume/AI/device predicates and save calls |
| `mission_final` entry | `bsp5,6` | Save; containment fight setup | Progress through final trigger groups; another save at `final_trigger_6` or `final_trigger_11` |
| `mission_final` resolution | Final trigger group, enemy-count waits | Wait with timeouts; kill remaining designated enemies; start final conversation | Wait for `end_trigger` OR `$delay_late` timeout; not unconditional kill-all gate |
| `mission_final` ending | Resolution wait ends | Stop intercom/conversations, open device, clean objects; skip wrapper around `x30` | Fade out then `game_won` |

The project's Thank You/title flow must replace the original next-mission behavior
after `game_won`; it is not a scenario event already implemented here.

Confirmed endpoint: full escape after `mission_final` -> `x30` -> `game_won`,
then the project's Thank You screen and title.

## Encounter activation checklist

These are first waits in each script, not all prerequisites or final completion
conditions. Use `events.json` plus full syntax graph for nested predicates/timeouts.

| Script | First wait | Static save calls |
| --- | --- | --- |
| mission_cryo_explosion | cryo tech command-list status equals 2 | 1 |
| mission_containment_1 | containment_1_trigger_1 | 1 |
| mission_crossfire | crossfire_trigger_1 | 1 |
| mission_bridge | bridge_trigger_1 | 1 |
| mission_shoot | shoot_trigger_1 | 1 |
| mission_cafeteria | cafeteria_trigger_1 | 1 |
| mission_airlock_1 | bsp1,2 | 1 |
| mission_flank | flank_trigger_1 | 1 |
| mission_loop | loop_trigger_1 | 1 |
| mission_airlock_2 | airlock_2_trigger_1 | 1 |
| mission_knot | knot_trigger_1 | 1 |
| mission_stairs | bsp3,4 | 1 |
| mission_containment_2 | containment_2_trigger_1 | 1 |
| mission_lifepod_1 | lifepod_1_trigger_1 | 1 |
| mission_tunnel | all players in tunnel_trigger_close | 2 |
| cryo_search | cryo_search_trigger_1 | 1 |
| mission_boom | boom_trigger_1 | 1 |
| mission_final | bsp5,6 | 2 |

## Slice closure (from `mission_a10`)

- 142 scripts reachable by call/wake/reference; 189 distinct opcodes (of 195 in scenario).
- 21 more scripts run as startup/continuous entrypoints outside that closure (flavor
  dialogue, rumble, tutorial helpers, `test_looking_*`, `test_melee`). They add four
  opcodes: `*`, `player0_look_invert_pitch`, `player_action_test_back`, `random_range`.
  Tutorial helpers only matter on the `tutorial_setup` branch; decide per script whether
  to run them. `test_*` names suggest dev leftovers; verify before skipping.
- Global initializers add no opcodes beyond the above.
- Heaviest opcodes by call sites: `sleep` 449, `sleep_until` 236, `players` 183,
  `camera_set` 181, `begin` 174, `volume_test_objects` 169, `sound_impulse_start` 163,
  `ai_actors` 159, `object_destroy` 150, `object_teleport` 130. Full table: `slice.json`.
- Cinematic-only opcodes (`camera_set`, `cinematic_*`, `custom_animation`, `recording_play`,
  `object_beautify`, many `effect_new`) are mostly inside `x10`/`x20`/`x30` and their
  helper threads. Cutscenes now render in-engine, so these run through the cinematic
  timeline rather than being stubbed; do not blanket-stub by name.
- Bomber/hangar/autumn/atmos/lifeboat scripts belong to `x10`/`x30` cinematic support
  (BSPs `a10_space`, `x10hangar`); the in-engine scenes use those BSPs.

## Implementation cautions from extraction

- Script datums contain index AND salt. Exporter validates both, rejects cycles and
  out-of-bounds references. Unused syntax capacity is not executable code.
- Syntax string-offset field is not universally a string pointer. Numeric nodes
  can carry source positions. Only function/string primitives decoded as text.
- AI datum scope in bits 30..31: encounter, platoon, squad. Sub-index in bits 16..23.
  Treating entire high word as squad gives wrong encounters. Synthetic test covers it.
- Pack dependencies are rebased to tag indices; embedded script tag values retain
  original Xbox datums. They need separate binding before runtime use.
- Named object operands, some enums, HUD indices and tag literals remain raw typed
  values in review notation. Do not pretend this notation is recompilable HSC.
- Call/reference closure includes dormant wakes and conditional calls; execution
  requires scheduler, branch semantics, sleep timeouts and global state.
- `game_save` call site does not guarantee save accepted. Later checkpoint engine
  must account for safety rules and asynchronous completion.
- `intro_play()` plays converted `bink/intro.bik`; real mission startup invokes `x10`
  with scene switches and actors. Movie filename alone does not prove equivalent
  content. Review playback before choosing movie replacement versus in-engine path.

## Reference evidence

- Local Invader `scenario.json`: ScenarioScript, ScenarioGlobal, ScenarioScriptNode,
  ScenarioScriptNodeTable, trigger and encounter layouts.
- `tools/assets/export_tags.py`: DCTG/DCTI layout and pointer/tag rebasing rules.
- Local `<Halo 64 checkout>/source/hs/hs_scenario_definitions.h`
  and `hs_runtime.c`: syntax child/next links, flags, script scheduling semantics.
- Same clone `source/ai/actions.c`: AI scope/sub-index encoding.
- OpenCE available at `<OpenCE checkout>`; inspect matching
  HS/cinematic/AI functions during runtime implementation. No OpenCE code copied here.

## Verification and next Claude task

Seven synthetic tests pass: signed literal decode, stale/out-of-range datum rejection,
cycle rejection, truncated strings/header, oversized reflexive rejection, AI scopes,
slice closure.
Real a10 export succeeds, validates all roots and 12 BSP-switch references.
No Dreamcast rebuild needed: Python tools/docs only. No emulator launched.

Follow-up done: the thread audit, supported-operation table (unsupported required
operations rejected) and phases 3-12 landed; see [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md).
