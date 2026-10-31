# Chief colour calibration: capture plan (pin-up sheet)

Why: the Chief is the hero asset and must match the Xbox original in a still frame. Parity measures matched Xbox / Dreamcast stills region by region (plates, edges, undersuit, visor, black parts, boots, arms); graphics fixes the lighting first, then bakes per-region gains. The c40 opening pair is NOT a valid reference (that cutscene differs in moment, pose and camera). Base colour stays OpenCE's (0.341, 0.404, 0.145).

## How to capture

- One pair per row: an Xbox still and a Dreamcast still of the SAME moment and camera, the Chief large in frame.
- Dreamcast: Flycast at native 640x480, scaler off. A video is fine; parity pulls the frames at the listed times.
- Xbox: as lossless as the source allows. Include something neutral in frame if you can (sky, a white wall, the HUD) so capture levels can be checked.
- File name: `<map>_<scene>_t<MMSS>_<xbox|dc>.png` (for example `a30_bridge_t0010_dc.png`).
- Tell parity, once, the engine settings of the Dreamcast capture and use the same ones for every pair: OBJECT DETAIL, ARMOUR SHINE, OBJECT LIGHTING.

## The list (in priority order)

| # | Map / scene | What it is | Times | Notes |
|---|---|---|---|---|
| 1 | a30 `cutscene_bridge` | the a30 opening, 23.5 s, not skippable, Chief + rifle from tick 15 | 0:03, 0:10, 0:18 | First choice: short and fully deterministic |
| 2 | a10 x20 | the cryo scene, 2:25, Chief + Keyes + Cortana from tick 30 | 0:10, 0:40, 1:20 (whichever shows the Chief large) | a10 is frozen: stills only |
| 3 | a10 x30 | lifeboat scene, 1:23, Chief + marines | 0:10, 0:40 | |
| 4 | Gameplay, first person, standing still at the spawn | a30 start (daylight) | at spawn | Hands + weapon only, camera centred, no HUD if you can hide it |
| 5 | Gameplay, first person, standing still at the spawn | one DARK interior (c10 or b40) | at spawn | Same framing as row 4 |

Skip third-person gameplay: there is no mirror.

## After the first pair (a30 bridge)

Parity samples the regions by ID against graphics' render and reports the residual error per region (targets: plates <= 6 dE, undersuit <= 10, visor <= 8; noise floor about 3 dE) BEFORE any bake. No colour bake happens until the stills with numbers are signed off.

## Also still open (the c40 opening cutscene)

If a specific beat in the c40 opening looks wrong (candidates: about 0:46 "getting index", 1:24 "yes", 2:30 "is it true"), name the beat or tick so the animation can be compared numerically.
