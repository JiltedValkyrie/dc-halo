# MP map inventory: every Xbox CE MP map on her ISO + the Halo 2 maps we hold (Scholar, 2026-11-03; MP_PHASE2 sec 1). Data, no code.

Source: her CE ISO `maps/` (halotags XIso walk, sizes as on disc), each scenario read through export_netgame.from_scenario (starts, Slayer-rated starts per OpenCE game_engine.c:3569, teleporter pairs :4426, netgame equipment rows, vehicle placements + palette). H2: H2B_WAR_GAMES.md sec 2 (her four maps measured 2026-10-26) and assets_build/h2 / export/h2/maps on disk. Nav node counts only where a bake exists (mpnav.bin header: BG 334 nodes 1,842 links, HEH 173 / 723, Midship 38 / 93; cap MP_NAV_MAX 512).

## Xbox CE multiplayer maps (13; all one BSP)

| map | scenario | blurb players | ISO MB | starts (Slayer-rated) | teleporter pairs | items | vehicles placed (palette) | power items | notes |
|---|---|---|---|---|---|---|---|---|---|
| Battle Creek | beavercreek | 4-8 | 21.1 | 70 (22) | 2 | 35 | none | sniper 2, rockets 1, needler 3, OS 2, camo 3 | two bases, creek, water shader, trees |
| Blood Gulch | bloodgulch | 8-16 | 21.5 | 71 (16) | 2 | 35 | warthog 2, ghost_mp 4, scorpion_mp 2 | sniper 2, rockets 1, shotgun 4, OS 1, camo 1 | BAKED (Disc 3). Slayer variant vehicle set = Warthogs: 2 hogs spawn, Ghosts / Scorpions only with their set |
| Boarding Action | boardingaction | 4-16 | 21.1 | 73 (16) | 8 | 52 | none | sniper 2, rockets 4, shotgun 2, needler 4, OS 2, camo 2 | two ships, teleporters only link, long sniper lanes; big item count |
| Derelict | carousel | 2-8 | 19.3 | 63 (27) | 4 | 37 | none | sniper 3, rockets 1, shotgun 2, flamethrower 1 (cut weapon, OpenCE remaps :7790), OS 3, camo 3 | round Covenant deck, two tiers; cheapest 8-player BSP |
| Chill Out | chillout | 2-6 | 19.4 | 58 (25) | 3 | 33 | none | sniper 1, rockets 1, shotgun 1, needler 2, OS 1, camo 2 | small Forerunner rooms; the classic 1v1 / 2v2 map |
| Damnation | damnation | 4-8 | 22.7 | 67 (30) | 2 | 46 | none | sniper 2, rockets 1, shotgun 4, plasma pistol 1, OS 1, camo 1 | tall Covenant tower, waterfalls, vertical |
| Hang 'Em High | hangemhigh | 4-10 | 20.4 | 67 (28) | 0 | 45 | none | sniper 3 (2 CTF-only), rockets 1, shotgun 4, needler 3, camo 2 | BAKED (Disc 3) |
| Longest | longest | 2-6 | 19.6 | 71 (28) | 0 | 40 | none | shotgun 2, OS 1, camo 1 | two parallel corridors; no sniper, no rockets |
| Prisoner | prisoner | 2-6 | 20.3 | 58 (24) | 0 | 51 | none | sniper 4, rockets 1, shotgun 4, OS 3, camo 1 | three floors round a pit; small floor, many items |
| Chiron TL-34 | putput | 2-6 | 18.9 | 59 (27) | 30 | 40 | none | rockets 1, shotgun 1, plasma pistol 4, camo 1 | 30 teleporter pairs: the teleporter-maze map; smallest ISO file |
| Rat Race | ratrace | 2-6 | 22.7 | 48 (48) | 4 | 30 | none | shotgun 3, OS 1, camo 1 | loop corridors; every start Slayer-rated; fewest items |
| Sidewinder | sidewinder | 8-16 | 23.7 | 76 (16) | 4 | 47 | warthog 2, ghost_mp 4, scorpion_mp 2 | sniper 2, rockets 2, shotgun 4, needler 4, OS 2, camo 1 | ice canyon, two bases + tunnels; biggest file, same vehicle set as BG |
| Wizard | wizard | 2-6 | 18.8 | 48 (16) | 4 | 44 | none | rockets 2, shotgun 2, needler 2, OS 2, camo 4 | four-way symmetric arena; Midship's ancestor (H2 Warlock remake) |

