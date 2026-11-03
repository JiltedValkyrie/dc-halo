# Settings + Video rearrangement proposal (Scholar, 2026-11-01, her order via Lead)

Status: PROPOSAL, docs only. No code, no bake. Tracker F-MENU-REDO. Mockups: dc-halo-cortana. Code owner later: Senior.
Sources read: src/menu.c (video_tab_rows, video_tab_row_count), src/menu.h (SROW_*, CONTROLS_ROWS, PAUSE_ROWS, menu_page_t), src/menu_draw.c (labels, notes, pause/settings/controls pages), docs/GAME_GUIDE.md "Video settings", docs/CONTROLS.md, docs/archive/ui/MENU_LAYOUT.md, PREGAME_MENU_THEME.md. Halo 2: HALO2_DECOMP clone (config key), include/screen_widgets.h, ui_definition.h, font_loading.h, dialog_callbacks.h, main_menu.h. Halo 2 ISO (HALO2_XISO) NOT extracted this pass: visual facts below from the decomp structs plus well known retail look, each marked.

## 1. Current tree (as drawn today)

MAIN (menu_draw.c:610): CAMPAIGN, OUTPOST (FIREFIGHT), ONI DATABASE, DISCOGRAPHY, SETTINGS, VIDEO, CONTROLS, CREDITS.
PAUSE (menu_draw.c:1566): RESUME GAME, RESTART CHECKPOINT, RESTART LEVEL, SETTINGS / MAIN MENU, DEBUG INFO, QUIT TO TITLE.

| Page | Rows now | Problem |
| --- | --- | --- |
| SETTINGS (menu.h:145) | MUSIC, MUSIC VOLUME, MENU SOUNDS, DEBUG INFO, VMU SCREENS, RUMBLE STRENGTH, RESTORE DEFAULTS | audio, debug and controller mixed in one list; DEBUG INFO is a tester row; MUSIC on/off + VOLUME is one thing twice |
| CONTROLS (menu_draw.c:1635) | CONTROL SCHEME, INVERT LOOK Y, LOOK SPEED, REMAP CONTROLS, BUTTON GUIDE, RESTORE DEFAULTS | fine; RUMBLE lives on SETTINGS instead of here; a separate top-level page beside SETTINGS |
| VIDEO tab DISPLAY (7) | QUALITY, SCREEN SHAPE, RESOLUTION, FRAME RATE, CAMPAIGN FOV, HUD MARGIN, RESTORE DEFAULTS | good |
| WORLD (5) | DRAW DISTANCE, DETAIL DISTANCE, BUMP MAP, OBJECT DISTANCE, FAR PROPS | good; names ok |
| OBJECTS (6) | OBJECT DETAIL, CUTSCENE DETAIL, OBJECT LIGHTING, OBJECT SHADOWS, ARMOUR DETAIL, CHEST MOTION | CHEST MOTION is not a quality knob (menu_draw.c:429 comment) |
| REFLECTIONS (4) | WALL + GLASS SHINE, REFLECTION DISTANCE, VEHICLE SHINE, CHARACTER SHINE | good |
| EFFECTS (5) | PARTICLES, VEHICLE PARTICLES, FLASHLIGHT ON OBJECTS, FLASHLIGHT SENSITIVITY, ANTI-ALIASING | ANTI-ALIASING is display, not effect; FLASHLIGHT SENSITIVITY is a test knob (menu_draw.c:476) |
| SHADERS (1; 3 on SHADERS_TEST) | WATER RIPPLES (GRASS, SNOW test only) | one row tab; "SHADERS" is an engine word (AGENTS: no engine name in player text) |
| DEBUG (dev image, 7) | DISABLE VEHICLE CARDS, DISABLE ALL CARDS, MEMORY LOG, LOG ON SCREEN, FORCE RAM LADDER, KEEP TAG NAMES, SERIAL LOG | inside VIDEO, reached by LT/RT past SHADERS |
| COMPARE (dev, 9) | ENEMY HIDE/SLEEP OFF, CROSS-QUADS OFF, FAR ROCKS OFF, BALANCED NEAR/FAR OFF, SPHERE CAP OFF, ENEMY EYES FROM TAGS, BOULDER HULLS, SURFACE REJECT OFF, KEEP ACROSS BSP | same |
| TOOLS (dev, 9) | TELEPORT TO CLUSTER, NEXT CLUSTER, GODMODE, FREEZE AI, SHOW HIDDEN WALLS, HIDE GRAV LIFT, GIVE OVER SHIELD, GIVE CAMO, UPFAILS | same; cheats beside video rows |
| PAUSE DEBUG INFO | OFF, SIMPLE, VERBOSE, ASSETS, FOGGY, KOS | tester row on the player's pause list; duplicate of SETTINGS DEBUG INFO |

