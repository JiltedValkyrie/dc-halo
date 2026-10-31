# FIREFIGHT bots: the character bible (data first)

Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat. The three allies of FIREFIGHT (players 2 to 4) are original characters, invented for this port: no canon character, name or backstory is used.
KILN and QUILL are new Spartans and REEF is a marine sergeant seconded to their detachment: **recruited adults**, not raised for it like the Chief, up and coming in the Halo 4 era. Each keeps one slot, one name and one voice for good.

**One place.** The text below is `src/firefight_bots.h` (`ffb_people[]`, the CODEX page reads it), and the lines the bots say are in the same file (`ffb_say[bot][situation][variant]`). A rename or an edit is made there; this file is the reading copy.
The pin `tests/test_firefight_bots.py` checks the names, ages and colours here against the header.

| | REEF | KILN | QUILL |
| --- | --- | --- | --- |
| Slot / armour | bot 2, BLUE | bot 3, RED | bot 4, WHITE |
| Full name | Tamsin Ouko | Dov Reznik | Sorrel Aldana |
| Age | 34 | 41 | 24 |
| Rank and role | Sergeant grade. Anchor: holds a point for the squad. | Master Sergeant grade. Veteran gunner: the squad's anvil. | Private grade. Scout and scribe: keeps the squad's log. |
| Hometown | Tern Landing, a tidal colony | Varga Station, a refinery ring | Low Cairn, a mining town |
| Relationship | Engaged to Bram Teague, a tug pilot, who taught her to drive | Divorced from Mirela; a daughter, Anja, 12, lives with her mother; he writes every week | Girlfriend Pilar Voss, a med tech on Pellam Dock; they write letters |
| Driving (`drive_pref`) | LOVES: takes the wheel first | IF NOBODY: drives if nobody else will | REFUSES: rides the gun, happy there |
| Saying | "Slow water wins." | "Pressure is the point." | "I write it down so it happened." |
| In a fight | Picks a spot and holds it; calls out the hidden and the flanking enemy; lets the fight come to her | Takes orders literally and finishes them; short hot bursts at close range; stays on the front line | Keeps close to the squad and hits whatever comes near; never the first to start a long range fight |
| Talkativeness | 4 (speaks up first) | 2 (rarely) | 3 |

## Backstories

**REEF (Tamsin Ouko).** Eleven years a hull rigger at Kestrel Yard, four in the fleet, the last as a marine sergeant seconded to the Spartan detachment. The yard shut when the war budget moved and the fleet wanted riggers who could work under fire, so she signed for the pay and the rank. She hums old sea songs on the comm, names her rifles after ships, jokes when she is frightened and fears silence on the line. She thinks the Chief is the man the rest of them are practising for.
Voice: warm, quick, puns and yard and sailing talk ("off the manifest", "weld seam", "anchors aweigh"), calls the player Spartan (her TAG once she has one) or boss, never swears, laughs at herself.

**KILN (Dov Reznik).** Eighteen years a Marine gunnery sergeant, on the ring when it fell, then the Spartan program took him as a veteran mentor, an adult in a unit of young ones. He did not want to retire. He counts rounds aloud, chews mints and carries a lopsided clay charm Anja fired at school, which he taps before every wave. He fears being the slow one and fears cracks in his kit. He calls the Chief Chief and means it.
Voice: terse, dry, one to four words, "copy", counts, a dark joke now and then, never exclaims much, says "Chief" like a rank.

**QUILL (Sorrel Aldana).** A logistics clerk and half a medical degree before the aptitude tests found her; the fleet recruited her and she took it to pay for Pilar's last year. The newest of the three. She keeps a paper logbook of every wave, quotes numbers, says "uh" and "sorry", whistles when scared and is afraid of falling behind and of deep water. She thinks the Chief is a hero and has said so too often.
Voice: earnest, nervous, polite, fast, "uh", "sorry", numbers and estimates, exclamation marks, calls the player sir, mentions Pilar.

## Namesakes (research 2026-10-24; what the callsign means in legend, and the trait taken from it)

The lead asked for real sources. What the search found, and how good it is:

