# Boot checklist: open needs-boot issues #282-#313

Written by Parity, 2026-11-13, from the open `needs-boot` issues. One line per issue: map, what to look at, preset, pass condition. Grouped by map so one boot covers many. "As shipped" = the preset the build starts with. Issues with no map yet are marked, and Lead asks her which map.

## Launcher and build (no game boot, fresh-clone check)

- #309 | launcher campaign bake | Build a fresh setup past P0 BSP | as shipped | nine maps pass P0 with no `ModuleNotFoundError: pymeshlab`
- #310 | launcher Build, existing maps | Build log: chunk-vis step | as shipped | the six existing .vis files are reused, no ray rebake
- #313 | launcher Build, fresh clone | Build through the multiplayer / directory step | as shipped | no manual `git fetch` of the OpenCE pin; step completes

## Menu and settings (any map, title and pause)

- #282 | any map, VIDEO > OBJECTS | LIGHTS row on BALANCED+ | BALANCED+ | LIGHTS reads MAX on the BALANCED+ row
- #283 | any map, first start of the new build | old settings file from an earlier build | as shipped | old values ignored, new defaults shown
- #291 | any map, right stick on foot | pitch vs yaw turn rate at default | as shipped | pitch and yaw rates match the OpenCE default, or the gap is named
- #292 | any map, combat | reload press with the flashlight bound to the same button | as shipped | a tap reloads on every try; it no longer toggles the light instead
- #295 | any map, flashlight | new save, beam look | as shipped | SPOT C is the default beam
- #303 | any map, DEBUG > RENDER | sh4der rows listed | as shipped | every new row starts OFF; release picture unchanged
- #305 | pause menu, any map | OBJECTIVE text | as shipped | text wraps inside the left panel; nothing past the edge
- #301 | PARITYTEST image, serial log | log size after the gate-rows cut | as shipped | about 1.4 MB (was 4.83 MB); LOADRAM, HEAP after load, VRAM LEDGER lines still present

## Any map (campaign)

- #284 | any map with a Warthog (campaign; check MP too) | exit the Warthog | as shipped | she gets out on foot and can move
- #294 | any cutscene | Lights setting while a cutscene plays | as shipped | cutscene uses SIMPLE lights; gameplay keeps the menu value
- #293 | any multi-room map (she has not named one) | flashlight cone after several room changes | as shipped | cone comes back after room changes; no whole-room light
- #300 | any map with two BSP chunks | flashlight on, cross a chunk change | as shipped | flashlight stays on after the change
- #298 | any map with a Banshee; compare d40 intro | Banshee wing-tip contrails | as shipped | contrails on the Banshee outside the d40 intro
- #297 | Banshee start of a map (map not named in report; Lead to ask her) | shoot a Banshee down | as shipped | the wreck breaks up or falls; it does not fly off

## a30 (start)

- #296 | a30 start, and every map except a10 | sky dome from the start view | as shipped | the dome no longer warps over large triangles; the floor / ocean band is present
- #302 | a30 start | grass tuft ring | as shipped | ring out to 8 wu with the new tuft texture (later build; not in this pair)

## c40

- #285 | c40, the driveable Banshee pair (side by side) | board and look at the hull | as shipped | neither hull sits in the floor
- #286 | c40, fly a Banshee through a zone change | Banshee after the zone change | as shipped | Banshee stays; it does not fade out after about 1 s
- #288 | c40 mid-covenant cutscene | Flood Keyes and Chief in the cutscene | as shipped | Flood Keyes is drawn; the wide-shot Chief does not pop out; the close-up Chief reaches a visible Keyes

## d20

- #289 | d20 hangar, load | load d20_hangar | as shipped | level loads; no `COULD NOT LOAD LEVEL` line; no `LOAD SHORT` in the serial log
- #287 | d20 Flood cave, debug overlay on | Tris and CPU at the Flood cave | as shipped | record Tris and CPU; pass needs Tris under the 6,000 on-screen budget (open RnR item, not yet a fix)
- #304 | d20, just after the first two Elites | frame cost with off-screen models | as shipped | record CPU ms before and after the drop; choice of fix comes from these numbers

## Pass for the whole list

Each line above passes on its own pass condition. A line marked "record" is a measurement: the numbers go in the issue, and Lead decides.
