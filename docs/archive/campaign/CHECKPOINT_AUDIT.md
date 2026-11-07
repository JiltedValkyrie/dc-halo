# Campaign checkpoint audit

## OpenCE behavior

- `source/hs/hs.c:game_save_definition`, `game_save_no_timeout_definition`, and
  `game_save_totally_unsafe_definition` route the three script operations to the
  corresponding `main_save_map_*` functions. They are requests, not serialized
  script-thread copies at the call site.
- `source/main/main.c:main_save_map_safe` starts a pending safe save.
  `main_save_map_private` checks `game_safe_to_save` at intervals while game time
  runs, requires repeated safe checks, and lets ordinary `game_save` time out
  after roughly eight seconds. `source/game/game.c:game_safe_to_save` checks
  visible enemies, nearby projectiles/items/effects, dangerous units, airborne
  or dead players, and nearby moving vehicles. `main_saving_map_private` then
  calls `game_state_save`.
- `source/saved games/game_state.c:game_state_save` invokes before-save procs,
  stops game time, and writes the game-state image. `game_state_revert` calls
  before/after-load procs around a valid image read. If no valid checkpoint
  exists, it calls `main_reset_map` instead. `source/main/main.c:main_lost_map_private`
  invokes that revert after the single-player death timer. Thus dying before
  the first save starts the mission again; it does not leave play.

## Dreamcast state and limits

`src/campaign.c:campaign_ack` advances the acknowledged checkpoint event's
script PC before `src/level.c:save_checkpoint` copies the script, combat,
device, weapon, and player-view values. `campaign_restore` validates the
package generation and saved indices before applying them. The checkpoint is
RAM-only while playing: source Xbox can serialize its much larger game state, while this
Dreamcast port has a bounded value snapshot, written to the VMU on quit and win ([docs/archive/feature/SAVEGAME.md](../feature/SAVEGAME.md)). On
restore, resident models and audio are rebuilt at the level boundary.

The converter maps `game_save`, `game_save_no_timeout`, `game_save_totally_unsafe` and `game_save_cancel` to `CAMP_CHECKPOINT` with aux 0, 1, 2 and 3 (`tools/assets/convert_campaign.py` `SAVE_AUX`). `src/level.c` (the `CAMP_CHECKPOINT` case) passes aux 0-2 to `autosave_request` and aux 3 to `autosave_cancel`, so the three save modes of OpenCE `main_save_map_*` are kept in `src/autosave.c` (constants from OpenCE main.c:2127, :2105, :2114 in `src/autosave.h`). The save waits for a safe moment in `autosave_frame`; level.c:26601 names `game_safe_to_save` (game.c:538) as that test. Not verified: the port's safe test against OpenCE on hardware, and the timeout case. Do not claim checkpoint timing fidelity until a boot compares it.

The no-checkpoint death path is covered by
`tests/test_campaign_integration.py`: two consecutive simulated deaths before
a usable checkpoint must produce a fresh playable handoff on the same
difficulty, replaying the initial scene with no leaked audio after the handoff
returns. This guards the `game_state_revert` reset behavior.
`src/level.c:campaign_begin_state` now performs that reset on a failed restore,
including a manual checkpoint restart with no valid snapshot. It reuses the
loaded package and cinematic assets, then restarts the opening scene; unlike
OpenCE `main_reset_map`, it does not reread the map from disc.

Alpha maps (docs/archive/campaign/MAPS.md) have no scripts, so no checkpoint event ever fires
there: every death takes the same no-checkpoint path, and
`campaign_begin_state` puts the player back at the chosen start point with the
map's starting profile. Campaign VMU saves are M6 ([docs/archive/feature/SAVEGAME.md](../feature/SAVEGAME.md)).

## Death, pings and bodies (M4, 2026-10-16)

OpenCE: `source/saved games/game_state.c:game_state_revert` restores the whole object state, so a body that lay on the floor at the
checkpoint is there again, and one made after it is gone. `units/units.c:unit_died` (:2743) is where the biped stops being an actor;
the body is an ordinary object from then on. `game/game.c:game_safe_to_save` (:533) counts a unit in its dying animation as dangerous
(`units/units.c:any_unit_is_dangerous`, :2322).

What the Dreamcast checkpoint holds and drops:

- **Grew.** `gameplay_t` is still copied by value (`checkpoint.combat = gameplay`). `gameplay_actor_t` gained the damage fractions and
  their decay timers, the ping and kill records, the per-actor thresholds, the dying time and the pointer-free animator (28 B: base
  clip, soft ping overlay, blend): +104 B per actor, **+3328 B in the snapshot** (actor 320 B, `gameplay state 47572 bytes`). A restore
  therefore brings back the clip an actor was in, its damage fractions and a ping that was running.
