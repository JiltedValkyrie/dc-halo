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
