# How humans play CE Slayer -> bot personality table (Scholar, 2026-11-03; hardware note 5, P1). DATA ONLY, no code.

Source: Xbox CE Slayer play (Blood Gulch, Hang 'Em High), MLG-era habits, OpenCE weapon numbers (pistol 3-shot headshot, shotgun 1-shot close, rockets splash, sniper 1 head / 2 body), our skill ladder as coded in mp_bot.h (Lead accepted 11-03): react_ticks EASY 24 / NORMAL 15 / HEROIC 10 / LEGENDARY 7 (0.80 / 0.50 / 0.33 / 0.23 s), aim_error 0.140 / 0.080 / 0.050 / 0.035 rad, fov 60 / 70 / 80 / 90 deg, retreat_at 0.50 / 0.40 / 0.30 / 0.25 (resume 0.80 / 0.65 / 0.55 / 0.50). Personality = a multiplier on the skill row, never a new skill: skill stays the difficulty, personality is the flavour. Bots never pick up the sniper (mp_bot_gun.h zoom refusal): sniper rows below are "wants it, walks there, leaves it" until that changes.

## What humans do (the model)

1. **Routes.** Spawn -> nearest power weapon -> known fight lane. BG: base roof (sniper) -> hill / cave -> centre rock (rockets). HEH: tombstones -> pit (rockets) -> high ramp. Midship: base rail -> top mid (sword slot) -> street. Humans path by landmark, not shortest line; they take cover edges (rock, wall) and avoid open middles unless in a vehicle.
2. **Weapon priority (CE Slayer, open map):** rockets > sniper > shotgun (indoor / base) > pistol > plasma rifle > AR > needler > plasma pistol. Pistol is king at range: a human drops the AR for a pistol every time. Indoors (HEH bunkers, Midship bases): shotgun > pistol.
3. **Engage range:** pistol 15-40 wu, shotgun under 5, rockets 8-25 (splash self-harm under 5), AR / plasma rifle 5-15. Humans close or open range to their gun; a bot with the wrong gun for the range should retreat or swap, not stand.
4. **Camping.** Snipers hold the base roof / tombstone high ground and move only when shot. Shotgun players hold doorways and corners. "Camper" = low roam, stays within 10 wu of a chosen spot, re-peeks.
5. **Retreat.** Shield down (shield 0, health < 70 %): break line of sight, wait 5-8 s (OpenCE shield recharge delay ~ 5 s then 2-3 s to full), come back. Aggressive players retreat only at health < 30 %. Nobody retreats with a shotgun at 3 wu.
6. **Grenades.** Frag on retreat corners and at spawn pads; plasma stick at vehicles and at close runners; grenade first when the target is behind cover or in a group (2+). Humans throw before they see the enemy if they heard him (motion tracker dot). One grenade per fight, not a stream.
7. **Power weapon timing.** Humans count: rockets 90 s, sniper 120 s, over shield 60 s, camo 180 s (BG rows, MP_PICKUPS_CE.md). Leaders go back to the pad 10 s before it returns.
8. **Vehicles (BG).** Warthog = two humans (driver + gunner) or a solo driver splattering; Ghost = solo boost-splatter; Scorpion = slow king, everyone else tries sticking it. Bots: foot only for now; when driving comes, Ghost first (one seat, no gunner).
9. **Team play.** Team Slayer: stay 2 together, call the sniper spawn, do not chase into the enemy base. Leader goes first, follower covers.

## Personality table (DATA)

Fields: aggression (0-1: chase vs hold), roam_radius (wu from spawn / chosen spot, 0 = camper), weapon_pref (ordered list, first = will walk to it), accuracy_mul (times the skill aim_error: < 1 = better, > 1 = worse), retreat_hp (health % at which the bot breaks off; shields count first: 0 = never), grenade_rate (0-1 chance to open a fight with a nade), power_timer (1 = returns to the power pad on time), stick_together (Team Slayer: 1 = follows a mate). Names match MP_BOT_NAMES.md rows; chat voice names match MP_BOT_CHAT.md.

| # | name | chat voice | aggression | roam_radius | weapon_pref | accuracy_mul | retreat_hp | grenade_rate | power_timer | stick_together | one line |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | Zealot | takesTooSeriously | 0.9 | 60 | rockets, shotgun, pistol, plasma rifle | 0.9 | 20 | 0.3 | 1 | 0 | hunts, close range, dies proud |
| 2 | Ultra | theNaturalLeader | 0.6 | 40 | pistol, rockets, plasma rifle, AR | 0.8 | 50 | 0.4 | 1 | 1 (leads) | mid range, calm, the best shot |
| 3 | Ranger | theQuietType | 0.4 | 20 | sniper*, pistol, plasma rifle | 0.85 | 60 | 0.2 | 1 | 0 | high ground camper, long range |
| 4 | Bravo | theLoudOne | 0.8 | 50 | shotgun, AR, frag | 1.2 | 30 | 0.7 | 0 | 1 | charges, sprays, throws everything |
| 5 | Echo | theFlirtyGirlSpartan | 0.5 | 35 | pistol, needler, plasma pistol | 1.0 | 50 | 0.5 | 0 | 1 | needler + plasma pistol combos, kites |
| 6 | Kilo | takesTooUnseriously | 0.3 | 70 | whatever is nearest, plasma pistol | 1.3 | 70 | 0.6 | 0 | 0 | wanders the whole map, dies a lot, laughs |
| 7 | Tango | theJokester | 0.7 | 45 | rockets, shotgun, plasma grenade | 1.1 | 40 | 0.8 | 1 | 0 | splash and sticks, trash talk |

*sniper: pref kept for when the zoom refusal lifts; today Ranger falls to pistol.

Skill scaling: roam_radius and aggression unchanged by skill; accuracy_mul times the skill aim_error; retreat_hp replaces the skill retreat_at only when it is higher than the skill's (a camper on LEGENDARY still runs at 60 %, a Zealot on EASY still holds to 20 %). Team Slayer: Red gets odd rows, Blue even (MP_BOT_NAMES.md); Ultra leads, Bravo and Echo follow the nearest mate (stick_together 1).

## Why 7 distinct shapes

Camper (Ranger), hunter (Zealot), leader (Ultra), rusher (Bravo), kiter (Echo), wanderer (Kilo), grenadier (Tango). maintainers asked "unique personalities": these are seven different problems for the player, each readable from how the bot moves in 5 s. Rejected: a "sniper only" bot (bots cannot snipe yet), a "vehicle" bot (no driving yet; add when Senior lands Ghost driving: Kilo takes the Ghost, Bravo the hog gun).
