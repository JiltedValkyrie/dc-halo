# Xbox retail game types and default variants = menu content for the 1:1 pass (Scholar, 2026-11-03; MP_PHASE2 sec 2). Lore + OpenCE data, no code.

Source: OpenCE game/game_engine.c build_game_variant_* (26 builders, :6046 slayer onward; name lookup :7069), weapon set enum :670, vehicle set enum :695. Respawn columns are ticks in the code (30 tps): shown here in seconds as the menu shows them. Menu names = the Xbox retail strings, read 11-03 from her ISO ui.map, ustr `ui\default_multiplayer_game_setting_names` (26: Slayer, Slayer Pro, Elimination, Phantoms, Endurance, Rockets, Snipers, Oddball, Reverse Tag, Accumulate, Juggernaut, Stalker, King, King Pro, Crazy King, Race, Rally, CTF, Invasion, Iron CTF, CTF Pro, Team Race, Team Rally, Team Ball, Team King, Team Slayer); code name per OpenCE builder. Parity owns the ported / not table (MP_MODES_PARITY.md); this file is what the player expects to see.

## Five categories, as the Xbox menu groups them

### Slayer (engine slayer)

| menu name | code | score | teams | lives | respawn s | growth s | weapons | vehicles | flags | what players expect |
|---|---|---|---|---|---|---|---|---|---|---|
| Slayer | slayer | 15 kills | no | inf | 0 | 0 | normal | Warthogs | motion tracker on | free-for-all, first to 15 |
| Team Slayer | team_slayer | 50 kills | Red / Blue | inf | 10 | 0 | normal | Warthogs | tracker on | 50 team kills |
| Rockets | rockets | 25 | no | inf | 0 | 0 | rocket launchers only | Warthogs | generic start gear, tracker OFF | everyone spawns with rockets |
| Snipers | snipers | 15 | no | inf | 0 | +5 each death | sniping | Warthogs | generic start, tracker OFF | sniper + pistol, no radar |
| Phantoms | phantoms | 10 | no | inf | 5 | 0 | normal | Warthogs | always invisible, tracker OFF | all players camo |
| Elimination | elimination | 25 | no | 1 | 0 | 0 | normal | Warthogs | tracker on | one life, last man standing |
| Endurance | endurance | 10 | no | 5 | 0 | +10 each death | normal | Warthogs | tracker on | five lives, longer waits |
| Slayer Pro | slayer_pro | 25 | no | inf | 0 | 0 | normal | Warthogs | generic start, tracker on | pistol start, 25 kills |

### Oddball (engine oddball)

| menu name | code | score | teams | respawn s | vehicles | note |
|---|---|---|---|---|---|---|
| Oddball | oddball | 2 min held | no | 5 | none | hold the skull |
| Team Ball | team_oddball | 2 min | yes | 10 | none | generic start |
| Reverse Tag | reverse_tag | 2 min | no | 5 | none | tracker OFF, carrier hunted |
| Accumulate | accumulation | 5 | no | 5 | none | points per second held |
| Juggernaut | juggernaut | 10 | no | 5 | Warthogs | ball carrier is the juggernaut |
| Stalker | stalker | 10 | no | 5 | Warthogs | hunt the carrier |

### King of the Hill (engine king)

| menu name | code | score | teams | respawn s | note |
|---|---|---|---|---|---|
| King | king | 2 min in hill | no | 5 | |
| Team King | team_king | 2 min | yes | 10 | |
| Crazy King | crazy_king | 2 min | no | 0 | hill moves |
| King Pro | king_pro | 2 min | no | 10 | generic start |

### Capture the Flag (engine ctf, always teams)

| menu name | code | score | lives | respawn s | vehicles | health | note |
|---|---|---|---|---|---|---|---|
| CTF | ctf | 3 captures | inf | 10 | Warthogs | 1.0 | |
| CTF Pro | ctf_pro | 3 | inf | 10 | Warthogs | 1.0 | generic start |
| Invasion | invasion | 3 | 5 | 0 | Warthogs | 1.0 | one side defends, five lives |
| Iron CTF | iron_ctf | 3 | inf | 15 | Scorpions | 2.0 (double health) | tanks, tough players |

### Race (engine race)

| menu name | code | score | teams | vehicles | note |
|---|---|---|---|---|---|
| Race | race | 3 laps | no | Warthogs | checkpoint flags |
| Rally | rally | 15 flags | no | Warthogs | any-order flags |
| Team Race | team_race | 3 laps | yes | Warthogs | |
| Team Rally | team_rally | 5 | yes | Warthogs | |

26 built-ins, names now data (ui.map ustr, 11-03). Xbox retail menu showed these plus "Custom" slots the player edits (saved variants).

## Variant settings a player expects to edit (Xbox "Edit Game Type" screen, OpenCE universal_variant fields)

| setting | options (Xbox) | OpenCE field |
|---|---|---|
| Score / time limit | kills 5-50 / minutes / none | score_to_win, time_limit |
| Lives | infinite, 1, 3, 5 | lives |
| Respawn time | instant, 5, 10, 15 s | respawn_time (ticks) |
| Respawn growth | none, 5, 10, 15 s | respawn_time_growth |
| Suicide penalty | 10 s default | suicide_penalty (300 ticks) |
| Shields | on / off | _game_variant_no_shields_bit |
| Health | 50 / 100 / 150 / 200 / 300 / 400 % | health (1.0 = 100) |
| Invisible players | off / on | _game_variant_always_invisible_bit |
| Infinite grenades | off / on | _game_variant_infinite_grenades_bit |
| Motion tracker | on / off | _game_variant_draw_object_in_motion_sensor_bit |
| Friendly navpoints | on / off | _game_variant_allow_friendly_navpoints_bit |
| Starting equipment | custom (map) / generic | _game_variant_generic_starting_equipment_bit |
| Weapon set | Normal, Pistols, Assault Rifles, Plasma, Sniping, No Sniping, Rocket Launchers, Shotguns, Short Range, Human, No Grenades (11; PC adds Covenant, Classic, Heavy) | weapon_set |
| Vehicle set | Default (map's own), None, Warthogs, Ghosts, Scorpions | vehicle_set |
| Teams | off / on; Red / Blue; odd man out | teams, odd_man_out |
| Friendly fire | on default (OpenCE port option) | game_variant_options friendly_fire |

## Disc 3 scope reminder

Her Slayer + Team Slayer stay first (score 15 / 50, motion tracker on, Warthogs, 1:1 numbers above). Any further mode is Parity's ported / not list; nothing here departs from OpenCE.
