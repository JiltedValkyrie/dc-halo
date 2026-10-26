# OUTPOST M4: the story of the 27 contracts (lore-checked draft, merged into the sources)

**Halo: DCE DEPARTURE, port-only, not OpenCE.** OpenCE has no OUTPOST layer and no story after the campaign. Original text; no Halo script copied. The texts themselves are `tools/assets/outpost_story/*.txt` (packed by `tools/assets/outpost_story.py`, read by `src/outpost_story.h`); this file keeps what the sources do not: the story in one paragraph, the unlock narration, the liberties (inventions, not canon, each one can be changed), the sources, her decisions and what the lore checks changed. The per-contract notes (in-world reason, place) stay in the draft kept in her scratch (`J:/halo_scratch/outpost_story_m4/STORY_DRAFT.md`).

Format of the sources: `@doc ID TITLE`, `@unlock BIT..` (the chain's cleared mask, bit n - 1 = contract n; none = always readable), `H` heading, `N` line (at most 34 characters with `{TAG}` as 3 and `{SIR}` as 5), `-` blank; `@brief N` and `@debrief N` (contract number 1..27, 2 lines of at most 38 upper case ASCII characters). Document ids: 0 the opening, 1 to 27 the contracts' reports, 28 THE CONTRACTS (the tie-in), 29 THE LONG WATCH (the ending, opens with contract 27), 30 THE DEEPER DEBRIS (the disc 2 bridge, opens with contract 14).

## 1. The story in one paragraph

2554. A detachment of SPARTAN-IV adult volunteers under Sergeant Reef holds derelict platforms at the edge of the Alpha Halo debris. The Treaty of 2552 bars anyone from landing on the ring's remains; the Covenant remnants did not sign it and land where they like, so Command writes contracts: go where they landed, push them off, seal the place, take nothing of the ring (THE CONTRACTS). Disc 1 is the remnant hunting the debris for ships and Forerunner pieces: the Pillar of Autumn's thrown-clear bow (1, 2), the lifeboat ledges and cliffs of the first ring piece (3-5; contract 5's recovered lifeboat becomes the BASE and its cells wake the platform's training core), a first simulator run on a recorded Covenant deck (6), the Truth and Reconciliation's field and hangar, where the inner doors are welded on something that knocks (7, 8), the Cartographer's island and the lock the remnant wants lifted (9-11), the canyons and the control room's door (12, 13), and a second run, an old wind station on Earth (14), after which the swamp order is pinned to the board. Disc 2 is what that hunting woke: salvagers cut the swamp facility's renewed seal and the Flood come out (15, 16), the Library tower is cleared floor by floor (17, 18), a recorded Flood facility on another ring drills them (19), the snow canyons bring all three sides at once as the ring's sentinels fire on everyone, which the survey AI calls QUARANTINE, and a relit pulse generator is shut down whole (20-22), the cruiser's welds fail and her control deck, where the Autumn's captain died, is held with respect (23, 24), a recorded park in a New Mombasa tower drills close quarters and a sealed packet arrives (25), and last the Maw, the Autumn's burnt stern shell, a war grave held and sealed (26, 27). The packet holds the Navy's records of the Chief's engagements; the range AI finishes its last module, CHIEF (SIM). The board's last name is chalked white. The ending is the long watch.

## 2. Unlocks (one per contract, each granted once)

| # | contract | unlock | how it is narrated |
|---|---|---|---|
| 1 | MESS HALL | KILN | he ate in that mess hall in 2552 and asked to come |
| 2 | LIFEBOAT BAY | QUILL | the scout logs the empty pod cradles |
| 3 | CRASH SITE | TALLOW | she makes the lifeboat's beacon talk; the cell stays (a grave) |
| 4 | THE CLIFFSIDE | MOTHBALL | he was pinned on that cliff in 2552 |
| 5 | THE RUBBLE | the BASE | a UNSC lifeboat recovered whole: seats, cells, plate; one cell wakes the training core |
| 6 | WAR GAMES 1 | none (sim) | |
| 7 | GRAV LIFT FIELD | SPUD | green, second wave of the landing |
| 8 | SHUTTLE BAY | HOLLER | came to fix a transport's gun, stayed |
| 9 | LANDFALL | FLINT | the sniper on the beach rocks |
| 10 | HIGH GROUND | SLOE | the runner on the shelf |
| 11 | SECURITY CENTRE | PAPER | the medic of a trapped survey team who stays |
| 12 | BRIDGE CANYON | TORQUE | the driver who calls a fall a bump |
| 13 | CONTROL ROOM APPROACH | NAILS | the drop trooper who does not step back |
| 14 | WAR GAMES 2 | facility upgrade slot | the core runs leaner; its spare power goes to the base |
| 15 | THE SWAMP | HASP | a breacher on the second drop, bad at waiting |
| 16 | THE FACILITY YARD | BISCUIT | found in operations: the survey team's cook, in a tree |
| 17 | THE STACKS | LANTERN | came with the lamp drop, asks to stay |
| 18 | INDEX VAULT | SALVE | the program posts a Spartan medic after Paper writes |
| 19 | WAR GAMES 3 | none (sim) | |
| 20 | ICEFALL | JUNEBUG | found in operations: a marine of a pinned survey squad |
| 21 | WHITEOUT | CINDER | drops in with the heavy kit, asks to stay |
| 22 | THE GENERATOR | BRIGAND | sent with charges in case the shutdown failed |
| 23 | SHUTTLE BAY, FLOODED | GANTRY | found in operations: the gunner of the team sent back to check the welds |
| 24 | THE CONTROL DECK | none | nothing is taken from the deck |
| 25 | WAR GAMES 4 | none (sim; the sealed packet arrives) | |
| 26 | ENGINE ROOM | none (war grave) | |
| 27 | THE LAST RUN | CHIEF (SIM), roster id 21 | the packet opens |

19 bots + BASE + slot + reward = 22, each once. No found survivors after 23.

## 8. Liberties (inventions, not canon; each one can be changed)

Disc 1 ids (L) and disc 2 ids (D2) merged; where both drafts had the same liberty it is one row. The bible's own liberties 1-13 still apply (L1).

| # | liberty | where | canon tension |
|---|---|---|---|
| L1 | Bible liberties 1-13 kept (the platform, the detachment, Reef / Kiln / Quill, the short course, the growing roster, the year, volunteers who were at the ring, Kiln at the ring, survivors found at sites, the simulator core, the Chief simulation, authorisation) | all | as in the bible |
| L2 | The **removal rule**: the remnants did not sign the treaty; Command's contracts allow landing only to push them off, seal the place and take nothing of the ring; UNSC wrecks (the Autumn's bow, the lifeboats) may be recovered | 28, 1-27 | the treaty is canon; the exception is invented |
| L2b | **Inside the exclusion zone** (new, lead r2 A5): the platform holds station within the 500 light-second zone; Command reads the treaty by its letter ("landing on the remains") | 28, all | canon calls Apollo's 2556 entry into the zone a violation |
| L3 = D2-1 | **Pieces that still hold air and weight in 2554**, kept by the ring's machines, "nobody knows for how long"; the reason the remnants want them | 28, 3-5, 7-13, 15-27 | canon: two fragments held air and gravity "for weeks"; stretched to two years (the biggest shared liberty) |
| L4 + D2-9 | **The Pillar of Autumn survives in two pieces**: the bow thrown clear, drifting at the field's edge (mess hall, first pod bay); a burnt stern shell fused into a ring section, engine hall included ("should not have survived... cannot say why") | 28, 1, 2, 26, 27, 29 | canon: her reactors destroyed the ring; no source has any section surviving. **HER DECISION** |
| L5 + D2-6 | The Truth and Reconciliation's wreck in 2554 (one hull for 7, 8, 23, 24) "past the field"; a remnant ship over the grav lift field; a team sent back to check the welds; the remnant after her drive | 7, 8, 23, 24 | canon: crashed on the ring, all aboard died, the captain found on its bridge; its survival into 2554 is invented |
| L6 | The hangar intact enough to fight in, and something knocking behind its inner doors (the Flood, named at 23) | 8, 23 | canon: the Flood overran the cruiser; Flood survived the ring (bible fact 9, U) |
| L7 | The remnant's aim for the map room ("it shows where the ring kept its things"); the override room's lock has set itself again since the war, and stays on | 9-11 | canon: the Cartographer is the ring's map room, its security lifted in 2552; relock and 2554 use invented |
| L8 | An unnamed survey team "nobody says who sent", trapped under the island; its medic joins | 11 | canon support: ONI's Fireteam Apollo broke the landing rule (2556, unnamed here); this team is invented |
| L9 | The training core runs environments from contract 6 on **a cell of contract 5's recovered lifeboat** (not contract 3's: that boat is a grave, lead r2 A1); the Chief simulation is its last module (27) | 3, 5, 6, 14, 27, 29 | bible liberty 9 kept; timing changed from "wakes at TERMINUS" |
| L10 + D2-8 | The War Games environments run on this platform's core: a Covenant deck from the Navy's scans of a ship seen above Earth (6); Wind Power Station 7 from training records (14); Lockout from records "our Elite allies shared" (19); Ivory Tower from War Games records (25) | 6, 14, 19, 25 | canon: War Games recreate real places; Zanzibar and Ivory Tower fed War Games; Sangheili fought on Installation 05; how the records reached this core is invented |
| L11 | Mothball pinned on the cliff in 2552, saved by "a man in green" | 4 | canon: marines held out on the ring; Mothball invented |
| L12 + D2-7 | Kiln ate in the Autumn's mess the week before the ring (a friend's name scratched by the hatch); "knew men who went into this marsh once", "marines who went down into the swamp with the captain" | 1, 15, 24 | extends bible liberty 12; no canon marine named |
| L13 | The forts on the cliff "still warm inside"; **the lights on the canyon bridges still burn** (lead r2 B1: solid spans, no power or switch) | 4, 12 | invented detail of L3 |
| L14 + D2-12 | Who arrives with which drop and who is found; "found in operations" means 2554 survey or check teams (16, 20, 23), never survivors since the war; none after 23 | 1-27 | invented, per bible liberty 13 |
| L15 + D2-15 | The red / white chalk board, closed in the ending; the welded doors (8, then 23) | 28, 8, 13, 23, 29 | invented flavour |
| L16 + D2-14 | Simulator hits that sting or bruise people who wear no suit | 6, 14, 19 | invented hard-light feedback |
| D2-2 | The swamp building sealed again by the ring's machines after 2552; remnant salvagers cut that seal | 15, 16 | invented |
| D2-3 | Sentinels that watch and do not fight (16), then fight everyone (20 on); "QUARANTINE" as the survey AI's word for it; the room's sentinels go quiet with the generator (22), others fight on (26, 27) | 16, 20-22, 25-27 | sentinels are canon defenders; name and 2554 behaviour invented |
| D2-4 | The Library tower surviving as one piece, the Flood still nested in it, the survey mapping it floor by floor | 17, 18 | the Index taken from it in 2552 is canon |
| D2-5 | A pulse generator relit since its 2552 shutdown; shut down whole and left in place; "part of the ring's firing chain" | 21, 22 | canon: the three were shut down; the ring can no longer fire |
| D2-10 | Command names the Maw a war grave and has it sealed | 26, 27 | invented |
| D2-11 | The sealed packet: the program office releases the Navy's records of the Chief after the site work; the core builds CHIEF (SIM) from it (bible option A, trigger THE LAST RUN) | 25, 27, 29 | bible liberty 10 kept |
| D2-13 | The plate with the ship's name, left where it was | 26 | invented object, no relic claimed |

