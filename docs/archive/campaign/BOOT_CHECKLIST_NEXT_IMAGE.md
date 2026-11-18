# Boot checklist, her next full image (agent-only)

Source: docs/plans/FEATURE_GAPS.md at HEAD 931484c9, every row CODED / need boot since 2026-11-02 (a few 11-01 rows kept where the item is level-blocking: marked 11-01). One line per check: what to do | what you see if right | tracker row. Star N = one of the 10 most important, level-blocking first. Rows say "need boot"; nothing here is booted yet. Prepared by Junior; the boot line of each row is the source, no new claims.

Bake before boot (else the check is void): anims a50 / b30 / b40 / c10 / d20 (F-CHIEF-WALK), b40 anims + sharing (F-HEAP-GATE), d40 models (F-X5-SKY), d20 + c20 (F-D20-BOOT, F-D20-END-ELITES), c10 cinematics (F-C10-X50), b40 (F-BOMBARD), c40 (F-PARITY-C40-SPAWN), 9-map opaque / RGB565 bitmaps (F-OPAQUE-RGB, F-RGB565-STRAGGLERS: NOT BAKED yet), MP bake of bloodgulch / sidewinder / beavercreek / hangemhigh (MP rows). Serial rows need a PARITYTEST image or SERIAL LOG = FULL (LOADRAM, HEAP after load, SPAWNACT, HEAPLEAK).

## Real-hardware finds 2026-11-18 (b6)

| Check | What you do | If right | Row |
|---|---|---|---|
| Halo lines | x10 bridge, Cortana's hologram | No white horizontal bars. Probe if they stay: dev / PARITYTEST image, DEBUG > SHADERS HALO BRIGHT 0 in the cutscene: bars gone = they were the halos, bars stay = another pass | F-HALO-LINES-434 |
| c20 load | Start The Library | Loads (guard now in the campaign ELF) | F-DISC-TAIL-CAMPAIGN-435 |
| Lighting | Video tab, OBJECT LIGHTING | Three values; Balanced ROOM + WEAPONS, Performance ROOM LIGHTS | F-LIGHT-3-437 |

## All maps (do once, any gameplay map)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★10 Heap gate | Load each map, read `HEAP after load` | >= 2,048 KB free (a30_b, b30a, b40_a / b40_b are the known short ones; b40 expected still short after the diet) | F-HEAP-GATE |
| Enemy fire rate | Fight Elites (plasma rifle), needler Grunts, Flood shotguns | Slower, gapped volleys, shotgun about 1 a second | F-AI-FIRE-RATE |
| Cutscene camera | Watch any baked scene | Shots ease in and out, no stall at keyframes | F-CINE-OBSERVER-ALL |
| Ground spots | Look at a30 / other ground (needs 9-map bake) | No pink / black / green dots; no banding on ground | F-OPAQUE-RGB, F-RGB565-STRAGGLERS |
| Floor dashes | Walk detail-map floors | No dashed flicker on the floor | F-DETAIL-TIE |
| Water | Turn the view over water, all maps | Water does not flip solid / clear | F-WATER-ALPHA-POP |
| Scorch / bullet marks | Grenade a wall and floor | Scorch sits on the surface, not in the air | F-DECAL-SURFACE |
| Vehicle hulls | Look at Pelican and Warthog close | Hull texture sharp (not 64-128 px) | F-VEHICLE-HULL-FIT |
| Vehicle help text | Open vehicle help (a30 Warthog, b40 Scorpion / Banshee, c40 Banshee) and b30 objective | Real quotes / the bound button, no "?" | F-HUD-QMARK |
| Quality presets | Pick each preset, check VIDEO | Presets apply, MIP BIAS 0.75 (a10 stays 1.00), DYNAMIC default | F-PRESETS-V43, F-MIP-BIAS-PRESET |
| Shadow styles | OBJECT SHADOWS: CALIBUR, WORLD SERIES, YOKOSUKA on a cutscene + a fight | Shadows draw, no TA overflow, WS leans like OpenCE | F-CALIBUR-LAYER, F-WS-LEAN, F-SHADOW-YOKOSUKA |
| VMU | Put a VMU in 1 / 2 | VMU 1 LOADOUT live, VMU 2 CORTANA | F-VMU-LOADOUT |
| Sun / flares | a10, a30, b30, d40 outdoors facing the sun | Flare chain with occlusion behind scenery | F-SUN-MAPS |

