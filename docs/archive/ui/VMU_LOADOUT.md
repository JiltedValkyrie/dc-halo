# VMU LOADOUT screen (Gouache layout, 2026-11-03; her item via Lead). Agent-only. Scholar codes (MENU_WORDING.md section 10), Parity facts, Senior codes. CODED 11-03 (Senior, vmu_loadout_render), Gouache GOOD on the exact LCD bits: the Senior render sheet (vmu_loadout_sheet_3x.png) matches pad1_loadout_sheet_3x.png.

Renders from the real 3x5 font (src/vmu_font.h), 1x and 3x, FINAL with her 1-dot padding (11-03 "nearly perfect, bring everything in 1 dot"): pad1_loadout_sheet_1x.png, pad1_loadout_sheet_3x.png, pad1_loadout_<state>_3x.png (full, energy, empty, one, vehicle, nothing). The unpadded loadout_*.png are the first draft. Script in Gouache's scratchpad; Senior re-renders from vmu.c once coded.

## Grid (final coordinates for Senior)

48x32 with 1 dot of padding on every side: content x 1..46, y 1..30. 3x5 glyphs at 4 px pitch. A full 12-character line is 47 px and does not fit, so nothing is laid out as a 12-character string: every line is a LEFT part at x = 1 and a RIGHT part right-aligned so its last glyph column is x = 46 (x = 47 - (4n - 1) for n characters). Text rows y = 2, 10, 18, 25 (the grenade row sits one higher so its inverse cell, y 24..30, keeps the bottom dot).

| line | y | left (x 1) | right (ends x 46) |
|---|---|---|---|
| 1 held | 2 | code | total, zero-padded to the weapon's max-total width (`459`, `08`, `060`, `000`) or battery `87%` |
| 2 other | 10 | code | same; whole line blank when one weapon |
| 3 | 18 | blank | blank |
| 4 grenades | 25 | `FG-n` glyphs at x 2..16 | `PG-n` glyphs at x 31..45 |

Inverse bar for the held line: x 1..46, y 1..7 (one row above and below the glyphs), glyphs cut out. ACTIVE GRENADE (her 11-03): the cell of the type the grenade button throws is inverse when its count is not 0: FG cell x 1..17, PG cell x 30..46, y 24..30 (one dot of margin round the glyphs, never touching the other cell); plain when that count is 0; nothing inverted when no grenades. `LOADOUT` on the nothing state centred at y 14. Longest right parts (`060`, `100%`) are 11 and 15 px; longest left `PISTL` 19 px; the gap never closes below 12 px.

## Marks and states

- Held weapon: line 1 always (CE puts the held gun first), drawn INVERSE: a filled bar y 0..6 with the glyphs cut out. On a 48x32 mono LCD this is the only mark that reads from a sofa; a caret would cost a column. Line 2 is plain.
- Low / empty: no word. The number says it: `PISTL    000`. Zero-padding keeps the column still so a falling count is visible at a glance.
- Energy weapon: the battery as `nn%`, right-aligned: `PR       87%`, `PP      100%`.
- One weapon: line 2 blank.
- No weapon held (vehicle turret, cutscene): lines 1 and 2 blank, no inverse bar; grenades stay on line 4.
- Nothing at all (no player, menu): `LOADOUT` centred on the middle rows (y 13). Never the Halo logo (title and loading only).

## Codes (Scholar 11-03, <= 5 chars, CE-true)

AR, PISTL, SHOTG, SNIPR, SPNKR, PR, PP, NEEDL; FG / PG for grenades. BALL / FLAG in MP carry no count: line 1 reads the code alone. FLAME never held; fuel rod and gravity rifle not player weapons in CE Xbox.

## Facts (Parity 11-03, code read, wt-mp) and the calls they settle

- Held weapon rounds: weapon_t mag / reserve (authoritative), capacity weapon_mag_capacity; inactive guns from weapon_t.slots[k]. Total shown = mag + reserve.
- Energy: mag_capacity 0; battery = weapon_battery(w) x 100. Carried energy gun: 1 - slots[k].age. Heat is not shown (one number a line).
- Grenades: player.grenades (frag) and plasma_grenades; both always shown; the selected type (grenade_type, switches with the grenade-switch input, Parity confirms) is the inverse cell when its count is not 0.
- Held slot: the HUD frame's weapon_kind, not weapon.kind, so the LCD agrees with the HUD: -1 (cryo tutorial, riding without seat fire, turret) = lines 1-2 blank, grenades stay.
- Scripted camera (HUD hidden, f.visible false): CALL = lines 1-2 blank, grenades stay; the LCD never shows what the screen hides.
- Write cadence: the 250 ms gate in vmu.c is the BIO scroll's only. LOADOUT writes on CHANGE with its own 250 ms floor (4 writes a second at most), never in the per-shot path; absent or failed VMU silent. One LCD write is a blocking Maple transaction: Junior measures its ms before the Hitch cap is trusted. RAM: a 192 B bitmap in the sink, VRAM / AICA 0, no save write.

## Defaults (her order)

ONLY TWO VMUs (her 11-03): VMU 1 = LOADOUT, VMU 2 = CORTANA; no VMU 3 / 4 rows, no OFF value. FPS COUNTER optional, Halo logo at title + loading only (not selectable), debug screens hidden unless the debug flag. VMU SCREENS page rows and notes follow in MENU_WORDING.md (G3 VMU rows).

## Code facts for Senior (Parity 11-03) and the design calls

1. LOADOUT is a new id, append only (id 6; ids saved as a nibble; no OFF id, Lead 11-03). Picker uses an ORDER table (like video_wall_order): LOADOUT, CORTANA, FPS; HALO LOGO and the debug ids keep their ids but leave the cycle. Load clamp allows 6.
2. HALO LOGO stays in code (title / loading, slots past VMU_SLOTS); only the picker hides it. No OFF: a slot always shows something.
3. Hidden saved ids with debug off (LOGO, TRIS / VERTS, POSITION, FRAME TIME) resolve at use to THAT SLOT's default (VMU 1 LOADOUT, VMU 2 CORTANA), stored value untouched (Lead 11-03); a saved FPS stays FPS. Existing saves: MIGRATE only a still-default save (all four nibbles exactly the old CORTANA, FPS, LOGO, GEOMETRY -> LOADOUT, CORTANA), no HALOCFG step, no write at load; any deliberate choice kept (Lead 11-03).
4. Debug screens appear in the picker only with the debug flag (DEBUG INFO on, or the dev image: Senior says which, one rule in GAME_GUIDE). ADDITION row only; OpenCE has no VMU screens.
Pins moving with the default table {LOADOUT, CORTANA}: menu.h:161, tests/menu_test.c vmu defaults, CONTROLS.md:10, GAME_GUIDE VMU section, PROFILING.md link text, FEATURE_GAPS row. Boot check: fresh VMU 1 LOADOUT, VMU 2 CORTANA, 3 / 4 dark; RESTORE DEFAULTS on a changed save.
