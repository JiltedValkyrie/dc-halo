# Audio tiers (ruling by the Lead for the user, 2026-10-31; single source of truth)

Agents-only. Planner and runtime follow this order; change it only after a boot proves it wrong, and then via Lead.

Load/residency order (AICA, gameplay phase; cutscenes keep their own budget):
- T1 feedback and core: drivable-vehicle engines + guns (Warthog untouched), HUD warnings (shield_depleted, health_low_heart, all 5), player weapons fire/empty/reload + grenades (heavy tags capped at 2 perms), player footsteps (never culled, 1 perm), doors/devices of the current BSP, pickups, wpncharge, melee (all perms until R8 caps it to 1: pending), material responses (1 perm floor + the tag's own random pitch).
- T2 enemy involuntary clips (pain, death, scream_pain, incl. pain_falling, death_falling, death_agonizing, hurt_enemy_grenade; distinct clips only).
- T3 ambient: background bed streamed on a free dialogue stream (R3); ambient is a priority on EVERY map; big ambient is re-encoded lower (per-map ladder) before it is dropped.
- ambd detail one-shots (resident). Her ruling 2026-11-01 (F-AICA-YIELD, no silent moments): before variety on every map but a10; a10 keeps variety first, everything fits there.
- Variety (before chatter): second perms, responses first. Then T4.
- T4 chatter, refused first: marine pain/death, groupcomm, shouting, small named barks.
Never cut: HUD, involuntary, drivable engines, player footsteps. Cut order when short: S-rung fire to A (her +50 % floor), heavy-tag perms, response variety, melee perm, ambd, chatter.
Script-only ships: pinned for the BSP where they appear (a30 ships are created mid-fight, so no gain until the IO thread P1 exists); load-at-predict (R6) only after P1 lands and a boot shows no GD hitch; never a disc read mid-fight; non-Warthog vehicle loops use the lower quality rung.
R2 (+60 KB KOS reserve): not hand-spent; it raises the ceiling and the tier order spends it.
Rulings on the debate: responses floor 1 perm (Senior) + random pitch per play (Scholar's condition); HUD/doors/pickups/wpncharge are T1 (Scholar); script ships at boundaries only (Senior); R2 spent by order (Senior).

Planner rule (scholar, 2026-10-31): gameplay footsteps are 1 perm; perms > 1 count in neither floor nor yield (cutscene block only). Marine involuntary (v_* blocks of marines/crewman) are T4a yield, not floor.
