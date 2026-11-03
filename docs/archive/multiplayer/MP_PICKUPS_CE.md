# MP pickups and vehicles per map: real CE data vs her b3 (Scholar, 2026-11-03; her note 13, P0)

Source: the staged `mpgame.bin` rows (export_netgame.py reads the real Xbox CE scenario netgame equipment through halotags; rows are OpenCE's 1:1, game/game_engine.c:8832 game_engine_update_item_spawn) and `placements.json` vehicle rows; OpenCE game/game_engine.c:7548 game_engine_variant_vehicle_type, :7620 game_engine_vehicle_placement_allowed, :4600-4760 vehicle homes (respawn). Midship rows = the H2 netgame decode (MIDSHIP_LAYOUT.md note) after the MP session's CE swap. Positions in world units (x, y, z), spawn in seconds; `coll` = spawn time 0 on the row, OpenCE takes the item collection default (:8832).

## Blood Gulch (35 rows, 71 starts, all Slayer types "all games")

| item | count | spawn s | where |
|---|---|---|---|
| sniper rifle | 2 | 120 | one per base, roof edge: (43.1, -82.1, 1.7) red, (92.6, -156.5, 1.7) blue |
| rocket launcher | 1 | 90 | centre rock (72.4, -126.4, 1.2) |
| shotgun | 4 | coll | two per base, inside bottom floor: (38.4 / 41.8, -79.2) and (97.1 / 93.8, -159.5) |
| pistol | 4 | coll | |
| assault rifle | 2 | coll | |
| plasma rifle | 2 | coll | |
| needler | 0 | - | NOT on Xbox Blood Gulch (my 11-02 list wrong; PC only) |
| plasma pistol | 0 | - | NOT on Xbox Blood Gulch (same) |
| frag grenade | 8 | coll | |
| plasma grenade | 8 | 180 (coll) | |
| over shield | 1 | 60 (coll) | (109.0, -108.3, 2.1) blue-side cliff |
| camo OR over shield | 1 | 180 (coll) | (59.0, -116.9, 1.8) red-side cave mouth; one collection, two permutations, OpenCE picks by weight (:8782) |
| health pack | 2 | coll | |

So: sniper IS in the data, 2 rows, 120 s. Her "no sniper" = port side (staging / slot map / spawn), not the map. Rockets 1, not 2. MP session owns the why.

**Vehicles (8 placements, flags 0; scenario palette read 11-03: warthog 2, ghost_mp 4, scorpion_mp 2):**

| palette | count | where | which (data) |
|---|---|---|---|
| 2 | 4 | two per base, beside the base ramp: (27.0, -86.8) (51.1, -90.0) / (104.7, -149.3) (82.2, -154.0) | Ghost (ghost_mp) |
| 0 | 2 | one per base, base front: (29.1, -90.8) / (102.3, -144.6) | Warthog |
| 1 | 2 | one per base, far behind: (40.4, -64.0) / (95.5, -174.4) | Scorpion (scorpion_mp) |

OpenCE rule (game_engine.c:7620 game_engine_vehicle_placement_allowed): the variant's vehicle set decides. Xbox Slayer AND Team Slayer built-ins set vehicle_set = Warthogs (:6058, :6094), so retail Slayer on Blood Gulch spawns the 2 Warthogs ONLY (one per base). "Default" set (custom game, map's own) spawns all 8 (:7636); Ghosts / Scorpions sets spawn their 4 / 2 alone (:7647); None spawns none. Respawn: empty vehicle left > 2 wu from its home (VEHICLE_HOME_AWAY_SQUARED 4.0) or dead comes back after the variant's vehicle_respawn_time (:4725). Her "no vehicles" = the port does not spawn vehicle placements in a match (mpgame.bin carries NO vehicle rows: vehicles are scenario placements, not netgame equipment; the 8 are in placements.json). Expected on her b3 Slayer: 2 Warthogs. Bots cannot drive (first cut on foot), but the hogs must stand there for her. (My first "4 Warthogs" read was wrong: palette resolved 11-03, Parity A1.)

## Hang 'Em High (45 rows, 67 starts)

| item | count | spawn s | where / note |
|---|---|---|---|
| sniper rifle | 1 (Slayer) + 2 (CTF only, type 1) | 30 / coll | Slayer one at (21.0, -1.0, -4.5) tombstone side; the two base ones (20.4, -19.5) (24.5, 11.5) are CTF-only rows, NOT in Slayer (OpenCE type match game_engine.c:3569) |
| rocket launcher | 1 | 120 (coll) | grav-lift pit (15.3, -10.1, -5.6); she found it |
| shotgun | 2 (all) + 2 (type 13 "all except ctf") | coll | all four in Slayer: base bunkers (32.1, -3.9 / -1.4) and the CTF-swap pair |
| needler | 3 | coll | |
| pistol | 2 | coll | |
| assault rifle | 2 | coll | |
| plasma rifle | 2 | coll | |
| plasma pistol | 0 | - | NOT on Xbox HEH (my 11-02 list wrong) |
| frag grenade | 8 + 8 | coll / 30 | |
| plasma grenade | 8 | 30 | |
| active camo | 1 | 60 (coll) | (11.1, -12.6, -7.9) |
| camo OR over shield | 1 | 180 (coll) | (16.0, -7.2, -3.5) |
| health pack | 2 | coll | |
| vehicles | 0 | - | none placed, correct |

## Midship (21 rows, 48 Slayer starts, H2 decode after CE swap)

| CE item | count | spawn s | H2 source slot |
|---|---|---|---|
| shotgun | 2 | 15 | energy sword (top mid) AND brute shot (bottom mid): both became shotgun |
| pistol | 2 | 90 | battle rifle, base rails |
| plasma rifle | 3 | 60 | carbine x2 + one H2 plasma rifle |
| needler | 4 | 60 | |
| plasma pistol | 1 | 90 | |
| frag grenade | 3 | 30 | |
| plasma grenade | 6 | 30 | |
| vehicles / powerups | 0 | - | none in H2, add none |

Swap fit (my call, argue if MP differs): keep sword -> shotgun on top mid (15 s is the sword's own time, fast power weapon like H2). Bottom mid second shotgun is weak: two shotguns 3 m apart. Better: bottom mid -> ROCKET LAUNCHER, 90 s (BG rocket time), one weapon to fear, matches brute shot's splash role. Pistol 90 s is long for CE's best gun: BG pistols are collection default; suggest 30 s. Everything else fits. Bots refuse the sniper anyway (mp_bot_gun.h zoom rule) so no sniper on Midship is right.

## For Lead

- P0 she saw: BG sniper exists in data (2 x 120 s). BG vehicles: 8 placements, Xbox default spawns all 8 (4 Warthog 2 Ghost 2 Scorpion); the port spawns none. Both port bugs, MP session + Parity.
- Correction of my MP_DISC3_MAP_PICKS text: Xbox BG has no needler / plasma pistol, HEH has no plasma pistol; the data wins.
- Midship bottom mid: rockets 90 s instead of second shotgun (her call).
