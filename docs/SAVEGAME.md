# Campaign save on the VMU (ROADMAP M6)

Status: coded, host tested, in the dev image; not booted. Code: `src/savegame.c/.h` (format, VMU file), `src/level.c` (`save_build`,
`save_apply`, `save_write`, `level_save_peek`), `src/menu.c` and `src/main.c` (the CONTINUE row). Tests: `tests/savegame_test.c`
(`test_campaign_conversion.py` `test_savegame_serialisation`), `tests/menu_test.c`.

## OpenCE evidence

| What | Source | Established |
| --- | --- | --- |
| The save is the last checkpoint, written when the game is left | `game/game_state.c` :375 `game_state_save_to_persistent_storage` | quitting writes the checkpoint, not the live state |
| Continue reads it back and restores | `game/game_state.c` :989 `game_state_try_and_load_from_persistent_storage` | the same restore as a retry after a death |
| Checkpoints are requests that wait for a safe moment | `main/main.c` (`docs/CAMPAIGN_RUNTIME.md`, "Checkpoints") | what is saved is always a checkpoint the player saw ("Checkpoint... done") |

The OpenCE save is the whole game state; that cannot fit a VMU (a block is 512 bytes, a card holds 128 and the settings take one). The port
writes the script, the player and the world's state that matter and rebuilds the rest.

## When it is written

* Quitting to the title from the pause menu, and ABANDON TO TITLE on the CAMPAIGN page: the last checkpoint, if there is one (a quit during
  the opening movie, before the first checkpoint, writes nothing and leaves an older save alone).
* Winning a map: a header-only save marked *won*. CONTINUE then begins the next map (map.h order) at the same difficulty, as the plan's
  disc swap needs; a map on the other disc says "X is on disc N" when it loads.
* Vehicles (vehicles spec P-B6, labelled difference F11): the save holds no vehicle poses and `SAVE_VERSION` is unchanged. The saved eye of a checkpoint taken while seated is the exit spot beside the vehicle, so Continue puts the Chief on foot there; the vehicles come back from the object bits at their scenario placements. A revert (in memory) keeps the whole vehicle table and the seat.
* Never on Alpha maps (no script, no checkpoint state worth keeping). a30 is a compiled campaign since vehicles spec P-A4 and saves like a10 (map byte 1, package id of its own `.dccp`).

Not written at each checkpoint: a VMU write stalls the machine for a second or two, and OpenCE writes on leaving too.
After a write the CAMPAIGN page shows the result: `Game saved to VMU (N blocks).`, `No VMU: game not saved.`,
`VMU full: game not saved.` or `VMU write failed: game not saved.` Overwriting frees the old file's blocks first (`vmufs_free_blocks`).

## File

`HALOSAV` with a 32x32 icon (the LCD logo squeezed to 32 columns, two colours) and no eyecatcher. The payload is at most
`SAVE_MAX_BYTES` = 30 blocks minus the package overhead (14208 bytes); a typical a10 save is about 11 KB (25 blocks); `save_pack` drops
the units farthest from the player until it fits, and refuses (`Game not saved: too much to keep.`) when the devices and groups alone are too many.

Little endian, field by field (never a struct dump). Header, 28 bytes: `HSAV`, version (3), map, difficulty, flags (bit 0 won), bsp, track
count, package id, spawn count, body size, CRC-32 of the body. The body: the script snapshot (track program counters, waits, globals, bits of
placed / dead units and created / destroyed objects, device positions and powers by object name, unit health fractions and flags, nav
points, help text state), the level state (eye, yaw, pitch, crouch height, HUD flags, input lock, cinematic flag, look invert override,
vitality maximums, looping music tag and alternate), the player (health, shield, grenades by type, shield switch), the weapon inventory (kind
and every slot's rounds, heat and battery), the units (a persistent record each: id, position, yaw, health, shield, waypoint; nearest first),
the devices and groups that differ from the scenario's start (position, power, machine flags; group value and flags), and the ids of the
placed pickups already taken. Arrays of floats, shorts and bytes are sparse (a count, then index and value of what is not the array's default).

Version 3 (work item J1, a50) raises `CAMPAIGN_MAX_SPAWNS` from 512 to 768: the placed and dead spawn bit arrays are 24 words instead of 16 and the sparse arrays index up to 767, so a version 2 save is refused (`SAVE_BAD_FORMAT`; Continue starts nothing, a new game is needed). The a50 worst case is not measured: its 689 spawn rows are
about 19 bytes each if all four sparse spawn arrays were non-zero (more than the 14,208 byte cap together with the rest), about 4 bytes each when only the generation counts are (the usual case); `tests/savegame_test.c` still measures a30 only.

Version 2 (vehicles spec P-A3) stores the 160 track program counters, waits and sleep targets, the 64 conversation statuses and the dormant-script bits (one bit per track: a dormant script nobody has woken yet). The worst case of a30 (160 tracks
all running with waits and sleep targets, 64 conversation statuses, 256 spawns placed, 61 busy objects, 4 devices, 8 groups, 40 pickups, 32 units) is 12,078 bytes of the 14,208; with 200 units asked, `save_pack` keeps 92 and writes 13,878
(`tests/savegame_test.c` `test_a30_worst_case`). The a10 sample of the same test is 11,357 bytes.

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
