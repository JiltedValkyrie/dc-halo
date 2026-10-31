# HSC census (vehicles spec phase P-A1)

Tool: `python tools/assets/hsc_census.py --map a30` ([tools/assets/hsc_census.py](../../../tools/assets/hsc_census.py)).
Tests: `tests/test_hsc_census.py`. Spec: [SPEC.md](VEHICLES_SPEC.md) (P-A1, D3, D12, Review log 29-33).

Read-only: it reads `assets_build/<map>/campaign/{inventory,scripts}.json` (made by `inspect_campaign.py`; the census never reruns it, which would
write into `assets_build`) and prints to stdout. `--json` prints the structured form, `--dump SCRIPT` (repeatable) prints a decoded script with
object, script, volume and global names resolved. It does not touch `convert_campaign.py`, `runtime_audit.json` or any package.

## What it runs

Since vehicles phase P-A2 the census is a thin reader of the REAL compiler's skip-and-log mode: `convert_campaign.Compiler(strict=False, module=a30)` compiles every non-static void script (statics are inlined at
their call sites, so a helper's skipped op counts once per call), and the census prints the compiler's own skip log `{script, node, op, kind, reason, behaviour, polarity}`. What is skipped here is exactly what
`python tools/assets/convert_campaign.py --map a30 --dry-run` skips. Two deliberate differences from a real build, the first gone since P-A4 (the compiler reads a30's own audio manifest and the real durations; the numbers below are P-A4's): every sound had a fake 30 tick duration and the wake and track
limit is reported, not enforced (`track_overflow`; the wake counters of P-A2 are gone since P-A3, a wake is the `CAMP_WAKE` event of a dormant track). P-A1 (before the split) measured the same with a subclass of the then strict compiler: 73 of 135 scripts had a rejected node and
`begin_random` (12) and the nine static helper calls (`music_a30_01..07`, `player_count`, `cutscene_bridge`) were rejected; P-A2 compiles `begin_random`, inlines the helpers and skips only the two
cutscene statics by map decision (D3b), which is why the numbers below differ from the P-A1 text.

## Gated waits and the D1 rule

A `sleep_until` is listed when its condition has no value leaf left once the rejected predicates are removed (constants allowed). A rejected predicate
directly under `and` / `or` / `not` is a boolean gate: the D1 rule gives it the value that lets the gate pass (1 at even `not` depth, 0 at odd).
Under a comparison or arithmetic it is a value and gets the table constant 0. `passes` evaluates the whole condition with those values; a wait that
does not pass and has no timeout is flagged DEADLOCK RISK. Partly rejected waits (a supported leaf or a global remains) are only counted.

## Vehicle route model

Scripts carry no clock, so "peak concurrently created vehicles" needs a stated model. Evidence it rests on: OpenCE `hs_wake` (a woken script is a
separate thread, no queue), `object_new_from_scenario` (create on a live name is a no-op), `recorded_animation_play_and_delete` (the object goes when
the recording ends).

* a route is an automatic entry point (startup or continuous script) and everything it wakes or calls;
* statements run in order; `object_create` / `_anew` add a vehicle name, `object_destroy` removes it, `recording_play_and_delete` removes it when the
  enclosing thread ends (the recording length is unknown offline);
* `if` branches start from the same live set; the peak is the max over branches, the live set afterwards the union;
* `wake X` runs X from the caller's live set; the peak while X runs counts, afterwards the caller keeps what X leaves alive. This assumes X ends
  before the caller's next create (under-counts a long-lived child, over-counts nothing);
* static scripts are inlined; wake recursion is cut.

`vehicle_routes(children_finish=False)` is the loose bound: no woken script ends before its caller, so every `recording_play_and_delete` vehicle
stays until the entry point's thread ends.

## a30 results (2026-10-18)

