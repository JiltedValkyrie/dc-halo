# FRIENDS page brief (Gouache, 2026-11-03; her ask via Lead: save a friend's address under a name, edit it when it changes, pick it to join). Agent-only. Scholar words, Parity facts, Cortana mock + cost, networking codes after Gouache GOOD on the mock.

## What it is

A list of up to 16 saved friends, each a name and an address (+ port). Pick one and you are joining. Add one, edit one, remove one. Nothing else: no online status, no invites, no "last played" (we hold no such data; nothing invented).

## Where

- SUPERSEDED 2026-11-04 (MULTIPLAYER page order, CUSTOMISE_BRIEF.md): no FRIENDS row on the MULTIPLAYER list. JOIN is row 02 (under CUSTOMISE, above the setup); its value is the saved friend's name if one, else ADDRESS. The FRIENDS list below lives on the JOIN page, above the typed address; ADD FRIEND stays its last row. The screens, card, wording and file facts below are unchanged.
- Was: one new row `FRIENDS` under JOIN, value "3 SAVED" / "NONE", note "Saved addresses. Pick one to join." (kept for the card note on the JOIN page's list section).
- JOIN page stays as it is for a typed address. One addition: once an address is typed or a join succeeds, the footer gains `X SAVE` which opens the FRIEND card with that address filled and the cursor on NAME. That is the natural moment to save; no second entry path.

## Screen 1: FRIENDS (list)

| row | value | A | note |
|---|---|---|---|
| 01..16 friend name (e.g. SPARTAN) | address, "192.168.001.020 : 5150" | joins: goes to the JOIN page with address and port filled, STATUS JOINING | "A joins. X edits." |
| last: ADD FRIEND | | opens an empty FRIEND card | "Save a name and an address." |

Footer: `A JOIN  X EDIT  B BACK` (on ADD FRIEND: `A ADD  B BACK`). Order = order added, newest at the bottom; no sorting, no moving. Up to 8 rows in view, scroll window like VIDEO DISPLAY (marks at the rule); the "never more than 8 rows" rule bends here because a list of names is a list, not a menu.

Empty state: one dim line in the list, "No friends saved.", ADD FRIEND selected, card note "Save a name and an address." Nothing else on the screen; no illustration.

Full state (16): ADD FRIEND row dim, its note "Full. Remove one to add another." A on it does nothing but a low tick.

No VMU: list works for this session (kept in memory until the console is off); status line at the card foot in warn colour: "Not saved: no VMU in port 1." (section 9 wording). Nothing blocks.

## Screen 2: FRIEND (card, new or edit)

| row | value | control | note |
|---|---|---|---|
| 01 NAME | up to 8 characters | the OUTPOST TAG editor (UP / DOWN letter, LEFT / RIGHT move, A or B done), widened to 8 | "Up to eight characters." |
| 02 ADDRESS | 192.168.001.020 | the JOIN page digit editor as is | "The friend's console address." |
| 03 PORT | 05150 | the JOIN page digit editor | "Leave it unless your friend says otherwise." |
| 04 SAVE | | A: saves, back to the list, the row selected | "Keep this friend." |
| 05 REMOVE | (edit only) | A: asks once in the card, "REMOVE SPARTAN? A removes, B keeps."; then back to the list | "Forget this friend." |

Header: FRIEND. Breadcrumb (DOSSIER): FILE 02 / MULTIPLAYER / FRIENDS / FRIEND. Footer: `A SELECT  B BACK`; while editing a field, that editor's own footer. SAVE with an empty name: name becomes the address's last group ("020")? No: SAVE stays dim until NAME has one character; note "A name first." Duplicate name allowed (two friends can share a name; the address tells them apart).

## Look

- FEET FIRST: list + card as every page, tick selection, values paper. The address in the value column in tabular digits so the colons line up down the list.
- DOSSIER: ledger, rows numbered 01-16, address right-aligned, scroll window of 8 with marks, card right: NAME as the card title, address and port under it as two key / value lines, note last. Zero amber.
- No avatars, no flags, no coloured plates: a name and an address.

## Wording (Scholar checks; UK spelling; no "IP", the player word is "address")

- MULTIPLAYER row: FRIENDS, value "3 SAVED" / "NONE", note "Saved addresses. Pick one to join."
- List note on a friend: "A joins. X edits."
- ADD FRIEND note: "Save a name and an address." Full: "Full. Remove one to add another."
- Empty line: "No friends saved."
- FRIEND card notes as the table; REMOVE ask "REMOVE SPARTAN? A removes, B keeps."
- JOIN page X SAVE footer word: SAVE. Its card after save: status "Saved as SPARTAN."
- No VMU: "Not saved: no VMU in port 1."

## Facts for Parity / networking

- Own VMU file HALOFRND (never inside HALOCFG or a save): 8 B header + 16 x 20 B (flags 1, name 12, address 4, port 2, spare 1) + 128 B pkg = 456 B = 1 block; saving notice total 36 (Lead 11-03; section 9 reads one constant). Networking's numbers.
- Address and port editors are the JOIN page's own; the FRIEND card calls them, no second editor.
- Joining from the list = the JOIN page path with fields filled, so STATUS, NO ANSWER, OFFLINE behave exactly as a typed join.

## Not in this page

Online status, invites, friend codes (OUTPOST FRIEND ID is a different thing: squad import, stays there), sorting, favourites, notes per friend.

## Open

- DECIDED (Gouache 11-03): the name is 8 characters, editor cap 8, charset A-Z 0-9 space; the file field stays 12 on disk, never written past 8 by us, so no hidden letters and no format step later. Reason: a 12-letter name plus "192.168.001.020 : 5150" does not share a row at 640 wide; 8 does, and the OUTPOST callsign is 4. Scholar's "twelve" declined on fit.
- Parity: session-only list when no VMU, acceptable? (Nothing is lost that was ever saved.)
- Cortana: mock both themes, list with 3 friends, empty, full, FRIEND card new and edit, JOIN page with X SAVE in the footer; cost of the scroll window reuse.