## a10 (Pillar of Autumn; F78 / F82 frozen: look must be unchanged)

| Check | What you do | If right | Row |
|---|---|---|---|
| Command display radar | Start a10 gameplay, read the radar | Radar / tracker crisp (512), serial `VRAM LEDGER KEEP512 side` = 512 | F-RADAR-512 |
| x10 opening | Play x10 from the start | Black holds shorter, no OOM rows | F-X10-OPENING-HOLDS |
| Heroes in x10 / x20 | Watch cutscenes | Chief, Cortana, Captain at cutscene detail, load fine | F-CUTSCENE-DETAIL |
| Longsword | See the bomber in a10 | Low-poly bomber reads fine from the camera | F-BOMBER-LOW |

## a30 (Halo)

| Check | What you do | If right | Row |
|---|---|---|---|
| Holo displays | Cave `bridge_control` displays | One steady face, no striping | F127 |
| Warthog vs marines | Drive a Warthog at marines | They step off its line | F-AI-DANGER |
| Marines board | Marines board the Pelican / Warthog | Walk round the vehicle, no hull hugging | F47-HULL |
| Heap | a30_b load | HEAP after load >= 2,048 KB | F-HEAP-GATE |

## a50 (Truth and Reconciliation)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★8a Chief walk | Rescue scene, energy lift scene | The Chief walks and turns with legs, not standing in idle | F-CHIEF-WALK |
| Start to extraction | Play objective 0 to extraction | Energy lift, gravity room, prison, extraction all advance; no soft-lock | F-CAMPAIGN-BEAT |

## b30 (Silent Cartographer)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★5 Riders | Ride the Pelican insertion | All marines upright in their seats, no leaning / rocking | F47-RIDER-AIR |
| ★6 Exit | Leave a vehicle parked, then at speed | Parked: no jolt, no landing sound; at speed: carries on | F47-CHIEF |
| ★7 Warthog | Drive a Warthog at marines | They step off its line, no dive shown, `AIDANGER` rows | F-AI-DANGER |
| ★8b Ledge walk | Ledge scene | Chief walks (chief_ledge_walk) | F-CHIEF-WALK |
| Ambience | Play b30 | ambd0 loaded (no NOT loaded row) | F-AICA-AMBD |
| Objective text | Read the objective | "doors" with a real apostrophe, no "?" | F-HUD-QMARK |
| Heap | b30a load | HEAP after load >= 2,048 KB | F-HEAP-GATE |

## b40 (Two Betrayals)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★8c Extraction walk | Extraction scene | Chief walks (chief_walk_1 / 2) | F-CHIEF-WALK |
| Wraith | Break line of sight from a Wraith | It keeps shelling near your last spot | F-BOMBARD |
| Ambience | b40_a3, b40_b1, b40_b2, b40_c2 | A bed plays, never dead silent | F-B40-SILENT-BEDS |
| Heap after diet | b40_a and b40_b load | HEAP after load; b40 expected still short (about 914 / 225 KB per estimate) | F-HEAP-GATE |

## c10 (The Library / x50)

| Check | What you do | If right | Row |
|---|---|---|---|
| x50 lab Flood | x50 scene 4:22 to 4:58 | Flood pour in waves of 8, scene frame rate holds | F-C10-X50 |
| Pelican bay | x50 camera inside the Pelican | Bay and hull geometry present | F-CINEMA-INSIDE |
| Flood hitch | c10 Flood pour-in in play | No long hitch | F-SPAWN-CAP |
| ★8d Crouch walk | x50 chief_crouch_walk | Chief walks crouched | F-CHIEF-WALK |

## c20 (Spark)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★1 Spark leads | Floor 1 follow Spark door to door | Spark flies ahead, monitor1_10 / _11 advance, no 20 s teleport / STUCK; end-load heap >= 2 MB | F-MONITOR-FLY |
| Skip opening | START at the c20 opening | Skip lands in play; die with no later save: no intro replay | F-D20-BOOT |