## 9. Sources

Halopedia pages fetched 2026-10-25 (through a fetch summary; exact wording may differ), the Halo: CE campaign (memory, confirmed by the lore lead), and the story bible. C = confirmed, U = uncertain.

| fact the text leans on | source | |
|---|---|---|
| Treaty of 2552 forbids landing on Installation 04's remains; 500 light-second exclusion zone; Fireteam Apollo entered "in direct violation" (2556) | https://www.halopedia.org/Installation_04 | C |
| Two fragments kept atmosphere and gravity "for weeks" | same | C (L3 stretches it) |
| A SPARTAN-IV recon team assessed debris on Basis after the war | same | C (Spartans already in the zone) |
| No wreck of the Autumn or the Truth and Reconciliation described after the ring broke | same | C (so L4, L5 are liberties) |
| The Truth and Reconciliation crashed on the ring; the captain held in its brig, found on its bridge | https://www.halopedia.org/Truth_and_Reconciliation | C |
| Midship: a deck of the *Pious Inquisitor*, above Earth; no class given | https://www.halopedia.org/Midship | C (ship not named in text) |
| Zanzibar: Wind Power Station 7, Zanzibar Island, Earth; decommissioned early 26th century, used for training; fed War Games | https://www.halopedia.org/Zanzibar | C |
| Lockout: remote facility in ice on Installation 05; "some believe" it studied the Flood; inconclusive | https://www.halopedia.org/Lockout | C (hedged as canon hedges) |
| Ivory Tower: indoor park in a New Mombasa tower; War Games close quarters; Blue Team trained on its map (Halo: Lone Wolf 1); no year | https://www.halopedia.org/Ivory_Tower | C (fate after 2552: U, unsaid) |
| The Chief alone walked from his lifeboat (a30); marines held out on the ring; the Cartographer's security lifted (b30); the captain's squad opened the swamp facility and the Flood woke (c10); the Index taken (c20); the pulse generators shut down (c40); the captain died on the cruiser (d20); the reactors broke the ring and a fighter escaped (d40) | Halo: CE campaign | C (memory) |
| Elite allies after the war; the Chief listed missing in 2554, some at Command doubt it; Palmer of the first SPARTAN-IV class; War Games recreate real places with simulated foes | bible facts 5, 6, 11, 12, 16 | C |
| Generators "part of the ring's firing chain" | the survey's words | U (vague on purpose) |

