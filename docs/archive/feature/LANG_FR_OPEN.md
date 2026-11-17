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