Nine tabs on one page when a dev image; six on release. Player order today: how a row got added, not how often it is used.

## 2. Proposed tree

Rule: group by purpose, most used first, DEBUG out of the player's path. Halo 2 has ONE Settings screen with sub-screens (section 4): we do the same. MAIN loses VIDEO and CONTROLS as top rows (they become sub-pages of SETTINGS), so MAIN reads: CAMPAIGN, OUTPOST, ONI DATABASE, DISCOGRAPHY, SETTINGS, CREDITS. Pause: RESUME GAME, RESTART CHECKPOINT, RESTART LEVEL, SETTINGS, MAIN MENU, QUIT TO TITLE (6 rows; DEBUG INFO leaves the pause list; see DEBUG). Mockup shots2 pause shows 5: QUIT TO TITLE missing, keep it (campaign abandon needs its own row + confirm). If she wants VIDEO kept on MAIN for one-press reach, keep it as a shortcut to SETTINGS > VIDEO, same page.

### SETTINGS (hub, 4 rows + defaults)
1. CONTROLS
2. VIDEO
3. AUDIO
4. CONSOLE (VMU + rumble; hardware things)
5. RESTORE ALL DEFAULTS
(6. DEBUG: dev / PARITYTEST image only, or hidden chord; see below.)

### SETTINGS > CONTROLS (unchanged order, + rumble)
CONTROL SCHEME, LOOK SPEED, INVERT LOOK Y, RUMBLE STRENGTH, REMAP CONTROLS, BUTTON GUIDE, RESTORE DEFAULTS.
Why: Halo 2 Controller Settings = layout, look sensitivity, invert, vibration, auto-level in one screen (s_player_profile_settings: button_layout, thumbstick_layout, look_sensitivity, controller_flags.invert_look / vibration / auto_level; HALO2_DECOMP include/screen_widgets.h). Rumble is a controller thing, not a sound thing.

### SETTINGS > AUDIO (3 rows)
MUSIC VOLUME (OFF, 10 .. 100 %: OFF replaces the MUSIC on/off row, one row less), MENU SOUNDS, RESTORE DEFAULTS.
Later rows if ever added: SFX VOLUME, VOICE VOLUME (Halo 2 has voice_mask / voice_through_tv in the profile, same struct). Subtitles would live here too (profile byte subtitles).

### SETTINGS > CONSOLE (2 rows)
VMU SCREENS, RESTORE DEFAULTS. (Rumble moved to CONTROLS.) If she prefers fewer pages: fold VMU SCREENS into CONTROLS as its last row and drop CONSOLE.

### SETTINGS > VIDEO: 5 tabs (release), player order
| Tab | Rows (top = most used) | Change |
| --- | --- | --- |
| DISPLAY | QUALITY, SCREEN SHAPE, RESOLUTION, FRAME RATE, ANTI-ALIASING, FIELD OF VIEW, HUD MARGIN, RESTORE DEFAULTS | ANTI-ALIASING in from EFFECTS (it is a picture setting, applies on load like RESOLUTION); CAMPAIGN FOV -> FIELD OF VIEW (note says campaign only) |
| DISTANCE | DRAW DISTANCE, OBJECT DISTANCE, FAR PROPS, DETAIL DISTANCE, BUMP MAP, REFLECTION DISTANCE | WORLD renamed: every row is "how far"; REFLECTION DISTANCE moved here (metres, like the rest); order by what the player sees first |
| CHARACTERS + OBJECTS | OBJECT DETAIL, CUTSCENE DETAIL, OBJECT LIGHTING, OBJECT SHADOWS, ARMOUR DETAIL, FLASHLIGHT ON OBJECTS | FLASHLIGHT ON OBJECTS in from EFFECTS (it lights objects); CHEST MOTION OUT (see EXTRAS) |
| SHINE | WALL + GLASS SHINE, VEHICLE SHINE, CHARACTER SHINE | REFLECTIONS renamed to the word the rows already use; distance row gone to DISTANCE |
| EFFECTS | PARTICLES, VEHICLE PARTICLES, WATER RIPPLES | SHADERS tab gone: WATER RIPPLES joins EFFECTS (GRASS, SNOW follow it on test images); FLASHLIGHT SENSITIVITY -> DEBUG (test knob, no preset sets it, menu_draw.c:476) |
Tab count 6 -> 5 on release; row totals unchanged minus 2 moved to DEBUG/EXTRAS.
CHEST MOTION: it is "a general setting, not a QUALITY knob" (menu_draw.c:429). Put it last on CHARACTERS + OBJECTS if it must stay visible, else SETTINGS > EXTRAS with other non-quality toggles. Scholar vote: last row of CHARACTERS + OBJECTS, nothing new to learn.

