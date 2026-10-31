# E: ladder fall-through — NOT APPLICABLE, see lift/elevator census instead

Her answer (2026-10-29, routed through the lead): "Ladder? The lifts? All of them." The fall-through
is through LIFT/ELEVATOR MACHINES (moving platforms) on every map, not ladders. This note's analysis
below (bipmove.c climbable-neighbour mechanism) does not apply to the real bug. See the new lift/elevator
collider census (queued after the AI weapon rate-of-fire census) for the real investigation.

Kept for the record only, in case ladder climbing itself is reported again separately:

Ruled out: the same-day BSP winding fix (commit 84bc379, `convert_bsp.py` `wind_bsp`/`orient_groups`)
only reorders render-mesh triangle winding for back-face culling. `tools/assets/collision_features.py`
builds the climb/neighbour tables (`m.climb`, `rings_of`) straight from the raw source BSP's own
`surf`/`edge` arrays, with no dependency on `wind_bsp`'s output. Not the cause.

Real candidate, generic engine code (shared by every map with a ladder, so it alone does not explain
why only five maps are named — the differentiator would have to be in those maps' specific ladder
geometry):

- `src/bipmove.c:1639-1723`, the "stick to a climbable neighbour of the support surface" mechanism.
  It only runs when `collision_count == 0` this tick AND the biped had a support surface last tick.
  If the pill's normal sweep (`bipmove_move_pill`) finds zero collisions in one tick — fast movement,
  or thin/steep rung geometry, tunnelling past the surface in a single step — this whole path is
  skipped and gravity integrates unopposed: a genuine fall-through.
- Even when it does run, the neighbour search is pruned to a 2×width radius
  (`bipmove.c:1655`, `w2 = (width*2)^2`). A ladder edge farther than ~2 biped-widths from the
  player's projected support point is invisible to the search.

Next step once she names the mission: decode that map's baked `.dcm` climb table (surface width /
rung edge spacing) and check it against the 2×width radius above; or, if reproducible, host-drive
`bipmove_actor_step` along the real ladder geometry to catch the one-tick tunnel directly.
