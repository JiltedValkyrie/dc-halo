# F98 boot check: scripts that now wait for squads to arrive

Since F98, a script that waits for a squad to reach a place waits until those soldiers are really there, as in Halo PC. Before, it moved on at once.
If a squad gets stuck on the way, the script now waits as well: that is the one thing to watch for on the next boot.

Places to check (count = waits in that script), most important first:

| Map | Script | Waits | What to look for |
|---|---|---|---|
| a10 (Pillar of Autumn) | mission_containment_1 | 3 | security reach the door before their line; the next room opens |
| a10 | mission_stairs | 8 | crew / marines arrive, the stairs fight goes on |
| a10 | tutorial_first_contact | 3 | the first-contact scene moves on once the crew is in place |
| a10 | mission_crossfire | 1 | the crossfire wave starts |
| a10 | mission_cafeteria | 1 | the cafeteria door / wave goes on |
| a10 | mission_cryo_explosion | 1 | unchanged (was already exact) |
| a50 (Truth and Reconciliation) | mission_area5, mission_gravity_room, ini_area4_grunts_m | 1 each | the area 4 / 5 waves and the gravity room go on |
| b40 (Assault on the Control Room) | ini_ext_c_ghosts | 3 | the Ghosts of exterior C start |
| c40 (Two Betrayals) | e2_a | 1 | encounter e2_a goes on |
| d20 (Keyes) | enc3_8, enc6_3 | 1 each | those two fights go on |
| d40 (The Maw) | enc5_1_manager | 4 | the section 5 fight goes on |

a30, b30, c10 and c20 have no such waits. c20 and d40 also have 10 waits each on things that are not squads: those still move on at once, as before.

A stall shows as: the fight is over or the squad has arrived, but nothing happens next (no line, no door, no next wave) for more than a few seconds.
Report the map, where you stood, and the serial file.
