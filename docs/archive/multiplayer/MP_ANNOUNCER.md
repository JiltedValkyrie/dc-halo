# Announcer events per game type, CE (OpenCE) and H2 (Scholar, 2026-11-03; hardware note 16, P2). Lore and data only.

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
Game: match start "Slayer" / "Team Slayer", "One minute remaining", "Thirty seconds", "Game over", lead changes ("Red team has the lead" / "Blue team has the lead" / "Lost the lead" / "Tied") = the H2 and H3 lead calls. CE has NO lead calls (not in the enum above): if maintainers wants "lead" lines that is a departure row.

## Recommendation

Slayer Disc 3: the 15 CE rows, CE voice from her ISO. No H2 medals (not OpenCE). If AICA is tight: keep game_over, killing_spree, running_riot, double_kill, triple_kill, killtacular, slayer / team_slayer (8 rows, about 40 KB) and drop the timer ticks (Slayer kill-limit games never hit the timer).


## KOTH / CTF / ODDBALL / RACE announcer sets (Scholar, 2026-11-04; her overnight order; docs only, F15.mode10)

Source: OpenCE game/game_engine_multiplayer_sounds.c:35 enum multiplayer_information_sound (44 rows 0..43, play_ball 0 .. countdown_timer_end 42, ting 43); call sites game_engine_king.c, game_engine_ctf.c, game_engine_oddball.c, game_engine_race.c, game_engine.c (cited per row). Sizes read 11-04 from the Xbox bloodgulch.map globals `multiplayer information` sounds block (43 refs; ting absent on Xbox): every clip 22050 Hz mono Xbox ADPCM, 1 permutation. Seconds = bytes / 12,403 (36-byte block per 64 samples). KB = seconds x 5.5 (port 11 kHz AICA 4-bit) or x 11 (22 kHz). Durations are the file length WITH its tail silence: a trim at bake saves about a third (Junior / Senior measure).

### When each plays (ids are the enum value)

