# F90 note: a10b RAM tight and AICA refusals (junior, proposal only, 2026-10-31)

Source: newest serial log (v0.5.0b11, a10b gameplay loads). Nothing built, no src edit.

## Evidence (a10b gameplay load)

- Free RAM after load: 921 KB at the vehicle sound step; HEAP after load 1081 KB free, largest block 824 KB.
- AICA refuses: ambl5 31 KB, ambl6 31 KB, ambd0 30 KB, vehl0 33 KB, vehl1 3 KB (about 128 KB). Sound resident 1279614 of 1769472 B.
- Biggest RAM steps in the load (free before -> after):
  - characters\crewman: about 957 KB
  - characters\elite: about 852 KB
  - characters\cyborg\cyborg (player body): about 797 KB even after MODEL SLIM (246 -> 36 KB, 204 KB freed)
  - weapons\plasma rifle: about 453 KB, weapons\plasma pistol: about 410 KB, grunt: about 453 KB, marine: about 15 KB + anim
  - level geometry 3.9 MB BSP, collision 485 KB, placements 940 KB (mover step)
- The a10b BSP arena says 311 KB reserved beyond this BSP (unused).

## Cheap candidates (unverified, each needs Scholar OpenCE check on whether a10b spawns it)

1. Weapon models for weapons no a10b actor or pickup uses (plasma rifle, plasma pistol world models: about 860 KB). Defer-load only when the scenario places them. Gameplay-safe only if no actor drops one.
2. Elite and grunt models and anims (about 1.3 MB) if the a10b encounter list has none at this checkpoint; load per encounter instead. Needs scenario trace.
3. Crewman at the lowest model tier (957 KB, largest single NPC step). Look at MODEL SLIM for NPCs: today only the player arms/body are slimmed.
4. Release the 311 KB BSP arena reserve once the BSP is loaded if nothing else uses it.
5. AICA: the 5 refused blocks are ambience and vehicle loops (about 128 KB). Free it by dropping cinematic-only or a10a-only SFX from the a10b set, or by shrinking the footsteps block (175 KB, 39 sounds) for surfaces a10b does not have. Keeps arms, body, scene Chief untouched.

Priority order for the lead: 4 (free), 5 (audio only), 3, then 1/2 behind the scenario trace.

## Scholar's OpenCE verdict (a10 scenario: encounters, squad actor type, actor palette, weapon)

a10b places: crossfire (crewman security pistol, engineer), crossfire_anti (elite plasma rifle, grunt plasma pistol), shoot_anti (grunts), shoot (crewman), bridge (crewman command x12, pilot x2), cafeteria (marines AR), cafeteria_anti (elite plasma rifle squads, grunt plasma pistol squads), fetch and bridge_kill (marines). Placed weapons: assault rifle x3.

- Candidates 1 and 2 are OUT: elites, grunts, plasma rifle and plasma pistol are live in a10b, actors drop their weapon on death, and the BSP switch can bring the player back to an encounter; a mid-fight lazy-load hitch is worse than the RAM.
- Candidate 3 (crewman lowest tier) is OK as a look cut if hit regions and markers stay (head marker for sound_impulse_start "head", scripted_sound_new); four crewman variants share the model, so one tier change covers all.
- Candidates 4 (unused BSP reserve) and 5 (AICA ambience) are fine by OpenCE, but sounds that x20 / bridge scene scripts start in a10b (sound_impulse_start) must stay resident.

Remaining order: 4, 5, 3.

## Not touched

src/level.c is owned by senior (F89/F91). Nothing here edits it.
