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
RAM-only: source Xbox can serialize its much larger game state, while this
Dreamcast port has a bounded value snapshot and no campaign VMU save. On
restore, resident models and audio are rebuilt at the level boundary.

The converter currently maps safe, no-timeout, and unsafe `game_save` calls to
the same immediate `CAMP_CHECKPOINT` event. This can save during danger where
OpenCE would defer or time out, and can capture a slightly earlier script
state. It is an explicit remaining behavior difference; implementing the
OpenCE safety tests needs the combat/physics state at the level driver, not
just the campaign interpreter. Do not claim checkpoint timing fidelity until
that integration exists.

The no-checkpoint death path is covered by
`tests/test_campaign_integration.py`: two consecutive simulated deaths before
a usable checkpoint must produce a fresh playable handoff on the same
difficulty, replaying the initial scene with no leaked audio after the handoff
returns. This guards the `game_state_revert` reset behavior.
`src/level.c:campaign_begin_state` now performs that reset on a failed restore,
including a manual checkpoint restart with no valid snapshot. It reuses the
loaded package and cinematic assets, then restarts the opening scene; unlike
OpenCE `main_reset_map`, it does not reread the map from disc.

Alpha maps (docs/MAPS.md) have no scripts, so no checkpoint event ever fires
there: every death takes the same no-checkpoint path, and
`campaign_begin_state` puts the player back at the chosen start point with the
map's starting profile. Campaign VMU saves are planned as M6
([ROADMAP.md](ROADMAP.md)).
