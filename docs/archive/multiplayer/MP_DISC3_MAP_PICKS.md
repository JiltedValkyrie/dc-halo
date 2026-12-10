# MULTIPLAYER disc 3: map picks, loadouts, H2 swap (Scholar, 2026-11-02)

design rule (via Lead): Slayer + Team Slayer, 8 players max (7 bots), Blood Gulch + one more CE map + Halo 2's smallest map. Lore and reference only; the dc-halo-multiplayer session builds.

## Map 1: BLOOD GULCH (`bloodgulch`),

Canyon, two bases, Red vs Blue home. Xbox CE blurb count 8-16. Big open terrain BSP, sky, two base interiors, 2 teleporters. Vehicles (CORRECTED 11-03, scenario palette + Parity A1 wins): scenario places 8 = 2 Warthogs (one per base, chaingun; rocket hog PC only), 4 Ghosts (two per base), 2 Scorpions (one per base). Xbox Slayer / Team Slayer built-in vehicle set = Warthogs (OpenCE game_engine.c:6226 / :6094, placement rule :7620): retail Slayer spawns the 2 hogs only; "Default" set in a custom game spawns all 8. Banshee is PC / Coagulation only. Weapons on map (data, MP_PICKUPS_CE.md): sniper x2 (base roofs, 120 s), rocket launcher x1 (centre rock, 90 s), shotgun x4 (2 per base), pistol x4, assault rifle x2, plasma rifle x2, frag x8, plasma grenade x8, over shield (60 s) + camo / over shield slot (180 s), health x2. NO needler, NO plasma pistol on Xbox Blood Gulch (my first list wrong). Start loadout Slayer default: assault rifle + pistol, 2 frags. Bots driving Warthogs = hard; first cut bots on foot, Warthogs player-only (say so in notes). RAM: largest CE MP BSP; b30 beach is the comparable terrain and fits, so BG fits under the same tier rules.

## Map 2 (my pick): HANG 'EM HIGH (`hangemhigh`)

Why: THE Xbox CE Slayer map, blurb 4-10 so 8 is the sweet spot; one open stone yard, two levels, no water, no sky dome beyond a flat plate, no vehicles, no doors, NO teleporters (scenario data, 11-02; my "2" was wrong) = smallest bot-pathing problem of the 8-player maps and the cheapest BSP among them. Forerunner stone shaders = b40 / c40 texture family already baked. Weapons: sniper x2 (tombstone + high ramp), rocket launcher (grav lift pit), shotgun x2 (base bunkers), pistol, AR, plasma rifle, plasma pistol, needler, overshield, camo, frags, plasmas. Start AR + pistol. Size estimate: BSP about one third of Blood Gulch triangles, lightmaps only, no water shader. Alternatives if RAM bites: DERELICT (`carousel`, Covenant round deck, 2-8, tiniest BSP that still takes 8, two tiers, 4 teleporters, bots path well) then BATTLE CREEK (4-8, water + trees = cost). NOT Prisoner / Wizard / Longest / Chill Out for 8 (2-6 maps, spawn-kill).

## Halo 2 smallest map: MIDSHIP (on disc); WARLOCK is smallest overall (DLC)

Halo 2 disc (12): Lockout, Ascension, Midship, Ivory Tower, Beaver Creek, Burial Mounds, Colossus, Zanzibar, Coagulation, Headlong, Waterworks, Foundation. Smallest on disc = MIDSHIP (Covenant cruiser hold, symmetric, two bases, centre platform with the sword, 4-8 players, no vehicles, no doors, under one minute walk end to end; Foundation close but bigger floor). DLC 2005 (Multiplayer Map Pack): Warlock (Wizard remake, THE smallest H2 map, 2-6), Gemini, Elongation (Longest remake), Backwash, Containment, Relic, Sanctuary, Terminal, Turf, Desolation, Tombstone. Pick MIDSHIP: canon purple Covenant interior = our Covenant shader family (a50 / c40 / d20) already baked, 8 players is its design count, pure Slayer map, iconic. Confidence HIGH on the lists, MED on "smallest on disc" (Midship vs Foundation by floor area; Midship by walk time).

### MIDSHIP weapon swap H2 -> CE

H2 placements: Battle Rifle x2 (bases), SMG x4 (start), Carbine x2 (side ledges), Plasma Rifle x2, Plasma Pistol x2, Needler x2, Energy Sword x1 (centre top), Brute Shot x1 (bottom mid), frag x4, plasma grenade x4; no vehicles, no equipment. CE swap: BR -> CE pistol (the BR is the pistol's heir); SMG start -> assault rifle (CE start); Carbine -> plasma rifle (Covenant precision stand-in, CE has no carbine); Plasma Rifle, Plasma Pistol, Needler stay; Energy Sword -> SHOTGUN (centre power weapon, close range, same role; the CE sword is Elite-only, not a pickup) or rocket launcher if maintainers wants one weapon to fear; Brute Shot -> rocket launcher only if the sword slot became shotgun, else needler. Grenades 1:1. Start loadout AR + pistol like the CE maps. Overshield / camo: none on Midship in H2, add none. Respawn points: H2 Midship 16, use all.

## Shared rules

Gametypes: Slayer 15 kills, Team Slayer 50 (OpenCE build_game_variant_slayer is bible; my 25 withdrawn). Bot fill 7. Motion tracker ON (CE Slayer default). Shields recharge, 1:1 CE damage tables. No new visible look: CE Xbox map blurbs and loading tiles from her ISO ui.map. H2 ADDRESSES: any Midship data read from the H2 decomp goes same day into the dce-notes clone (AGENTS rule).

### H2 -> CE swap additions for Lockout and Ivory Tower (Scholar ruling, 2026-11-03; Junior's export_netgame_h2 gaps)

Host stays HANG 'EM HIGH for all three H2 maps: its staged tag set (models.json / tagindex) already carries pistol, sniper rifle, rocket launcher, rocket launcher ammo, over shield (the HEH "camo OR over shield" collection) and camo. No better host needed, 0 MB extra.

| H2 item path | CE tag in HEH host | why |
|---|---|---|
| objects\weapons\pistol\magnum\magnum | weapons\pistol\pistol | same gun, H2 magnum is the CE pistol's heir; Lockout + Ivory dual-wield rows become one pistol |
| objects\weapons\rifle\sniper_rifle\sniper_rifle | weapons\sniper rifle\sniper rifle | 1:1 (Lockout sniper tower, Ivory top); bots refuse it (mp_bot_gun.h zoom), players get it |
| objects\weapons\support_high\rocket_launcher\rocket_launcher | weapons\rocket launcher\rocket launcher | 1:1 (Ivory bottom) |
| objects\powerups\over_shield\over_shield | powerups\over shield | 1:1 (Ivory lift top) |
| objects\powerups\rocket_launcher_ammo\rocket_launcher_ammo | powerups\rocket launcher ammo | CE has the tag and HEH holds it (5 refs); keep, do NOT drop, do NOT make it a second launcher |
| Lockout: 2 equipment rows with empty itmc ref | SKIP, log row in the bake report | H2 placeholder rows (no collection = nothing spawns in H2 either) |

Rule for later H2 maps: a path not in the table fails the bake on purpose; Scholar adds the row, Lead ratifies. H2 beam rifle / BR / carbine / sword / brute shot swaps stand as the Midship table.
