# CUSTOMISE page brief (Gouache, 2026-11-03; her ask via Lead: the MULTIPLAYER Spartan). Agent-only. Scholar words, Parity facts, Cortana mock + cost, Lead approves. No code before Gouache GOOD on the mock.

## What it is

One page, reached from the MULTIPLAYER list, where the player sets what other consoles see of them: a callsign, an armour shade, and MALE / FEMALE. Nothing else. Three decisions, one screen, no scroll.

## Where (her words 2026-11-03: "The player's character is CUSTOMISE.")

First row of the MULTIPLAYER list, above GAME TYPE. Reason: you first, then the match, then START. The list reads: who you are (CUSTOMISE), what you set for this match (GAME TYPE to BOT SKILL), what you do (START, HOST, JOIN). Never among the bot / match rules. DOSSIER two-column: first row of the PLAYERS column, above your own plate, the thing it changes. Value = the callsign, swatch beside it. Card note: "Your callsign and armour, as other players see them."

## Rows (both themes, same order)

| # | row | value | control | note (card) |
|---|---|---|---|---|
| 01 | CALLSIGN | 1-4 chars, e.g. SPARTAN | the OUTPOST TAG editor as is (UP / DOWN letter, LEFT / RIGHT move, A or B done) | One to four characters. Other players see it on your plate. |
| 02 | ARMOUR | shade name, e.g. COBALT | LEFT / RIGHT through the 18 CE shades (MP_SPARTAN_COLOURS.md table, CE names); swatch on the card | Your armour shade in free-for-all. Team games use the team colour. |
| 03 | GENDER | MALE / FEMALE | LEFT / RIGHT | Your voice and build. Same armour, same stats. (Lead 11-03: ships; the profile gender sets the human body, Senior wires it) |
| 04 | DONE | | A | Back to MULTIPLAYER. B does the same. |

Card right side = the player plate exactly as the lobby draws it (stripe in the armour shade, callsign, YOU, READY), so the preview is the real thing, not a render. No Spartan model on this page (no new asset, no VRAM).

## One source of truth (Parity / networking)

- CALLSIGN and GENDER = the OUTPOST profile fields TAG and GENDER (PROFILE_TAG, PROFILE_GENDER). Editing here edits the same stored values; the OUTPOST PROFILE page shows the same. No second name.
- ARMOUR = MP's own byte: index 0-17 into OpenCE profile_color_table (CE names in CE order: WHITE, BLACK, RED, BLUE, GRAY, YELLOW, GREEN, PINK, PURPLE, CYAN, COBALT, ORANGE, TEAL, SAGE, BROWN, TAN, MAROON, SALMON; GRAY stays CE spelling, Scholar; team override per game_engine_player_get_change_color). It is NOT the OUTPOST hue slider (0-255 around the circle, squad-facing). Reason: CE MP picks from 18 named shades and team games override it; the OUTPOST hue is a different thing with a different rule. Networking: this is the colour byte already planned in HELLO / WELCOME.
- Default when nothing is set: callsign from the OUTPOST profile if one exists, else CHIEF; armour index 0-2 random on first run (CE "good random" first 3); MALE.
- Save: callsign and gender already live where OUTPOST saves them; armour index = 1 byte. Session or HALOCFG is Cortana's number and Parity's rule; my ask is that it survives a reboot (a player sets this once).

## Look

- FEET FIRST: list + card as every page, tick selection, swatch 44x22 by the value. Card plate drawn with the net lobby plate code.
- DOSSIER: ledger, numbered 01-04, value right-aligned, plate in the right column under a hairline, MEMORY block not on this page.
- ARMOUR chips: no. 18 shades as chips is a paint shop; LEFT / RIGHT with the name and the swatch is enough. The plate shows the result.
- Zero amber on DOSSIER as always; FEET FIRST tick only.

## Wording (Scholar checks; CE shade names exact: White, Black, Red, Blue, Gray, Yellow, Green, Pink, Purple, Cyan, Cobalt, Orange, Teal, Sage, Brown, Tan, Maroon, Salmon; shown upper-case, GRAY stays CE's spelling or we take GREY: Scholar's call)