- **Grew again (2026-10-17).** The difficulty work added per actor the scaled maxima, velocity, the burst machine (`ai_fire_t`, 52 B), shield stun,
  the variant link and a few flags (`gameplay_actor_t` 324 -> 408 B in a host build) and to the player the maxima and the shield stun
  (40 -> 52 B): `gameplay_t` 47,700 -> **50,412 B** (+2,712 B in the snapshot). The checkpoint copy restores the burst state, the link and the
  player's maxima with the rest, and a live fight resumed from a copy is bit for bit the same (`tests/gameplay_test.c` `fight_determinism`). The weapon
  tables themselves (`weapon.c`) are not state.
- **Allegiance (2026-10-20).** `gameplay_t.friend_mask` (the faction pairs a mission script's `ai_allegiance` made friendly, OpenCE `game/game_allegiance.c`) is in the
  by-value copy: a revert to a checkpoint made before the script ran un-allies the pair, and the script, restored to the same instant, makes it again. The VMU save keeps it in
  the header's allegiance word (`save_t.allegiance`, [docs/archive/feature/SAVEGAME.md](../feature/SAVEGAME.md)): `save_apply` runs `gameplay_init` (which is `game_allegiance_initialize_for_new_map`: only each
  faction's diagonal is friendly) and then `allegiance_apply` of the word, so a loaded game has the pairs the checkpoint had. Not kept: OpenCE's incident counter and its decay
  (`game_allegiance_incident`), because the port does not model the betrayal rule ([docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Allegiance and faction tests").
- **Blind and deaf encounters (2026-10-20, SAVE_VERSION 6).** `ai_encounter_state_t.senses` (`ai_set_blind` / `ai_set_deaf`, OpenCE `encounter->blind` / `->deaf`) is inside `ai_state_t`, which the in-memory checkpoint copies by value, so a revert to a checkpoint made before
  the script ran gives the sight back and the script, restored to the same instant, takes it away again. The VMU save writes the two encounter bit arrays (`save_t.blind` / `.deaf`, [docs/archive/feature/SAVEGAME.md](../feature/SAVEGAME.md)) and `save_apply` loads them into the fresh `ai_state_t` after `ai_reset` (`ai_senses_set`). It is the only
  field of `ai_state_t` that a save keeps. The `GP_AI_BLIND` / `GP_AI_DEAF` bits of the actors are rebuilt from it every tick.
- **Not saved: the corpse pool.** `src/corpse.c` (16 slots, 772 B, pointer-free) is cosmetic state owned by `level.c`, with its
  level-side blend, visibility cache, pending ping and deferred weapon drop tables. `restore_checkpoint`, `campaign_begin_state` and
  `unload_models` empty it through `actor_death_reset` (a restore and a new game discard the deferred weapon drops, a BSP unload
  spawns them first). It is not a RAM limit (the pool is small); it is the plan's decision to keep bodies cosmetic. The difference from
  OpenCE: a body made before the checkpoint is not drawn again after a revert, and one made after it disappears with the lost timeline
  (OpenCE shows the first and removes the second).
- **Dead stays dead.** The persistent ledger (`gameplay_persistent_t`, `campaign_set_dead`) still remembers a dead actor id, so a revert
  or a revisit never raises it again (`gameplay_spawn` returns `GP_SPAWN_DEAD`); it just has no body. Bodies of actors that died in an
  earlier visit of a BSP are not recreated.
- **Reapplied after every spawn.** Thresholds, soft interrupt and the dying time are not in the persistent record: `populate_actors`
  calls `actor_set_thresholds` after every spawn, restores included. An actor suspended mid-fight (`populate_actors` suspends the ones
  beyond the nearest 32) restarts its animator in idle.
- **Autosave waits for the dying clip.** `gameplay_danger_near_player` and the slot reuse in `gameplay_spawn` use the actor's
  `death_duration` (the clip length in seconds, set by `actor_death_start`; the default 1.0 s only remains for a model with no `DCDA`
  row) in place of the old one-second guess, so a checkpoint request is held while a body is still falling, as `any_unit_is_dangerous`
  does. Autosave stays blocked while the player is dead (`game_safe_to_save`: `any_player_is_dead`).
- **Player death.** Revert after 92 game ticks (`main.c:main_death_timer_expired`), no checkpoint means `campaign_begin_state` (the map
  reset of `game_state_revert`), as above. The dead camera and the player's body are not saved: a restore calls `deadcam_done` and
  empties the pool. The timer details are in [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "Actor and player death (M4)".