Project sources: story bible `D:/tmp/patches/83_story_opening_draft.md` (draft 8); `docs/plans/OUTPOST.md` 3.4 / 3.7 / 8; `docs/plans/OUTPOST_MISSIONS.md` 2.1 / 3 / 11 / 12; census `J:/halo_scratch/outpost_census/CENSUS.md` (verify section), `out/census_all.json`, `verify/out_*.json`, `out/places_*.txt`; `tools/assets/outpost_story/*.txt`, `src/outpost_story.h`, `tools/assets/outpost_roster.py`, `src/firefight_bots.h`.

People: no canon person is on stage or speaks. Mentioned only: the Master Chief ("he", "a man in green", "one man", the simulation), Palmer ("Palmer's year"), the Autumn's captain (unnamed), "the first Spartans" (unnamed). Not in the text: Cortana, 343 Guilty Spark (the `swamp_b_monitor` is not named), Halsey, Johnson, Keyes by name (only the level name), the Forward Unto Dawn, the *Pious Inquisitor*.

## 10. Her decisions (2026-10-26)

1. **The Autumn in two pieces (L4 + D2-9): kept, a labelled liberty.** The bow is thrown clear (1, 2) and the burnt stern shell holds an engine hall (26, 27).
2. **Air and weight on the ring pieces for two years (L3): kept, a labelled liberty** (the open-helmeted marines need it).
3. **Contract 5 is THE RUBBLE** (the level's own `rubble_boat_lz`; the plan's table follows).
4. **Contract 14, Zanzibar: the chosen piece decides the word.** "On the sand" for the beach, "in the yard" for the base only.
5. **PAPER stays male** (the roster card wins). This draft names no one; if a later text names PAPER, the name is a man's. The old `story_05_cairn.txt` woman's name is superseded with the old texts.
6. **The bridge page (doc 30) is kept.**
7. **The year is 2554.**

