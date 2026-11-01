# Collision speed-up ideas (Lead, 2026-10-31, for tnr and senior to ARGUE; numbers are estimates until a replay proves them)

Facts: cost is per step/probe = surface-block decode (60-400 bit-unpacked vertex decodes/step) + plane/edge/polygon arithmetic. a50 step 0.86 ms; a30_a 0.25 ms; lifepod move 3-5.6 ms. SH-4: FIPR (4-D dot) ~1 issue, FTRV (4x4 matrix x vec4) ~4 cycles throughput, FSRRA, FSCA, pref (prefetch), 32-byte cache lines, 8 KB I$ / 16 KB D$, store queues.

## A. Math/algorithm (the big wins)
1. EDGE-PLANE POLYGONS (no vertex decode). Store each convex surface as a 4x4 matrix M of plane + inward edge planes (rows [nx ny nz -d]); point-in-polygon + plane side = ONE FTRV: v = M * [p,1]; inside iff edge rows >= 0, |row0| <= radius for a sphere. A pill/sphere vs polygon becomes: row0 = signed distance, rows 1-3 = edge distances: classify face/edge/vertex Voronoi region from the signs (then a single FIPR for the closest-edge distance). 64 B per surface (2 cache lines) vs ~10 B packed: use ONLY in the polygon cache (tnr's planned cache: 32 slots = 2 KB) so RAM stays flat. Est. 3-5x on the surface-test share.
2. EXPANDED-HULL BSP (Quake clipping hulls): at bake, Minkowski-expand the collision planes by the pill radius for each pill class (player stand/crouch, marine, elite, grunt, hunter...: ~6 classes) with bevel planes at edges/corners; a walk step becomes a LINE trace through the BSP using only plane tests (FIPR per node), no polygon, no decode, no probe sphere. Est. 5-10x on walk steps; exact for planar faces, rounded/bevelled at edges (the 'departure'); data +30-60 % per class (cap to 3 classes first, a50/a30). Highest gain, highest risk (behaviour change at corners, OpenCE collision_move_pill is a swept sphere vs polygons).
3. TEMPORAL COHERENCE: remember each actor's last support surface/plane and last leaf; test the cached plane first (one FIPR); if still valid the step/floor lookup exits early (like GJK warm start). Exact if validity is checked (distance and edge margin). Est. 2-4x on floor lookup (13 %) and walk steps on flat ground.
4. HEIGHTFIELD FLOORS for outdoor maps: per-leaf/per-cell cached floor height + normal for up-facing surfaces (n.z > 0.707) = O(1) floor under (x,y), exact where one surface covers the cell; fallback to the full test elsewhere.
5. PROBE MEMO / NAV FIELD: AI probes (5 ms each, worst 60 ms) steer whiskers; cache per (cell, heading bucket, radius class) with an object/door epoch; or precomputed 'blocked direction' bits per nav cell. Exact memo is already in the F62 plan (8-19 % repeats): extend to heading buckets only with her approval (behaviour).
6. EARLY-OUTS: swept-box prefix is in; add sphere-vs-leaf-bounds reject with the leaf AABB packed in the node (one FIPR with the expanded box centre), skip surface blocks whose bounding sphere the sweep cannot touch.
7. FIXED-POINT: node/plane tests in int16 with MAC/dmuls where the sweep is short (<= 2 wu): halves bandwidth; keep float for response.

## B. KOS/SH-4 hacks (cheap, low risk first)
1. PREFETCH: `__builtin_prefetch`/pref the child node(s) and the next surface block while testing the current one (BSP walk is pointer chasing; 32 B-aligned nodes = 1 line).
2. NODE LAYOUT: pack node = 32 B (plane 4 floats + 2 child idx + flags), van Emde Boas / BFS order so the top 3 levels sit in 2 cache lines; surface blocks 32 B aligned.
3. dcache_alloc_block / dcache_pref_range (KOS) for the decoded-polygon cache (avoid fetching a line you will overwrite).
4. OCRAM: SH7750 CCR.ORA gives 8 KB of D-cache as scratch RAM (0x7C000000, KOS does not use it): keep the polygon cache + top BSP levels there: zero cache misses on the hottest data. HIGH RISK (CCR mode, interaction with KOS dcache ops): prototype only after A1.
5. Store queue (sq) for bulk result copies (collision result structs, sweep lists): minor.
6. Compiler: -O2 stays (-fipa-pta banned); `restrict`, `__attribute__((hot))`, hot/cold split, inline the plane test, `shz_vec4_dot`/`shz_mat4x4_mult_vec4` instead of scalar; check asm for FIPR/FTRV emission (junior's hour task).
7. Batch 4 planes per FTRV in the node walk for convex brush tests (4 distances per op).

## C. Arguments to settle (tnr vs senior)
- Is the expanded hull acceptable as a DEPARTURE (OpenCE swept pill)? or only for AI/probes and crates, never the player?
- A1 (edge-plane cache) vs a bigger decode cache: prove 3x on the real a50 replay before the edit.
- A3/A4 exactness proof: replay-identical hits on a30/a50.
- Order of work by gain/risk: A3 + B1/B2 (exact, cheap), A1 (cache), A4 (outdoor), A2 (hull, last, her approval).
- Targets: a50 step 0.86 ms -> <= 0.2 ms; lifepod move < 0.3 ms (boxes planned); player body in fights 1.2 ms -> 0.3 ms.
