# Campaign save on the VMU (ROADMAP M6)

Status: coded, host tested, in the dev image; not booted. Code: `src/savegame.c/.h` (format, VMU file), `src/level.c` (`save_build`,
`save_apply`, `save_write`, `level_save_peek`), `src/menu.c` and `src/main.c` (the CONTINUE row). Tests: `tests/savegame_test.c`
(`test_campaign_conversion.py` `test_savegame_serialisation`), `tests/menu_test.c`.

## OpenCE evidence

| What | Source | Established |
| --- | --- | --- |
| The save is the last checkpoint, written when the game is left | `game/game_state.c` :375 `game_state_save_to_persistent_storage` | quitting writes the checkpoint, not the live state |
| Continue reads it back and restores | `game/game_state.c` :989 `game_state_try_and_load_from_persistent_storage` | the same restore as a retry after a death |
| Checkpoints are requests that wait for a safe moment | `main/main.c` (`docs/archive/campaign/CAMPAIGN_RUNTIME.md`, "Checkpoints") | what is saved is always a checkpoint the player saw ("Checkpoint... done") |

The OpenCE save is the whole game state; that cannot fit a VMU (a block is 512 bytes, a card holds 128 and the settings take one). The port
writes the script, the player and the world's state that matter and rebuilds the rest.

## When it is written

* Quitting to the title from the pause menu, and ABANDON TO TITLE on the CAMPAIGN page: the last checkpoint, if there is one (a quit during
  the opening movie, before the first checkpoint, writes nothing and leaves an older save alone).
* Winning a map: a header-only save marked *won* (written when the next compiled map begins, and on the thanks screen of the last compiled map; OpenCE main_won_map_private saves the level completed on every win). CONTINUE then begins the next compiled map (map.h order, `alpha == 0`; after the last compiled map, a50, that map again) at the same difficulty, as the plan's
  disc swap needs; a map on the other disc says "X is on disc N" when it loads.
* Vehicles (vehicles spec P-B6 / F11, work item H, `SAVE_VERSION` 5): the save holds the vehicle table of the checkpoint's BSP (`src/save_world.c`): each created vehicle's pose, velocity, flags, open door clip, the ship's baked path cursor (a path that plays continues tick for tick), the riders (units by spawn id, a cargo vehicle by the carrier's seat, the player by seat), the marines walking to a seat (`ai_go_to_vehicle`) and the driver / gunner seats. OpenCE `game_state_save_to_persistent_storage` (game_state.c :375) calls `game_state_revert` (the checkpoint) and then writes the whole game state image, so a loaded game has every vehicle, its riders and the seated player exactly as the checkpoint had them; the port keeps that part. The saved eye of a checkpoint taken while seated is the exit spot beside the vehicle; `vehicle_checkpoint_apply` snaps the Chief into the saved seat after the BSP load, as it does for an in-memory revert. Differences: a driven truck restarts at rest (its velocity is kept, its wheel and suspension state is not) and the marines restart their AI (below); a player whose exit clip was running when the checkpoint was written stands outside. A table that does not match this build's `vehicles.bin` (a placement with another type) is dropped row by row and those vehicles start from the object bits at their placements. Ship path rows past this build's `vehpaths.bin` are ignored.
* Never on Alpha maps (no script, no checkpoint state worth keeping). a30 is a compiled campaign since vehicles spec P-A4 and saves like a10 (map byte 1, package id of its own `.dccp`).

Not written at each checkpoint: a VMU write stalls the machine for a second or two, and OpenCE writes on leaving too.
After a write the CAMPAIGN page shows the result: `Game saved to VMU (N blocks).`, `No VMU: game not saved.`,
`VMU full: game not saved.` or `VMU write failed: game not saved.` Overwriting frees the old file's blocks first (`vmufs_free_blocks`).

## File

`HALOSAV` with a 32x32 icon (the LCD logo squeezed to 32 columns, two colours) and no eyecatcher. The payload is at most
`SAVE_MAX_BYTES` = 30 blocks minus the package overhead (14208 bytes); a typical a10 save is about 11 KB (24 blocks); `save_pack` drops
the units farthest from the player until it fits, and refuses (`Game not saved: too much to keep.`) when the script, devices and groups alone are too many (the older save then stays on the card).