### DEBUG (separate, never in VIDEO)
Reach: SETTINGS row 6 "DEBUG" on dev / PARITYTEST images (menu_dev_image), hidden on release; or on release behind the existing LT + RT hold chord (CONTROLS.md:7 already opens the perf overlay that way) so testers reach it without a row. Four tabs, today's rows unchanged:
1. INFO: DEBUG INFO (OFF, SIMPLE, VERBOSE, ASSETS, FOGGY, KOS; one place instead of SETTINGS + PAUSE), LOG ON SCREEN, MEMORY LOG, SERIAL LOG (QUIET / FULL), UPFAILS, KEEP TAG NAMES, FORCE RAM LADDER.
2. RENDER: DISABLE VEHICLE CARDS, DISABLE ALL CARDS, FLASHLIGHT SENSITIVITY, (GRASS, SNOW on SHADERS_TEST).
3. COMPARE: the 9 rows as today.
4. TOOLS: TELEPORT TO CLUSTER, NEXT CLUSTER, GODMODE, FREEZE AI, SHOW HIDDEN WALLS, HIDE GRAV LIFT, GIVE OVER SHIELD, GIVE CAMO.
Pause DEBUG INFO row: drop from the pause list on release (stays reachable through SETTINGS > DEBUG on dev images, and the chord). Release pause = 6 rows (RESUME GAME, RESTART CHECKPOINT, RESTART LEVEL, SETTINGS, MAIN MENU, QUIT TO TITLE), all player words. GODMODE stays DEBUG TOOLS only (her ruling 2026-10-28, menu.h:143).

## 3. Mapping old row -> new row (ids keep, only video_tab_rows / page tables move)

| Old place | Row | New place |
| --- | --- | --- |
| MAIN | VIDEO | SETTINGS > VIDEO (optional MAIN shortcut) |
| MAIN | CONTROLS | SETTINGS > CONTROLS |
| SETTINGS | MUSIC + MUSIC VOLUME | AUDIO > MUSIC VOLUME (OFF = old MUSIC off) |
| SETTINGS | MENU SOUNDS | AUDIO |
| SETTINGS | DEBUG INFO | DEBUG > INFO |
| SETTINGS | VMU SCREENS | CONSOLE (or CONTROLS last) |
| SETTINGS | RUMBLE STRENGTH | CONTROLS, after INVERT LOOK Y |
| SETTINGS | RESTORE DEFAULTS | SETTINGS > RESTORE ALL DEFAULTS (+ one per sub-page) |
| PAUSE | DEBUG INFO | DEBUG > INFO; row gone on release pause |
| PAUSE | SETTINGS / MAIN MENU | two rows: SETTINGS, MAIN MENU |
| VIDEO DISPLAY | all 7 | DISPLAY (+ ANTI-ALIASING after FRAME RATE; CAMPAIGN FOV renamed FIELD OF VIEW) |
| VIDEO WORLD | DRAW DISTANCE, DETAIL DISTANCE, BUMP MAP, OBJECT DISTANCE, FAR PROPS | DISTANCE, order DRAW, OBJECT, FAR PROPS, DETAIL, BUMP |
| VIDEO REFLECTIONS | REFLECTION DISTANCE | DISTANCE, last |
| VIDEO REFLECTIONS | WALL + GLASS SHINE, VEHICLE SHINE, CHARACTER SHINE | SHINE |
| VIDEO OBJECTS | OBJECT DETAIL, CUTSCENE DETAIL, OBJECT LIGHTING, OBJECT SHADOWS, ARMOUR DETAIL | CHARACTERS + OBJECTS, same order |
| VIDEO OBJECTS | CHEST MOTION | CHARACTERS + OBJECTS, last (or EXTRAS) |
| VIDEO EFFECTS | FLASHLIGHT ON OBJECTS | CHARACTERS + OBJECTS, after ARMOUR DETAIL |
| VIDEO EFFECTS | FLASHLIGHT SENSITIVITY | DEBUG > RENDER |
| VIDEO EFFECTS | ANTI-ALIASING | DISPLAY |
| VIDEO EFFECTS | PARTICLES, VEHICLE PARTICLES | EFFECTS |
| VIDEO SHADERS | WATER RIPPLES (GRASS, SNOW) | EFFECTS (test rows DEBUG > RENDER or EFFECTS tail on SHADERS_TEST) |
| VIDEO DEBUG (7) | all | DEBUG > INFO / RENDER as listed |
| VIDEO COMPARE (9) | all | DEBUG > COMPARE |
| VIDEO TOOLS (9) | 8 tools + UPFAILS | DEBUG > TOOLS; UPFAILS to DEBUG > INFO |