* Scripts compiled: 110 non-static void scripts (29 static scripts are compiled where they are called); 53 contain at least one skipped node (P-A3: 60 in P-A2, 73 of 135 in P-A1 before inlining; the 28 `ai_conversation` sites compile since the conversation table has 64 slots).
* Vehicle placements 31: warthog 4, banshee 4, pelican 4, c_dropship 14, lifepod_entry 5, lifepod 0; all `not placed`, all named.
* Only `mission_a30` (via its wake tree) creates vehicles. Modelled peak **8**: the 3 jeeps and the 4 banshees that nothing ever deletes, plus one dropship
  (`midrubble_cship_1`) while a late mid-map script runs; the 3 lifepod_entry and the Pelicans peak at other times (5 live in `mission_first`: `foehammer_first`,
  `jeep`, 3 lifeboats). Loose bound **27**. `VEHICLE_MAX` = 8 + 2 = **10**.
* Never deleted by a script (leave the route alive): `jeep`, `jeep2`, `jeep3` and the four banshees (`pass_banshee_1/2`, `mid_banshee_1/2`).
* `jeep` is created by `mission_first` only, after the six first waves (confirmed, SPEC context).
* P-A4: 7 fully rejected gated waits, all pass, no DEADLOCK RISK (was 19 with one: `device_group_get`, `game_safe_to_*` and `ai_living_fraction` are real now). Note the real `device_group_get` waits for the bridge control (SPEC log 44).

## Full report

