# Language glossary and string rules: FR / IT / DE (translator, 2026-11-16; Refs #415 IT, #416 DE, #417 FR)

Shared by dc-halo-french, dc-halo-italian, dc-halo-deutsch. Owner: dc-halo-translator. Terms marked ? wait for Scholar (lore) and Gouache (tone). Not a commit: Lead only.

## Source and format

- Source: `src/lang_en.json` (4,819 rows, per `blob`: M menu/pause, H HUD, T map tag text, F FIREFIGHT, O OUTPOST, S OUTPOST story). Never edit it.
- Your file: `src/lang_<code>.json` = `{"lang": "<code>", "strings": [{"text", "ctx"?, "blob"?, "tr"}]}`. `text` (+ `ctx`) is the English key, copied exact. Style reference: `src/lang_pt.json`.
- Order: M, then H, then T, F, O, S (`python tools/lang_strings.py blobs` = rows left).
- Slots (translator landed, HALOCFG byte 364): EN 0, PT_BR 1, RU 2, **FR 3, IT 4, DE 5**. Code page Latin-1 for all three: no oe ligature, no typographic quotes, no `…`, no en/em dash, no `„ “`. Use `oe`, `"`, `...`, `-`; German quotes `» «`.
- Keep `%s %d %u %x %c %f` in the same ORDER and count (the bake refuses a mismatch). Keep `{TAG}`, `{SIR}`, `%name` tokens, ` | ` pick-field splits and leading/trailing spaces of joined pieces as in English.
- A count is a whole phrase per number, never a glued "s" (`n == 1 ? "%u track" : "%u tracks"` are two keys). If your language agrees by number differently, write each key whole.
- Rows English by design (INFO, not errors): names, callsigns, units, codes, dev rows, map names, mode names (FIREFIGHT, OUTPOST), weapon and vehicle names, skull names.
- Crossplay (user ruling 2026-11-16, replaces her 11-14 "no crossplay" order and Lead's MULTIPLAYER order): the word is allowed; it means connections with other platforms (any, not PC only). Four English keys (CROSSPLAY, PC CROSSPLAY, "No bots during crossplay.", "Not available during crossplay.") use each language's modern-game term (table below), never MULTIPLAYER; a language with no own word keeps CROSSPLAY. English source rows unchanged (checked: src/lang_en.json no diff).
- Menu notes: say WHAT, one short sentence, about 60 characters (100 max), no judgement words (slowest / worst), no mechanism, no repeat of the option name.
- No time, minutes or file paths in player text. Numbers match the menu (seconds, %, metres, on/off).

## Length (fit)

PT is the measured reference: 1.07 x English median, 1.33 p90, 1.75 p99 (menu_overlap_test: no buffer cut). German runs longer (~1.12 / 1.46 / 1.94): compress capitals labels (button rows, HUD) first, notes second. A HUD toast must fit the HUD cell, a menu label its column: shorten, never cut. Check with `python tools/lang_review.py <code>`.
Cap: each table 65,536 B of text (M, H, F, O each its own file). The bake prints the margin.

## Glossary (keep English = proper name, same in every language)

| English | FR | IT | DE | Note |
|---|---|---|---|---|
| Halo, Master Chief, Cortana, Spartan, UNSC, Covenant, Flood | same | same | same | proper names stay (Scholar ?) |
| Elite, Grunt, Jackal, Hunter, Brute, Prophet | same | same | same | species stay English (Scholar ? official FR/IT/DE release) |
| Banshee, Warthog, Scorpion, Pelican, Ghost, Wraith | same | same | same | vehicles stay |
| weapon names (Assault Rifle, Needler, Plasma Pistol...) | same | same | same | stay |
| FIREFIGHT, OUTPOST, MULTIPLAYER, CAMPAIGN | same except CAMPAIGN | same except CAMPAIGN | same except CAMPAIGN | mode names stay English like PT/RU |
| CAMPAIGN | CAMPAGNE | CAMPAGNA | KAMPAGNE | |
| shield(s) | bouclier(s) | scudo / scudi | Schild(e) | |
| health | santé | salute | Gesundheit | Latin-1 has é (capitals É) |
| ammo / grenade | munitions / grenade | munizioni / granata | Munition / Granate | |
| difficulty: EASY NORMAL HEROIC LEGENDARY | FACILE NORMAL HÉROÏQUE LÉGENDAIRE | FACILE NORMALE EROICA LEGGENDARIA | LEICHT NORMAL HEROISCH LEGENDÄR | Heroic / Legendary are Halo difficulty names: Scholar ? keep English if official |
| crossplay (label) | CROSSPLAY (sentences "en multiplateforme") | CROSSPLAY (sentences "tra piattaforme") | CROSSPLAY (sentences "plattformübergreifenden Spiel") | Gouache final 2026-11-16: label CROSSPLAY in every language (RU КРОСС-ПЛЕЙ, JA クロスプレイ), sentences native: PT "jogos entre plataformas", RU "кросс-платформенной игре". No PC in the label. |
| ON / OFF | ON / OFF | ON / OFF | AN / AUS (Deutsch) | FR and IT keep ON / OFF (two-letter word, RU kept ON) |
| SETTINGS, CONTROLS, SUBTITLES, LANGUAGE | PARAMÈTRES, COMMANDES, SOUS-TITRES, LANGUE | IMPOSTAZIONI, COMANDI, SOTTOTITOLI, LINGUA | EINSTELLUNGEN, STEUERUNG, UNTERTITEL, SPRACHE | |
| BACK / SELECT / START | RETOUR / VALIDER / START | INDIETRO / SELEZIONA / START | ZURÜCK / AUSWÄHLEN / START | button names (A, B, X, Y, D-PAD, START) stay |
| ß in capitals | | | SS | Latin-1 has ß lower case only; capitals write SS |

Rows marked "same except" mean: the English word is the translation. Edit this table in place when a session settles a word; tell translator.

## Register

- FR: "vous" in prose notes, imperative infinitive on buttons (RETOUR). IT: "tu" imperative short on buttons (SELEZIONA), notes neutral. DE: Sie vs du is Gouache's call (open); neutral wording until he rules.
- Dialogue and menu text pass Scholar (lore, characters; Pilar is a character) AND Gouache (tone) before it ships (her 11-14). Bot lines (F table) keep the bot's voice: short, dry.
- F table bot lines and OUTPOST text: `ffc_sir_words` in `src/firefight_chat.h` has rows for EN and PT-BR only (fixed 7 / 8 byte fields: "senhor" fits, FR "monsieur" does not): no row = the English "sir / ma'am" is not swapped. Gap for Lead / Senior; until then write these lines without the address word where you can.

## Font and HUD letters

- Menu: Saira Latin-1 pak (`dossier_fonts.pak`, SAIRA_LATIN1 0xA1-0xFF in convert_fonts.py), same as PT-BR: à é ç ä ö ü ß are there; French oe ligature and typographic quotes are not.
- HUD / level text: Halo's own Latin-1 0xA0-0xFF atlas (PT path, hud.c hud_lang_atlases), 256 x 256 atlas, VRAM +32 KB over English (the PT / RU figure; FR / IT / DE share the PT atlas, never two at once).
- Language name: FRANÇAIS (Ç, 0xC7, in the Latin pak), ITALIANO, DEUTSCH.

## Review route

Session finishes a table -> `python tools/lang_review.py <code>` (0 ERROR, WARN read) -> translator review (glossary, length, format, register) -> Scholar (lore terms, official names) + Gouache (tone) -> Lead (RAM / disc cost, bake, boot). Report only to Lead.

## Cost (ESTIMATE until a bake exists; from PT at 1.07 x English)

Per language: menu table about 45-50 KB while a menu / pause page is up (freed before every load), H 5 KB with the level (gate), F 38 KB (FIREFIGHT only), O 38 KB (OUTPOST only), story 55 KB (reader only); disc about +150 KB each; gameplay resident 0; VRAM as PT-BR (same atlas); AICA 0. Code: 3 enum rows, 6 table rows (about +0.1 KB).

## Japanese (ja) column (jpn, 2026-11-16; Refs #418; slot LANG_JA = 6). All terms UNSURE until Scholar (lore, official ja names) and Gouache (tone)

Draft source: scratch lang_ja_draft.json (4,818 rows, machine-drafted by helpers, not reviewed). Code page `ja2` (own 2-byte glyph code, tools/lang_strings.py encode_ja), not Latin-1: ja rows may use kana, kanji, 、。「」・ー and ASCII only.

| English | ja (draft) | Note |
|---|---|---|
| Halo, Cortana, UNSC, Covenant, Flood, Forerunner, Sentinel | same (Latin) | UNSURE: official ja release may use katakana (コヴナント, フラッド) |
| Spartan / Master Chief | スパルタン / マスターチーフ | UNSURE; Chief as address stays チーフ or English |
| Elite, Grunt, Jackal, Hunter, Brute, Prophet | same (Latin) | UNSURE: species names |
| EASY / NORMAL / HEROIC / LEGENDARY | イージー / ノーマル / ヒロイック / レジェンダリー | UNSURE: M draft katakana, some tables kept English: make one |
| CAMPAIGN | キャンペーン | |
| CROSSPLAY | クロスプレイ | ruling 2026-11-16 (Lead; modern ja console games use クロスプレイ); not confirmed with an official Halo ja string |
| FIREFIGHT, OUTPOST, MULTIPLAYER | same (Latin) | mode names stay |
| ON / OFF | ON / OFF | |

The full list of 300+ UNSURE choices (outpost roles, achievement titles, difficulty, Chief, area names) is in the helpers' notes (scratch unsure_all.txt); Scholar and Gouache settle them through Lead.

## Level names (Gouache 2026-11-16, final): one native form per level per language

- Story prose (OUTPOST story, codex, bot lines, subtitles): native name. Titles, menu cards, mission-card references (e.g. "play THE MAW again" on a card that shows the title): English caps exactly as the title. One native form per level per language, no variants (a variant table check: grep the language's rows for each form).
- Proper names never translate in prose: Halo, Pillar of Autumn, Truth and Reconciliation, Keyes, 343 Guilty Spark (same in every language).
- Native forms below are PROPOSALS from memory of the localised Xbox releases, UNVERIFIED: Scholar checks them against the official release names before anything ships. Sessions use them now so the table is consistent; changing one later is a find and replace on the row set.

| Map | English title | FR | IT | DE | PT-BR | RU |
|---|---|---|---|---|---|---|
| a10 | The Pillar of Autumn | Pillar of Autumn | Pillar of Autumn | Pillar of Autumn | Pillar of Autumn | Pillar of Autumn |
| a30 | Halo | Halo | Halo | Halo | Halo | Halo |
| a50 | Truth and Reconciliation | Truth and Reconciliation | Truth and Reconciliation | Truth and Reconciliation | Truth and Reconciliation | Truth and Reconciliation |
| b30 | The Silent Cartographer | Le cartographe silencieux | Il cartografo silenzioso | Der stille Kartograf | O Cartógrafo Silencioso | Безмолвный картограф |
| b40 | Assault on the Control Room | Assaut sur la salle de contrôle | Assalto alla sala di controllo | Angriff auf den Kontrollraum | Assalto à Sala de Controle | Штурм рубки управления |
| c10 | 343 Guilty Spark | 343 Guilty Spark | 343 Guilty Spark | 343 Guilty Spark | 343 Guilty Spark | 343 Guilty Spark |
| c20 | The Library | La Bibliothèque | La Biblioteca | Die Bibliothek | A Biblioteca | Библиотека |
| c40 | Two Betrayals | Deux trahisons | Due tradimenti | Zwei Verrate | Duas Traições | Два предательства |
| d20 | Keyes | Keyes | Keyes | Keyes | Keyes | Keyes (table: Киз, Gouache / Scholar to settle) |
| d40 | The Maw | La Gueule | Le Fauci | Der Schlund | A Goela | Пасть |

ja, el: the sessions follow the same rule (native in prose, English caps in titles and cards); their native forms go in a column here when they send them. Level / map names are English in titles for every language.

## Other Gouache rulings (2026-11-16)

- FEET FIRST (theme name): English in every language, including PT and RU rows (the table had PÉS PRIMEIRO, НОГАМИ ВПЕРЁД, PIEDS D'ABORD: set back to FEET FIRST).
- Crossplay label: CROSSPLAY in all languages (RU КРОСС-ПЛЕЙ kept: not in the overlap list, fits), sentences native.
- "Shafted": the T-table row of map b30 (src/tag_text_en.json, kind "help": a string of that map's player_help_text tag, drawn by hud_game.c). Meaning (user): screwed over / cheated, slang. Final forms below (Gouache). Where exactly it shows was not traced (dropped by Lead).

## Mode names and "outpost" (Gouache 2026-11-16, final)

- FIREFIGHT and OUTPOST (the modes): English in every language, never translated, never abbreviated, one form everywhere (title, pause, version footer, notes). MULTIPLAYER and CAMPAIGN: native where the label column fits it whole (FR MULTIJOUEUR, DE MEHRSPIELER, CAMPAGNE / KAMPAGNE / CAMPANHA / КАМПАНИЯ), English where the native word does not fit (RU, PT, IT: MULTIPLAYER).
- "outpost" in prose: capitals OUTPOST = the mode, English. Lowercase "outpost" in a sentence = a place, native common noun: FR avant-poste, IT avamposto, DE Außenposten, PT posto avançado, RU аванпост (ja / el sessions pick). Test: could the menu button replace the word? Yes = OUTPOST English, no = native.
- "Forward Outpost" = the story's place name, not the mode: native, title case, one fixed form per language: PT "Posto Avançado" (no second "avançado" beside it), RU "Передовой аванпост" (caps ПЕРЕДОВОЙ АВАНПОСТ); FR "Avant-poste" (caps AVANT-POSTE; "avant" already means forward), IT / DE / ja / el: the session picks one form and writes it here.
- Shafted (b30 help-text string; a PUN: screwed over / betrayed first, shaft / drop inside; Gouache FINAL 2026-11-16, supersedes every earlier form; sentence case, no article, no punctuation; IT / PT / EL are idiom picks; Scholar may replace by official titles): FR "Entubé", IT "Incastrato" (Lead closed it after Affossato and Fregato), DE "Reingelegt", PT "Pelo cano", RU "Кинули", JA "はめられた", EL "Μας έριξαν".
- crossplay: label CROSSPLAY everywhere; sentences native. FR "en multiplateforme" (Lead 2026-11-16, replaces my "jeu croisé" note), IT "tra piattaforme", DE "plattformübergreifenden Spiel", PT "jogos entre plataformas", RU "кросс-платформенной игре".
- Lowercase "firefight" (Gouache 2026-11-16, final): in achievement / note / instruction rows where it means a match of the mode ("Win a firefight on Legendary.") it is the MODE: FIREFIGHT in capitals, English, native word for match around it (RU "Выиграть матч FIREFIGHT на легендарной сложности.", PT "Vencer uma partida de FIREFIGHT no Lendário."). In spoken lines where it just means a fight (bot chat, story, PT "tiroteio", IT "sparatoria") it is a common noun, native. Test for every language: could the menu button replace the word? yes = FIREFIGHT English.
- Version footer: the key "MP " is the full mode word, never abbreviated (FR "MULTIJOUEUR ", DE "MEHRSPIELER ", PT / IT / RU "MULTIPLAYER "), trailing space kept. Code: src/menu_draw.c version_text passes "MP " as a %s argument (was a whole-format literal with the version number: no table key, the translation never applied). English output byte for byte unchanged ("MP 0.15 b6"). Width in the footer: unmeasurable on host, boot list.

## Ship gates (user ruling 2026-11-16)

Translations are free and "good enough": no human native reader before release. "Native read" is NOT a gate. UNSURE terms go in the language's LANG_<code>_OPEN.md for post-release feedback and block nothing. Gates that stay: RAM / VRAM numbers, tests, boot proof, Gouache tone, Scholar lore.