- MULTIPLAYER row note: Your callsign and armour, as others see them. (Gouache 11-05: one line, no orphan)
- Page header: CUSTOMISE. Breadcrumb (DOSSIER): FILE 02 / MULTIPLAYER / CUSTOMISE.
- Footer: LEFT / RIGHT CHANGE   A SELECT   B BACK (editing the callsign: the TAG editor's own footer).

## Not in this page

Emblems, service tag numbers, voice packs, a model preview, interests, backstory. OUTPOST keeps those where they are.

## Open

- Scholar answered: GRAY, CE order. Lines pass. Default callsign PLAYER.
- Networking: is the callsign already in HELLO / WELCOME at 4 chars, or does the plate need a longer field?
- Cortana: plate preview reuse cost; HALOCFG byte; mock in both themes at 640x480 + 2x.

## Networking answer (2026-11-03)

Callsign: already in HELLO + WELCOME, 12 B field, menu sends the OUTPOST tag (empty = "PLAYER"). Plate needs nothing longer. Colour byte exists (today hue 0-255); switches to armour index 0-17 with team override, same byte, protocol unchanged (nothing shipped). Gender: no field; (a) bit 7 of the colour byte (index fits 5 bits), 0 B, or (b) +1 B in HELLO and WELCOME. Networking leans (a); Parity / Lead call. Gouache: (a) is fine by me, it is a bit nobody sees. Default callsign when empty: SPARTAN everywhere (CUSTOMISE, plates, FRIENDS, wire); Lead ruling 11-03, CE has no default player name. Callsign clamp 11 on the wire (CE max, Parity).

## MULTIPLAYER page order (Gouache 2026-11-04; her words via Lead: "Start isn't at the top or bottom. I hate it. See how Halo 3: ODST does it.")

Logic: what needs no setup first, the setup, the one action last (every Bungie lobby ends on the START bar). HOST and JOIN were never peers of START: JOIN uses none of this page, HOST is a mode of starting. Both themes, pitch 30 / 24 (row pitch ruling, same day).

| # | row | value | note |
|---|---|---|---|
| 01 | CUSTOMISE | callsign | as this brief |
| 02 | JOIN | a saved friend's name if one, else ADDRESS in the value colour, never blank | the JOIN page carries the FRIENDS list above the typed address (FRIENDS_BRIEF.md); no separate FRIENDS row |
| | hairline (paper / slate) centred in a gap 8 px wider than the pitch (next base = base + pitch + 8); Cortana's half-pitch air each side was too much (START at 437 on the 456 footer) | | |
| 03 | GAME TYPE | | |
| 04 | MAP | | |
| 05 | BOTS | | |
| 06 | TEAM | | team games; slot fixed, nothing jumps |
| 07 | SCORE | | |
| 08 | BOT SKILL | | |
| 09 | NETWORK | < OFFLINE > / < HOST ONLINE > | a LEFT / RIGHT value row with chevrons like every other; HOST stops being a button |
| | hairline, same 8 px gap | | |
| 10 | START | | full width, white, no fill; note "Start the match." or, on HOST ONLINE, "Open the match to other consoles and wait." |

Fit: last baseline 122 + 9 x 30 + 16 = 408 FEET FIRST, 354 DOSSIER, card bottom 440. No section labels, hairlines only. Cursor: GAME TYPE on first visit, remembered after; wrap at the ends so UP from CUSTOMISE lands on START. B = main menu, settings kept.

DOSSIER: the ledger as every page, numbered 01-10, START row 10 under the second rule (Gouache 11-04 on Cortana's mock; the earlier two-column line is withdrawn, no such layout exists for this page).

Open: her three MCC screenshots (custom game lobby, a settings page, the campaign lobby) via Lead; Cortana mocks both themes before it goes to her; Senior codes with the CUSTOMISE page on feature/mp-row-live.

Mock 1 (Cortana 11-04, <scratch>/cortana/row_pitch/mp_modes_*): order GOOD. Values SLAYER, TEAM SLAYER, CTF, KING OF THE HILL, ODDBALL, RACE; SCORE 15 KILLS / 50 KILLS / 3 FLAGS / 2:00 / 3 LAPS, TEAM lit for TEAM SLAYER + CTF. KING OF THE HILL: FEET FIRST label 97 % passes; DOSSIER label floor 72 % refused -> the ROW takes a short form on both themes (Scholar's CE-true word, fallback HILL), chip and card title keep KING OF THE HILL. Card value line must not repeat the row's chevrons. Card notes placeholder until Scholar's text via Gouache (MENU_WORDING.md G9).

## Her rows (2026-11-04 night, via Lead; supersede the table above): 01 NAME (8 chars, TAG editor widened as FRIENDS; was CALLSIGN 1-4), 02 COLOUR (18 CE shades, swatch beside the value), 03 SEX (MALE / FEMALE, her word, F-MP-HUMAN-GENDER voice rule), 04 DONE. Panel frame (MENU_LAYOUT.md "Compact pass REDONE"): list, hairline, note, the lobby plate preview under the note, footer line. Default name SPARTAN stays; wire field 12 B holds 8.