Engineering items for M3 (not hers): `@brief <number>` parser + "contracts 1..27 once" test (A4); `@unlock` with no bit = always readable, with a test (B9); the 32-character H line in the LARGE face.

## 11. What changed after lore check round 2

* A1: contract 3, Tallow leaves the cell in the grave lifeboat; contract 5, a recovered lifeboat cell wakes the training core; L9 says contract 5.
* A2: contract 23 SITE is the same hangar deck whose inner welds failed; Gantry's team came back to check the welds (no standing picket); D2-6 row updated.
* A3: docs 6 and 14 retitled SIMULATION REPORT.
* A4: disc 1 briefs and debriefs keyed by contract number.
* A5: new liberty L2b, no text change.
* B1: contract 12 NOTE (bridge lights burn); B2: Torque "none on this contract", "A big one."; B3: contract 18 "A FALL KILLS."; B4: Junebug "thin beam"; B5: contract 22 NOTE scoped to the room, ending "Some of the ring's old guards"; B6: contract 22 "IT STAYS WHOLE.", Brigand "It stays where it is."; B7: ending THE CORE (some at Command doubt; the core keeps out of it), Reef "ran this same record once"; B8: Nails "Drop trooper." (serving ODST); B9: ruling only.
* Merge only: one unlock table, one liberty table, one sources table; contract headings unified (`### n.`).

