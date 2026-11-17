# Boot checklist, one boot (Parity, 2026-11-16)

Every "boot owed" from the Parity reviews of #421 (crossplay E/D/A, B, C, F OFF), the language commit (#415-#420, ja pool fix) and the lobby look. Serial log is the proof: keep it (`dc-halo-logs\<date>-v<ver>b<N>-<HHMM>.txt`). Gate on every gameplay map: HEAP after load at least 2 MB free, no `UPFAIL`, no `Texture upload failed`, no `SFX block ... NOT loaded`.
Companion lists: docs/archive/feature/LANG_BOOT_CHECKS.md (language detail), docs/archive/multiplayer/XP_VEHICLES_PARITYTEST_NOTES_20261116.md (vehicles, ON build only).

## A. Boot and menus (no match)
1. Title footer: `v<campaign> b<N>  MP <mp>` in English; then with DE `MEHRSPIELER 0.33` width, and FR, IT, PT, RU, EL, JA: no clipped or overlapping footer (version_text mode word is a %s argument now).
2. SETTINGS > LANGUAGE: all 8 languages offered; pick each once, menus draw (no `?` boxes), JA and EL use their own pak. Return to English.
3. Crossplay menu text reads CROSSPLAY (no "PC CROSSPLAY"), RED TEAM / BLUE TEAM translated.
4. Log: VRAM LEDGER lines for the language atlas (FR/IT/DE/EL: +32 KB over English, one atlas at a time), no `Texture upload failed`.

## B. Campaign level in English, then in Japanese (one level each)
5. Per level: `LOADRAM`, `HEAP` after load >= 2 MB free, `VRAM LEDGER`.
6. JA only: log shows `VRAM LEDGER: ja glyph pool 8 KB` (not "NOT loaded"), glyph file 51-85 KB RAM, HEAP after load against English. Check: HUD toast draws, subtitles draw, a page turn shows no corrupt glyph (the pool line is per frame now), open the pause menu in the level (dossier ja pak about 310 KB VRAM: must not go under the VRAM reserve), pause menu has no LANGUAGE row (language lock), no language change mid-mission.
7. One Latin language (PT or DE) in a level: HUD prompts such as `Drücke [A] zum Aufnehmen: Pistol`, subtitles, no `?`.
8. Cutscene and credits in JA: text draws (frame hooks in credits and outpost intro).

## C. Crossplay, broadband (Ethernet / BBA)
9. Public list: feed up, OFFICIAL rows load. Pull the list down once: the pin stays joinable past 90 s; A on it joins; a refused join shows "Could not join this game. Try REFRESH." with REFRESH and B working.
10. Fresh link (hang up, reopen, open the list at once): the DNS retry resolves, log `XPLIST` with `ms_dns` up to about 1.75 s, no error.
11. Join a PC host match. Log rows to keep: `LOADRAM`, `HEAP` after load, `XPROSTER`, `XPJOIN`.
12. Two-player match then 8-player match (PC host, 7 others): lobby shows the 2-column roster past two players (names white, team headings tinted, YOU grey, note "Waiting for the host to start the match."). Look verdict is Gouache's.
13. Team Slayer lobby: teams red / blue from the host; the host auto-balances while this console loads: the match must NOT end (ticket rebind). Friendly teammates are not targeted.
14. In the 8-player match: bodies and corpses, kill a few players, the log must show no `Actor placements full`; the kill feed and HUD show the host's names.
15. Drop-in: join a match already running (late begin): the console loads, the body appears, you can shoot and be shot. Another player joining or leaving does not end your match (packets 21/22: log `XPROSTER in-game player added/removed ... the match goes on`).
16. Force a failure once (pull the cable mid-join): exactly one `XPFAIL ...` row, then the menu.

## D. Modem (if available, DreamPi 33.6k)
17. Join list shows 8-slot lobbies as joinable at admission; with more than 2 players the roster is refused (BAD_ROSTER), a 2-player match plays. Roster cap is 2; machine limit stays 8+1.

## E. Only if the image is built with XP_VEHICLES=1 (QA image, default OFF)
18. See XP_VEHICLES_PARITYTEST_NOTES_20261116.md. LOADRAM / HEAP on Blood Gulch with vehicle models (+1,884 B heap per native match); seat in a vehicle, the driver has one round trip of input lag (DEPARTURE 2, needs Lead / user yes before shipping ON).

## Pass rule
Any `Texture upload failed`, `UPFAIL`, HEAP under 2 MB, `Actor placements full`, or more than one `XPFAIL` per failure: not PASS, send the log to Lead.
