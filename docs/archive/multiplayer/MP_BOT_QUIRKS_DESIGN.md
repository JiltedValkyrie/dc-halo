# MP bot quirks and 8 new personas: design (Junior, 2026-11-04). DESIGN ONLY, no code yet

Order (user, via Lead): bots that walk a little, teabag after a kill, jump a lot, run when low or zerg you; add a CLOWN (oblivious and arrogant). Skill stays difficulty, a persona is flavour on top (src/mp_bot.h:79). Names and tags: Scholar (2026-11-04). All HYPOTHESIS, OpenCE has no bots. MP only: campaign and a10 untouched. Code waits until Senior says src/mp_bot.h and the level.c bot block are free.

## What exists (read from HEAD bee8a885)

- `mp_bot_persona_t` is 12 B, 7 rows in rodata (84 B). `mp_bot_t` is 216 B (measured: tests/mp_bot_test.c prints it), 7 bots = 1,512 B. `mp_bot_out_t` = 2 x float[3] + 4 flags = 32 B.
- `retreat_hp` 0 = never retreats (mp_bot_retreats, :236). `camper`, `aggression`, `roam_radius`, `grenade_rate` exist. Rows already cover: hunter (Zealot), leader (Ultra), camper (Ranger), rusher (Bravo, retreat 30), kiter (Echo), wanderer (Kilo), grenadier (Tango).
- The bot body (level.c mp_level_bot_act) takes only `move_to`, `aim`, `fire`, `grenade`. No crouch, no jump, no walk speed in the out struct.
- **Crouch path exists for actors**: `gameplay_actor_t.dcrouch` bits `GP_DCROUCH_HELD | GP_DCROUCH_DOWN` (gameplay.h:441, gameplay.c:1720 keeps a bot held crouched; firefight_allies_drive.h:54 is the precedent). level.c draws the crouch idle clip (stance_crouch) and the small hit capsule from `GP_DCROUCH_DOWN`. So a teabag is: `o->crouch` -> set/clear those two bits. No new physics.
- **Jump path does NOT exist for actors.** actor_move_slot walks on the ground plane (a flat step per tick); only the human player jumps (player_motion, amove_player_*). So "jumper" cannot be done on "existing input only".

## Lead's calls (2026-11-04)

- JUMPER = **B** (real hop, maintainers said "jump a lot"), only if Senior confirms the mover re-grounds the bot and a hop never clips through floors or ledges; if not safe, fall back to **A** and tell Lead.
- SNIPER NEST is merged into Ranger (one camper): row 13 below is not built; 7 new personas (rows 8-14 become WALKER, TEABAGGER, JUMPER, COWARD, ZERGER, OBJECTIVE HOG, CLOWN), 14 rows in all, 14 x 18 = 252 B rodata.
- Senior (2026-11-04): the mover re-grounds a raised bot (actor_move_slot -> bip_step keeps a ground plane and an airborne flag, level.c:25565; actor_settle / amove_settle, level.c:25586, runs gravity on every airborne actor that did not walk), so option B is a one-shot launch (pos[2] or vel up once), no own gravity code; check the amove_body vel field for the launch speed before relying on it, and a hop must not clip floors or ledges. `mp_bot_killed` stays pure in mp_bot.h (a counter, no state outside the bot), called from mp_level_died. Hands off mp_bot.h and the level.c bot block until Senior says "mp_bot FREE"; the patch goes to him as a diff against HEAD after his files land (he merges by hunk), bytes per bot in its header.
- Hog and Flank: phase 2, flags unset. CLOWN as designed. Order: Senior's bot take / dry work first, then this code in the same files (agree with Senior), then Parity review. Test list as written plus a 7-bot total sim.

## Jump options