Little endian, field by field (never a struct dump). Header, 28 bytes: `HSAV`, version (6), map, difficulty, flags (bit 0 won), bsp, track
count, package id, spawn count, the allegiance word (16 bits at offset 18, one bit for each of the ten pairs of the five fighting factions in the order
human+covenant, human+flood, human+sentinel, human+unused6, covenant+flood, covenant+sentinel, covenant+unused6, flood+sentinel, flood+unused6, sentinel+unused6, set when a mission script's
`ai_allegiance` made the pair friendly: `gameplay_t.friend_mask` via `level.c allegiance_pack`; a bit above the tenth makes the file `SAVE_CORRUPT`; it sits outside the body checksum, only
its range is checked), body size, CRC-32 of the body. The body: the script snapshot (track program counters, waits, globals, bits of
placed / dead units and created / destroyed objects, device positions and powers by object name, unit health fractions and flags, nav
points, help text state), the level state (eye, yaw, pitch, crouch height, HUD flags, input lock, cinematic flag, look invert override,
vitality maximums, looping music tag and alternate), the player (health, shield, grenades by type, shield switch), the weapon inventory (kind
and every slot's rounds, heat and battery), the units (a persistent record each: id, position, yaw, health, shield, waypoint; nearest first),
the devices and groups that differ from the scenario's start (position, power, machine flags; group value and flags), the ids of the
placed pickups already taken, the vehicle table, the boarding walks and, last, the blind and deaf encounters (two bit arrays of `CAMPAIGN_MAX_ENCOUNTERS` / 32 = 2 words each, encounter n = bit n,
16 bytes in every save). Arrays of floats are sparse (a count, then index and value of what is not the array's default). The per spawn arrays
(generation count, body vitality, object flags) are one bitmap of the spawns that carry anything plus one control byte each (count 0 / 1 / byte / short, a float when the vitality is not 1.0 for a
placed living spawn or 0.0 otherwise, a byte of flags): version 5, because the sparse (index, value) pairs cost 10 bytes per placed spawn and a50 has 689.

**Version 6 (2026-10-20, the user authorised a save format change: no save games existed; `CAMPAIGN_VERSION` 6 as well).** Three changes, every older save is refused (`SAVE_BAD_FORMAT`):

* The sixth faction `GP_UNUSED6` (OpenCE team `unused6`, `characters\marine_suicidal` of c10, hostile to every other team: `game_allegiance_initialize_for_new_map`, `game_allegiance.c` :142). `GP_FACTIONS`
  is 6, so the allegiance word has 10 pairs (it had 6) and the pair order changed (above); the spawn row's faction runs 0..5 (`CAMPAIGN_FACTION_LAST`).
* 192 tracks (`CAMPAIGN_MAX_TRACKS`, 160 before): the program counters, waits and sleep targets are stored per package track (the save header's track count), the dormant bit array is 6 words
  (was 5). b40 compiles to 170 tracks and no longer compiles ten of its dormant scripts at their wake site.
* `ai_set_blind` / `ai_set_deaf` (OpenCE `encounter->blind` / `->deaf`, `ai_script.c` :1707 / :1681, `encounters.c` :1097 / :1107): per encounter state, kept by `ai_state_t.encounter[n].senses`; a checkpoint
  copies it with the rest of `ai_state_t` and the save writes the two bit arrays above, so Continue gives back the blind and deaf encounters. It is the only part of `ai_state_t` the save keeps; the rest of the
  AI state (force_active, follow, allow_dormant, maneuvers) is rebuilt by `ai_reset` and the units' placement as before.

Measured with `tests/savegame_b40_test.c` (170 tracks, 649 spawns, 94 devices, 32 groups changed, all tracks asleep with a target, two encounters blind and one deaf, 200 units asked): 13,773 of 14,208 bytes, 154 units kept
(13,593 with 160 tracks and no senses: +180 bytes). The a30 synthetic worst case now has 192 tracks all running with a wait and a sleep target, 64 conversation statuses and 256 spawns: 12,518 bytes with 32 units kept
(it was 12,078 at 160 tracks); with the 8 vehicle table 13,385 and with a full table (10 vehicles, 160 riders) 14,198 of 14,208 (`tests/savegame_test.c`). The a50 late game is 14,147 of 14,208 with 56 of 200 units kept.

**CE fidelity F (2026-10-21), no version step.** A vehicle row carries `body` (4 B) only when its flags hold VEH_F_DAMAGED (bit 6) and a Banshee pilot's live command list (list s16, atom u8, radius f32: 7 B) only with VEH_F_FLY_LIST (bit 7); a version 6 file never sets those bits, so it reads unchanged. a50's late game stays 14,147 of 14,208 B (worst +4 B per damaged vehicle). `tests/savegame_test.c` round-trips both. [docs/archive/feature/VEHICLES.md](VEHICLES.md) "Banshee combat and damage".

Version 3 (work item J1, a50) raised `CAMPAIGN_MAX_SPAWNS` from 512 to 768 (the spawn bit arrays are 24 words). Version 4 added the vehicle table. Version 5 (work item H review) packs the per spawn
arrays, adds the player's seat and the boarding walks; every older save is refused (`SAVE_BAD_FORMAT`, a new game is needed).

**a50 measured (`tests/savegame_test.c` `test_a50_worst_case`, 139 tracks, 689 spawns, 216 devices and 100 groups changed, all 689 spawns placed, 300 alive, every device with a power, every track
waiting with a sleep target, 40 hurt units, 8 vehicles with 40 riders, 60 pickups): 14,127 of 14,208 bytes with 56 of 200 units kept; with only 100 devices and 40 groups changed 105 units fit. Before the
packing the same late game was refused. The script and the devices are never cut; only the units farthest from the player are, and they restart at their spawn point after Continue. An artificial worst
case (every sparse spawn array full on all 689 spawns) does not fit and is refused whole (the older save stays); nothing in play reaches it. The a30 worst case of the next paragraph is now 11,986 bytes
(was 12,143) and 12,853 with an 8 vehicle table (+867 bytes for 8 vehicles and 30 riders).

Version 2 (vehicles spec P-A3) stores the 160 track program counters, waits and sleep targets, the 64 conversation statuses and the dormant-script bits (one bit per track: a dormant script nobody has woken yet). The worst case of a30 (160 tracks
all running with waits and sleep targets, 64 conversation statuses, 256 spawns placed, 61 busy objects, 4 devices, 8 groups, 40 pickups, 32 units) is 12,078 bytes of the 14,208; with 200 units asked, `save_pack` keeps 92 and writes 13,878
(`tests/savegame_test.c` `test_a30_worst_case`). The a10 sample of the same test is 11,357 bytes.

Not kept in a Continue, on top of the list below: the walk state of a boarding marine (the stuck timers start over), the Warthog's wheel and suspension state, and the AI of every unit.

A save is only valid for the package that wrote it: the package id (a hash of the converted campaign) must match, every program counter must
lie inside its track, and every float must be finite. A rebuilt package refuses an old save with "The saved game belongs to another version".

## Continue

`CONTINUE` heads the idle CAMPAIGN page when `level_save_peek` finds a valid header (the map, difficulty and whether it was a win are
shown). It is `level_campaign` action 5: read the file, take the map and difficulty from it, load that map's campaign as for a new game,
put the saved state in the `checkpoint` slot (`save_apply`: a fresh `gameplay_t` with the player and the unit records, the devices from the
scenario plus the saved differences, the weapon, the script snapshot, the HUD flags) and call `restore_checkpoint`, the same path as the
retry after a death. The units alive in the script are then given back their AI (`ai_place_unit`). A death after Continue returns to the
saved state.

## What is not kept (differences from OpenCE)

* Projectiles and grenades in flight, effects, sounds in flight (the music loop restarts), the voice queue.
* Weapons dropped on the floor and the bodies of the dead (the dead stay dead by the script bits, but their corpses are not placed again).
* The AI's squad state (firing positions, current command list steps, `ai_state_t`): units come back where they stood with their command
  lists and fights started over.
* The animation state of devices beyond position and power, and the scripted camera: a save is never taken inside a cinematic (checkpoints
  are not requested then).
* The settings are in `HALOCFG`; they are not part of the save.

## Checks for the user's boot

Play a few minutes past a checkpoint, quit to title, check the message on the CAMPAIGN page, power off, boot, CONTINUE: the player is at the
checkpoint with the weapons and ammo, doors and enemies as they were, the objective and music as before; a death returns there.