Notes: every moved row keeps its note text; three notes change (WHAT not WHERE, <= 60 chars): FIELD OF VIEW "Campaign view width, 40 to 90 degrees. Presets 60 or 70." (55), MUSIC VOLUME "How loud the music plays. OFF silences it." (43), SETTINGS > RESTORE ALL DEFAULTS "Controls, video, audio and console back to default." (51). GAME_GUIDE "Every row, by tab" table and CONTROLS.md lines 4, 6, 16 change in the same commit as the code (AGENTS Player video settings rule). QUALITY presets unchanged: video_presets / video_apply_options untouched, only tab tables move.

## 4. Halo 2 reference (how its menu is built)

Confirmed from HALO2_DECOMP (branch dce-notes clone, include/):
- One Settings model: the profile. s_player_profile_settings (screen_widgets.h, 0x1e0 bytes) holds controller_flags {invert_look, vibration, auto_level}, button_layout, thumbstick_layout, look_sensitivity, colors[4], model, voice_mask, voice_through_tv, subtitles. No video field at all: Halo 2 has NO video page (the Xbox has one output). The settings screens edit a COPY (g_54e5d0 at 0x54e5d0, profile_edit_begin / profile_edit_save / profile_edit_end): cancel throws the copy away, accept writes it. Our RESTORE DEFAULTS + "applies on next load" rows can copy that: edit a copy, B = cancel, A on DONE / leaving the page = save (today we save on the main menu, main.c; same idea).
- Screens are a stack with history: each screen's vtable slot 26 returns its load procedure "which the screen history uses to rebuild it" (screen_widgets.h header comment); B pops to the previous screen, rebuilt from its parameters (s_screen_parameters, 0x20 bytes, built by function_149f49). Main menu return and leave-session dialogs are callbacks (dialog_callbacks.h: dialog_callback_return_to_main_menu, _leave_sessions_to_main_menu). Rule for us: Back never loses typed state above it; one Back = one level; a destructive leave gets a choice dialog.
- Three shell modes pick three shared-globals tags (ui_definition.h e_shell_mode: campaign, multiplayer, main_menu; s_user_interface_shared_globals: ui_definition, screens[], game_variant_settings, strings). So pause (campaign shell) and title (main_menu shell) are different screen sets on the same widget code. Ours: PAGE_PAUSE vs PAGE_MAIN share menu.c; keep SETTINGS one page tree in both shells, as Halo 2 does.
- Fonts: a font table of up to 10 cached font files (font_loading.h k_maximum_font_count 10, s_font_header ascending/descending/leading heights, 96 kerning pairs); the retail set is the Conduit family (UNVERIFIED by decomp: file names not in headers; ISO fonts folder not opened this pass). Three sizes in use on screen: title/header bold, item, small description. Our four fonts (MENU_LAYOUT.md: INTERSTATE, LARGE, SMALL, SYSTEM) already map: HEADER, ITEM, SUBTEXT.
- Window manager (unknown_234c64.h c_window_manager): per-controller window channels, up to 0x23 screens, a color3f color14 = one tint colour for the whole UI. Halo 2's menu is ONE colour family (blue) with cyan focus; our PREGAME tokens (#081526 panel, #315B79 border, #39D9FF focus) match that.