- **A (recommended v1, zero physics):** JUMPER = jitter: strafe segments 3x shorter (repos 8-20 ticks), reverse often, a stand-in that gives "jittery, hard to hit, bad aim" (Scholar's own wording) with no hop. `hop` stays a row field, 0 drives nothing yet.
- **B (later, needs your OK: it is physics):** a visible hop = per-bot vertical offset `hop_z`, `hop_vz` (8 B each bot, level.c), ballistic with the player's jump speed and gravity from the biped tag, landing clamped to the mover's ground z, `stance_air` clip while up. Cost: about 30 lines in mp_level_bot_act, 56 B for 7 bots, the mover must not fight the offset (Senior must say whether actor_move_slot re-grounds a raised z).
- C: drop jumper. Not advised: Scholar ships it.

## New row fields (appended, 6 B: row 12 -> 18 B, all uint8_t, neutral = 0 / 100)

| Field | Meaning | Neutral |
|---|---|---|
| walk_pct | % of run speed while no target (ROAM). 55 = strolls. level multiplies `step` by it | 100 |
| teabag | max crouch-toggle pairs after a kill (3..5 drawn from it per kill, 0 = never) | 0 |
| hop | % of strafe segments that jitter (A) or hop (B) | 0 |
| hold | RETREAT stays this many x15 ticks after the shield is back (cover hold); 4 = 2 s | 0 |
| notice_pct | % of the skill's react_ticks and radar/hearing notice delay (cap 300; skill unchanged, 250 on LEGENDARY 7 -> 17 ticks, still faster than EASY 24) | 100 |
| flags | `Q_RECKLESS` 1 (teabag ignores the safety gate), `Q_CHARGE` 2 (closes in, no standoff, no back-off, no strafe-hold), `Q_FLANK` 4 (phase 2), `Q_OBJECTIVE` 8 (phase 2) | 0 |

## Behaviour rules (each a small function in mp_bot.h, no per-frame print)

- **Teabag.** Level calls `mp_bot_killed(b, victim_pos, tick)` from mp_level_died (killer side). The bot sets `tb_n` = 3 + rng % (teabag - 2) (teabag 5: 3..5), `tb_pos`. Condition to start AND to continue each toggle (the safe gate): within `MP_BOT_TEABAG_WU` 4 wu of tb_pos, state not RETREAT, no target sensed (b->target == MP_NONE), no `self.carry` (new 1 B in mp_bot_self_t: flag/ball/hill token, set by the level mode state), not hurt this tick. Toggle at fixed ticks: down 6, up 6 per pair (12 ticks per pair, at most 60 ticks = 2 s). While teabagging: move = 0 (standing over the body), fire 0. Cooldown `MP_BOT_TEABAG_COOL_TICKS` 600 (20 s) after a sequence. The gate failing mid-sequence cancels it and the bot stands up.
- **Q_RECKLESS (CLOWN).** Skips the safe gate: starts and continues with enemies sensed, while carrying, while hurt, even in RETREAT state (it stops walking and crouches). Still capped by count 3..5 and the 20 s cooldown, still only within 4 wu of the corpse, so it cannot loop. Dead bots clear the sequence.
- **Walk.** `walk_pct` only applies in ROAM and SPAWN (no target): level `step *= walk_pct / 100`. The walk clip plays slower via the existing move speed; no new clip.
- **Zerg.** `Q_CHARGE` + retreat_hp 0: in ENGAGE the bot always goes straight to the target (`mp_bot_go` known pos) until d < 1.5 wu (melee reach), skips the TOO_CLOSE back-off and the strafe, ignores `fight` range. retreat_hp 0 already means no retreat at any health. Weapon pref shotgun, rockets.
- **Coward.** retreat_hp 80 (breaks off early), `hold` 4: after shield >= retreat_resume the RETREAT state stays until `hold_until` (new int32 per bot). Retreat keeps going to the nearest health pack, else the far node (existing). Grenade throws on the way out (grenade_rate 50).
- **Clown notice.** Clumsy numbers all come from existing fields plus notice_pct: slow notice (250), roam 100 (walks into open ground), aggression 25 (wanders off, forgets a target 1.75x memory: MEMORY x (1 + 3 x 0.25)), accuracy 135 (worse aim), no stick. "Ignores flank fire for a moment": after being hurt with no target sensed, it holds its heading `MP_BOT_BLIND_TICKS` 20 (0.7 s) before turning to the radar contact (one int32 `blind_until`). "Loses the flag carrier": objective code is phase 2; until then only the wander part runs.
- **Hog (Q_OBJECTIVE) and Flank (Q_FLANK): phase 2.** The bot has no objective input (grep carry/flag/ball in mp_bot.h: none). Hog needs `w->goal[]` from the level mode state (flag, ball, hill positions + who carries), about 40 lines and a second input struct; Flank needs a perpendicular nav goal (12 wu off the line to the target, one A* a second: the plan budget exists) about 25 lines. Rows can ship with the flag unset (the persona then plays as its other numbers) so names are not wasted.

## Per-persona table (rows 8..15; the 7 existing keep their numbers; columns: aggr roam acc ret gren pow stick camp | walk tea hop hold notice flags)

| # | Name (Scholar tag) | Traits | aggr | roam | acc | ret | gren | walk | tea | hop | hold | notice | flags | pref |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 | WALKER (CULTURE) | strolls the lane, calm until shot | 30 | 60 | 100 | 40 | 20 | 55 | 0 | 0 | 0 | 100 | - | pistol, rifle |
| 9 | TEABAGGER (CULTURE) | competent, taunts only when safe | 65 | 45 | 95 | 45 | 30 | 100 | 5 | 0 | 0 | 100 | - | pistol, plasma rifle |
| 10 | JUMPER (CULTURE) | jittery, hard to hit, bad aim | 60 | 55 | 120 | 40 | 30 | 100 | 0 | 70 | 0 | 100 | - | shotgun, pistol |
| 11 | COWARD (CANON echo) | breaks early, hides, returns at full shield | 20 | 30 | 100 | 80 | 50 | 100 | 0 | 0 | 4 | 100 | - | pistol, needler |
| 12 | ZERGER (CULTURE) | charges, no cover, never retreats | 100 | 70 | 110 | 0 | 10 | 100 | 0 | 0 | 0 | 100 | CHARGE | shotgun, rocket |
| ~~13~~ | ~~SNIPER NEST~~ merged into Ranger (CULTURE) | one high spot, picks shots (camper=1, sniper pref refused today -> pistol) | 25 | 10 | 70 | 55 | 20 | 100 | 0 | 0 | 2 | 100 | - | pistol, plasma rifle |
| 14 | OBJECTIVE HOG (CULTURE) | tunnel vision on ball, flag, hill (phase 2; until then a plain hunter) | 55 | 40 | 100 | 35 | 30 | 100 | 0 | 0 | 0 | 100 | OBJECTIVE | pistol |
| 15 | CLOWN (CULTURE) | oblivious and arrogant: "Sure he is winning. Sees nothing, taunts everything." | 25 | 100 | 135 | 30 | 40 | 100 | 5 | 0 | 0 | 250 | RECKLESS | none |

Scholar dropped ELITE, GRUNT, SPARTAN (names repeat the existing seven or the default bot). Overlap check from numbers: Bravo (aggr 80, ret 30) is the nearest rusher but still retreats and strafes; ZERGER differs by ret 0 + CHARGE. Echo already kites. COWARD is new (ret 80 + hold). Ranger is a camper with high ret 60; SNIPER NEST is the same shape with worse accuracy 70 (better, 0.7x aim error) and a 10 wu leash: if Parity/Scholar want one camper only, merge it into Ranger.

## RAM / VRAM / audio

- Rows: 14 x 18 B = 252 B rodata (15 x 18 = 270 B before the merge) (was 84): +168 B in the ELF, 0 resident heap.
- Per bot (mp_bot_t, +32 B: `tb_pos[3]` 12, `tb_tick` 4, `cool_tick` 4, `hold_until` 4, `hop_tick` 4, `blind_until` 4 would be 32; `tb_n`, `tb_phase` 2 B fit in the padding): 216 -> about 248 B, x 7 bots = +224 B BSS.
- `mp_bot_out_t` +2 flags (`crouch`, `hop`) = still 32 B (pads into the existing 4 B flag word? 4 flags + 2 = 6 B -> 32 B stays 32 on 4-byte align: 24 + 6 = 30 -> 32).
- `mp_bot_self_t` +1 B `carry` (padding).
- Option B only: +56 B BSS for 7 bots.
- Total about +410 B (A) / +470 B (B). VRAM 0, AICA 0 (no voice; Scholar: MP bots stay silent). Per-frame cost: one extra branch per bot, no print. The out->crouch edge writes one byte of `dcrouch` per toggle.
- Gate on a hardware boot: HEAP after load, before/after (it is far under 1 KB).

## Files (after Senior frees them)

src/mp_bot.h (row, fields, `mp_bot_killed`, `mp_bot_speed_pct`, teabag/charge/hold/blind logic), src/level.c (mp_level_bot_act: apply `o->crouch` to dcrouch, speed pct; mp_level_died: call `mp_bot_killed`; `self.carry`), tests/mp_bot_test.c (+ row size and neutral-persona regression), new tests/mp_bot_quirk_test.c. docs: tracker row F-MP-BOT-QUIRKS; MP_BOT_PERSONALITIES.md gets the 8 rows after Lead's yes.

## Test plan (host, deterministic seeds, N ticks, no level.c)

Synthetic world: 2 bodies, flat nav, a stub los. Bot 0 kills (the test calls `mp_bot_killed`), then:
1. sizeof(mp_bot_persona_t) == 18, 14 rows, row 13 exists, 14 does not, MP_PERSONA_NONE has no row; mp_bot_t size printed (<= 256).
2. TEABAGGER, enemy absent: crouch toggles per kill in [3,5] pairs, all within 60 ticks, none after cooldown inside 600 ticks, second kill at +700 ticks starts again.
3. TEABAGGER, enemy sensed (target set) from the first tick: 0 toggles. With `self.carry = 1`: 0. In RETREAT: 0. NONE persona and the 7 old personas: 0 over 3,000 ticks.
4. CLOWN, same three cases: toggles 3..5 each time (threat sensed N times -> N sequences, but never closer than the 600 tick cooldown); beyond 4 wu of the corpse: 0.
5. JUMPER: strafe flips per 1,000 ticks in ENGAGE >= 2.5x NORMAL persona; hop events (B) rate within the row's 70 %.
6. ZERGER at health 0.1 shield 0: state never RETREAT, distance to target falls to < 1.5 wu; TEABAGGER at same health retreats. COWARD retreats at 79 %-health with shield 0, stays in RETREAT >= 60 ticks after shield >= resume, then returns.
7. WALKER: `mp_bot_speed_pct` 55 in ROAM, 100 in ENGAGE; CLOWN: react/notice delay >= 2.4x the NORMAL persona on the same skill; skill ladder unchanged (EASY reacts slower than LEGENDARY clown).
8. No printf in mp_bot.h (grep test).
9. Total sim: all 7 bots at once (mixed personas, 3,000 ticks, several kills): no crash, per-bot counters stay in band, the sum of teabag toggles matches the per-bot rule, mp_bot_t size <= 256 B.

## Parity / OpenCE notes

OpenCE has no bots and no teabag; the crouch uses the same defensive-crouch state OpenCE actors use (actor_moving.c:3161-3170, already ported as J2a). Everything here is a flavour HYPOTHESIS; the chat/voice stays off.