## c40 (Index)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★4 Load swap (11-01, OPEN) | Run the c40 route with its BSP swaps, quit and restart | `c40_b` loads, no LOAD FAILED; with PARITYTEST read HEAPLEAK / HEAPCENSUS | F-C40-LOAD |
| F-C40-LOAD bisect route (PARITYTEST) | Same route, N swaps: N = 0, 1, 2, 4, all, then quit and restart; read HEAPCENSUS + largest block at every swap exit and at the failed load | The `c40_b` load needs 2,308,192 B contiguous: the first N whose largest hole drops under 2,254 KB names the swap that leaves the stray block; then repeat with SNOW OFF, then ON, then quit-restart with no swaps | F-C40-LOAD |
| c40_a heap (never booted) | Load `c40_a`, log HEAP after load AND largest block | Predicted under 2 MB free: the log gives the real number | F-HEAP-GATE |
| Sentinel spawners | Reach e65_a, e66_a (11-01) | Sentinels arrive, no `no unit made` row | F-PARITY-C40-SPAWN |
| Cutscene fps | c40 insertion | No Hitch lines in c40_c | F-C40-SERIAL |
| Pulse generators | Take the three generators | Shield strips, you stay alive | F-PARITY-SWEEP |

## d20 (Keyes / Flood)

| Check | What you do | If right | Row |
|---|---|---|---|
| ★2 Flood spawners | First minutes, then trigger the Flood fight (PARITYTEST) | Quiet at the start; `SPAWNACT` limiter stops spawns, `DIFFCTL` start / restore equal | F-SPAWN-DIAG |
| Opening | START at the opening, die early | START skips, lands in play; death does not replay the intro | F-D20-BOOT |
| Load | First load | One BSP hop, no 6.7 s double load | F-D20-OPENING |
| Hangar and muster | Load d20 hangar, then d20 muster (BSP 4,036,176 B, bigger than the 3,582 KB hole of the old a10 sequence); log HEAP after load AND largest block on each | Both load without LOAD FAILED; the log gives the free heap and largest block | F-HEAP-GATE, F58 |
| Ending Elites | End of the level | Two Elites fly the Banshees, leave at the end of the recording | F-D20-END-ELITES |
| ★8e Captain walk | Captain scene | Chief walks (chief_walk_1) | F-CHIEF-WALK |

## d40 (The Maw)

| Check | What you do | If right | Row |
|---|---|---|---|
| d40e heap (never booted) | Load `d40e`, log HEAP after load AND largest block | Loads; the log gives the free heap and largest block | F-HEAP-GATE |
| d40 insertion (Scholar, retail script rows) | Play the Maw opening: part 1 fly-in (0:00 to 0:47), part 2 (0:47.8 to 1:14) | Fly-in camera blends smoothly through flyin_1..13 (no steps at keys, not too low, no ground clip); Banshee enters at 0:40; crash at 1:00.8 with explosion and impact sound; dialogue d40_insert_020..070 plays; foley loop starts at 0:47.8; Banshee only, no Ghost | F-CHIEF-WALK, F-CINE-OBSERVER-ALL |
| ★3 Maw route | Play the Maw: press the lit switches, wreck the generators, run the timer | Shutdown advances to the endgame, win; oven heat hurts in the oven; Elites fire slower | F-CAMPAIGN-BEAT, F-PARITY-SWEEP |
| ★9 x70 finale | Both x70 variants, cockpit shots int_1..int_4 | The Chief climbs in and is seen in every cockpit shot | F-X70-SEAT |
| x70 space shot | Space shot in x70 (needs d40 rebake) | Stars and nebula, no grey veil | F-X5-SKY |
| Freeze (OPEN) | Pass t3139 of the d40 scene | No 1.1 s freeze (still unexplained) | F-D40-ENC1-SPIKE |

## Menus, title, loading, OUTPOST, FIREFIGHT

