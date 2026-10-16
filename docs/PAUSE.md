# Resident pause lifecycle

## OpenCE evidence

Authoritative checkout: `D:/Workspace-Claude/game-decomps/xbox/OpenCE`.

- `source/interface/ui_widget.c`: widget creation checks `pause_game_time`, increments
  `widget_globals.pause_game_time_count`, calls `game_time_set_paused(TRUE)` and
  `sound_pause(TRUE)`. Widget destruction decrements the count and unpauses when it
  reaches zero. Normal pause dismissal does not perform a map transition.
- `source/game/game_time.c`, `game_time_set_paused`: sets the active/paused clock state.
- `source/interface/ui_widget_event_handler_functions.c`: `pause_game_restart_at_checkpoint`
  calls `main_revert_map`; `pause_game_restart_level` calls `main_reset_map`;
  `pause_game_quit_to_main_menu` saves persistent solo state then calls `main_goto_main_menu`.
  These are separate actions, not consequences of opening or dismissing a pause widget.
- `source/main/main.c`, `main_menu_load` loads the UI scenario and menu resources;
  `main_menu_unload` stops menu music before leaving the menu;
  `main_setup_connection` disposes the old UI map before `main_new_map` starts
  a solo level, and `main_load_ui_scenario` disposes the game map on return;
  `source/interface/ui_widget_event_handler_functions.c`, `main_menu_initialize`
  starts menu music after the menu is present. Title resources are restored after
  an explicit quit or completed campaign, not on pause dismissal.

## Dreamcast implementation

`level_view` opens `resident_pause` inside the loaded game loop. Only menu input,
rendering and existing audio-stream servicing run during this loop. Physics,
AI, campaign scripts, particles, placement animation and weapon updates do not run.
Looping HUD warning sounds (low shield, heartbeat) are stopped on entry
(`hud_game_silence`); the frame loop re-triggers them after resume.
The frontend draws the existing menu with resident glyph atlases over the world;
no menu scene, menu music, level assets or sound indexes are reloaded.

Resume resets frame timing and suppresses held controller buttons. Controls take
new values immediately; video changes recreate only the RTT target after PVR idle,
not the level. Settings retain existing VMU persistence. The regular menu remains
available; its campaign entry returns to the pause page. Checkpoint restart and quit
leave the resident loop explicitly. Quit uses its own status, not campaign completion.
After campaign exit, the frontend verifies that its title UI texture was
allocated before drawing the title, then starts title music. Failed title VRAM
allocation ends with a logged error instead of passing a null texture to PVR.
The two CPU title images (1,228,800 bytes total) are freed before entering the
level and recreated on return. Resident pause draws through the HUD, so it does
not need these title-only buffers. This follows OpenCE's menu/map ownership while
reducing Dreamcast campaign RAM use; repeated title returns recreate the images.

## Known differences, not fidelity claims

- OpenCE pauses sound. KOS streaming currently continues servicing/playing existing
  dialogue/music while the simulation is paused. Exact sound cursor pause/resume is
  still unsupported; this change does not stop/restart clips or pretend muting pauses them.
- This port has session checkpoints, not OpenCE persistent solo saves on quit.
- Video target allocation can fall back to full resolution when VRAM is insufficient,
  as in the existing video setup path.
- The standalone viewer without frontend binding retains its legacy START exit.

## Validation

Host regression drives the real resident pause loop and menu input: held START,
debug toggle, settings navigation, resume, checkpoint and quit. Build with KOS.
On emulator/hardware: pause during movement/animation, wait, resume; verify no
loading screen, no catch-up simulation, no accidental grenade/action from held
buttons, stable memory across repeated pauses, and explicit checkpoint/quit behavior.
