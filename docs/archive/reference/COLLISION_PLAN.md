# Collision plan (meeting ruling by the Lead for the user, 2026-10-31; owners in brackets)

Target: the WHOLE collision budget (T&R 19 ms avg, a50 steps 0.86 ms, probes ~1 ms each), not only the player step. Player collision stays EXACT (hit-identical by replay). Departures only for AI / far work, each behind a flag with a divergence report and her say-so on the default.
Facts: probes 2 % of calls = 27 % of time; free steps 79-82 % (a50 control/hangar/muster), 43 % exterior; SH4ZAM dot has FIPR off, no cheap math win; a50_exterior world BSP is RAW f32 (decode ~free), a30_a packed (8 ns/vertex).

PHASE 0 measure (b18, console, one boot): far-step share (steps by actors out of PVS / > 20 wu), probes per frame + ms, free-step share per BSP, console vertex-decode row (done), probe reach divergence in the replay. [tnr counters in the Mover tab; junior harness]
PHASE 1 exact (no behaviour change): leaf AABB reject [tnr]; temporal reuse A3 for the PLAYER only, 16 B [tnr]; vertex cache DROPPED: if the decode row shows > 10 % of a player move, bake vmode 1 (raw f32, +1.5-8.6 KB per map) on the packed maps instead [junior bake]; prefetch only if console misses show [later]; replay identity harness [tnr].
PHASE 2 AI departures, flagged: I2 probe = 2-3 sweeps [junior code, senior AI side]: ON by default only if reach divergence <= 2 % on a50 x4 + a30_a legs and 0 % on stair legs; COMPARE-tab toggle to flip and judge; I3 far-actor kinematic walk [senior rules, scholar cites]: out of the PVS, beyond 20 wu, no external forces, own speed, never through a closed device, never with a script order, exact handback (coll_ground + slide, re-path if penetrating); counter first.
PHASE 3 props: boxes where a tag fits within 0.05 wu and keeps its material; survey of every a50/a30 objcoll tag first [tnr]; crates not box-like, rocks no; boulders need her say-so; lifepod done.
LAST: I5 baked walk raster (6-60 KB/BSP) only if phases 1-3 miss; I4 per-actor feature cache only where RAM shows >= 2 MB free after load.
REJECTED: 3-capsule hit volumes (headshots/regions are 1:1; capsules only as a broad phase), FIPR/FTRV tricks, expanded hull, heading buckets, fixed point, OCRAM, decoded-surface cache.
Expected: exact phase ~1.5-2x on the player; I2 + I3 on AI ~3-5x on the AI share (T&R 19 ms -> ~5 ms); 10x only with I5 or a high far-actor share.
