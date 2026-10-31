# F62 Truth & Reconciliation collision cost: host profile and ranked exact proposals (junior, 2026-10-31)

Host x86-64 only, no behaviour change, src/ untouched. Map note: Truth & Reconciliation is **a50** (a50_control / exterior / hangar / muster); c10 is 343 Guilty Spark, so the BSPs used are a50's.

## Method

`tests/ai_walk_test.c` is the existing harness that runs the REAL gameplay.c + ai.c + collision.c + actor_mover.c + bipmove.c over a BSP's real ai.bin encounters and firing-position legs (96 actors a map). I linked it with `-Wl,--wrap` counters (scratch copy, `wrap.c` in my scratch folder) around coll_trace / coll_ground / coll_point_leaf / amove_step / amove_probe_reach, timed with QueryPerformanceCounter, caller found from the return address. All four a50 BSPs, `AI_MOVER=bip` (the shipping mover). It does NOT contain level.c's projectiles, grenades, hitscan, vehicles, devices or the render-side callers, so those callers are NOT in these numbers. gprof gave no samples on this toolchain, so there is no line-level split inside bipmove.

## Result (4 a50 BSPs summed, host)

| entry point | caller | calls | total | per call |
|---|---|---|---|---|
| amove_step (the walk, every tick per moving actor) | w_move_slot | 287,136 | 619 ms (51 %) | 2.2 us |
| amove_probe_reach (steering probe, up to 72 mover calls) | ai_body_actor_cb | 8,662 | 326 ms (27 %) | 37.6 us |
| coll_ground | floor_pos (harness helper) | 94,219 | 159 ms (13 %) | 1.7 us |
| coll_trace | w_trace (shots / sight) | 180,022 | 63 ms (5 %) | 0.35 us |
| coll_trace | harness main, ai_trace_cb | 26,963 | 14 ms | 0.5 us |
| coll_point_leaf | floor_pos, cluster_of | 693,923 | 31 ms (3 %) | 0.05 us |

Probes are 3 % of the mover calls but 35 % of the mover time (a probe costs about 17 steps). The walk step is OpenCE's collision_move_pill every tick (bipeds.c:3546-3551, no OpenCE-equivalent sleep for a living biped), so it cannot be skipped exactly.

## Repeat rates (is a cache exact and useful?)

A cache is exact only for identical arguments in an unchanged world (BSP + props + door poses). Measured in the harness, consecutive identical calls of the same entry point:

| entry | calls | back-to-back identical | seen earlier in the run (inflated: the harness replays each leg for several unit types) |
|---|---|---|---|
| coll_trace | 207k | 25 % | 66 % |
| amove_probe_reach | 8.7k | 15 % (8-19 % by BSP) | 50-70 % |
| coll_ground | 94k | 0 % | 95 % (harness replay) |

## Ranked proposals (all exact, none landed)

1. **Measure first (cost 0 ms, the missing evidence).** PHYSDIAG (src/phys_split.h, level.c, VERBOSE) already splits the phase into plyr / dev / veh / settle / walk / move / probe / corpse / trace / sight per frame; no T&R PHYSDIAG row exists in any log I have (b11 has no a50 gameplay). One boot of a50 with VERBOSE tells which bucket owns the 36 ms. Every number below is host-share, not console ms.
2. **Probe memo, exact (est. 2-5 % of collision time, about 1-2 ms of 36 if probes are 27-35 % as in the harness).** Key: (variant tag, kind, 3 position floats, 2 delta floats, flags) plus a world epoch (a counter bumped when a door/device pose changes, and any prop add). Return the stored reach and blocked result. Hits only on back-to-back identical probes (idle or stuck units re-probing); exact by determinism, proven by replay on the 4 a50 BSPs (old vs memo, bit-compare reach, pos, return). RAM: 1 entry per actor slot (32 x ~40 B = 1.3 KB).
3. **coll_trace last-result cache per caller (est. under 1.5 % of collision, under 0.5 ms).** 25 % back-to-back repeats of the same segment, but traces are only 5 % of the harness time. Same exactness argument; same epoch key. Low value alone; worth doing only together with 2 because the epoch machinery is shared.
4. **No further exact win found in amove_step / coll_ground:** zero consecutive repeats for coll_ground, and the step's state changes every call. The only big lever left is changing how often units walk or probe (AMOVE_PROBE_MAX_WORK 72, GP_MOVE_GROUPS, probe count per pick): behaviour changes that need her ruling, not exact.

## What I could not determine

- Console ms: the host ratio SH4/x86 is not measured, so the table gives shares only. A rough cut (25-40x) would put one walk step near 50-90 us and one probe near 1 ms on the console, i.e. 10 probes in a frame would cost ~10 ms, which matches the size of the problem; that is a hypothesis for PHYSDIAG to confirm.
- Share of projectiles, grenades, hitscan, vehicles and devices: not in this harness.
- Which of the 36 ms are the player (plyr bucket) versus actors: needs the PHYSDIAG row.