Retail layout from the tags (Cortana, 2026-11-01, wgit / font_table read from the ISO; beats the memory text that stood here):
- Settings screen (wgit): list at x 96, y 171, row pitch 22; the description is a text box x 86..320 from y 285, UNDER the list, font index 5. Not a right-hand panel.
- Main menu wgit: logo at x 65, y 195 (not top-left). List y unresolved (field 35 overflow if read as pitch).
- Fonts on disc: Conduit AND Handel Gothic, both in font_table (font_loading.h k_maximum_font_count 10). "Conduit family" alone was wrong. MCC Halo 2 font_table (her install, read only; index = slot): 0 fixedsys-9, 1 conduit-12, 2 handel_gothic-11, 3 handel_gothic-24, 4 conduit-13, 5 conduit-9, 6 conduit-13, 7 conduit-12, 8 MSLCD-14, 9 conduit-13, 10 handel_gothic-13. So the settings description (font index 5) is conduit-9, headers handel_gothic-24, list items conduit-12/13. Ours: INTERSTATE 150 % = handel_gothic-24 role, LARGE 90 % = conduit-13, SMALL = conduit-9.
- Corners: real bitmaps (ul / br) with glow, not a 45-degree 1 px cut. A flat cut corner is Cortana's choice for the pause panel only, where no texture fits.
- Sounds: cursor tick, accept chime, back lower tick (sound ui tags; names still unverified). Back = B everywhere; pause list Resume, Restart Checkpoint, Restart Level, Settings, Return to Main Menu (menu.h:379 cites ui_widget_event_handler_functions.c :1523-1527 for the restart rows).

What Halo 2 has that we skip: profile names, Appearance, Xbox Live rows. What we have that Halo 2 lacks: VIDEO (needed, the Dreamcast is CPU bound), VMU SCREENS, DEBUG.

## 5. Which Halo 2 screen each of ours copies (for Cortana)
| Ours | Halo 2 screen | Note |
| --- | --- | --- |
| MAIN | main menu | left list; H2 description UNDER the list, ours stays RIGHT (6 rows at 31 px end y 386, band at 400: no room; DEPARTURE look, her call, Cortana 11-01) |
| PAUSE | campaign pause | same list skin over the dimmed game, 5 rows |
| SETTINGS hub | Settings | left list of sub-screens |
| CONTROLS | Controller Settings | LEFT/RIGHT values; description under the list; BUTTON GUIDE = our own picture page |
| AUDIO, CONSOLE | Audio Settings | 2-3 rows, same skin |
| VIDEO tabs | NO Halo 2 counterpart | keep our list + card (MENU_LAYOUT.md) but in the Settings skin; tabs as a thin row of 5 chips under the header, LT/RT, never more than 8 rows a tab |
| DEBUG | none | plain mono SYSTEM font allowed, no theme polish, dev only |

## 6. What Cortana needs for mockups
- Both shells: title (scene behind) and pause (dimmed level behind), 4:3 and 16:9 (SCREEN SHAPE squeezes 0.75; MENU_LAYOUT.md safe region).
- Pages: MAIN (6 rows), PAUSE (5 rows release), SETTINGS hub (5 rows), CONTROLS (7), AUDIO (3), VIDEO DISPLAY (8 rows + 5 tab chips), DEBUG INFO tab (dev look, optional).
- Text roles and colours from MENU_LAYOUT.md (HEADER INTERSTATE 150 %, ITEM LARGE 90 %, SMALL notes, chips) and tokens from PREGAME_MENU_THEME.md section 4. Right card = our existing card (name, value with chevrons, option chips, note, CPU/GPU/VRAM pips on VIDEO rows).
- Row labels exactly as section 2; notes <= 60 chars, WHAT not WHERE; values in player numbers (m, %, degrees, fps).
- Help strip: A SELECT, B BACK, LT/RT TAB on VIDEO, as today (menu_draw.c:281-284).
- No logos (SEGA, Bungie, Dreamcast), no spiral stand-ins (PREGAME_MENU_THEME.md section 1).

## 7. Cost and risk (for Lead)
Code: table moves in menu.c video_tab_rows / row counts, a SETTINGS hub page, AUDIO/CONSOLE pages (small), pause list minus one row, DEBUG page gated on menu_dev_image or chord. No new assets, 0 KB VRAM, RAM a few hundred bytes of tables. Risk: HALOCFG layout unchanged (ids keep); tests/menu_draw_render.c and tools/menu_screens.py screenshots need re-golden; CONTROLS.md / GAME_GUIDE.md tables same commit. Her approval needed for: VIDEO leaving MAIN, pause DEBUG INFO leaving release, CHEST MOTION placement, tab names DISTANCE / SHINE / CHARACTERS + OBJECTS.

## 8. Final look: LOCKED (her approval, 2026-11-01; Cortana + Scholar)

Design locked: nobody changes it without her. Mockups stay in Cortana's scratch, not in the repo. Numbers are estimates until Junior measures on real menu code. No src yet: Senior ports after sun stages 1 + 2, on Lead's go.

