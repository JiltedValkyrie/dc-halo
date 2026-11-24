# Greek (el) open terms (greek session, 2026-11-16; Refs #420)

Post-release feedback only: none of these blocks a build (ship rule via Lead: translations are "good enough", no native-reader gate). Gates that stay: RAM / VRAM, tests, boot, Gouache tone, Scholar lore.

| English | Greek now | Question |
|---|---|---|
| EASY / NORMAL / HEROIC / LEGENDARY | ΕΥΚΟΛΟ / ΚΑΝΟΝΙΚΟ / ΗΡΩΙΚΟ / ΘΡΥΛΙΚΟ | translated like fr / it / de / pt / ru; Scholar: official Halo el names? |
| HOST | ΔΗΜΙΟΥΡΓΙΑ or kept HOST | button width; decide with Gouache |
| CONTRACTS | ΣΥΜΒΟΛΑΙΑ | |
| SUPPLY / survey crew / RUN | ΕΦΟΔΙΑ / ΤΟΠΟΓΡΑΦΟΙ / RUN | Outpost terms |
| HIGH | ΥΨΗΛΟ | |
| building names (MESS HALL, MED BAY, MOTOR POOL, MAP ROOM, LIFEBOAT BAY) | translated | names stay English by rule? Gouache |
| skull and achievement titles | English | |
| Shafted (b30) | Μας έριξαν | Gouache final; Scholar may replace by an official title |
| Piñata, Madrigal Début | Pinata, Madrigal Debut | cp1253 has no ñ or é (loses a letter) |
| crossplay sentences | μεταξύ πλατφορμών | label stays CROSSPLAY |
| outpost (lowercase, a place) | φυλάκιο | translator accepted |
| capitals | no tonos | standard Greek; dialytika stays |
| Language name | ΕΛΛΗΝΙΚΑ | Latin twins E H N I K A + Plex Sans Λ (code 0x89 Latin pak, 0x84 RU pak); ja pak: jpn's glyph id 11 |
| Greek font | IBM Plex Sans Medium subset | Gouache: Plex JP had no tonos / ς, rejected; Plex Sans (OFL, IBM public repo) complete, track 0 |

## Terms and lines to check (greek session, 2026-11-16)

- Monitor (343 Guilty Spark's role): Επόπτης. Check against LANG_GLOSSARY.md.
- Unclear source lines (the English itself is garbled, Greek is a guess): b30 #7 ("shotgun"), b30 #8 ("VIMS ON SHOTGUN"), d40 #12 ("taps" rendered as επαφές, contacts).
- Subtitle reading speed: the English breaks 15 chars/s in about half the rows, so each Greek line is held to max(15 x seconds, English length). Rows more than 5 characters over the English: a10 #134 cryoassist_011 (45 vs 37), a10 #188 a10_690_captkeyes (133 vs 114, 7.1 s), a30 #101 a30_870_cortana (49 vs 41), a30 #113 a30_1030_pilot (34 vs 24), a30 #93 a30_840_cortana (32 vs 27). Shorten if the boot shows a line cut off.
- Speakers: Πλοίαρχος Keyes (Navy captain), Λοχίας Johnson, Πεζοναύτης / Πεζοναύτες, Πιλότος (Echo 419); Cortana, Master Chief, 343 Guilty Spark stay English.
- Weight check (Gouache, later): when a title page with FIREFIGHT / OUTPOST beside ΕΚΣΤΡΑΤΕΙΑ exists, one shot; if the Greek rows look darker, capital labels go Plex Sans Regular.

## OFF in b6 (her order 2026-11-17)

Greek is switched off: her boot showed it garbled on hardware (cause not known; not reproducible on the host: tables, paks and the atlas bake clean). Hidden from LANGUAGE, a saved EL reads English, nothing staged on the disc. Everything stays in the tree. Switch: src/lang.h LANG_DISABLED_MASK (clear the LANG_EL bit, rebake, restage). First look when it comes back: the HUD atlas (hud.c loads the HUD pak into the RU slots, cp1253 bytes) and the menu pak on the image's disc root (serial `DOSSIER:` rows).

## Update 2026-11-23 (connect-first: the "Still connecting" pop-up, F-NET-STARTING-REFUSAL)
- "Still connecting. Try again in a moment." = "Ακόμα συνδέεται. Δοκίμασε σε λίγο." (UNSURE: a native sentence written without a native read; the register and the wording are for a later native pass).

## Update 2026-11-23 (#473 HEAD START, F-SKULLBASHER P3)
- "HEAD START" (SKULLS page row) = "ΠΡΟΝΟΜΙΟ" (UNSURE: "privilege", the weakest of the eight; the sense is a start ahead, not a right; a later native read may pick a better word). Not a gate (Lead, her translations rule 2026-11-16).