```
HSC census of a30: 110 void scripts compiled non-strict (29 static or parameter scripts compiled where they are called)
scripts with at least one rejected node: 35 of 110
distinct ops: 165, call nodes: 3982

REJECTED OPS (op, node uses in the map, rejected nodes, kind, class)
  vehicle_unload                                uses   96  rejected   96  action               vehicle class (D12)
  ai_go_to_vehicle                              uses   45  rejected   45  action               vehicle class (D12)
  vehicle_test_seat_list                        uses   41  rejected   41  predicate            vehicle class (D12)
  vehicle_hover                                 uses   40  rejected   40  action               vehicle class (D12)
  object_teleport                               uses   45  rejected   33  action               vehicle class (D12)
  recording_time                                uses   36  rejected   32  predicate            vehicle class (D12)
  recording_play_and_hover                      uses   34  rejected   30  action               vehicle class (D12)
  recording_play_and_delete                     uses   26  rejected   26  action               vehicle class (D12)
  unit_set_enterable_by_player                  uses   17  rejected   14  action               vehicle class (D12)
  object_set_collideable                        uses   11  rejected   11  action               skip and log (P-A4: c_dropship only, no objcoll toggle)
  volume_test_objects                           uses  143  rejected    9  predicate            vehicle class (D12 addition): a named vehicle list (jeep, jeep2, jeep3) in a volume
  activate_team_nav_point_object                uses    4  rejected    4  action               skip and log
  ai_disregard                                  uses   29  rejected    4  action               implemented in P-A4 for ai references; the 4 rejected calls name cutscene objects (setup_dead): skip and log
  ai_going_to_vehicle                           uses    4  rejected    4  predicate            vehicle class (D12)
  custom_animation                              uses    8  rejected    4  action               skip and log
  damage_object                                 uses    4  rejected    4  action               skip and log
  deactivate_team_nav_point_object              uses    4  rejected    4  action               skip and log
  object_destroy                                uses   25  rejected    4  action               vehicle class (D12); the 4 `cont_*_kill` actor destroys skip and log
  objects_attach                                uses    7  rejected    4  action               vehicle class (D12)
  ai                                            uses    5  rejected    3  action               skip and log (OpenCE ai_globals_ai_active, ai.c:556; cutscene scripts only)
  camera_time                                   uses    5  rejected    3  predicate            skip and log (P-A4: cutscene extraction scripts only)
  unit_has_weapon_readied                       uses    2  rejected    2  predicate            REAL since the tutorial_sniper fix (CAMP_P_WEAPON_READIED; this census has no tag index, so it still lists it)
  unit_solo_player_integrated_night_vision_is_active uses    2  rejected    2  predicate            REAL since the tutorial_sniper fix (CAMP_P_NIGHT_VISION)
  ai_allegiance                                 uses    1  rejected    1  action               skip and log
  ai_attach                                     uses    1  rejected    1  action               skip and log
  cutscene_bridge                               uses    1  rejected    1  action (static script call) static script skipped by the map module (D3b)
  cutscene_intro                                uses    1  rejected    1  action (static script call) static script skipped by the map module (D3b)

VEHICLE PLACEMENTS (inventory)
  warthog          4 placed rows,   4 not placed,   4 named
  banshee          4 placed rows,   4 not placed,   4 named
  pelican          4 placed rows,   4 not placed,   4 named
  c_dropship      14 placed rows,  14 not placed,  14 named
  lifepod_entry    5 placed rows,   5 not placed,   5 named
  lifepod          0 placed rows,   0 not placed,   0 named

VEHICLE ROUTES (peak concurrently created, route model of hsc_census.py)
  mission_a30          peak  8 {'banshee': 4, 'c_dropship': 1, 'lifepod_entry': 3, 'pelican': 1, 'warthog': 3}  leaves alive: ['jeep', 'jeep2', 'jeep3', 'mid_banshee_1', 'mid_banshee_2', 'pass_banshee_1', 'pass_banshee_2']
                       alive at the peak: ['jeep', 'jeep2', 'jeep3', 'mid_banshee_1', 'mid_banshee_2', 'midrubble_cship_1', 'pass_banshee_1', 'pass_banshee_2']
  busiest route: mission_a30; worst-case peak with the other routes' survivors: 8 (per-type peaks, not simultaneous: {'lifepod_entry': 3, 'banshee': 4, 'warthog': 3, 'pelican': 1, 'c_dropship': 1})
  loose upper bound (no woken script ends before its caller): 27
  VEHICLE_MAX = modelled peak 8 + 2 = 10

VEHICLE OPS BY TARGET (op[argument index]; object names resolve to their object type, a vehicle to its palette type)
  object_create                    {'vehicle:pelican': 11, 'vehicle:warthog': 8, 'vehicle:banshee': 4, 'vehicle:c_dropship': 16, 'biped': 7, 'vehicle:lifepod_entry': 4, 'scenery': 1}
  object_create_anew               {'vehicle:lifepod_entry': 1, 'biped': 2}
  object_destroy                   {'vehicle:pelican': 3, 'other:(list_get (ai_actors 17:': 4, 'biped': 10, 'scenery': 3, 'vehicle:banshee': 2, 'vehicle:lifepod_entry': 3}
  object_teleport                  {'vehicle:pelican': 11, 'other:(player1)': 5, 'vehicle:banshee': 4, 'vehicle:c_dropship': 16, 'vehicle:lifepod_entry': 6, 'other:(player0)': 2, 'biped': 1}
  unit_set_enterable_by_player     {'vehicle:pelican': 13, 'vehicle:banshee': 4}
  unit_enter_vehicle               {'vehicle:warthog': 8, 'biped': 2}
  unit_enter_vehicle[1]            {'vehicle:pelican': 8, 'vehicle:warthog': 1, 'vehicle:lifepod_entry': 1}
  unit_exit_vehicle                {'vehicle:warthog': 11}
  vehicle_test_seat_list           {'vehicle:pelican': 12, 'vehicle:warthog': 29}
  vehicle_riders                   {'vehicle:warthog': 8}
  vehicle_load_magic               {'vehicle:pelican': 6, 'vehicle:banshee': 4, 'vehicle:c_dropship': 12}
  vehicle_unload                   {'vehicle:c_dropship': 96}
  vehicle_hover                    {'vehicle:pelican': 8, 'vehicle:c_dropship': 32}
  recording_play                   {'vehicle:lifepod_entry': 2, 'biped': 1}
  recording_play_and_delete        {'vehicle:pelican': 7, 'vehicle:c_dropship': 16, 'vehicle:lifepod_entry': 3}
  recording_play_and_hover         {'vehicle:pelican': 12, 'vehicle:c_dropship': 22}
  recording_time                   {'vehicle:pelican': 13, 'vehicle:c_dropship': 23}
  ai_go_to_vehicle[1]              {'vehicle:pelican': 25, 'vehicle:warthog': 20}
  ai_going_to_vehicle              {'vehicle:pelican': 4}
  objects_attach                   {'biped': 1, 'vehicle:lifepod_entry': 2, 'scenery': 4}
  objects_detach                   {'vehicle:lifepod_entry': 1}
  object_set_collideable           {'vehicle:c_dropship': 11}
  volume_test_objects[1]           {'other:(player0)': 2, 'other:(player1)': 2, 'other:(players)': 112, 'vehicle:warthog': 27}
  volume_test_objects_all[1]       {'other:(players)': 66}

GATED WAITS: 7 sleep_until made only of rejected predicates; 12 more are partly rejected
  tutorial_sniper: (unit_has_weapon_readied (player0) 31:1749)  rejected=['unit_has_weapon_readied'] timeout=None passes=True
  tutorial_sniper: (or (not (unit_has_weapon_readied (player0) 31:1749)) (unit_solo_player_integrated_night_vision_is_active))  rejected=['unit_has_weapon_readied', 'unit_solo_player_integrated_night_vision_is_active'] timeout=None passes=True
  objective_cave: (vehicle_test_seat_list @jeep "w-driver" (players))  rejected=['vehicle_test_seat_list'] timeout=None passes=True
  mission_first: (= 0 (ai_going_to_vehicle @foehammer_first))  rejected=['ai_going_to_vehicle'] timeout=None passes=True
  mission_cliff: (= 0 (ai_going_to_vehicle @foehammer_cliff))  rejected=['ai_going_to_vehicle'] timeout=None passes=True
  mission_rubble: (= 0 (ai_going_to_vehicle @foehammer_rubble))  rejected=['ai_going_to_vehicle'] timeout=None passes=True
  mission_river: (= 0 (ai_going_to_vehicle @foehammer_river))  rejected=['ai_going_to_vehicle'] timeout=None passes=True
```

