# Menu layout, list + card (2026-10-22; first layout 2026-10-19)

The user's complaint (2026-10-22): every menu text was one big size, so headers, notes and help text got lost on what to choose. Mock-ups
(`<scratch>\menu_mockups\`, sheet_C2_43.png) were shown; she picked direction C: a left list and a card.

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
| FOOTER | SMALL faint: music state, version (title and pause) | 0x50697d |
| LOAD ERROR POP-UP | a failed level load: the page dimmed, a 440 px card centred at 640 x 480 (WIDE centres it), COULD NOT LOAD LEVEL in amber, the whole message wrapped over up to 8 lines (70 % before the 8th, a word wider than the line cut hard, never "..."), a lit OK button with the A chip (ENTER plate with the keyboard). A, ENTER, START or B dismiss it; the page behind gets no input until then | MW_WARN, MW_WHITE |

Geometry: list x 40..272, card x 288..614 (text 298..604), card top 140 (164 under a tab strip), bottom 400, help strip from 408 (chips baseline 432, status
line 454; the action safe line is 456). The compact HALO logo (`scene.c`) is 200x80 from (40, 8) and the header sits under it. Tabs: `mw_draw_tabs`
shows the tabs that fit with the selected one always inside, an accent chevron at an edge hiding more; a scrollbar (progress only, `mw_scrollbar_t`) with
up / down triangles appears beside a list longer than its window. Mouse scrolling and dragging the bar are not in yet; `mw_scrollbar_hit` and
`mw_scrollbar_first_at` hold the geometry for it. Pad only for now.

## List rows, chips, centring, shrink to fit (2026-10-22, her boot of the list + card menu)

- **Two-line rows.** A list row whose value does not fit beside its label (any value the row can take, so the row never changes height while she changes it) puts the value on a second line: SMALL, right aligned to the list column's edge (`LIST_X + LIST_W - 6`), the value colour. The selected bar covers the label line only; the row is 16 px taller; the list windows by real heights (`mw_list_window`) so the selected row is whole. VIDEO (OBJECT SHADOWS, OBJECT DETAIL, ...), CONTROL SCHEME and the campaign LEVEL list use it; ARMOUR DETAIL (OFF / ON) stays one line.
- **Chips in one row.** The card's choice chips are never wrapped: one row inside the card's width, names kept; the spacing and size shrink in steps (14 / 8 / 6 / 5 / 4 px gap, text 100 / 90 / 80 / 70 %). A row that does not fit even at the last step (OBJECT SHADOWS has nine names) shows no chips: the value line above names the choice.
- **Centring.** Chevrons, chip text, selected bars, the help strip's chips and the tab strip's chevrons are centred on the CAP height of their font, not the glyph tile (`mw_cap_height`, `mw_text_centre_y`, `mw_chevron_cap`); `tests/menu_layout_test.c` measures 685 chips, 205 chevron pairs and 220 bars on every VIDEO row, preset and shape: worst error 0.5 px.
- **Shrink to fit (her rule: "menu label not respect boundary. Shrink to fit if too long").** No text is clipped or runs past its box. `mw_fit_scale` / `mw_text_fit` (menu_widgets) pick the largest scale from the role's size in steps of 5 down to a floor (headers 70 %, list labels 72 % of their 90 %, values and notes 80 %), and only below the floor shorten the text with "...". Applied to the page headers (inside the scrim; CONTROL SETTINGS was the case), list labels and the two-line values, the card's action / slot names, status and extra titles, the help strip's status line (it makes room for the version), the button guide columns. The test draws every page, every VIDEO tab and row, in both shapes, and checks each text box against the screen, the list column and the scrim.

## Cost pips (2026-10-22, her request: "What happened to the CPU/GPU/VRAM pips from the mock-ups?")

`src/video_costs.[ch]`: for each VIDEO row that has a documented cost, a table of CPU / GPU / VRAM figures 0..4 per STORED value (-1 = no figure: the card draws a dash), relative to the row's own values, with the source of every block in a comment (README row, PERF_NOTES line, docs/DETAIL_MAPS.md, the value hints in `menu_draw.c video_row_text`, or "estimate"; since 2026-10-24 those texts no longer hold cost wording, the pips are the cost and the old wording is in PERF_NOTES "Video menu text pass"). Distance rows follow an area rule, `ceil(4 * (value / largest)^2)`; OBJECT DISTANCE is linear (props are sparse). Rows without a number (QUALITY, SCREEN SHAPE, HUD MARGIN, RESTORE DEFAULTS, FLASHLIGHT ON OBJECTS, ARMOUR DETAIL) show none; a locked RESOLUTION shows none. `card_draw` draws the pips line under the choice chips (it stands in for the rule above the note on those rows) and the faint caption "Relative cost, estimated from measurements." at the right of the SELECTED tag line. `tests/video_costs_test.c` checks the table (range, sources, area rule, ordering); `tests/menu_layout_test.c` checks the filled pips drawn equal the figure at every value of every row.

The card's note now gets as many lines as it needs (`mw_wrap_fit`: the largest size from 100 % down to 70 % whose last line stays above the status line, never dropping a line; the longest, WORLD SERIES, draws at 80 % with its credit "Used with permission by John Brooks." as the last line); the test compares the drawn words with every VIDEO row's note (`menu_draw_video_note`), pins the credit line on both WORLD SERIES notes at 4:3 and wide, and checks every page's card at 12 cursor rows stays inside the card.

## Where it lives

`src/menu_widgets.[ch]` the widgets, drawn through a sink (rect, text, width), no menu state: the gallery's HUD panel can call it. `src/menu_sink_frame.[ch]`
the sink for the title menu's ARGB4444 frame. `src/menu_draw.[ch]` the pages, a function of `menu_t` (menu.c still owns focus, back and sounds). `main.c`
builds the sink (frame, or HUD quads for the in-game pause menu, or the BIOS font when fonts.pak is missing) and calls `menu_draw_page`.
`src/menu_sink_hud.[ch]` is the HUD quad sink (the in-game pause menu and the credits roll, `src/credits_draw.c`). `tests/menu_draw_render.c` + `tools/menu_screens.py` draw every page on the host through the same files (screenshots, 16:9 = the picture stretched
to 854x480 as a TV does). The card's CPU / GPU / VRAM pips are `video_costs.c` ("Cost pips" above).

VIDEO: the five tabs are `mw_draw_tabs` (the LT / RT chips are in the help strip); the rows keep their value words and notes (`menu_draw.c video_row_text`,
moved from main.c), and the card adds every choice of the rows that have a few as chips (`video_chips`: quality, screen shape, resolution, HUD margin,
the three distances, object detail, lighting, armour detail, wall shine in its LEFT / RIGHT order, vehicle and armour shine, particles,
flashlight, anti-aliasing); DRAW DISTANCE, OBJECT SHADOWS and REFLECTION DISTANCE have too many values for chips. REMAP: nine action rows in a window
(`mw_window_first`) with the progress bar, the card holds slot 1 and slot 2 (the active one lit, chevrons), the capture prompt and the strip's
WAITING FOR AN INPUT.

SCREEN SHAPE (4:3 / 16:10 / 16:9) only flags the TV (the 640x480 picture is squeezed by menu.c video_xsq and the TV stretches it); the menu keeps the 4:3 layout. PAGE_WIDE_TEST (the 768x480 WIDE live test, menu_draw.c page_wide_test) is the one page drawn in another mode: main.c centres it 64 px in the 768-wide frame.

## Speed (2026-10-22: the first boot of the list + card menu ran at 15 frames a second)

The title menu's frame is a 640 x 480 ARGB4444 CPU picture that `scene.c` uploads (1 MB through a 1024 wide texture) and draws over the 3D scene. The first version cleared
and redrew it every loop: about 280,000 translucent pixels (the scrim, the card, the help strip) and a few hundred glyphs, each pixel with a division by 255 per channel
(the SH4 has no divide instruction), about 40 ms or more a frame. Now:

- **The frame is redrawn only when it changed** (`src/menu_cache.[ch]`, `main.c draw_menu`): a copy of `menu_t`, the info that is not the clock and `menu_draw_time_key` (the
  title's PRESS START step, the wide test's seconds left, 0 for every other page) says whether anything differs; an unchanged loop does no drawing at all and `scene_hold_ui`
  tells `scene_render` not to copy and upload the same frame again. The cache is forgotten when the title buffers are made again.
- **The selected row's glow is the scene's quad** (`mw_sink_t.glow`, `scene_set_glow`): the frame sink records the bar's rectangle and clears it in the frame; `scene.c` draws
  the scrim colour and then the pulsing glow (`mw_glow_alpha`, 800 ms) under the frame texture, so it breathes at 60 Hz without a redraw. The resident menu's HUD sink draws it as
  a rect every frame, as before.
- **No division in a pixel loop**: a rect's blend is three 16 entry tables made once per rect (a frame channel has 4 bits), an opaque or empty pixel takes one precomputed word;
  `font.c`'s glyph blends use `div255_round` (`src/div255.h`, exact for every input, tested). The page's own work (text measuring, wrapping, the chips, the header scaled to 150 %)
  happens once per change instead of every frame.
- **The HALO logo is drawn above the frame** (`scene.c`: z 1100, the frame quad is 1000): never dimmed by the scrim.

Host numbers (`tests/menu_draw_bench.c`, one full redraw of a page, 640 x 480, MinGW -O2; the SH4 is 15 to 25 times slower): before 0.27 ms mean / 0.47 ms worst over a cleared frame
and 0.41 .. 0.47 ms over the opaque backdrop; after 0.22 ms mean / 0.40 ms worst (cleared) and the same opaque. The host divides in hardware, so its numbers hide the division; the
change that matters is that a redraw happens on a press instead of every frame. `tests/test_menu_perf.py` pins the blends against the old formula for every frame pixel word and alpha,
the cache, the glow, the time key, a loose redraw budget and the wiring (main.c redraws only when the cache says so; scene.c holds the frame and draws the logo on top).

## Difficulty badge (2026-10-27, her request: "show the real game's difficulty SKULL graphic" instead of the pips)

The top right of the OUTPOST contract cards (STORY > CONTINUE, CONTRACTS, the BRIEFING) and of every FIREFIGHT card carries Halo CE's own difficulty icon, 32 x 35 menu
pixels, right aligned to the card's edge from 6 px under its top; the card's name wraps 8 px short of it (`card_t.badge`, `menu_draw.c badge_draw`).

- Graphic: `ui\shell\main_menu\difficulty_select\difficulty_options` (ui.map), four 256 x 256 DXT5 bitmaps: EASY the empty shield, NORMAL one blade, HEROIC two
  blades, LEGENDARY the skull. OpenCE `interface/ui_widget_game_data_input_functions.c difficulty_select_menu_update_extended_description` shows bitmap n for list
  item n (`animation.current_frame_index = index`), so index 0..3 is EASY..LEGENDARY. Its `difficulty_options_small` (64 x 64, the same four) is not used: the large
  one scales down cleaner. CE has one picture per level, not a skull repeated, so a level is one icon.
- Which level: a contract shows its fixed rating, `opc_contract_t.stars` 1..4 -> EASY..LEGENDARY (`menu_icons.h menu_icon_of_stars`), the same on its briefing
  whatever the DIFFICULTY row says; FIREFIGHT shows the player's DIFFICULTY (`ffd_level_from_flags`, `menu_icon_of_level`) on every row's card.
- Asset: `tools/extract-menu-graphics.py` crops the four to the box they share, scales them (premultiplied LANCZOS) to 32 x 35 and writes
  `assets_build/menu/difficulty.argb` ('DIF1' | w | h | count | 0, then ARGB4444, 8,972 bytes); staged to the disc root with the other menu files (`disc_sort.py ROOT_FILES`).
- Drawing: `main.c difficulty_icons_load` reads it once at boot into 9 KB of main RAM; `menu_sink_frame.c menu_frame_icon` blends it into the title menu's CPU frame
  (`menu_icon_blend`, no division), so it costs no VRAM. A missing or wrong-size file, the pause menu's HUD sink or a host test without the hook draws the old four
  12 px squares, lit up to the level, in its place. `tests/menu_icons_test.c` / `test_menu_icons.py`.

## OpenCE trace (unchanged)

Root `<OpenCE checkout>`:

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

## DISCOGRAPHY main menu row (2026-10-24)

The fourth row of the MAIN MENU since the 2026-10-24 reorder (it was the eighth; `menu.h` DISCOGRAPHY_MODE, `MAIN_ROWS` 8; `menu_draw.c page_main`; no launch number: nothing is loaded): label DISCOGRAPHY, card note
"The music player. Play the albums back to back or one track at a time." Over a campaign in progress A does nothing and the card says "Quit the
campaign first." A Halo: DCE DEPARTURE, not OpenCE.
One page, `PAGE_DISCOG` (`menu_draw.c page_discog`, `menu.c discog_page`), three views (`menu_t.dg_view`): the list (PLAY ALL, then an album per row; the card names the album, its artist and
its track count), an album's tracks (a list row per present track: the title, its length on the right, or a subtitle as the row's second line; the card shows the title and artist), and the player
(the card: the title as the name, the artist as the value, the five buttons as the chips with the pressed one lit, the note `M:SS / M:SS`, the subtitle, the album, Playing or Paused, the loop).
The rows come from `src/discography.h` (one table) and only tracks whose file is on the disc are listed (`menu_t.dg_present`, probed by `main.c discog_host` when the page opens). The state is
`menu_t.dg_player` (`src/discog_player.h`); `discog_host` applies it to the audio stream each frame (`audio.c audio_player_*`). `tests/menu_layout_test.c` draws every view for every track at both
widths (nothing leaves the card, no title is cut with "...", "THE WELD GIVES WAY" and the OUTPOST tracks' second line "Copyright (c) 2026 Jilted Valkyrie" are drawn exactly).

## OUTPOST FIREFIGHT main menu row (2026-10-24)

The second row of the MAIN MENU since the 2026-10-24 reorder (it was the seventh, after ONI DATABASE; `menu.h` FIREFIGHT_MODE, `MAIN_ROWS`; `menu.c` launch 9; `menu_draw.c page_main`): label OUTPOST FIREFIGHT, card note
"Survive wave after wave of the Flood or the Covenant in a ruined arena. Play alone or with up to three Chief bots." Over a campaign in progress A does nothing and the card says "Quit the
campaign first." (the same rule as ONI DATABASE: both drop the map in memory). A Halo: DCE DEPARTURE, not OpenCE; docs/plans/FIREFIGHT.md.
A opens the OUTPOST FIREFIGHT page (`PAGE_FIREFIGHT`, `menu_draw.c page_firefight`, `menu.c`): seven list rows with OUTPOST (`MENU_FF_ROWS`; eight without it), FIGHT, ARENA (`< PURGATORY >` / `< TERMINUS >` on every host, then the side's host's real-level `< LANDFALL >` / `< HIGH GROUND >` (b30) or `< ICEFALL >` / `< WHITEOUT >` (c40); `menu_t.ff_arena`, MENU_FF_ARENAS 16 = firefight.h FF_PICKS (the Halo 2 war games `< LOCKOUT >`, `FF_PICK_H2`, `< ZANZIBAR >`, `< MIDSHIP >` and `< IVORY TOWER >` are the last picks, offered by the c40 and b30 hosts that carry them); `menu_t.ff_arenas[side]` the offered ones from level_firefight_arenas, `menu_ff_arena_mask` / `menu_ff_arena_fit`; the card's chips list only the offered ones, four at most), DIFFICULTY (`MENU_FF_ROW_DIFF` 2, `< EASY >` .. `< LEGENDARY >`, `menu_t.ff_table.flags` bits 4-6 through `ffd_level_from_flags` / `ffd_flags_with_level` (src/firefight_difficulty.h), default NORMAL, LEFT / RIGHT wrap; the card's note prints the level's own numbers from `ffd_steps`; every row's card carries this level's icon at its top right, see "Difficulty badge"), FRAME RATE (`< 60 >` / `< 30 >`, `menu_t.ff_table.flags` FFR_FLAG_FPS30, the card a note per value), PLAYERS (`< 1 >` .. `< 4 >`, `menu_t.ff_table.flags` bits 1-3 through `ffa_players_from_flags`, default 2, a note per value; with OUTPOST the row stops at 1 plus the recruited bots seated on ROSTER, `menu_ff_players_max` / `menu_ff_players_of` in menu.h, and the note names only those bots), START and HIGH SCORES (the page list reads FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START, HIGH SCORES; without OUTPOST only, a final CODEX row remains); FIGHT (`< FLOOD >` / `< COVENANT >`, or NOT ON THIS DISC; the card carries a note per side
and the options) and START (note: "Clear each wave to end it, rest and take the loot, then the next comes. 10 waves, then endless."); START asks main.c for launch 9 with `menu_t.ff_side`; the
sides on offer are `menu_t.ff_sides`, set by main.c from `level_firefight_sides` at start and after every level. The page is in `tests/menu_draw_test.c` (every row, both sides, every disc).
HIGH SCORES (`MENU_FF_ROW_SCORES` 6, the seventh row) opens `PAGE_FF_SCORES` (`page_ff_scores`): the list windows (`list_rows`) over the best sixteen runs of `menu_t.ff_table`, each row the score and `1H 1B W<wave>[*] <E|N|H|L>[ C<n>]` (players as the match started, a star when all 10 were cleared, the DIFFICULTY word's first letter, `ffr_entry_level`, and C with the contract's number for a contract run); the card has `#rank  score` and the note "Wave N, vs SIDE[, endless], 1H 1B, LEVEL[, contract n]. Time m:ss. K kills. Favourite weapon: NAME."; the status line says Saved to VMU / No VMU. UP / DOWN walk, B returns to the OUTPOST FIREFIGHT page.

## Validation

Host tests: `tests/menu_widgets_test.c` (tab window, scrollbar geometry and hit tests, chevrons, help strip bounds, wrap), `tests/font_test.c`
(scaled text), `tests/menu_draw_test.c` (every page's draws stay inside 640x480, text inside its column, the card never overlaps the list or strip);
menu, controls and settings suites unchanged. Dev image boot and the visual judgement belong to the user; no emulator boot by an agent.

## OUTPOST FIREFIGHT START overlay (2026-10-25)

Not a menu page: drawn by level.c `firefight_overlay_draw` after `firefight_hud` (the game HUD stays under it) through the same widget sink as the CARNAGE REPORT (`gallery_mw`). A dim of
`0x80000810` over the running world, `mw_draw_tabs` at baseline 72 (CONTROLS, CHAT LOG, WAVE, CARNAGE), a card 40, 90, 560 x 316 with the tab (CONTROLS: two columns of action and binding,
`controls_binding_text` of the live scheme map; CHAT LOG: 14 lines of name and text, 83's `ffc_log_*`; WAVE: label / value rows `ffrep_row`, the bots in their colours; CARNAGE: `ffrep_draw` of the run so far), three
buttons at baseline 440 (RESUME, SETTINGS, QUIT RUN, 190 px apart, `mw_selected_bar` on the chosen one) and the hint line at 468. SETTINGS hands the pad to the pause menu's PAGE_MAIN (drawn by `pause_draw` over the dimmed
world); B back to PAGE_PAUSE returns to the overlay. A Halo: DCE DEPARTURE, not OpenCE (docs/CONTROLS.md OUTPOST FIREFIGHT controls).

## OUTPOST FIREFIGHT ALLY CHAT (2026-10-25)

Not a menu page: `ffc_draw` (src/firefight_chat.h) in level.c `firefight_hud` through the HUD widget sink. 640 x 480: the panel at x 24, 340 wide, the last line's baseline at 372, 16 px apart, 5 lines newest at the bottom, `NAME:` in the speaker's armour colour (REEF 0xff4f8cff, KILN 0xffe05050, QUILL 0xfff0f0f0, the player light yellow) then the text on a faint plate; a line shows 8 s and fades over 1.5 s. The typing box sits under the panel (`> text_`, 40 characters at most). The order wheel is drawn alone (the panel is hidden while it is open): the pointer, 8 wedges, a `TO: ALL / REEF / KILN / QUILL` box and a footer with the input's words. Every canned line fits the panel (widest 287 of 328 px; `tests/firefight_chat_test.c` measures all 1002). The pause menu's CHAT LOG tab lists the last 24 lines; the CARNAGE REPORT's box the last 12 (`ffrep_draw_full`). The hooks are pinned by `tests/test_firefight_chat_hooks.py`.

## OUTPOST FIREFIGHT WAVE PLATE (2026-10-25)

Not a menu page: `firefight_wave_plate_draw` in level.c (called by `firefight_hud` after the chat panel), the lines, the plate and the markers are `src/firefight_wavehud.h`. A plate 300 x 52 at x 170, y 30 (inside the TV's safe area; ends at y 82, the DEBUG INFO line sits at y 92) in 0x90040c18 with an accent line 2 px on top; the top line is LARGE at 90 % (narrowed to the plate), the second the small face centred: GET READY / WAVE 1 IN n before the first wave, WAVE n OF 10 (MAYHEM, or ENDLESS) with ENEMIES LEFT, SCORE and KILLS in a wave and the finish, WAVE n CLEARED / NEXT WAVE IN n in the break, VICTORY. With 1 to 3 enemies left and none still to spawn the second line turns orange and each enemy gets a marker (0xffffa020): on the screen a down pointing triangle 14 px over its head (the head point 0.25 wu over the body) with its distance in metres above it, off the screen the hit arrows' ellipse arrow (`fhit_edge_arrow`) with the metres beside it; seen through walls on purpose. The wheel's hold bar and hint line are unchanged.

## OUTPOST FIREFIGHT HIT DIRECTION (2026-10-25)

Not a menu page: `firefight_hits_draw` in level.c (called by `firefight_hud` before the name tags), the slots, the bearing and the shapes are `src/firefight_hits.h`. One red (0xffff3a28) triangle per source direction on the ellipse (320, 240) with half axes 262 x 186 (inside the TV's safe area), its tip pointing out from the centre (20 px out, a 9 px back and 13 px to each side), under it a black outline 3 px larger at 60 % of its strength; the bearing is the source's direction in the render camera's frame (`atan2(right . d, forward . d)`, the third person camera when it is on); full strength for 1.0 s, then a linear fade to nothing at 1.5 s; a hit within about 20 degrees of a live arrow refreshes it, at most four, the oldest replaced; a source with no direction (the player's own feet, straight over the camera) shows nothing. OpenCE's four arrows (interface/hud_unit.c:614) are not drawn in this mode. The enemy muzzle flash is `fx_enemy_flash` (0.12 s, additive, half size 0.34 wu falling to 0.14 and a white core) at the muzzle of every enemy shot within 45 wu.

## OUTPOST FIREFIGHT NAME TAGS (2026-10-25)

Not a menu page: `firefight_tags_draw` in level.c, called by `firefight_hud` before the chat panel, through the HUD widget sink; the layout, the projection and the dots are `src/firefight_tags.h`. The head point (feet + 0.88 wu, a marine 0.80) is projected with the 3D view's own constants (`screen_consts`) and converted to the 640 x 480 layout space through the inverse of hud.c `text_draw`'s transform (`320 + (x - 320) * aspect`, `* hud_scale_x + hud_off`), so a tag sits over the head in 4:3, wide and 768 x 480. The name is the small face centred on the anchor in the ally's armour colour, a black copy 1 px down and right at 75 % under it; alpha 1 up to 18 wu, linear to 0 at 30 wu, 0.45 of that when the ally is downed; dropped behind the camera, nearer than 0.25 wu along the view, or within 8 px of the screen edge; at most 7, the nearest. The typing dots are three 3 px squares, 3 px apart, 15 px above the tag's baseline, the lit ones in the ally's colour and the rest at a quarter, one, two, three lit on the chat clock (a step every 0.25 s). `ffc_bot_typing` (a bot has a line queued in `ffc_t.pending`) and `ffc_player_typing` (the chat line is open) drive them: no new timer, and the dots end in the tick that shows or drops the line.

## OUTPOST FIREFIGHT CARNAGE REPORT (2026-10-24)

The end-of-run screen of OUTPOST FIREFIGHT (`src/firefight_report.h ffrep_draw`, host tested by `tests/firefight_report_test.c` with the real fonts; hooks in `level.c firefight_hud` and `firefight_tick`). Not a menu page: it
is drawn in the level over the frozen arena through the HUD sink (`gallery_mw`, `menu_sink_hud.c`), with the menus' widgets (`mw_card`, `mw_text_fit`, `mw_help_strip`) and palette, so it looks like
HIGH SCORES. 640 x 480: a full scrim, the header CARNAGE REPORT (INTERSTATE at 150 %, the accent rule), a line RUN SUMMARY / arena / side / VICTORY or GAME OVER, NEW HIGH SCORE #n at the right when the
run ranked; three cards (y 164..400): left top PLAYERS (x 40..288, 76 high: PLAYER / SCORE / KILLS / DOWNS, a header row and up to four rows at 13 px: an 8 px chip in the armour colour, the name, ranked by kills with a tie to the lower slot, the human's kills are the total less the bots', SCORE only for the human, the best KILLS in the accent colour); left bottom the numbers (one column, 13 px rows: WAVE, TIME, HEADSHOTS, MELEE KILLS, GRENADE KILLS, MULTIKILLS, BEST CHAIN, ACCURACY, DAMAGE TAKEN, TOP WEAPON, FAVOURITE, label left, value right; the menus' font is wide so two columns do not hold the worst case); right CHAT LOG (x 296..604, `FFREP_CHAT_LINES` 12 lines at 16 px from y 204, `ffrep_draw_full(..., const ffc_t *chat)`, NULL leaves the box empty): the last 12 lines of `ffc_log_get`, the oldest at the top, newest at the bottom, the name in `ffc_who_argb`, the text in a light blue, a line wider than the box (a typed one) shrinks to 70 %; no scrollback, no fade. Every canned line fits (the widest is 287 of 292 px: the test measures all 1002). Every text through `mw_text_fit`. Footer: A CONTINUE and B CONTINUE
(key plates under KEYBOARD + MOUSE). No bitmap, no texture, no VRAM, nothing on the disc. `ffrep_draw` and `ffrep_draw_ex(flags)` are `ffrep_draw_full` with no chat. The test draws the worst case numbers, both outcomes, an empty run, a run with no weapon kill, the four player rows with their ranking, the chat box empty, part full and overfull (30 lines pushed one by one: the newest at the bottom, the oldest gone from the top) and a long typed line, and checks that no text leaves its card and none is cut with "...". 4:3 and 768 x 480 share the 640 x 480 menu space.

## MAIN MENU order (2026-10-24)

Her ruling: the logical order. Top to bottom: **CAMPAIGN, OUTPOST FIREFIGHT** (the play modes), **ONI DATABASE, DISCOGRAPHY** (the extras), **SETTINGS, VIDEO, CONTROLS** (the options), **CREDITS** last. Before: CAMPAIGN, SETTINGS, VIDEO, CONTROLS, CREDITS, ONI DATABASE, OUTPOST FIREFIGHT, DISCOGRAPHY. The display order is ONE table, `menu.c menu_main_order` (row -> id, ids in `menu.h main_id_t`; `menu_main_row_of(id)` finds a row; a running campaign hides OUTPOST FIREFIGHT, ONI DATABASE and DISCOGRAPHY (her ruling 2026-10-25: they drop the map in memory, so they belong to the title; they are not greyed, they are not listed): `menu_main_rows(m)`, `menu_main_id(m, row)` and `menu_main_shown_row_of(m, id)` give the list shown now, `main_row` is a row of that list, and when `campaign_active` changes the cursor follows its id (CAMPAIGN if its row went away); over an OUTPOST / FIREFIGHT run (`menu_t.run_active`, set by level.c when the run's pause menu opens its SETTINGS pages, `menu.c main_mode` 2) VIDEO is hidden too (not greyed; it stays on the title's main menu); CREDITS is hidden too (the real roll runs from the title's main menu only; the short three name credits page that used to open over a campaign is gone, with `PAGE_CREDITS`); the `*_MODE` switches drop their rows from it, `MAIN_ROWS` counts them); `menu_draw.c page_main` and the accept handler look rows up by id, so every row keeps its behaviour (launch ids 5-9, the pages, "Quit the campaign first." for ONI DATABASE, OUTPOST FIREFIGHT and DISCOGRAPHY over a campaign). The pause menu's first row stays RESUME on top (the CAMPAIGN id). The tests name rows by id (`menu_test.c`, `menu_draw_test.c` and `menu_layout_test.c` draw every row of every page).

## OUTPOST FIREFIGHT CODEX (2026-10-24)

Without OUTPOST_RELEASE only, the last row of the OUTPOST FIREFIGHT page (the eighth; `menu.h` MENU_FF_ROW_CODEX 7, `PAGE_FF_CODEX`; `menu_draw.c page_ff_codex`, `menu.c`): the list names the three bots of `src/firefight_bots.h` with a 6 x 14 armour colour chip each (REEF blue, KILN red, QUILL white); the card at the right shows the highlighted bot: a 14 px colour square, the name (INTERSTATE), then `FULL NAME   AGE n`, a rule, and a scrolling body of field titles (RANK AND ROLE, HOMETOWN, RELATIONSHIP, DRIVING, SAYING, IN A FIGHT, BACKSTORY, NAMESAKE) in the muted colour, each followed by its wrapped text in white (the small font, 16 px lines, the card's width less 16). The wrap is measured with the font (`codex_wrap`), the number of lines past the window is the scroll limit, written to `menu_codex_max_scroll` by the draw each frame and read by `menu.c` to clamp LEFT / RIGHT (one line) and LT / RT (six lines); a scrollbar shows when the profile is longer than the window. Footer: UP/DOWN BOT, LEFT/RIGHT SCROLL, B BACK. Flat quads and the menu font, no art; the text is the data table (docs/plans/FIREFIGHT_BOTS.md is the same). `tests/menu_layout_test.c` draws every bot from the top to the last line at 4:3 and wide (nothing leaves the card, nothing cut with "...", the NAMESAKE field is reachable), `menu_draw_test.c` every bot at several scrolls, `menu_test.c` the navigation.


## OUTPOST hub (O1, 2026-10-25)

MAIN MENU > OUTPOST (label OUTPOST while `OUTPOST_RELEASE` is 1, src/outpost.h; OUTPOST FIREFIGHT otherwise) opens `PAGE_OUTPOST`: STORY, ROSTER, BASE, FIREFIGHT, CODEX, PROFILE, in that order (`OP_ROW_*`, menu.h). First visit opens PROFILE, then the opening once, then the hub. STORY is below. B returns CONTRACTS -> STORY -> hub -> main menu. FIREFIGHT is free play, has no objective selector, and cannot clear contracts. `MENU_FF_FREEPLAY_MASK` keeps picks 0..5 and 12..15; legacy contract-only picks 6..11 never appear. CODEX has PEOPLE / ARCHIVE tabs, not a separate hub archive shortcut. The three original companion cards already come through `ocx_card` from `ffb_people`; no duplicate people or card table. A Halo: DCE DEPARTURE, not OpenCE. FIGHT keeps FORERUNNER only with OUTPOST_RELEASE and an available host. FRAME RATE stays on FIREFIGHT. HALOPOST layout unchanged (the briefing's DIFFICULTY is the existing `mission_difficulty` byte); the STORY pages add session-only fields to `menu_t` (`story_menu_row`, `con_row`, `brief_*`, `launch_contract`, `con_present`, `story`). Custom-run SUPPLY / EARNED / trust are still saved after returning.

ROSTER (O2, 2026-10-25): the hub row ROSTER opens `PAGE_OP_ROSTER` (`menu_draw.c page_op_roster`): the 21 rows of `outpost_roster_data.h` as a list (a locked one reads `? ? ?`, dimmed; an unlocked one `NEW`; a recruited one `SEAT n` or `IN RESERVE`), the card names the person with rank and role, skill, weapon, driving and trust (`outpost_affinity.h oaf_tier_name`); a locked person's card says which clear brings them (the reward row: `OCX_SIM_LOCKED_HINT`). A recruits an unlocked person into the first empty seat (BARRACKS caps the recruits, `outpost_base.h obase_can_recruit`) and walks a recruited one through seats 1, 2, 3 and out (`ops_slot_assign` / `ops_slot_clear`). The seats reach the match through `outpost_team.h ot_apply`, which fills `firefight_allies.h` `ffa_slot_callsign` / `ffa_slot_argb` / `ffa_slot_id` / `ffa_team_cap` before a run (main.c); `ffa_name` and everything keyed by the callsign (skills, bodies, tags) follow, and `ffa_team_cap` caps the match's bots (level.c). `ot_clear` puts the three companions back after the run.

ARENA row (O6, 2026-10-25): `MENU_FF_ARENAS` 12 = `firefight.h FF_PICKS`; main.c `ff_arenas_refresh` leaves a mission pick out while its arena is locked (`outpost_missions.h opm_picks_open`); a mission pick's card note is the arena line plus the briefing (`opm_briefing`) and the status line says `CONTRACT CLEARED` or `CONTRACT NOT CLEARED YET` for the chosen side.

ARMOUR UP (O12, 2026-10-25): `PAGE_OP_ARMOUR_UP` (`page_op_armour_up`) opens after a run whose contract clear raised the tier (the story chain: C05 MARK V, C15 MARK VI; `outpost_armour.h oa_tier_for`, `oa_armour_up`, main.c): FROM / TO rows, the card `OLD > NEW` with `NEXT ARMOUR AT Cnn` and the SERVICE bar (`oa_service_percent`: the chain contracts cleared toward the next tier's contract), the bonuses of the new tier from `outpost_caps.h` and the colour chip. A or B continue to FIREFIGHT after a custom run and to the CONTRACTS list after a contract run (`menu_t.au_next`).

PROFILE (O4, 2026-10-25): the hub row PROFILE (and the first visit to the OUTPOST, before the hub) opens `PAGE_OP_PROFILE` (`menu_draw.c page_op_profile`): TAG (A edits: UP / DOWN change the letter in brackets, LEFT / RIGHT move, A or B done; A-Z then 0-9), COLOUR (0 to 255 around the hue circle, step 4, a swatch by the card tag line, `outpost_profile.h opp_colour_argb`), GENDER, INTERESTS (A opens `PAGE_OP_INTERESTS`, the 16 interests, three at most), the five background picks HOMETOWN / CIVILIAN JOB / SERVICE BEFORE / WHY I JOINED / DEFINING LOSS (six texts each, `opp_choices`), ROMANCE FLAVOUR (default ON) and DONE. B leaves (and marks the profile seen). The edits are `menu_t.op` (a copy of the save, `outpost_save.h`); main.c writes it to HALOPOST when `op_dirty` is set and the player is out of the editing pages, and swaps it with the global around a run. Footer rows as the other list pages. `tests/menu_draw_test.c` draws every row and variant, `menu_test.c` walks the page.

Wiring (2026-10-25): before every OUTPOST run main.c `outpost_run_setup` sets the player (`level_set_outpost_player`: the shown tier of the story chain (`oa_tier_for(chain, tier)`) with `level_outpost_mark_vi_available()`, gender, tag, the swatch nearest the YOU colour), the voices (`ov_set_cast`: the player by the TAG checksum, a bot by its roster row), and the base (`level_outpost_base`). The page decides the song (`om_of_page`, `outpost_music.h`; the title theme outside OUTPOST).

ARCHIVE (2026-10-26): the CODEX has two sections, PEOPLE and ARCHIVE (`menu_t.cdx_tab`, LT / RT switch them, `mw_draw_tabs`). The ARCHIVE section (`page_op_codex_story`) lists all 31 documents of `outpost_docs.h`: the opening and THE CONTRACTS once the opening has played (`OPS_F_INTRO_SEEN`), the report of each cleared contract (27), THE DEEPER DEBRIS after contract 14, THE LONG WATCH after contract 27, with READ or NEW (a bit of HALOPOST `global_hi`); the others read `? ? ?` (dimmed) and their card says what opens them (`od_locked_hint`); A on a locked entry does nothing, A on an open one reads it, as many times as she likes: `launch_level` 11 and `story_doc` for main.c, which loads `outpost_story.bin` (`outpost_file_load`, `ost_load_doc`), runs `level_outpost_reader_doc` on the title music's stream, and on the first full read adds `OD_READ_POINTS` (25) EARNED (reading never raises the armour tier); the opening counts as read when it has played, a re-read earns nothing. The opening (`level_outpost_intro`, launch 12) plays once when PROFILE is left for the first time (`OPS_F_INTRO_SEEN`). `PAGE_OP_REWARD` (`page_op_reward`): after the run that unlocks the reward entry (CHIEF (SIM), 83's `ocx_sim_unlock`), then on to ARMOUR UP or FIREFIGHT (`reward_next`).

CODEX / TALK (O8, 2026-10-25): the hub row CODEX opens `PAGE_OP_CODEX` (`page_op_codex`): the 21 people as a list (a locked one `? ? ?`, dimmed; the others with their trust tier) and the selected card (`outpost_codex.h ocx_card`: name, age, the eight fields, scrolling like the standalone bot CODEX, `cdx_row` / `cdx_scroll`); a locked person's card gives the clear that brings them, the reward row `OCX_SIM_LOCKED_HINT`. A on an unlocked person opens `PAGE_OP_TALK` (`page_op_talk`): the list is the topics the person can answer now (`oct_wheel`, new ones first, labels `oct_topic_label`) or, after a topic about someone, something or somewhere, the choices (the unlocked others, the 16 interests, the 8 arenas); the card is the log (the TAG's questions and the person's answers, `talk_log`, newest at the bottom, a note when trust crosses a tier). The answers are `outpost_talk.c` (weak functions of `outpost_talk.h`, so the menu host tests link without it): the lines image `outpost_lines.bin` is read when the page opens and freed when it closes, HALOPOST's flags and trust are written back (`op_dirty`), +1 trust for the first use of a topic with a person per run, three topics at most (`oaf_chat_topic`, reset by `outpost_talk_new_run` at every game run). Song OM_CODEX / OM_TALK.

BASE (O9, 2026-10-25): the hub row BASE opens `PAGE_OP_BASE` (`page_op_base`): the six facilities of `outpost_base.h` (ARMOURY, BARRACKS, MOTOR POOL, MED BAY, COMMS, SHOOTING RANGE; HALOPOST `base[]`) with their level (`LEVEL n` or `MAX`), then PRACTICE. Closed until KESTREL YARD is cleared once (`ops_base_open`; the card says so). A buys the next level for SUPPLY (`obase_buy`; an ENGINEER in the recruited roster takes 10% off the MOTOR POOL); the card shows the level and the next price, what the level does and what the next adds (`obase_rows`), the ARMOURY's second weapon as chips from level 2 (LEFT / RIGHT, `armoury_pick` in HALOPOST), and the last answer (BOUGHT, NOT ENOUGH SUPPLY, ...) beside the BALANCE. PRACTICE (launch 10, main.c) runs `level_outpost_range` when the SHOOTING RANGE is bought.


### OUTPOST menu source trace (2026-10-26)

OpenCE `source/interface/ui_widget.c` `event_handler_dispatch` invokes `ui_widget_event_handler_function_invoke` and applies widget navigation/audio flags. `source/interface/ui_widget_event_handler_functions.c` `difficulty_set` validates selection 0..3 and calls `main_set_difficulty`; `difficulty_menu_initialize` restores the matching-map difficulty, otherwise selects NORMAL (index 1). The handler function table is their caller. OUTPOST is an existing labelled DCE extra; OpenCE has no contract/base/roster counterpart. This reorganization changes that extra's menus and rejects implicit contract identity on custom launches; no claim of OpenCE story fidelity. Campaign navigation, pause, audio lifecycle and difficulty remain on their existing paths. No math added.

### OUTPOST STORY: CONTINUE, CONTRACTS, BRIEFING (2026-10-26)

A Halo: DCE DEPARTURE (OpenCE has no Firefight or OUTPOST). The calling surface is [plans/OUTPOST_CHAIN_API.md](plans/OUTPOST_CHAIN_API.md); the 27 contracts are `outpost_chain.h`, the progress is `menu.op.chain`, the briefing lines are `outpost_story.bin` (`ost_brief`).

- `PAGE_OP_STORY` (`page_op_story(.., 0)`): two rows. **CONTINUE** (value: the number of the next contract not cleared, or ALL CLEARED) opens the briefing of that contract (`opc_next`); if it is on the other disc the card says so (INSERT DISC n) and A does nothing; with every contract cleared it opens CONTRACTS. **CONTRACTS** (value `n OF 27`) opens the list. The page opens on CONTRACTS when the chain is finished. The card shows the place, the level, the contract's rating as the difficulty badge (Halo CE's difficulty icon at the card's top right, see "Difficulty badge"), the story's two lines, the enemy and the objective.
- `PAGE_OP_CONTRACTS` (`page_op_story(.., 1)`): the 27 contracts as one scrolling list (`list_rows`, `LIST_ROWS_MAX` 32), value CLEARED, OPEN (her word is AVAILABLE; it does not fit the row beside the longer place names), LOCKED or DISC n (open, but the map is not in the drive: `menu_t.con_present`); locked rows are dimmed. The card has the same lines, the best score with its difficulty word (BEST, from `chain_best` / `chain_step`), and the reason a contract cannot start as it is (LOCKED: CLEAR CONTRACT n FIRST / ON DISC n: START ASKS FOR IT) in the warning colour. A opens the briefing of an open contract, on either disc (a cleared one too: it can be played again, only the first clear unlocks); A on a locked row does nothing. The hub's STORY row shows `n OF 27`. B goes back to STORY.
- `PAGE_OP_BRIEFING` (`page_op_briefing`): header CONTRACT n, rows **DIFFICULTY** (LEFT / RIGHT over EASY, NORMAL, HEROIC, LEGENDARY, wrapping; kept in HALOPOST `mission_difficulty`; the card shows the four words as chips and the score multiplier of the step, `ff_step_of` / `ffd_steps`) and **START** (the page opens on it); the card's difficulty badge is the contract's rating, not the DIFFICULTY row. Nothing else is selectable (her ruling 2026-10-26): the frame rate is the saved FIREFIGHT setting, the squad is ROSTER's. START sets `launch_contract` and `launch_level` 13: main.c runs `level_firefight_contract` as the API doc's section 5 and returns to `PAGE_OP_CONTRACTS` on the contract just played (ARMOUR UP and the CHIEF (SIM) reward page, when they come, go on to it). B returns to where the briefing was opened from (`brief_from`).
- `menu_t.con_present` is a mask of the contracts whose map is in the drive (main.c `contracts_present`: `map.bin` found; read at start, when STORY opens and after a level or a disc swap). START on an open contract that is not present calls `disc_prompt_ensure` (as the campaign path); B there returns to the briefing; `level_firefight_contract` still refuses a map that is not on the disc; `menu_t.story` is `outpost_story.bin` while these three pages are on screen (main.c `story_sync` loads and frees it, `story_release` before a run), NULL when it is not on the disc: the briefing then shows the enemy and objective lines only.
- The unlock rule in the texts is the chain's: the BASE opens at contract 5, THE RUBBLE; a locked person's card says "Clear contract n, PLACE" (`opc_unlocking`: KILN comes with contract 1, QUILL with 2, the CHIEF (SIM) with 27); the facility slot comes with contract 14 (not saved state yet).
- FIREFIGHT's ARENA row keeps the free-play picks 0..5 and 12..15 (`MENU_FF_FREEPLAY_MASK`), including the pieces contracts 9, 10, 20, 21 and the SIM contracts play: a custom run writes nothing to the chain. HIGH SCORES stays the FIREFIGHT list and a contract run never enters it (`firefight_record_run`: rank -1 for `ff.contract`); the contract bests are on the CONTRACTS card. The squad of a contract run is exactly the ROSTER's seats (`ffa_team_cap_get`), the PLAYERS row is ignored.
