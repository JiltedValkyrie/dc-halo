# MAP_STARTS notes: P5b scope, P4 design, P7b ruling, P8b (2026-10-26)

Companion to [MAP_STARTS.md](MAP_STARTS.md). Each item says what is confirmed, what is a hypothesis, and what a session needs to start.

## P7b: a50 flashlight (ruling, hers)

OpenCE `units_set_desired_flashlight_state` (hs.c:7469, a50: 4 calls in `mission_a50`, `ini_area4_marine_reins`, `ini_area5_pelican`) switches the unit's flashlight on or off.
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