| Check | What you do | If right | Row |
|---|---|---|---|
| Title | Boot, look at the title | Logo and name lockup centred, ring camera, sun flare, pitch 7 degrees | F-TITLE-LOCKUP, F-MENU-LOGO, F-RING-HOLD, F-TITLE-SUN, F-TITLE-PITCH |
| Menu | MAIN, CAMPAIGN, SETTINGS, VIDEO | Compact panel, new rows and labels, themes FEET FIRST / DOSSIER | UI-11, F-MENU-REDO, F-THEME-DOSSIER, F-DOSSIER-V2, F-MENU-LABELS |
| Version | Read the footer | `v0.55 b#`, MP pages `MP 0.30 b#` | F-VERSION-VV, F-MP-VERSION |
| Loading | Load a level | Flat menu-ink loading page with the level title | F-LOADING-G7 |
| RECORDINGS | Play a scene, open the RECORDINGS list | The seen scene appears; replay works | F-THEATRE |
| OUTPOST | Clear a contract the first time | Story report plays before ARMOUR UP; no ledge recovery | F-OUTPOST-CODEX-AUTOPLAY, F-OUTPOST-NO-LEDGE-RECOVER |
| FIREFIGHT | Pick a FIGHT on a disc that cannot host it | Prompt for the right disc; BEST badge after a win | F-FF-DISC-PROMPT, F-FF-BADGE-BEST |
| Credits | Roll the credits | New Networking names | F-CREDITS-NAMES |

## MULTIPLAYER (MP ELF; rows above the bake line need the MP bake)

| Check | What you do | If right | Row |
|---|---|---|---|
| Hop in | MAIN > MULTIPLAYER | MP ELF opens on the hub, no second title; back hops home | F15.exec, UI-13 |
| OFFLINE (BOTS) | Hub OFFLINE (BOTS), START | Match starts at once with bots, no link | UI-14 |
| Failure pop-up | Join a dead address | Pop-up with the reason | F-MP-FAIL-POPUP |
| CUSTOMISE | Set name, colour, sex, reboot | Survives reboot | UI-09, F-MP-HUMAN-GENDER |
| Pause | START in a match | Pause over the running match, match keeps going | F15.p |
| Scoreboard | Hold START, then end a match | Rows show (not emptied); postgame report lists everyone; serial `MULTIPLAYER REPORT up` line | F15.carnage, F15.e, F15.e.first |
| Markers | Team match | Teammate triangle, crosshair name, names over heads, none under the report | F15.names |
| Pickups | Look at placed weapons | Lie flat on the ground | F15.itemrest |
| Bot weapons | Watch bots | Hold a gun, strafe correctly, fire is heard, throw and avoid grenades | F15.h, F15.botsfx, F15.gren, F15.avoid |
| Bot cloak / camo | A bot takes camo | Bot cloaked; shots reveal | F15.camo, F15.k |
| Flag / ball | CTF, Oddball | Flag and ball draw (cloth in team colour); carried ones | F15.mode9, F15.flag, F15.ball |
| Teleporters | Chiron TL-34, Boarding Action | Jump works, blocked message | F15.tele |
| Rifle after pistol | Switch weapons at spawn | Rifle selectable | F15.w |
| Far players | Look across Blood Gulch | Team mates at range, no cross-quad rocks / trees as cards | F15.f, F15.xfar, F-MP-NO-ROCK-CARDS |
| Ground / walls | Battle Creek, Sidewinder; Beaver Creek corner | No dark spots; no missing wall near a cluster edge | F-MP-BLENDED-GROUND, F-MP-DCO-TOUCH |
| Female Spartan | Female bot / profile | Female mesh and voice; undecodable = male | F-MP-SPARTAN-FEMALE, F-MP-SEX-DEFAULT |
| Audio | Sidewinder ambience; announcer lines; death voices; Halo 2 maps | Ambience plays, announcer / voices resident, H2 arenas have their bed | F15.a, F15.ann, F15.y, F15.n.amb |
| Video / VRAM | PARITYTEST match | Video tab rows apply; `MULTIPLAYER VRAM min free` rows read | F15.d, F15.vram |
| Halo 2 maps | Midship, Lockout, Cyclotron | Load and play | F15.m, F15.n |
