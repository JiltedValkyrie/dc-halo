# SH4ZAM b9: bipmove.c and objcoll.c (plan only, no code)

Her answer 2026-11-08 (via Lead): "we will do this for a b9 since this build (b8) is a huge commit; I want to test that specifically after b8." b8 leaves both files as they are. Tracker: F-SH4ZAM-SWEEP. Owner lane: halo-tnr (collision / perf, owns bipmove.c, objcoll.c, convert_object_collision.py); Senior writes the swaps with tnr review, Parity reviews against OpenCE.

## Why apart

Both files are the player and actor mover and the object collision: every number feeds where a foot stands, which wall stops a step, which plane a slide follows. A one-ulp change can flip a step-up, a ledge catch or a "stuck" test. b8 proves the rest of the sweep first; b9 changes only these two, so a boot regression points at them alone.

## Scope (census 2026-11-08, dc8cdfe5 lines; census/CENSUS_ALL.json)

| File | Sites | Exact (same result) | Clamp class | Approximate | NONE |
|---|---|---|---|---|---|
| bipmove.c | 105 | 86 | 6 | 5 | 8 |
| objcoll.c | 21 | 9 | 6 | 4 | 2 |

- bipmove.c already has local helpers (dot3, mag2, cross3, normalize3, plane_dist on shz). The bulk are scalar sub / copy / lerp forms ("other" 57) and dot / length / normalize.
- Approximate sites: bipmove.c 332 (profile timer, debug only), 1246 (plane-intersection det: cross + dot as shz_vec3_triple), 1693 / 1696 (move speed remap with a divide), 1825 (facing normalize: invf(sqrt)). objcoll.c 219 / 358 / 384 (3x3 transforms: ftrv / fipr if moved to shz_mat3x3_*), 244 (grid size divide).
- NONE: objcoll.c 328 (3x3 multiply: no shz_mat3x3_mult), 379 (stride-4 3x4 transpose); bipmove.c 8 sites (integer / select / compare forms, listed in the census).

## Method

1. Exact and clamp class first, one commit: same rules as b8 (scratchpad b1try.py classifier, SH-4 objdump per function; clamp class value-identical except signed zero / NaN, her order).
2. Approximate class second, one commit per site group, each with an edge test:
   - 1246 det: the parallel-plane test (det near 0) decides a three-plane corner; record det on the oracle fixtures, swap only if no sign / zero-test flips.
   - 1693 / 1696 speed remap: delta bound on the speed table (all biped kinds, mz over its range).
   - 1825 facing normalize: keep the zero guard; delta bound on facing.
   - objcoll 219 / 358 / 384: keep the scalar dot order (exact) unless a transform helper keeps it; ftrv changes bits.
   - objcoll 244 grid size: integer result; test every map's objcoll.pak grid dimensions identical.

## Proof (all offline before the image)

- Golden traces (status 2026-11-08: there are NO stored golden files; the golden is OpenCE's own compiled collision code, tests/oracle/opence_oracle.py + opence_oracle_main.c + opence_physics.inc, run live beside bipmove in tests/test_bipmove.py on a10a, a30_a/a30_b, b30a, c20_3, d40b, a50_hangar and the synthetic scenes of bipmove_fixtures.py; tests/data holds only point lists, hardblock_places / stepup_places_a10a / a10d_pile_scenery. The "record at dc8cdfe5" step is therefore the lane table's --out): tests/bipmove_oracle.c + bipmove_fixtures.py / mover_fixture.py: record the fixture outputs at dc8cdfe5 (positions, contact planes, grounded flag), rerun after each step; exact class = identical, approximate = bound stated per fixture.
- Host tests: test_bipmove, test_actor_mover, test_ai_walk (ai_walk_maps.py), test_box_collision, test_collision, test_collision_features, test_object_collision, test_object_collision_level, test_door_collision, door_open_walk_test, test_portal_door, test_machine_collision, test_prop_walks, test_story_walk, test_campaign_gate_walk, test_stuck_hunt, test_mp_human_mover, test_mp_bot_stuck, test_outpost_lanes, test_fall_damage, test_hitch_collision_rows, test_a30_mover_priority.
- Lane walk probes: `python tests/lane_walk_table.py --out before.json` on the tree before a batch, then `python tests/lane_walk_table.py --compare before.json` after it (or `--src <other tree>` to build the other tree's bipmove / objcoll / collision / actor_mover / devices against the same baked assets). The real mover walks nine lateral offsets through each lane (door panels posed open, not-automatic scenery kept out) and the table prints P / B per offset and, for the fall spots, STANDS / FALL; the compare prints `identical`, `positions differ (max N mm)` or `PASS/BLOCK FLIP`, and exits 1 on a flip. Lanes: the a10 Jeffries tube hatch (bsp5_door, #121) plus the 15 `door jeff tube` machines of a10, the #16 door list (c10 1446/113, d20 220/112 and 835/48, d40 125/148, 129/16, 130/150, 136/133) and the three #16 fall spots (d20_hangar -12.5,-79.0; a50_exterior 0.5,-40.5 and -29.5,-8.0). Exact class = every lane identical (positions within 1 mm); approximate class = no flip and the printed max delta. The table runs in about 4 s, hidden (tests/test_lane_walk.py holds it; LANE_WALK_BASELINE adds the flip check).
- a10 F78 / F82 display lock: not touched by these files; run test_a10_bridge_isolation anyway (shared mover).
- Cost: text size per file (kos-cc), RAM / VRAM / AICA 0 expected.

## Boot (her, b9 PARITYTEST)

a10 hatch walk-through, c10 / d20 / d40 doors from the list, a step-up stair and a ledge on a30, a vehicle exit (actor_mover hand-off), one Flood and one Elite chase (AI walk), the d20 fall spots. Serial: STUCK rows 0, no new HITCH collision rows.

## Batch 1 done (Senior, CODED 2026-11-08; v2 after Parity's send-back, Parity PASS, committed 5323cbea)

Scanner hits only (83 in 10 files, bipmove.c 23, objcoll.c 11): all EXACT except seat_view.h shz_fmodf (approximate, edge test). objcoll.c code identical on SH-4; bipmove.c scheduling only plus one folded compare (GIMPLE identical in compares and FMAs). Lane walk table 29 lanes identical before / after. Detail: tracker row F-SH4ZAM-SWEEP (Senior b9). The census-only approximate sites above (1246 det, 1693 / 1696 speed remap, objcoll 219 / 358 / 384 / 244) are not scanner hits: untouched.
v2 added the forms the scanner misses (dot6f / vec2_dot / vec2_cross, vector add / sub / scale); 2 plane lines `n * s + 1` kept by hand (the shz form drops the fmac). test_bipmove oracle 28 OK base and v2.
