# Announcer events per game type, CE (OpenCE) and H2 (Scholar, 2026-11-03; her note 16, P2). Lore and data only.

## CE: OpenCE game/game_engine_multiplayer_sounds.c:35 enum multiplayer_information_sound (46 rows, globals multiplayer_information sounds block, same order)

Slayer / Team Slayer use (voice = Jeff Steitzer, the CE announcer):

| # | enum | spoken | when (Slayer) |
|---|---|---|---|
| 1 | game_over | "Game over" | match end |
| 2 | one_minute_to_win | "One minute remaining" | timed game, 60 s left |
| 3 | 30_seconds_to_win | "Thirty seconds" | timed game |
| 16 | double_kill | "Double kill" | 2 kills within 4 s (CE: the second kill lands while the first's window is open) |
| 17 | triple_kill | "Triple kill" | 3 |
| 18 | killtacular | "Killtacular" | 4+ in the window |
| 19 | running_riot | "Running riot" | 10 kills no death |
| 20 | killing_spree | "Killing spree" | 5 kills no death |
| 23 | slayer | "Slayer" | match start (game type name) |
| 37 | team_slayer | "Team Slayer" | match start |
| 28 | countdown_timer | tick | last 10 s? (timed) |
| 31 | countdown_for_respawn | tick | respawn wait |
| 33 | player_respawn | - | spawn sfx |
| 44 | countdown_timer_end | horn | timer out |
| 45 | ting | hit marker ting | headshot / kill confirm (CE "ting" on shield pop) |

Unused in Slayer, keep off disc for Disc 3: play_ball, red/blue team minute / 30 s / flag / score (CTF, KOTH), oddball, race, capture_the_flag, warthog / ghost / scorpion (race vehicle calls), teleporter_activate (CE plays this on teleport: HEH has none, BG two: keep if BG teleporters work), flag_failure, hill_move / contested / controlled / occupied, team_koth / team_oddball / team_race / koth, blue_team_ctf / red_team_ctf. Exact row-to-sound mapping and trigger rules: Parity cites game_engine_multiplayer_sounds.c:84 onward (queue, :199 / :244 play).

Slayer set for Disc 3 = 15 rows above. Lead budget: CE announcer lines are 22 kHz mono ADPCM in the ISO; "Killtacular" about 1.0 s, "Running riot" 1.1 s, "Game over" 0.9 s. At our 11 kHz 4-bit AICA that is about 5.5 KB per second: the 10 spoken rows about 10 s total = about 55 KB AICA if all resident, or stream from disc per event (MP session says which). "Ting" and ticks are tiny (< 2 KB).

## H2 announcer (Steitzer again; medals + events). For flavour only: Disc 3 keeps CE rules (OpenCE bible), H2 lines are a DEPARTURE if ever added.

Multi kills (4 s window): Double Kill, Triple Kill, Killtacular, Killtrocity, Killimanjaro.
Sprees (no death): Killing Spree 5, Running Riot 10, Rampage 15, Berserker 20.
Skill medals: Sniper Kill, Bone Cracker (melee), Assassin (back melee), Stick (plasma grenade), Splatter, Carjacking, Flag Carrier Kill, Bomb Planted / Flag Taken / Flag Dropped / Flag Returned (objective).
Game: match start "Slayer" / "Team Slayer", "One minute remaining", "Thirty seconds", "Game over", lead changes ("Red team has the lead" / "Blue team has the lead" / "Lost the lead" / "Tied") = the H2 and H3 lead calls. CE has NO lead calls (not in the enum above): if she wants "lead" lines that is a departure row.

## Recommendation

Slayer Disc 3: the 15 CE rows, CE voice from her ISO. No H2 medals (not OpenCE). If AICA is tight: keep game_over, killing_spree, running_riot, double_kill, triple_kill, killtacular, slayer / team_slayer (8 rows, about 40 KB) and drop the timer ticks (Slayer kill-limit games never hit the timer).