| mode | id | enum | when (OpenCE) | need |
|---|---|---|---|---|
| King | 36 / 32 | king_of_the_hill / team_king_of_the_hill | match start (king.c:365 game_starting, teams pick) | MUST |
| King | 40 | hill_controlled | a player alone takes the hill (king.c:1065) | MUST |
| King | 39 | hill_contested | two sides in the hill at once (king.c:990, :1038) | MUST |
| King | 41 | hill_occupied | in the block, no call site in king.c (grep: none): Xbox data only | optional |
| King | 30 | hill_move (sfx) | crazy king / moving hill jumps (king.c:794, :807, :1225) | MUST for crazy_king / team_king (moving hill), else off |
| King | 2 / 3 | one_minute_to_win / 30_seconds_to_win | a FFA player 60 s / 30 s from the hill time (king.c:509, :495, :1185, :1170) | optional (nice: the lead warning) |
| King | 4-7 | red / blue team minute / 30 seconds | same, teams (king.c:488, :502, :1163, :1178) | optional |
| King | 42 | countdown_timer_end (sfx) | hill time reached, game end tick (king.c:516, :1191) | MUST |
| King | 1 | game_over | game_engine.c:5855 every mode | shared, on disc |
| CTF | 22 | capture_the_flag | match start (ctf.c:395); no team variant, CTF is always teams | MUST |
| CTF | 11 / 8 | red / blue_team_has_the_flag | a player grabs the enemy flag (ctf.c:1258, the carrier's team); repeated every CTF_WARNING_SOUND_INTERVAL while held (ctf.c:1397, the OTHER team's clip: warning to the owners) | MUST |
| CTF | 13 / 10 | red / blue_team_score | a capture (ctf.c:1236) | MUST |
| CTF | 12 / 9 | red / blue_team_flag_returned | flag returned by touch (ctf.c:1284) or untouched timeout (ctf.c:1295) | MUST |
| CTF | 38 / 37 | red / blue_team_ctf | single-flag variants only: the flag changes side at round swap (ctf.c:672) and at time expired (ctf.c:1623) | optional (not in the 4 built-ins' default flags; invasion = assault uses it) |
| CTF | 28 | flag_failure (sfx) | score refused: your own flag not home, flag_at_home rule (ctf.c:1314) | optional (ctf_pro only) |
| CTF | 1 | game_over | shared | shared |
| Oddball | 19 / 33 | oddball / team_oddball | match start at ODDBALL_START_ANNOUNCEMENT_TICKS (oddball.c:919) | MUST |
| Oddball | 0 | play_ball | the ball spawns / respawns (oddball.c:935, :1534) | MUST |
| Oddball | 30 | hill_move (sfx) | a ball reset / magic ball move (oddball.c:629) | optional (reverse tag / random spawn) |
| Oddball | 2 / 3 and 4-7 | minute / 30 s, FFA and team | carrier 60 s / 30 s from the hold time (oddball.c:453-476, :1410-1432) | optional |
| Oddball | 42 | countdown_timer_end (sfx) | hold time reached (oddball.c:820, :1454) | MUST |
| Oddball | 1 | game_over | shared | shared |
| Race | 20 / 34 | race / team_race | match start (race.c:1438) | MUST |
| Race | 23 / 24 / 25 | warthog / ghost / scorpion | right after the start call: the vehicle the map spawns for the race (race.c:1448-1459) | optional (flavour; BG = warthog only) |
| Race | 26 | countdown_timer (sfx) | each lap flag touched (race.c:748, :1675) | MUST |
| Race | 42 | countdown_timer_end (sfx) | a lap completed (race.c:606) | MUST |
| Race | 1 | game_over | shared | shared |
| all | 29 / 31 / 26 / 27 / 14-18 / 21 / 35 | respawn ticks, timer, teleporter, multi-kill, Slayer names | game_engine.c:9505-9571, :4543, :8537-8663 | on Disc 3 already (Slayer set) |

### AICA cost per mode (new rows only; the Slayer set of 15 rows is already resident: 29.3 s = 161 KB at 11 kHz / 323 KB at 22 kHz)

| set | rows | seconds | KB 11 kHz | KB 22 kHz |
|---|---|---|---|---|
| KING MUST (36, 40, 39, 30, 42, 1; 42 and 1 shared) | 6 | 14.2 | 78 | 156 |
| KING optional (2, 3, 41) | 3 | 8.2 | 45 | 90 |
| TEAM KING adds (32) | 1 | 2.9 | 16 | 32 |
| TEAM KING optional (4, 5, 6, 7) | 4 | 18.0 | 99 | 198 |
| CTF MUST (22, 11, 8, 13, 10, 12, 9, 1) | 8 | 30.8 | 169 | 338 |
| CTF optional (37, 38, 28, 2, 3) | 5 | 14.7 | 81 | 161 |
| ODDBALL MUST (19, 0, 42, 1) | 4 | 7.4 | 41 | 81 |
| ODDBALL optional (30, 2, 3) | 3 | 8.2 | 45 | 90 |
| TEAM ODDBALL adds (33) | 1 | 2.8 | 16 | 31 |
| TEAM ODDBALL optional (4, 5, 6, 7) | 4 | 18.0 | 99 | 198 |
| RACE MUST (20, 26, 42, 1) | 4 | 5.4 | 30 | 59 |
| RACE optional (34, 23, 24, 25) | 4 | 8.4 | 46 | 92 |
| ALL 43 Xbox rows | 43 | 117.9 | 649 | 1,297 |

Net new if KOTH + Team King + CTF + Oddball + Team Oddball MUST only, minus the shared 1 / 42: about 30 + 16 + 152 + 23 + 16 = 237 KB at 11 kHz (475 KB at 22 kHz). Recommendation: load the active mode's set per match (not all resident); CTF is the heavy one (every clip a two-word team call, 3.7-4.5 s each). The team minute / 30 s warnings (4-7, 18 s) are the first to drop.

Per clip (id enum s KB11 KB22): 0 play_ball 2.24 12.3 24.6; 1 game_over 3.20 17.6 35.2; 2 one_minute_to_win 2.38 13.1 26.2; 3 30_seconds_to_win 2.77 15.2 30.5; 4 red_team_minute_to_win 4.35 23.9 47.9; 5 red_team_30_seconds_to_win 4.73 26.0 52.0; 6 blue_team_minute_to_win 4.29 23.6 47.2; 7 blue_team_30_seconds_to_win 4.63 25.5 51.0; 8 blue_team_has_the_flag 4.54 25.0 49.9; 9 blue_team_flag_returned 4.53 24.9 49.8; 10 blue_team_score 3.76 20.7 41.4; 11 red_team_has_the_flag 3.73 20.5 41.1; 12 red_team_flag_returned 3.98 21.9 43.8; 13 red_team_score 3.94 21.7 43.4; 14 double_kill 2.66 14.7 29.3; 15 triple_kill 2.44 13.4 26.9; 16 killtacular 2.55 14.0 28.0; 17 running_riot 2.62 14.4 28.8; 18 killing_spree 2.33 12.8 25.7; 19 oddball 1.79 9.9 19.7; 20 race 1.45 8.0 15.9; 21 slayer 1.99 11.0 21.9; 22 capture_the_flag 3.08 17.0 33.9; 23 warthog 1.89 10.4 20.8; 24 ghost 1.86 10.2 20.5; 25 scorpion 1.93 10.6 21.3; 26 countdown_timer 0.62 3.4 6.9; 27 teleporter_activate 2.73 15.0 30.1; 28 flag_failure 0.50 2.7 5.5; 29 countdown_for_respawn 0.09 0.5 1.0; 30 hill_move 3.00 16.5 33.0; 31 player_respawn 0.23 1.3 2.6; 32 team_king_of_the_hill 2.93 16.1 32.2; 33 team_oddball 2.83 15.6 31.2; 34 team_race 2.72 15.0 29.9; 35 team_slayer 2.56 14.1 28.2; 36 king_of_the_hill 2.65 14.6 29.2; 37 blue_team_ctf 4.43 24.4 48.7; 38 red_team_ctf 4.60 25.3 50.6; 39 hill_contested 2.36 13.0 25.9; 40 hill_controlled 2.86 15.7 31.5; 41 hill_occupied 3.01 16.5 33.1; 42 countdown_timer_end 0.13 0.7 1.4. Correction to the Slayer section above: its "about 1.0 s" figures were guesses; the measured files are 2.3-3.2 s with tail silence.

## HUD and menu wording for the new modes (Scholar with Gouache; Parity confirms, Lead approves)

Names. CE's own edit menu (ui.map ustr gametype_select_list_options) spells them CAPTURE THE FLAG, KING OF THE HILL, ODDBALL, RACE; the shell list (ui\multiplayer_game_text 3-7) "Capture the Flag", "Slayer", "Oddball", "King of the Hill", "Race". Port GAME TYPE values: SLAYER, TEAM SLAYER, CAPTURE THE FLAG (CTF only if the row cannot fit; CE's variant list itself says "CTF"), KING OF THE HILL (short form if needed: KING, CE's builder name and the Xbox variant name "King" / "Team King"; never KOTH), ODDBALL, RACE. Team forms where the TEAM toggle is on: TEAM KING, TEAM ODDBALL, TEAM RACE (Xbox variant names "Team King", "Team Ball", "Team Race"; TEAM BALL is CE-true but reads odd beside ODDBALL, keep TEAM ODDBALL unless Gouache wants the Xbox spelling).

SCORE row unit per mode (OpenCE score_to_win: MP_MODES_PARITY.md sec 3; Xbox edit-screen values from ui.map cap_* strings):

| mode | unit | Xbox values | CE words | port value style |
|---|---|---|---|---|
| Slayer / Team Slayer | kills | 5, 10, 15, 25, 50 (F15.mode4: port lacks 5) | "Frags" (shell), "Kills" (carnage) | 15 KILLS |
| CTF | flag captures | 1, 3, 5, 10, 15 (cap_ctf 12-16) | "Captures" | 3 FLAGS (CE HUD says flags: "You scored a flag!", "%s %d flags") |
| King of the Hill | time ON the hill, minutes | 1, 2, 5, 10, 15 min (cap_koth 2-6) | "Minutes" | 2:00 |
| Oddball | time holding the ball (or being It), minutes | 1, 2, 5, 10, 15 min (cap_oddball 32-36); Accumulate 5 points, Juggernaut / Stalker 10 kills | "Minutes" | 2:00 |
| Race | laps | 1, 3, 5, 10 (cap_race 6-9); Rally 15 flags | "Laps" | 3 LAPS |

Menu note per GAME TYPE value (card note, 60 chars max, CE's own extended description as basis: ui.map gametype_select_list_extended_dsc_text 0 CTF "Find the enemy's flag and return it to your base while keeping them away from yours.", 1 King "Get your bad self to the hill and defend it against those who would take it from you.", 3 Oddball "Become one with the ball. And keep the ball away from everyone else while you're at it."):
- CAPTURE THE FLAG: "Take their flag home. Keep yours in." (36)
- KING OF THE HILL: "Hold the hill. Time on it wins." (31)
- ODDBALL: "Grab the ball and keep it. Held time wins." (42)
- RACE: "Hit every flag in order. Laps win." (34)

HUD lines the port shows (OpenCE text/text_group.c fallback_multiplayer_game_text_strings ids 36..183 = Xbox retail's built-in HUD text; the disc ustr holds only 0..35; port mp_hud.h mp_hud_strings covers 36..100 today, the mode lines below are 140..183 and need adding, same words, no rewrite):
- CTF (ctf.c _ctf_message_* 0x1E.. -> strings 140-153): 140 "Red Team %d Blue Team %d" (score line), 141 "You scored %d to %d.", 142 "Enemy scored %d to %d.", 143 "Your ally scored %d to %d.", 144 "You returned the flag.", 145 "The enemy has your flag.", 146 "The enemy returned the flag.", 147 "Your ally has the flag.", 148 "Your ally returned the flag.", 149 "Your flag was returned.", 150 "The enemy's flag was returned.", 151 "Time expired.", 152 "You are on offense.", 153 "You are on defense."; you_have_the_flag prints "" (ctf.c: the nav arrow is the message). 167-169 "You scored a flag!", "Ally %s scored a flag!", "Enemy %s scored a flag!"; 174-175 "%s 1 flag" / "%s %d flags" (team score line), 178 "Flags" (carnage column).
- King (king.c king_message_*): 155 "%s (%d seconds)" (you on the hill: state line), 156 "Ally %s in on the hill (%d seconds)" (CE typo "in" for "is": keep, 1:1), 157 "Enemy %s in on the hill (%d seconds)", 158 "Time" (carnage column), 154 "Score".
- Oddball (oddball.c _oddball_message_* 30..): 162 "You have the ball.", 163 "An ally has the ball.", 164 "%s has the ball.", 165 "Ally %s has the ball (%d seconds)", 166 "Enemy %s has the ball (%d seconds)" (tick lines), 159 "You are it!", 160 "Ally is it!", 161 "%s is it." (reverse tag / juggernaut); ball_was_reset: no string (sound 30).
- Race (race.c _race_message_* 0x1E..): 170 "You completed lap %d in %.2f seconds.", 171 "Ally %s completed a lap %d.", 172 "Enemy %s completed a lap.", 173 "new best lap time %.2f.", 176 "%s all laps complete", 177 "%s lap %d of %d", 180 "New Target %s" (rally next flag).
- Shared, already in mp_hud.h: 60-64 lead lines, 55-59 outcome, 95-100 state.
Rule: these are OpenCE strings verbatim (1:1), not menu notes; the 100-char menu rule does not apply. "Hold BACK for score" (100) stays replaced per mp_hud.h (no BACK on the pad).

## Canon names check (Xbox retail variant list, ui.map default_multiplayer_game_setting_names, read 11-03)

King family: King, King Pro, Crazy King, Team King. CTF family: CTF, Invasion, Iron CTF, CTF Pro (the shell spells the engine "Capture the Flag"; the variant is "CTF"). Oddball family: Oddball, Reverse Tag, Accumulate, Juggernaut, Stalker, Team Ball. Race family: Race, Rally, Team Race, Team Rally. Engine names on a GAME TYPE row are CE-true as CAPTURE THE FLAG / KING OF THE HILL / ODDBALL / RACE (the edit screen's list); the Xbox default variants the player remembers are "CTF" and "King". Both spellings are canon; Gouache picks by fit.
