# d20 object + triangle count (junior, measure only, issues #304 #287 #288)
Source: assets_build/d20 placements.json + models.json (full-LOD tri per model tag, in_campaign, not disabled/hidden). Script: scratchpad d20_count.py (read-only).
| BSP | obj | tris |
|---|---|---|
| d20_exterior | 606 | 150095 (plant_yellowbig 42680, plant_yellowsmall 30360, rock_shardsmall 23074, c_field_generator 12048) |
| d20_hangar | 190 | 32224 |
| d20_muster | 236 | 32061 |
| d20_start | 95 | 12037 |
| d20_start+control | 64 | 11420 (flood_captain 4115) |
| hangar+control | 27 | 4215 |
| muster+hangar | 19 | 2209 |
| control | 10 | 128 |
| start+hangar+control | 8 | 196 |
| TOTAL | 1255 | 244585 |
Not measured: true on-screen split (no camera/vis run). Drop-spot BSP assumed, not checked.