**REEF.** A reef is a living wall built slowly by small creatures; it stops what rushes it and hides under the surface. Sailors' lore made hidden rocks and reefs the cause of wrecks, the way ancient sources have the Sirens lure ships onto rocky shores with a song
([New World Encyclopedia, "Siren"](https://www.newworldencyclopedia.org/entry/Siren): the Sirens "enchant" the sailor "and crash his ship upon the Sirens' rocky shore"). In the Yidinji (Cairns region) creation story of the Sacred Fish the reef is made by a broken warning
([AIATSIS, "Ocean Guardian"](https://aiatsis.gov.au/blog/ocean-guardian): Gunya spears a fish he was told to leave alone, the sea rises, the lava cools into the reef). Source quality: the first is a general reference, the second a cultural institute's account of one telling; neither says "patience", that reading is the port's own, from how reefs grow.
Taken for REEF: **patient, a barrier that holds** (she anchors a point and the fight goes around her), **a warner of hidden hazards** (she calls the flank and the hidden), **a hummer whose tune draws fire** (the siren: she hums on the comm), saying "Slow water wins."

**KILN.** Kilns turn clay into something hard by fire. A potters' custom, described in "Who are the kiln gods anyway?" ([Mesh and Cloth](https://meshandcloth.substack.com/p/who-are-the-kiln-gods-anyway)), is a little clay figure by the pit and a prayer to the kiln gods to keep the work from cracking (its "Homer" attribution for a kiln poem is a legend, treat it with caution).
Hephaestus, whom the Romans called Vulcan, is the god of the forge, a smith who made mechanical servants ([Wikipedia, "Hephaestus"](https://en.wikipedia.org/wiki/Hephaestus)), and Jewish folklore has the golem, a clay figure brought to life and bound to obey the word written into it
([Salvius, "A History of Robotics: Myth and Legend"](https://blog.salvius.org/2014/01/a-history-of-robotics-myth-and-legend.html)). Source quality: reference and blog level; the search found no source tying a kiln deity to Hephaestus, so the port keeps them separate.
Taken for KILN: **tempered by pressure** ("Pressure is the point."), **superstitious about cracks** (he taps a clay charm before each wave and checks his kit), **obedient like a golem** (orders are taken literally and finished), hard and quiet.

**QUILL.** The quill is the writer's tool. Thoth, the Egyptian god of writing, and Seshat, whose name is read "female scribe", are the patrons of those who write down and measure what is true; a scribe's pen is held to carry the duty to record truth
([Wikipedia, "Thoth"](https://en.wikipedia.org/wiki/Thoth); the same article names the reed pen and the palette among his symbols). A porcupine's quills are a defence by contact: the old belief that it shoots them is a myth, they only stick in what touches it. Source quality for the porcupine point: my search found only low quality pages; it is common knowledge and should be checked against a wildlife source before it is quoted anywhere public.
Taken for QUILL: **the scribe** (a paper logbook of every wave, numbers, "I write it down so it happened"), **defence by contact** (she stays close to the squad and hits whatever comes near; she does not start a long fight), **barbs that stay in**.

## What the bots say

`src/firefight_chat.h` picks, `src/firefight_bots.h` holds the lines: 49 situations, 3 bots, 1002 lines (8 variants for an event, 6 for an answer), every line at most 38 characters, never the same line twice in a row for a bot and a situation.
Events: KILL, HEADSHOT, MULTIKILL, BIG_ENEMY, CARRIER, WAVE_START, WAVE_CLEAR, WAVE_10, PLAYER_LOW, PLAYER_DOWN, REVIVING, GOT_REVIVED, BOT_DOWN, BOT_REVIVED, FRIENDLY_FIRE, PICKUP, AMMO_OUT, IDLE, GAME_OVER, VICTORY and, when a vehicle is in the arena, V_OFFER ("I'll drive"), V_GET_IN, V_HOLD_ON, V_REFUSE ("no way I'm driving"), V_NICE_SHOT, V_CRASH, V_ABANDON.
Answers: FOLLOW_TIGHT, COVER, AWAY, HELP, ATTACK, HOLD, FOLLOW, AMMO, WEAPON, THANKS, SORRY, NICE, WTF, LOL, HI, WHO, DRIVE, GET_IN, GUNNER, STOP, GET_OUT, UNKNOWN.
The intents the bots understand (typed text and the pad wheel) are the table in `src/firefight_chat_data.h`.

## The CODEX page

MAIN MENU > FIREFIGHT > CODEX (README "FIREFIGHT"): the three bots with their armour colour chips, and for the highlighted one a scrolling card with the fields above and the backstory and namesake text. It reads `ffb_people[]`.

## The chat engine (2026-10-24, written and host tested; wired into the game by the hook patch that follows the allies patch)

`src/firefight_chat.h` (portable, no heap, no file, no network; about 1.7 KB of static state, `sizeof(ffc_t)`, and about 35 KB of rodata for the 1002 lines; nothing per frame while nobody speaks).
- **They talk.** `ffc_event(&c, FFC_S_*, bot)` from the places things happen. An event is dropped inside its cooldown (the table in `firefight_chat_data.h`: KILL 14 s and a 35 % chance, HEADSHOT 7 s, MULTIKILL 8 s, BIG_ENEMY and CARRIER 10 s, PLAYER_LOW 10 s, IDLE 25 s ... wave and rescue lines have none), by its chance, and when no bot is up; two event lines are at least 1.2 s apart (the urgent ones, a downed player or bot, a wave, a rescue, the end, skip that gap). Who speaks: the bot named for its own cries (down, revived, friendly fire, reviving, "I'll drive", "no way I'm driving", a crash), else a talkativeness-weighted pick among the bots that are up (REEF 4, QUILL 3, KILN 2). A line is picked at random and never equals that bot's last line in that situation. The idle line fires once after 20 s of no movement or fire. Vehicle talk only when a vehicle is in the arena.
- **The panel.** The last five lines bottom left, `NAME: text` with the name in the armour colour (BLUE, RED, WHITE; the player is CHIEF in light yellow), a faint plate, each line shown 8 s and faded over 1.5 s; a 24 line log for the pause menu's chat log (`ffc_log_count`, `ffc_log_get`). Flat quads and the menu font, every canned line measured at most 287 px of the 328 px available.
- **Typing.** Enter or T opens a one line box under the panel (only when the caller allows it: not over the report or the pause menu), Enter sends, Esc cancels, Backspace deletes with a repeat, 40 characters at most, printable ASCII only (the keyboard reports HID usages; the US layout with Shift: a-z, 0-9, space and - = [ ] \ ; ' ` , . /). While it is open the caller zeroes the game's keys.
- **They understand.** Text is lower-cased, punctuation dropped, matched as whole words against the table (`ffc_rules`: 21 rules, one place to extend); the longest phrase wins; a bot's callsign, armour colour, first name, surname, any prefix of 3 or more letters of the callsign, first name or surname ("tam", "rez", "sorr"), or a nickname from `ffc_nicknames` ("tammy", "dovvy", "quills"; the one letter "q" only with a comma or colon after it: "q: cover me") addresses that bot ("reef get close", "Red, cover me"). Whole words only ("sorry" is not "sor", "tamper" is not "tam"), any case, punctuation ignored, a run of 3 or more of one letter squashed ("REEEF", "kilnnn"); a word that fits two bots names neither; no typo matching, "all / everyone / team" or no name addresses all. Orders (`ffb_orders_t`: follow LOOSE / NORMAL / TIGHT about 3 wu / FAR about 14 wu, stance NORMAL / COVER / HOLD / PUSH, a vehicle order DRIVE / PICK_UP / GUNNER / STOP / GET_OUT, `revive_first_until` = the clock + 20 s) are set on the bots addressed and read by the bots' AI (`firefight_allies.h`); the answer is in character, from the addressed bot or from the two most talkative bots up. Unknown text: one shrug.
- **The wheel (pad).** HOLD the wheel input: the first D-pad direction no action is bound to in the live map (DUAL STICK: up), else START (a tap is still the pause). Eight wedges clockwise from the top: FOLLOW ME, COVER ME, ATTACK, HELP ME, HOLD, GO AWAY, THANKS, NICE (the last two become PICK ME UP and DRIVE while a vehicle is in the arena); the stick picks one (dead zone 30 %), release sends it, release in the middle or B cancels; D-pad LEFT / RIGHT cycles who gets it: ALL, REEF, KILN, QUILL. The world keeps running; the caller zeroes the sticks and the D-pad while it is open. The command shows as the player's line and the bots answer.

### The player's name in OUTPOST (2026-10-24)

In FIREFIGHT the bots call the player "Chief" (95 times), "boss" (40) and "sir" (31): 165 of the bots' 1004 strings; 215 line variants change over both genders. In OUTPOST (docs/archive/outpost/OUTPOST.md) the player is a new Spartan with a TAG of one to four characters, never the Chief. `ffc_set_player(&chat, tag, female)` turns the
swap on; `ffc_push` then rewrites every bot line: the word "Chief" (and "Chief's") becomes the TAG, "sir" becomes "ma'am" for a female player (the case of the first letter kept), whole words only. "boss" is left alone (it is a word
for anyone). One line is about the real Chief and stays as written: Quill's "Chief's biggest fan." (she admires the legend; canon-safe: the Master Chief is a public hero, missing in action in 2554). The codex texts keep their Chief
sentences for the same reason (Reef thinks the Chief is the man they are all practising to be; Kiln calls him Chief and means it). The speaker label of the player is the TAG (`ffc_who_name_c`) in the chat panel, the CARNAGE REPORT's chat box and its players table. No new line; every substituted line
still fits the panel (the test measures all of them, both genders). Without `ffc_set_player` (FIREFIGHT) nothing changes.