Regenerate with the command at the top; the numbers above are asserted by the real-data tests in `tests/test_hsc_census.py`.

## Recordings of a30 (P-C1, 2026-10-19)

Tool: `python tools/assets/recorded_paths.py` ([tools/assets/recorded_paths.py](../../../tools/assets/recorded_paths.py)); tests `tests/test_recorded_paths.py`. Evidence and numbers: [SPEC.md](VEHICLES_SPEC.md) "P-C1 appendix".

* 63 recordings in the scenario, all decode to their declared length. 43 are referenced by the decoded scripts (`hsc_census.py --dump`, every `recording_play*`): 37 plane recordings (Pelican 9, c_dropship 28) in 38 uses
  (recording 15 serves two ships), 3 `lifeboat_N_in` (`lifepod_entry`), 2 cutscene pods (`intro_pod_fly`, `_2`), 1 `chief_intro_cam` (the Chief). 20 are unreferenced, among them both `pass_banshee_strafe` (**no recording is
  played on a Banshee**).
* The 38 plane uses form 17 chains, one per object (`A30_PLANE_CHAINS`): each starts at a cutscene flag (`object_teleport`, or `vehicle_hover true` on it), then recordings in order each after `vehicle_hover false`;
  `recording_play_and_hover` for all but the last, `recording_play_and_delete` for the last. 26,771 ticks in all (14.9 minutes), longest recording 1,258 ticks.
* Ship motion: top speed 0.395 wu/tick, altitude 19 to 125 wu. 14 of the 17 chains put a mass point sphere within its radius of the collision BSP at some point.
