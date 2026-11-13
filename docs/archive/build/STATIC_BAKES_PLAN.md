# Locked static bakes

2026-11-12. User directive. Steps 1-3 and 5 CODED (Senior); step 4 lands with the commit. Issue [#310](https://github.com/JiltedValkyrie/dc-halo/issues/310). Tracker: [F-STATIC-BAKES](../../plans/FEATURE_GAPS.md).

## Rule going forward

Existing maps already baked. Preserve finished static results; normal launcher builds restore/reuse them. No repeated ray bake because user pressed Build, switched branches, removed actors, or changed unrelated assets. New maps get developer bake once, then same lock.

First implementation: chunk visibility (`bsp/<name>.vis`). Static render chunks themselves also reusable when converter inputs match; separate their dependency record from actors, textures and campaign content. Do not make this change rebuild every other asset system.

No runtime/look/gameplay change. Incremental RAM **0 KB**, VRAM **0 KB**, AICA **0 KB**, disc **0 KB** when existing sidecars staged unchanged. Current six sidecars: **1,145,356 bytes** host storage before manifest/archive overhead. No measured time-saving claim yet; target = **0 ray-bake invocations** for unchanged existing maps. KOS/SH4ZAM: N/A, host orchestration only; existing renderer/math paths untouched.

## Confirmed current behavior

- `tools/assets/build_map.py`: `steps()` schedules `chunk-vis`; `build()` invokes exporter without reuse guard. Campaign P4 serializes this expensive step across maps.
- `tools/assets/export_chunk_vis.py`: `main()` calls `load_bsp()` then `bake_bsp()` again for eligible BSPs. No content-key lookup. Reads `.dcb` chunks, positions, triangles, bounds, material opacity, outdoor classification. Actors/placements, `.dcc`, audio and scripts are not inputs today.
- Exporter candidates: `a50_exterior`, `d20_exterior`, `d40g`, `a30_b`, `b40_b`, `c40_c`. Current files present; presence alone does not prove provenance or compatibility.
- `src/level.c:chunk_vis_validated()` enables first five only. **`c40_c` stays disabled**: existing validation found visible geometry culled. a10 stays outside this optimization; F78/F82 displays stay locked.
- `src/chunkvis.h` / `src/chunkvis.c`: DCVS v1, 40-byte header; runtime checks chunk count, not full geometry identity. Same chunk count is not enough to authorize reuse. No cell/data draws everything.
- Existing `tools/verify_build_inputs.py` generator records are not a static visibility artifact manifest. Integrate verification; do not relabel unrelated bake steps as current.

OpenCE source trace via `OPENCE_SOURCE`: `structures/structure_visibility.c`, `structure_visibility_compute()` -> `structure_visibility_find_clusters()` -> `structure_visibility_traverse_cluster()` (cluster/PVS/portal traversal). Chunk-ray sidecar already a Dreamcast performance adaptation. This plan reuses identical existing bytes; adds no gameplay departure and changes no eligibility/fallback rule.

## Lock record and artifact store

One versioned manifest covers current campaign/MP catalog. Record every BSP as `artifact`, `intentional-none`, or `rejected`; an omitted table is not automatically missing work. New maps need their own entries, never invalidate old entries.

Each artifact record holds map/BSP ID, source-map digest, geometry-profile ID, semantic input digest, ordered chunk count, DCVS format, pinned bake recipe/version, `.vis` SHA-256 and byte length, producer revision, validation evidence, runtime eligibility. Source-map digest and producer revision provide provenance; unrelated source-map/tag edits must not invalidate unchanged semantic inputs.

Visibility key hashes canonical exact data exporter consumes: ordered chunk IDs/membership/bounds, decoded triangle positions and sample order, opacity classification, outdoor/sky classification, effective cell/eye/sample/near-distance settings, pinned recipe and output format. No approximate geometry matching or chunk-count-only reuse. UV/colour/texture bytes excluded when they do not change those inputs. Different geometry profiles need different keys only when semantic inputs differ; GDemu/emulator/CD-R labels alone are not keys.

Render-chunk cache has its own full converter dependency key and output digests (`.dcb`, `.dco`, plus other outputs actually emitted by that step). A texture-related BSP metadata rebuild may still reuse `.vis` if visibility key unchanged. Collision/nav caches require separate dependency audit; do not assume their keys match visibility.

Artifact store must survive `assets_build/` loss and work on another machine. Keep small approved sidecars in version control, or use pinned project artifact bundle if size policy requires; implementation chooses documented path once. Launcher fetches/verifies bundle automatically on first use. Never require manual copy, pip command, or developer ray bake on player machine. Local cache optional accelerator, never sole copy. Manifest never carries local drive/user paths.

## Build decisions

| Situation | Required action |
|---|---|
| Locked artifact present; input/output digests match | Reuse byte-for-byte, no exporter process or rays |
| Local output/cache missing; approved artifact exists | Restore/fetch, verify, stage; no rays |
| BSP reconverted but visibility inputs identical | Keep same `.vis`, including across branches |
| Actor removed/moved; script, audio, animation, menu or texture-only edit | Rebuild affected content only; visibility stays locked |
| Opacity, geometry, chunk order/bounds or pinned recipe really changes | Name exact mismatch early; existing map needs explicit developer refresh, never silent hours-long fallback |
| `intentional-none` or `rejected` entry | Preserve existing runtime fallback/disabled state; no new bake or runtime enablement |
| New map/BSP | Developer generates/validates required artifact once, publishes lock; normal builds then reuse |
| Approved artifact unavailable/corrupt, including offline first install | Retry source/cache where available, otherwise stop before long bake with actionable error; never accept stale data |

Normal Build validates static prerequisites before expensive conversion. Hash cheap source dependencies first; decode geometry only when needed. Resume/retry must reuse completed static work. Repeated artifact integrity checks may read bytes; must never cast visibility rays.

Developer refresh is separate, explicit, scoped by map/BSP; command/flag still to implement. Merely selecting `--only chunk-vis` must not silently defeat lock. Produce candidate in separate path, validate against exact geometry, retain previous artifact, then publish new manifest revision. Failed refresh must not overwrite approved artifact or stamp failed/old output current. Existing approved bytes remain archived; mismatched geometry must never consume them.

## Delivery order

1. **Adopt existing work.** Inventory campaign and MP BSPs, six current sidecars, summaries, historical producer/validation evidence. Snapshot existing bytes before touching pipeline. Bind only proven geometry/artifact pairs; never stamp today's generator onto unknown historical output. Resolve unknown provenance individually; no blanket rebake. Preserve existing runtime eligibility, including rejected `c40_c`.
2. **Manifest + verifier.** Implement exact keys, artifact hashes, explicit none/rejected records, missing/corrupt diagnostics. Integrate `verify_build_inputs.py`; no runtime manifest loading or new resident memory.
3. **Restore/reuse path.** Wire `build_map.py`, launcher/build-game entry points, stale refresh and disc staging to same resolver. Skip producer before P4 lock/thread allocation. Keep current all-map scheduling for work actually needed; stage after all jobs finish. Static cache must not skip actor/cinematic/audio updates.
4. **Publish current catalog.** Store approved existing artifacts durably; fresh checkout obtains them automatically. A10/excluded BSPs recorded explicitly. No expansion to extra visibility-enabled BSPs in this work.
5. **Developer/new-map workflow.** Add explicit scoped refresh, candidate validation, immutable revisions and publication. Changing exporter default for future maps must not silently rebake locked old maps; existing map recipe advances only through explicit refresh.

## Acceptance and handoff

- Two unchanged builds, branch round trip, and fresh checkout with empty generated folder: **0 visibility ray-bake calls** for current catalog; identical `.vis` hashes. First install may fetch pinned artifacts.
- Removing actors, changing only textures without opacity changes, audio, scripts or placements: visibility key unchanged. A real static geometry/opacity/chunk change: mismatch detected before long bake; stale `.vis` never staged.
- Corrupt/missing artifact, interrupted fetch/refresh, offline cache hit/miss: deterministic recovery or early failure; approved artifacts never overwritten.
- Add synthetic new-map entry: one explicit developer production, second build reuse; existing-map hashes unchanged.
- Exact staged-byte comparisons, `tests/test_chunkvis.py`, build-map/staging/verifier/launcher tests, and `tests/test_no_local_paths.py`. No ray-heavy assertion added to routine reuse tests; spy producer invocation and validate small synthetic geometry.
- Before implementation merge/image: full suite **10 shards**. Shared renderer/BSP-code edits additionally need a10 display locks; prefer no such edit. Existing-map hardware check confirms no geometry disappearance/regression; no emulator boot in this planning task.
- Log actual before/after visibility-stage seconds, restored bytes and ray-bake count when implemented. No performance boot result invented for this docs-only plan. Tracker remains **OPEN** until code and reuse tests land; boot confirmation recorded separately.

## Implemented (steps 1-3, 2026-11-12)

- Store: `tools/assets/static_bakes/chunkvis/<bsp>.vis` + `chunkvis.json`, in version control (her word: in the repo, no bundle). Fresh clone has them; no fetch.
- Key: `static_bakes.visibility_key()` hashes exactly what `export_chunk_vis.load_bsp` / `bake_bsp` read (chunk bounds, strip-order triangle xyz, opacity, outdoor count) + pinned recipe `r1`. Standard library only. Cheap path: `.dcb` sha256 equal = no decode.
- Adoption proof: each of the six tables baked 2026-11-06 (staged disc) and 2026-11-12 from inputs with the same key, bytes identical. `c40_c` `.dcb` changed between them, key equal: a non-visibility edit keeps the lock. `c40_c` recorded `rejected`, staged as before, runtime off.
- Resolver in `build_map.py` (`chunk_vis_locked`, campaign `build()`, a10 `run_a10_step`, `stage_map`) and `verify_build_inputs.py` point 7. Exporter runs only for an outdoor BSP with no record.
- Leftover: no source-map digest recorded (retail map path is private; `.dcb` sha256 is the provenance); one geometry profile (`dcb-float`); developer refresh written (below).

## Developer refresh (step 5, 2026-11-12)

`python tools/assets/static_bakes.py --refresh --maps <map> --bsp <bsp>`: one BSP, on purpose. Bakes a candidate into `assets_build/<map>/static_bakes_candidate/` (never over the approved table), checks DCVS v1 format, exact length and chunk count against the `.dcb` it was baked from (which must not change during the bake), stores it as `<bsp>.<sha12>.vis`, keeps the replaced record in `history` (its bytes stay in the store), bumps the manifest revision, then restores the new table locally. Unchanged key: nothing baked. Exporter constants matching no `RECIPES` entry: refused until a new recipe is named. An existing record keeps its runtime eligibility; a new one records `src/level.c chunk_vis_validated`. Commit `tools/assets/static_bakes` after. A normal build meeting an outdoor BSP with no record runs the exporter with `--bsp` for it only and prints the refresh line.
