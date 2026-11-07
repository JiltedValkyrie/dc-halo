# MAP_STARTS notes: P5b scope, P4 design, P7b ruling, P8b (2026-10-26)

Companion to [docs/archive/campaign/MAP_STARTS.md](MAP_STARTS.md). Each item says what is confirmed, what is a hypothesis, and what a session needs to start.

## P7b: a50 flashlight (ruling, hers)

OpenCE `units_set_desired_flashlight_state` (hs.c:7475, a50: 4 calls in `mission_a50`, `ini_area4_marine_reins`, `ini_area5_pelican`) switches the unit's flashlight on or off.
**Departure (hers, 2026-10-26):** the Dreamcast pad has no spare button for OpenCE's toggle, so the Chief's light comes on by itself when the scene around him is too dark
(`src/flashlight.h`: on below a baked luminance of 0.12, off above 0.22, smoothed). The script calls stay unported; do not add a start-on state or an OpenCE-style toggle.
The converter keeps them in the skip census (`units_set_desired_flashlight_state`); this note is the label for that departure.

## P4: `(sleep N <script>)` (thread sleep / kill), design note only

Confirmed: OpenCE `hs_runtime.c` hs_evaluate_sleep (:2570-2645) with a script argument gives that thread `sleep_until` N ticks from now (-1: until woken); b40 `kill_all_continuous`
parks 16 continuous scripts at tick 0 and 24 sites in b40 use the form. Ours: `convert_campaign.py` (the `sleep` branch) emits nothing, so those 15 continuous scripts run from tick 0.
Design (not coded, needs the lead because it touches the save):
1. New event aux, e.g. `CAMP_WAKE` aux 1 = "park": arg = track index, value = ticks (-1 forever). The runtime sets the track's WAIT state: a parked track is `dormant` again (the same bit `CAMP_WAKE` clears), a timed sleep reuses `delay_target[]`.
2. No new snapshot field is needed if "park forever" = set the existing `dormant` bit (the snapshot already carries it, `CAMPAIGN_MAX_TRACKS / 32` words) and "sleep N" = `delay_target` (already saved). Check `campaign_save` / `campaign_restore` carry `delay_target` for a track that is not at a DELAY instruction: HYPOTHESIS, read `campaign.c` before relying on it.
3. Order: P1 (thread wake events) must be in: a parked continuous script has to be woken by the same `CAMP_WAKE`.
4. Pins: the 16 `kill_all_continuous` tracks are dormant after tick 0 in a host VM run; a checkpoint round trip keeps them parked.
Verified 2026-10-26 (the question the lead asked): `delay_target[]` IS in the RAM snapshot and the VMU save (`savegame.c:111/261`, sparse floats), but it is per-track WAIT/DELAY state, reset to -1 on entry to each wait (`campaign.c:793-832`), so it cannot carry a sleep set from OUTSIDE the track: the target track would read it at its next WAIT, not now. All 24 b40 sites are `(sleep -1 <script>)` (counted in events.json), i.e. park until woken: that is the `dormant` bit, which the snapshot (`campaign_snapshot_t`) and the VMU (`savegame.c:121/271`) already carry. So P4 for b40 needs NO snapshot or save change: a CAMP_WAKE aux "park" that sets `dormant[track]` is enough; a timed sleep of another thread (N > 0) has no user in any map and stays unsupported.
Risk: a continuous script that OpenCE kills but whose effect the port relied on from tick 0 (b40 `ext_a_migration` calls `ai_follow_target_players` at tick 0): run the b40 route test after.

## P5b: c10 Pelican insertion (scope, not started)

Confirmed (evidence/c10.md): OpenCE c10 `insertion` = fade, `cinematic_start`, the player seated in `insertion_pelican`, three camera points, chapter title, then `game_save_totally_unsafe` at the hover exit.
Ours: `c10.py` has `VEHICLES = False`, so every vehicle op is skipped (`unit_enter_vehicle`, `recording_play_and_hover`, `vehicle_hover`, `unit_exit_vehicle`).
Needed, in order:
1. `c10.py`: `VEHICLES = True`, `SIMULATED_VEHICLES = ("pelican", ...)`, `VEHICLE_PATH_OBJECTS = ("insertion_pelican",)`; model it on `campaign_maps/b40.py`.
2. Assets: `build_map.py --map c10` vehicle steps (vehicles.bin, vehpaths.bin for the recording, Pelican model, anims, collision): needs the retail map. Disc 2 budget check (vehicle models cost VRAM/RAM on c10: measure LOADTIME rows).
3. Runtime: the b40 Pelican path already exists; c10's recording index and the exit pose are UNKNOWN until a boot.
4. Pins: the compiled `insertion` has the enter / hover / exit vehicle events and the unsafe checkpoint after the hover exit; the load gate passes.
Not started because it cannot be verified without the retail map bake and a boot.

