# Menu layout, 2026-10-19

Existing logo already says Dreamcast Evolved. Keep asset; remove duplicate runtime brand heading.
Main, pause, campaign and settings lists use five visible rows. Selection stays visible; UP/DOWN markers show hidden rows.
Long setting rows use existing small font for both columns. Mission objective gets separate area below pause actions; footer stays clear.
Modal help wraps words, preserves newlines, scrolls with UP/DOWN, and keeps A/B continue.

OpenCE trace (root `D:/Workspace-Claude/game-decomps/xbox/OpenCE`):

- `source/interface/ui_widget.c`: `widget_event_function_list_widget_goto_next_item` advances focus and wraps selection;
  `widget_instance_render_text_box`, called by widget rendering, uses definition bounds and clip rectangle.
- `source/interface/ui_widget_game_data_input_functions.c`: `solo_game_objective_text`, registered in game-data input table,
  copies `hud_messaging_get_objective()` into its own text-box widget.
- `source/interface/ui_widget.c`: `display_scenario_help` selects map-specific player-help widget. Port caller remains
  `level.c:resident_help`, reached from scripted scenario help. Pause caller remains `resident_pause`.

Dreamcast adaptation: current frontend uses a fixed 640x480 surface and lightweight HUD text while gameplay stays resident.
It does not load OpenCE's widget layout engine. Five-row window and separate help/footer rectangles fit that surface without
new textures or resident allocation. Exact coordinates/window size are port choices, not claimed original Halo measurements.
Help wrapping uses 48-character word boundaries for the existing small font; hard breaks handle long words.
Only integer text/index layout added; no vector/matrix/interpolation math (SH4ZAM has no text-layout equivalent).

Validation: menu input host tests cover help scroll boundaries, long unbroken text and paragraph breaks; existing navigation
and settings tests remain applicable. Dreamcast dev image boot/visual judgement belongs to user. No emulator boot by agent.
Menu, controls and settings host suites passed (three tests). Existing staged assets reused for dev build; no asset bake needed.
`out/halo-dce-dev.cdi` built successfully; stable `out/halo-dce.cdi` untouched. Boot pending.
