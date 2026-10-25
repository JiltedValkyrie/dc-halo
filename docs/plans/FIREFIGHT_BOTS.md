# FIREFIGHT bots: the character bible (data first)

Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat. The three allies of FIREFIGHT (players 2 to 4) are original characters, invented for this port: no canon character, name or backstory is used.
They are the new Spartans: **recruited adults**, not raised for it like the Chief, up and coming in the Halo 4 era. Each keeps one slot, one name and one voice for good.

**One place.** The text below is `src/firefight_bots.h` (`ffb_people[]`, the CODEX page reads it), and the lines the bots say are in the same file (`ffb_say[bot][situation][variant]`). A rename or an edit is made there; this file is the reading copy.
The pin `tests/test_firefight_bots.py` checks the names, ages, pronouns and colours here against the header.

| | REEF | KILN | QUILL |
| --- | --- | --- | --- |
| Slot / armour | bot 2, BLUE | bot 3, RED | bot 4, WHITE |
| Full name | Tamsin Ouko | Dov Reznik | Sorrel Aldana |
| Pronouns | she / her | he / him | she / her |
| Age | 34 | 41 | 24 |
| Rank and role | Sergeant grade. Anchor: holds a point for the squad. | Master Sergeant grade. Veteran gunner: the squad's anvil. | Private grade. Scout and scribe: keeps the squad's log. |
| Hometown | Tern Landing, a tidal colony | Varga Station, a refinery ring | Low Cairn, a mining town |
| Relationship | Engaged to Bram Teague, a tug pilot, who taught her to drive | Divorced from Mirela; a daughter, Anja, 12, lives with her mother; he writes every week | Girlfriend Pilar Voss, a med tech on Pellam Dock; they write letters |
| Driving (`drive_pref`) | LOVES: takes the wheel first | IF NOBODY: drives if nobody else will | REFUSES: rides the gun, happy there |
| Saying | "Slow water wins." | "Pressure is the point." | "I write it down so it happened." |
| In a fight | Picks a spot and holds it; calls out the hidden and the flanking enemy; lets the fight come to her | Takes orders literally and finishes them; short hot bursts at close range; stays on the front line | Keeps close to the squad and hits whatever comes near; never the first to start a long range fight |
| Talkativeness | 4 (speaks up first) | 2 (rarely) | 3 |

## Backstories

**REEF (Tamsin Ouko).** Eleven years a hull rigger at Kestrel Yard, three in the fleet, one as a Spartan. The yard shut when the war budget moved and the fleet wanted riggers who could work under fire, so she signed for the pay and the rank. She hums old sea songs on the comm, names her rifles after ships, jokes when she is frightened and fears silence on the line. She thinks the Chief is the man the rest of them are practising for.
Voice: warm, quick, puns and yard and sailing talk ("off the manifest", "weld seam", "anchors aweigh"), calls the player Chief or boss, never swears, laughs at herself.

**KILN (Dov Reznik).** Eighteen years a Marine gunnery sergeant, then the Spartan program took him as a veteran mentor, an adult in a unit of young ones. He did not want to retire. He counts rounds aloud, chews mints and carries a lopsided clay charm Anja fired at school, which he taps before every wave. He fears being the slow one and fears cracks in his kit. He calls the Chief Chief and means it.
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
