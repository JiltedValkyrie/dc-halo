# Language boot checks (translator, 2026-11-16; Refs #415 #416 #417 #418 #419 #420)

What the host cannot measure and the user's boot must look at. Written for the user booting the next image (any PLAY_MODE: GDemu / emulator = full quality). Pass = every line below true; a miss: note the screen and the serial line, tell Lead (nothing is shortened on a guess: the width numbers go to Gouache).

Greek and Japanese are OFF in b6 (garbled on hardware, her order 2026-11-17: src/lang.h LANG_DISABLED_MASK; hidden from LANGUAGE, a saved EL / JA reads English, not staged on the disc; the EL / JA lines below apply only when they are switched back on). Check on the b6 boot: LANGUAGE offers ENGLISH, PORTUGUÊS, РУССКИЙ, FRANÇAIS, ITALIANO, DEUTSCH only.

Setup once: SETTINGS > LANGUAGE (title only; no row in a mission, in the pause or in a match) offers ENGLISH + the languages on the disc. Serial log: release images log QUIET; for the LANG / HEAP / VRAM LEDGER rows below use a PARITYTEST image or SERIAL LOG = FULL.

## Every language (PT, RU, FR, IT, DE, JA, EL), one pass each

1. Title / MAIN / SETTINGS in the language: no cut text, no `?`, no square glyph. LANGUAGE row shows the language's own name (PORTUGUÊS, РУССКИЙ, FRANÇAIS, ITALIANO, DEUTSCH, JA, EL native).
2. Serial: no `LANG: ... not loaded` line at the title or at a level load. Menu RAM only while a menu page is up.
3. Start a10 (or any level): `HEAP after load` equals English within a few KB; the level keeps 2 MB free (gameplay gate); no `UPFAIL`, no `Texture upload failed`, no `SFX block ... NOT loaded`.
4. Pause in the level: LANGUAGE row is NOT there (lock: lang_locked). Pause, SETTINGS, back: text still the language.
5. Level HUD: pickup toast, objective, a help screen in the language (H / T tables). Letters drawn, none missing.
6. Subtitles (SUBTITLES ON): a cutscene line in the language; speaker name in caps; page turn on a long line.
7. FIREFIGHT and OUTPOST pages: mode names written FIREFIGHT / OUTPOST in English everywhere, one form (title, pause, version footer, notes).
8. Version footer (MULTIPLAYER pages and the title): "MP" is written as the full word (FR MULTIJOUEUR, DE MEHRSPIELER, PT / IT / RU MULTIPLAYER, JA / EL their word). Width: the footer must not run into the other footer text or off the screen. Note the px overflow if any (title footer "v<ver> b<N>  <word> <ver>" is the longest).

## Per language, extra

- **RU:** roster headers КРАСНЫЕ / СИНИЕ (MULTIPLAYER crossplay lobby with a PC host past two players, Team Slayer): each fits its column (about 127 px), 8 px air. Page 19 (FIREFIGHT / records page) title FIREFIGHT clear of "РЕКОРД: ЛЕГЕНДАРНЫЙ" (was the 144 overlaps). Crossplay row label КРОСС-ПЛЕЙ. MP pages: HOST title vs the online row and MULTIPLAYER title vs "ОНЛАЙН 0 ms" overlap the same way English does (baseline, not a language bug).
- **EL:** roster headers ΚΟΚΚΙΝΟΙ (124 px of 127, tight: Gouache wants 8 px air each side) / ΜΠΛΕ. HUD and subtitle Greek letters (tonos, dialytika) drawn. `VRAM LEDGER: hud language atlas` row: the KB and free VRAM (RU atlas slots, +32 KB over English expected). Menu pak 43.7 KB, HUD pak 16.3 KB, subtitle pak 10.8 KB: serial `DOSSIER:` rows say nothing was refused.
- **JA:** serial `VRAM LEDGER: ja glyph pool 8 KB` and the free KB after it; HEAP after load vs English. ja toast + subtitles draw; no wrong or flickering glyph for one frame at a page turn (the pool line is per frame now); pause in a level in Japanese (glyph pool shared with the HUD), then resume: HUD text still right. Roster headers 赤チーム / 青チーム fit. GAME OPTIONS / long note rows: text within the note box.
- **DE:** roster headers TEAM ROT / TEAM BLAU; long compound words on buttons and notes not cut (DE length p90 1.45 x English).
- **FR:** ÉQUIPE ROUGE (119 px) / ÉQUIPE BLEUE (114) fit; É drawn in caps; the crossplay sentences ("en multiplateforme") in the lobby notes.
- **IT:** SQUADRA ROSSA 136 px vs the 127 px column: look at the RED header against the BLUE header. If it touches: fallback ROSSI / BLU, tell Lead (Gouache rules).
- **PT:** roster headers VERMELHO / AZUL; `Pelo cano` on the b30 help text (Shafted).

## Numbers to write down (for the tracker rows)

Per language: menu table KB (serial or the LANG row), HEAP after load, `VRAM LEDGER` rows (hud language atlas, ja glyph pool), serial `DOSSIER:` rows, any px overflow with the screen name.
Estimates until booted: menu table 39 - 52 KB (freed before every load), gameplay resident 0, disc +about 150 KB a language, HUD atlas 32 KB over English (never two at once).