ISO MB is the whole cache map (shared tags inside), not the BSP: all 13 sit in 18.8-23.7 MB, so bake output will track triangle count, not this column. Vehicle rule: a placement spawns by the variant's vehicle set (game_engine.c:7620); Xbox Slayer / Team Slayer set = Warthogs (:6058, :6094), so on BG and Sidewinder only the 2 Warthogs stand in retail Slayer. "Default" set (map's own) is what custom games pick for all 8.

## Halo 2 maps we hold

| map | H2 scenario | MP-capable | on disk | triangles | .dcb MB | notes |
|---|---|---|---|---|---|---|
| Midship | midship | YES, baked (hangemhigh host, mpgame_midship.bin 21 items, 48 starts, mpnav 38 nodes) | export/h2/maps/midship.map; assets_build/h2/midship | 11,080 | 0.62 | Disc 3 map 3; her P0 note 12 (midship.pl not staged) |
| Lockout | lockout | yes (H2 2-8 Slayer map; netgame rows not decoded yet, same scnr block as Midship) | assets_build/h2/lockout (dcb dcc dcm dcn dco h2bm), .map NOT in export/h2/maps now (converted 10-26) | 14,463 | 0.88 | sniper tower + BR tower; needs netgame decode + nav bake; H2 sword / BR / sniper swap like Midship |
| Ivory Tower | cyclotron | yes (H2 4-10) | assets_build/h2/cyclotron, .map not on disk now | 31,323 | 1.99 | biggest H2 we hold, lift + three floors; last pick |
| Zanzibar | zanzibar | yes but CTF / Assault map (H2 8-16, Warthog + Ghost), machines (wheel, gate) are OUTPOST war-games static stand-ins | assets_build/h2/zanzibar, .map not on disk now | 23,397 (39,795 with objects) | 1.60 (2.48) | Slayer on it is open-field; vehicles would be H2 models we do not have: skip for MP |
| (campaign) 01b_spacestation, 03a_oldmombasa, 05b_deltatowers, 07b_forerunnership, 08b_deltacontrol, mainmenu, shared, single_player_shared | - | NO (H2 campaign maps: Chief / Cortana / SMG asset sources) | export/h2/maps | - | - | not arenas |

MP-capable H2 set = Midship (done), Lockout, Ivory Tower. Zanzibar only as OUTPOST arena.

## Smallest map(s) for the 1-on-1 network test

| pick | why | numbers |
|---|---|---|
| 1. Midship (H2) | already baked + nav'd, smallest nav graph, no teleporters, no vehicles, symmetric | 38 nav nodes, 93 links, 11,080 tris, 0.62 MB .dcb, mpgame 2.6 KB |
| 2. Chill Out (CE) | smallest CE Slayer BSP by room count, 2-6 blurb, 3 teleporter pairs (tests the teleport hop), 1 sniper 1 rockets | 19.4 MB map file; nav unknown until bake (my estimate 60-90 nodes) |
| 3. Rat Race / Longest (CE) | corridor loops, 0-4 teleporters, no power weapons to desync over | 22.7 / 19.6 MB; nav est. 80-120 |

Avoid for the test: Chiron (30 teleporter pairs), Boarding Action (8 pairs, 52 items), Blood Gulch / Sidewinder (vehicles, 334 nodes).

Bake order suggestion for Junior (small first, her "all maps"): Chill Out, Wizard, Longest, Rat Race, Prisoner, Derelict, Chiron, Battle Creek, Damnation, Boarding Action, Sidewinder, then Lockout, Ivory Tower (H2 need netgame decode first).