## P8b: d40 `asspain_9`, `nipple_flood_1a` (open)

`mission` runs `object_create_containing "asspain"` and the startup script `food_nipple_test` creates `nipple_flood`: scenario bipeds outside every encounter. UNKNOWN what they are
(names suggest dev test props). First step: read the two bipeds' palette entries and positions in `inventory.json`; if they are Flood test props off the playable path, label them
a skipped dev leftover; if they stand in the player's route, give them FREE_ACTORS rows (the model is `campaign_maps/c10.py` FREE_ACTORS + `convert_campaign.py named_biped`).

**P4 implemented 2026-10-26 (b40 only, opt-in `PARK_THREADS` in the map module):** `(sleep -1 <script>)` compiles to `CAMP_WAKE` aux 1 (`campaign.c` sets the dormant bit; validate: aux <= 1). OpenCE (checked by the P4 review, `hs_runtime.c`): `hs_evaluate_sleep` (:2570-2650) on ANOTHER thread sets `_hs_thread_sleeping_bit`, keeps `previous_sleep_until` (only if the flag was not set) and sets `sleep_until = NONE-1`; `hs_wake` (:1468-1509) of a flagged thread RESTORES `previous_sleep_until` and clears the flag: it does not end the sleep the thread was in. Only an unflagged thread gets `sleep_until = 0`. So a wake after a park puts the thread back where it was (b40 `general_save`, parked inside its `(sleep -1)`, swallows the first wake; a thread parked inside a `sleep_until` goes back to polling). The port: the wake clears the dormant bit and does NOT advance the track (the old wake code); a running track at a WAIT/DELAY (never parked) still advances. The checkpoint restore accepts a dormant bit on a non-dormant track only when some park names it (`campaign_t.parkable`, computed at load, not saved).
Departures (labelled): (1) a park of a dormant script that never started needs TWO wakes in OpenCE (the flag restore leaves it dormant), one in the port; (2) b40 `ext_a_migration` is parked by `kill_all_continuous` and woken once: if the park comes first OpenCE would need two wakes, the port one; (3) a WAIT/DELAY clock does not accrue while parked (OpenCE sleeps on an absolute game time); (4) a timed park of another thread (N > 0, d40 `enc6_6_1` 850) stays unsupported.
Other maps keep the old bridge adaptation (the cancellation is skipped) until each is reviewed: a10, a30, a50, b30, c10, c20, c40, d20, d40 also have `(sleep N <script>)` calls (count them with `events.json`); turning `PARK_THREADS` on there changes booted behaviour and needs a boot check. Tests: tests/campaign_park_test.c (real campaign.c), b40 pin of the 24 parks.

## PARK_THREADS review of the other nine maps (read-only, 2026-10-26)

Counted from `assets_build/<map>/campaign/events.json` (every `(sleep N <script>)` of another thread). All are `-1` (park until woken) except one `850` in d40 `enc6_6_1` (timed sleep of another thread: stays unsupported, a noted no-op).

| map | parks | callers | verdict |
|---|---|---|---|
| b30 | 0 | none | nothing to do |
| a30 | 3 | `mission_killer` | small, one script: safe to enable after the b40 boot shows parked scripts behave; a booted map, so boot-check the extraction cutscenes |
| a10 | 3 | `mission_bridge`, `bridge_kill_kill_kill` | booted a lot, hand-built opening; the three kills end the bridge's loops. Enable only with a boot of the bridge fight |
| c10 | 11 | `kill_all_continuous`, `kill_tysons_crap` | same `kill_all_continuous` pattern as b40: SAFE to enable together with b40's boot result |
| c40 | 7 | `kill_all_cont`, `e53_a`, `e66_a` | same pattern, small: SAFE to enable together with b40's boot result |
| a50 | 46 | `kill_all_continuous`, `dialog_*`, `mig_marines_*`, `game_win_script`, `game_lost_script` | many dialogue / migration cleanups: needs a script-by-script check and a boot (the park of a dialogue thread that is mid-line stops the line) |
| c20 | 58 | `enc*` cleanups (`enc2_1`, `enc7_10` ...) | encounter scripts end themselves by parking the spawners: a faithful park changes the wave flow; boot needed (enc1/enc4 first) |
| d20 | 41 | `enc3_*` cleanups | same as c20; boot needed |
| d40 | 51 (+1 timed) | `enc*_cleaner`, `enc1_4`, `enc3_5` ... | same as c20; boot needed; the timed 850 stays a no-op |

Order to enable: b40 (done, rebake + boot) then c10 and c40 (one line each: `PARK_THREADS = True` in the map module, rebake, boot-check `kill_all_continuous` at tick 0), then a30, then the enc-cleanup maps one at a time. A park changes the package (new events), so saves of that map go stale.
