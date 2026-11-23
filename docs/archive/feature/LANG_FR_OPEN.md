# F-LANG-FR open questions (#417)

Table: src/lang_fr.json, 4,819 rows, Latin-1, no oe ligature (oe / OE). Review order: translator (glossary, length, format), Scholar (lore), Gouache (tone), Lead.

- ON / OFF = OUI / NON (PT: LIGADO / DESLIGADO). ACTIVE / DESACTIVE too long for toggles: Gouache call.
- SUPPLY = APPRO (short; CREDITS stays CREDITS). RAVITAILLEMENT / CREDITS options were dropped for one word.
- Remnant = vestiges (noun; "des vestiges" for the adjective). Kept English: Maw -> "la Gueule" (title THE MAW English), Sentinels, Marines, Hunters etc.
- Scholar: Kiln lore (Hephaistos / Vulcain row), "the ring" Halo vs anneau, "Never be your enemy" line, "Mum" = Maman, Gunnery Sergeant = sergent d'artillerie.
- Gouache: FEET FIRST = PIEDS D'ABORD, ROSTER = LISTE (bot text also EFFECTIF), KILLS = ELIMS, MARKSMAN = TIREUR, SHELLS = CARTOUCHES (1.67x), CROSSPLAY = MULTIJOUEUR, SHOOTING RANGE = STAND DE TIR.
- Level / map names kept English (PT translated several): rule needed.
- Role codes LOSR / MAR kept (PT: PRDR / FUZ). Keycaps ALT / CTRL / SHIFT kept English.
- Length: about 90 story rows past 1.4x; menu labels trimmed. Needs the host overlap test (menu_overlap_test) once the code is wired.
- Not done: shared code (LANG_FR=3, CODEPAGES, disc_sort, fonts) = translator; the F / O / T blob split bakes; subtitle JSON (assets_editable/subtitles/fr).

## Update 2026-11-16 (later)
- Table now 5,158 rows: M 1412, H 336, T 222, F 1276, O 798, S 1636 all covered (lang_review fr: 0 ERROR, 174 WARN length). tests test_lang + test_no_local_paths pass.
- Subtitles fr: assets_editable/subtitles/fr/<map>.json, 779 lines, 10 maps (speaker_fr, fr); bake not run, boot not done.
- CROSSPLAY rows = JEU CROISÉ (10 chars, label cap 12) / "Pas de bots en jeu croisé." / "Indisponible en jeu croisé." Evidence: French game menus say "Jeu multiplateforme" (EA Apex help, Epic Fortnite help "Autoriser le jeu multiplateforme", 15 chars); "jeu croisé" is the shorter French press and Fortnite-console wording (one search summary, screenshot not seen). EA FR and Activision FR keep "Cross-Play". Scholar or Gouache may prefer MULTIPLATEFORME if the label has room.
- SETTINGS = PARAMETRES (glossary), sir / ma'am = monsieur / madame (ffc_sir_words).
- Scholar: "Fireteam" = escouade, "Fortress World" = Monde-forteresse, "Party Crashers" = les trouble-fetes, "Silent Cartographer" = Cartographe silencieux (title English in menus), Reclaimer / construct / Forerunners kept, Cole Protocol = protocole Cole.
- Gouache: Johnson "enfoire", Cortana "Oh, merde.", "Sir!" = "Oui !", "Shafted" = "Coince", "over shield" = "surbouclier", 6 short a10 lines past 1.3x.
- Scholar (names / credits): Headhunter = Chasseur de têtes (mode name), Voice Talent = Comédiens de doublage (credits header). Width trims were tried and reverted: the host overlap test passes with the long forms (14,228 page states, 0 problems).

## Gouache rulings 2026-11-16 (via Lead), applied
- ON / OFF stay ON / OFF; ÉLIMS -> TUÉS (MULTI-TUÉS); LISTE -> EFFECTIF; FEET FIRST and level / map names English; crossplay label CROSSPLAY, sentences "en multiplateforme" (this replaces the JEU CROISÉ pick above).
- One punctuation rule: French space before ! ? : ; in the table and the subtitles. Dropship -> vaisseau de transport in subtitles.
- Kept for Scholar: "Sir!" = "Oui !" (c10 1624, loses rank). FINE per Gouache: TIREUR, CARTOUCHES, STAND DE TIR, surbouclier, PARAMÈTRES, vous.
- Later rulings applied: Shafted = "Entubé" (Gouache final); footer key "MP " = "MULTIJOUEUR " (never abbreviate; overlap 0 problems, real footer width needs boot); "poste avancé" -> "avant-poste" (place, lowercase prose); level prose = "le cartographe silencieux" (one form), La Gueule, La Bibliothèque.

## Update 2026-11-17 (HUD help, a10 tag text)
- STICK (HUD word for the analogue stick: H "STICK" = "STICK", "2ND STICK" = "STICK 2"): kept English as the gaming loanword. UNSURE: Gouache may prefer MANETTE.
- Table coverage unchanged: H 336 keys, T per map (a10 now staged: a10/lang_fr.bin, 3,528 B).

## Update 2026-11-17 (MULTIPLAYER HUD and match pause, H table: 150 keys, Refs: MP text report b5)
- Ordinals "1er" .. "16e" (place lines, "In %s place"): "first place" = "première place"; "tied for ..." = "À égalité en ... place". UNSURE: the place word form when the number is in the template.
- "is it" (tag / King, Oddball holder): "est le roi", "Vous êtes le roi!" (UNSURE: Scholar may prefer a game term).
- "was killed by the guardians" = "a été tué par les gardiens" (UNSURE: Scholar, lore term for the Forerunner guardians).
- "BACK TO ROOM" = "RETOUR À LA SALLE"; "PICK GAME" = "CHOISIR JEU" (button; the existing row, reused).
- "Blue leads Red %s to %s %s" = "Bleu mène sur rouge %s à %s %s" (UNSURE: argument order, team words in prose).
- "even" = "égal", "winning" = "en tête", "losing" = "en retard", "You are the odd man out" = "Vous êtes de trop" (UNSURE: Gouache tone).
- "Assists" = "Assistances"; Killtacular, Double Kill, Triple Kill, Running Riot kept English (badge names, like the existing rows).
- Not translated (UNSURE): mode names in the CARNAGE REPORT header ("TEAM SLAYER", "CTF", "KING", "ODDBALL", "RACE") come from mp_types.h and stay English.

## Update 2026-11-23 (connect-first: the "Still connecting" pop-up, F-NET-STARTING-REFUSAL)
- "Still connecting. Try again in a moment." = "Connexion en cours. Réessayez bientôt." (UNSURE: a native sentence written without a native read; the register and the wording are for a later native pass).