Look, theme ODST (default):
- Ring animation live behind every title page (src/scene.c scene_render). All chrome = pixels in the existing ARGB4444 frame quad, no new PVR layer expected.
- Selected row: amber slab, left edge to row end, slanted end, dark text. Other rows: white text, 1 px dark shadow. No panels, no hairlines (her approved look; a slab reads better, not a hardware limit).
- Wash: PVR Gouraud quads, not frame pixels (Lead's call; frame gradient counted 32-45 ms by Junior). scene.c scene_set_wash beside scene_set_glow, z between ring and frame quad 1000. Left ramp alpha about 190 to 0 by x = 400 of 640, 2-3 vignette strips top + bottom, 1 slash band quad alpha 26. 4-8 tris, about 300 B text, 0 VRAM. Dust: skip, or a few points. No rain.
- Plates for bright ring steps under the description, value column and Chief: proposed as Gouraud quads too (centre peak, edges 0; 8 tris each), pending Junior's count; trim the Chief plate first.
- Frame (CPU, 4444) holds only text, slabs, Chief, keys, footer. Logo stays its own quad.
- Wash traps (Senior): it shows only where the frame pixel is empty or translucent, so no page scrim (MW_SCRIM, menu_draw.c) or panel over the wash area. Text AA edges over an empty frame pixel blend differently than over a painted wash: check on the first port image. A press still uploads the 1 MB frame.
- White Halo logo on main only (section 9); inner pages: small text wordmark + big page title. Values white. Description column right of the list. Footer: boxed button names.
- One accent: amber, on selected, current tab, chips, DONE / SEND. Green only on friend names in chat. No third accent.
- Row art on main, our own models + weapons, 2-bit amber outline, window up to 240 x 336, alpha 60 / 110. Rows with several arts cycle: hold about 5 s, ease about 1 s. No row art beside the approved set.
- CAMPAIGN poses (approved): cropped, flush with the screen's right edge, cut by the footer line, placed from the body only. A weapon may be cut by the panel edge; never shrink a pose to keep a barrel. Weapon pixels are cleared from the note text band. Model on the right-hand marker, clip unchanged:

| Pose | Clip, frame, yaw | Body px | Weapon | RLE B |
| --- | --- | --- | --- | --- |
| Rifle | gameplay stand rifle idle, 0, 3.93 | 410 | assault rifle | 4498 |
| Kneel | gameplay crouch rifle idle, 0, 3.93 | 350 | sniper rifle | 5063 |
| Climb | d40 D40climbup, 257, 3.93 | 430 | plasma rifle (mostly out of frame) | 6511 |
| Leap | d20 D20JumpDown, 75, 3.93 | 370 | shotgun | 5397 |
| Grab, facing camera | d40 D40climbup, 45, 4.71 | 400 | none | 5570 |

- Grab: no hanging or ledge-grab clip was found in our a50 data, so the d40 climb stands in; she approved it on the shot.
- Other rows: OUTPOST Warthog, Pelican; ONI DATABASE chip, computer bank; DISCOGRAPHY Guilty Spark, ring record; SETTINGS helmet; CREDITS lifepod. Waveform and cryotube are out.
- Row art route: small PVR textured quads, not frame pixels. Two slots, 256 x 512 PAL4, 64 KB each. Vertex alpha does the ease, 0 CPU per frame. On each new art, decode one RLE from RAM into the free slot, once per 5 s or per row move. Point filter keeps lines crisp. z between wash and frame quad, so text stays on top. Chief blit leaves the frame, so a press gets cheaper. Rejected: crossfade in the frame, about 30 redraws + 30 x 1 MB uploads per ease (scene.c:316-324). Rejected: disc swap, a seek on each row move during title music.
- Palette-format trap (Senior): PVR paletted textures must be twiddled, and the palette format is one global register. No src file sets it today (grep at 90a6c27 for pvr_set_pal, PVR_PAL_, PVR_TXRFMT_PAL), so set it at title entry, write 16 entries, and confirm nothing later assumes otherwise. VRAM takes no byte writes: decode and twiddle into a RAM buffer, then upload (RAM cost below). Fallback ARGB4444, 256 KB a slot, 512 KB total, no palette. Slots freed with ui_texture before a level.
- MESSENGER: your lines right-aligned with YOU at the far right; replies left-aligned with the friend name first. No bubbles.
- OUTPOST, TAG keyboard, MESSENGER: full wash (alpha 165), ring behind, abstract blue-violet glyph ticks in side gutters only. No readable characters, no arcs.
- Keyboard: greyed keys for the mode, DONE or SEND per mode. Opaque keys.
- Pause: flat quads over the frozen game (HUD quad sink, not scene_render), so no wash, bands or dust. 0 VRAM.
- VMU status text: cut. Add back only as live data.

Fonts (Lead's ruling): our resident fonts.pak by role, RAM 0, no Halo 2 faces, no Halo 2 assets in the repo. Titles INTERSTATE 150 %, items LARGE 90 %, notes and values SMALL. Fit fixes from the recheck: long list values live in the card only; pips laid out from label width; CASE / SYMBOLS key 136 px wide.

Cost (estimates):
| Item | Cost |
| --- | --- |
| VRAM ring pages | +128 KB row art slots, title only, 0 in gameplay (palette entries are registers); existing 1 MB frame; logo 16 KB, was 256 KB (section 9). Net -112 KB |
| VRAM OUTPOST, TAG, MESSENGER | +8 KB glyph sheet, there only; 0 in gameplay |
| RAM title | row art sheet 44.4 KB RLE (13 arts: poses 27039 B, other rows 18426 B), title only; decode buffer up to 64 KB title only, or smaller if decoded per row; wash + quad state under 1 KB; draw code not counted; fonts 0 (resident) |
| Tris | wash 4-8; row art 2 quads + plates 16 tris during an ease; glyph columns 8 at 4:3, 40 at 16:9, one strip each |
| ms, not measured | wash + plates under 0.1 ms submit; ease 0 CPU per frame; art decode + twiddle + upload a few ms, once per 5 s or row move, off the ring's frame budget only then |
| Press | Junior's count on real menu code replaces all earlier estimates; plus the existing 1 MB frame upload. Press only, 0 between |

## 9. Themes: spec for after the first port (her go, 2026-11-01)

Two themes, her ruling. FEET FIRST (Cortana's name; the locked section 8 look, called ODST in older notes) is the default. Second theme, Reach-based: name from Scholar via Lead, DOSSIER (Scholar pick 2026-11-01, my call). Built after the section 8 port. Mockups stay in Cortana's scratch. Numbers are estimates.

Values as built (Cortana + Lead 2026-11-02, override the table below): DOSSIER head, body, value, selected row text 236,240,244; row 196,206,216; mute 150,165,178; faint 110,122,134 (FEET FIRST 94,106,116); wash 20,28,38, peak 165, flat to x 200 (FEET FIRST 280), ends x 360; vignette 100; band alpha 0. No slab, no text shadow in either theme. Row: 1 px rule at the slab's bottom edge, selected amber plus 3 px tick left of it, other 150,165,178 at alpha 90; a greyed row keeps its rule. HUD, FIREFIGHT overlays, gallery, credits and the intro stay FEET FIRST: the table only holds during a menu page.

One table in menu code, no second draw path. Layout, tabs, keyboard, pause rows and font set are shared.

| Value | FEET FIRST | DOSSIER |
| --- | --- | --- |
| Accent | amber 255,186,56 | same |
| Text / unselected row | 222,228,232 | 236,240,244 / 196,206,216 |
| Dim | 128,142,152 | 150,165,178 |
| Ink | 6,10,16 | 12,18,26 |
| Wash colour, peak alpha, ends at x | 5,10,18; 190; 400 | 20,28,38; 165; 360 |
| Vignette alpha | 120 | 100 |
| Slash band, dust | 1 band, per section 8 | none |
| Selected row | slab | amber 1 px rule + 3 px tick, white text |
| Unselected row | plain | dim 1 px rule |
| Row art | on | off |

- No text shadow in either theme (src draws none). Unselected rows use the brighter value above so they hold on bright ring steps.
- Row art off is a look choice, not a saving. Both themes swap live, so the art sheet (44.4 KB) and slots (128 KB VRAM) stay on the title for either theme; Reach saves only decodes. Amber outline fights the hairlines.
- Rules are frame pixels, so they add no tris. Target output is progressive 480p (her correction), so 1 px rules hold; 480i is a low-priority check only.

### Main logo (her ruling, both themes)

The real Halo logo, white, alpha kept, above text DREAMCAST EVOLVED (SMALL, dim). Replaces the chrome logo.argb on main. Inner pages keep the text wordmark, so no compact logo. No other logos.
- Source: tools/assets/data/menu_logo_white.png, tracked (her order: her own asset, not from the ISO; builds never need assets_editable). 320 x 48 RGBA, white, 8-bit alpha, 5215 B, SHA-256 4edb3ac493fea4e40376090d66880b934e6f1a5265cdb213309c933b91dad681. Regenerate only from assets_editable/halo-logo-clean.png (1540 x 455 RGBA, gitignored): crop to alpha bbox 1389 x 207, LANCZOS to 320 x 48, RGB white.
- Bake: tools/extract-menu-graphics.py reads the tracked file and takes alpha to 16 levels. Drawn 1:1 at x 44, y 44 of 640, so no filter softening; text under it at y 100.
- Format: 512 x 64 twiddled PAL4 with a 16-entry white alpha ramp in its own palette bank. VRAM 16 KB against 256 KB today, -240 KB; disc -240 KB. Quality matches ARGB4444 here, because white needs only the 4 alpha bits.
- Fallback if PAL4 is dropped (section 8 palette trap): 512 x 64 ARGB4444, VRAM 64 KB, -192 KB.
- Port: scene.c read_texture size + make_header, own quad as now, compact_logo path removed or left unused (Senior checks every caller); tests/test_disc_sort.py and test_disc_cdr_fit.py keep the file name, size changes.
- Stays legible on ring steps 4 and 7 in the mock, no shadow needed. Other ring steps not checked.

### First start

Order: PRESS START, CONTROLS question (with DUAL STICK warning), then THEME question, then main.
- New page PAGE_THEME_ASK in the locked list + card layout, title THEME, 2 rows, default row FEET FIRST. No thumbnails: the whole page draws in the highlighted theme, so the toggle is the preview. Card: name, one note, then WHICH THEME DO YOU WANT? and SETTINGS changes it later.
- UP / DOWN moves the row and previews at once. A, or START / ENTER where INPUT_ACCEPT carries them, takes the row, sets the asked bit, marks settings dirty, goes to main.
- B returns to the CONTROLS list and restores the theme in use. The scheme answer is already kept, so B from that list goes to the title, and START then opens THEME directly.
- Title check: scheme not asked, CONTROLS; else theme not asked, THEME; else main.
- A save older than v42: FEET FIRST, asked bit set, no prompt, row in SETTINGS available. It still gets the CONTROLS question if that bit is missing. No save: asks both.

### SETTINGS row

THEME in the hub, after CONSOLE, before RESTORE ALL DEFAULTS. Value row, LEFT / RIGHT or A swaps, live on change, saved like other rows. Note: "How the menus look." RESTORE ALL DEFAULTS sets FEET FIRST and never clears the asked bit. In a game, only palette and rows change; art slots belong to the title.

### Settings bytes (HALOCFG v42)

Byte 321 is full (bits 0-4 flags, 5-7 rumble), so a new byte.
- Byte 327: bit 0 theme (0 FEET FIRST, 1 DOSSIER), bit 1 theme asked, other bits 0. Release blob 328 bytes.
- SHADERS_TEST image: GRASS, SNOW move from 327, 328 to 328, 329, blob 330. A v41 test-image save reads them as OFF. Test image only.
- Read by version, not size: below v42, theme 0 + asked 1, because a v41 test save has GRASS in byte 327. Older build refuses a v42 save, the existing rule. Still one VMU block.
- feature/sun or any other change bumping VERSION first: take the next number; Lead orders it.

### Cost

Table about 80 B for both themes, resident so preview needs nothing extra. Extra text 2-4 KB for theme paths, about 1 KB for the page. VRAM +0 over section 8; logo saving counted there. RAM +1 settings byte. Effort about 1 session on top of the port. ms not measured; a toggle is one press (1 MB frame upload, Junior's count).

### Tests and docs

- tests/menu_test.c: first-start flow gets the THEME step, B path, toggle, title re-entry; hub row order; RESTORE ALL keeps asked bit. Check lines asserting PAGE_MAIN right after the scheme answer.
- tests/settings_test.c: v42 round trip, v41 and shorter saves load theme 0 + asked 1, no save asks, test-image bytes moved, out-of-range bit ignored.
- tests/test_first_start.py: pins `#define VERSION 41`, add page wording and storage; "no new byte" comment no longer covers theme.
- tests/menu_draw_test.c, menu_overlap_test.c, menu_layout_test.c: per theme, including THEME page.
- Same change: docs/GAME_GUIDE.md First start + settings, docs/CONTROLS.md first-start line, menu note (60 chars, what not where).
