# Menu layout, list + card (2026-10-22; first layout 2026-10-19)

The user's complaint (2026-10-22): every menu text was one big size, so headers, notes and help text got lost on what to choose. Mock-ups
(`C:\halo_recovery\menu_mockups\`, sheet_C2_43.png) were shown; she picked direction C: a left list and a card.

## Why it read "all large"

`assets_build/menu/fonts.pak` has four fonts (`convert_fonts.py`): INTERSTATE and LARGE have the same visible size (ink cap 13 px, line 21), SMALL is
cap 10 (line 20; its digit advance 9 equals the HUD counter's screen digit width, so it is the "weapons / counter" size, a full alphabet),
SYSTEM is a mono dev font (cap 9, unused). Before: the page header was INTERSTATE at 13 px in a dim colour (darker than the items), ITEM and VALUE
were LARGE, every note, hint and tab SMALL in one grey, long rows silently dropped to SMALL, five rows at a 34 px pitch, UP / DOWN as words. No new
font is needed.

## Text roles (menu pixels, 640x480)

| Role | Font, scale | Colour |
| --- | --- | --- |
| HEADER | INTERSTATE 150 % (`font_draw_scaled`), baseline 118, accent rule under it | 0xafe4fc |
| ITEM | LARGE 90 %, row pitch 28 | 0xa5c3d6 |
| SELECTED | LARGE 90 %, accent bar + glow | white 0xf0faff |
| VALUE in the list | SMALL, right aligned, only if it fits (long values live in the card) | 0x8cdcff selected, 0x708ea4 else |
| Card: name | LARGE, up to two lines | 0xafe4fc |
| Card: value | INTERSTATE 100 % (LARGE when too wide), accent chevrons either side when LEFT / RIGHT change it | white |
| Card: options | SMALL chips, the current one lit | |
| SUBTEXT / note | SMALL, wrapped to the card | 0xbed6e6 |
| HELP strip | SMALL + Dreamcast button chips (A red, B yellow, X blue, Y green), full width at y 408 | |
| FOOTER | SMALL faint: campaign error (amber), music state, version (title and pause) | 0x50697d |

Geometry: list x 40..272, card x 288..614 (text 298..604), card top 140 (164 under a tab strip), bottom 400, help strip from 408 (chips baseline 432, status
line 454; the action safe line is 456). The compact HALO logo (`scene.c`) is 200x80 from (40, 8) and the header sits under it. Tabs: `mw_draw_tabs`
shows the tabs that fit with the selected one always inside, an accent chevron at an edge hiding more; a scrollbar (progress only, `mw_scrollbar_t`) with
up / down triangles appears beside a list longer than its window. Mouse scrolling and dragging the bar are not in yet; `mw_scrollbar_hit` and
`mw_scrollbar_first_at` hold the geometry for it. Pad only for now.

## Where it lives

`src/menu_widgets.[ch]` the widgets, drawn through a sink (rect, text, width), no menu state: the gallery's HUD panel can call it. `src/menu_sink_frame.[ch]`
the sink for the title menu's ARGB4444 frame. `src/menu_draw.[ch]` the pages, a function of `menu_t` (menu.c still owns focus, back and sounds). `main.c`
builds the sink (frame, or HUD quads for the in-game pause menu, or the BIOS font when fonts.pak is missing) and calls `menu_draw_page`.
`src/menu_sink_hud.[ch]` is the HUD quad sink (the in-game pause menu and the credits roll, `src/credits_draw.c`). `tests/menu_draw_render.c` + `tools/menu_screens.py` draw every page on the host through the same files (screenshots, 16:9 = the picture stretched
to 854x480 as a TV does). No CPU / VRAM dots in the card: those numbers do not exist in the code, only the note wording.

VIDEO: the five tabs are `mw_draw_tabs` (the L / R chips are in the help strip); the rows keep their value words and notes (`menu_draw.c video_row_text`,
moved from main.c), and the card adds every choice of the rows that have a few as chips (`video_chips`: quality, screen shape, resolution, HUD margin,
the three distances, object detail, lighting, armour detail, chest motion, wall shine in its LEFT / RIGHT order, vehicle and armour shine, particles,
flashlight, anti-aliasing); DRAW DISTANCE, OBJECT SHADOWS and REFLECTION DISTANCE have too many values for chips. REMAP: nine action rows in a window
(`mw_window_first`) with the progress bar, the card holds slot 1 and slot 2 (the active one lit, chevrons), the capture prompt and the strip's
WAITING FOR AN INPUT.

SCREEN SHAPE (4:3 / 16:10 / 16:9) only flags the TV (the 640x480 picture is squeezed by menu.c video_xsq and the TV stretches it); the menu keeps the 4:3 layout. PAGE_WIDE_TEST (the 768x480 WIDE live test, menu_draw.c page_wide_test) is the one page drawn in another mode: main.c centres it 64 px in the 768-wide frame.

## OpenCE trace (unchanged)

Root `D:/Workspace-Claude/game-decomps/xbox/OpenCE`:

- `source/interface/ui_widget.c`: `widget_event_function_list_widget_goto_next_item` advances focus and wraps selection;
  `widget_instance_render_text_box`, called by widget rendering, uses definition bounds and clip rectangle.
- `source/interface/ui_widget_game_data_input_functions.c`: `solo_game_objective_text`, registered in game-data input table,
  copies `hud_messaging_get_objective()` into its own text-box widget.
- `source/interface/ui_widget.c`: `display_scenario_help` selects map-specific player-help widget. Port caller remains
  `level.c:resident_help`, reached from scripted scenario help. Pause caller remains `resident_pause`.

Dreamcast adaptation: the frontend uses a fixed 640x480 surface and lightweight text while gameplay stays resident. It does not load OpenCE's widget
layout engine; exact coordinates are port choices, not original Halo measurements. Help wrapping uses 48-character word boundaries for the small font;
hard breaks handle long words. Only integer text / index layout and a fixed point bilinear glyph resample (no SH4ZAM equivalent: it is not vector or
matrix math) were added.

## Validation

Host tests: `tests/menu_widgets_test.c` (tab window, scrollbar geometry and hit tests, chevrons, help strip bounds, wrap), `tests/font_test.c`
(scaled text), `tests/menu_draw_test.c` (every page's draws stay inside 640x480, text inside its column, the card never overlaps the list or strip);
menu, controls and settings suites unchanged. Dev image boot and the visual judgement belong to the user; no emulator boot by an agent.
