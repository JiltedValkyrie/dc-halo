# H2b: Halo 2 multiplayer maps as OUTPOST arenas (WAR GAMES)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Halo 2. What each Halo 2 layout is, how sure we are, and which `default.xbe` function or which data
check says so is kept in the Halo 2 decomp clone (`D:/Workspace-Claude/game-decomps/xbox/halo2-decompiled`, branch `dce-notes`, `docs/dce_notes/h2_mp_bsp.md` and
`addresses/h2_mp_bsp.csv`). This file is the pipeline, the numbers and the list of what no boot has proven. The plan it serves: [OUTPOST_MISSIONS.md](OUTPOST_MISSIONS.md) section 5.

## 1. Pipeline (all PC side; nothing here runs on the Dreamcast)

Her four maps (read only, from her Halo 2 disc image through `tools/audio/xiso.py`): `lockout.map`, `midship.map`, `cyclotron.map` (Ivory Tower), `zanzibar.map`.
Put them in `export/h2/maps` (git-ignored) or name the folder in `DCE_H2_MAPS` (`os.pathsep` separated; `shared.map` is read from `export/h2/maps`).

```
python tools/assets/convert_h2bsp.py lockout.map --out <dir>          # geometry, textures, lightmap, collision
python tools/assets/arena_bake.py --h2 <dir> --h2-hosts c40,b30 --h2-pick 12 --out <header>   # the arena's starts, ring, spawns
python tools/assets/stage_h2_arena.py <dir> <staged host folder>      # into disc/c40 (or ffc40): bsp files, bitmaps.pak, mover rows
```

| step | tool | writes |
|---|---|---|
| read | `tools/assets/h2bsp.py` | nothing (the reader: clusters, instances, collision, portals, materials, lightmap pages, geometry buckets) |
| convert | `tools/assets/convert_h2bsp.py` (+ `h2_shader_roles.py`, `h2_collision.py`) | `<n>.dcb` DCBS v6, `.dco`, `.dcn`, `.h2bm` (DCBM pak of the base maps), `.dcc` DCCB v4, `.dcm` DCMF, `.h2b.json` (report, PC only) |
| bake | `tools/assets/arena_bake.py --h2` | a header with the `ff_bsp_arena_t` rows (one per host) |
| stage | `tools/assets/stage_h2_arena.py` | `<host>/bsp/<n>.{dcb,dco,dcn,dcc,dcm}`, merged `<host>/bitmaps.pak` |

The converters reuse the Halo CE back end unchanged: `convert_bsp.py` (strips, cells, cones, owners, `pack_dcbs`), `convert_bitmaps.py` (VQ, mips, `pack_pak`),
`convert_collision.py` (`.dcc`) and `collision_features.py` (`.dcm`). Halo 2 is read into what they already take.

## 2. What was measured (her four maps, 2026-10-26)

| map | triangles | .dcb | base textures (128 px cap) | .dcc + .dcm | instances placed / merged into the collision |
|---|---|---|---|---|---|
| Lockout | 14,463 | 0.88 MB | 20, 0.14 MB | 190 + 171 KB | 75 / 75 |
| Midship | 11,080 | 0.62 MB | 23, 0.16 MB | 298 + 169 KB | 14 / 12 |
| Ivory Tower | 31,323 | 1.99 MB | 41, 0.28 MB | 277 + 220 KB | 187 / 81 |
| Zanzibar | 23,397 (39,795 with its objects) | 1.60 MB (2.48 MB) | 34, 0.23 MB (56, 0.36 MB) | 548 + 314 KB | 62 / 62 |

A Halo CE level for scale: b30a is 42.0k triangles, 2.04 MB `.dcb`, 0.75 MB `.dcc`. Every Halo 2 map is smaller than that.

## 3. Decisions and departures (each says what Halo CE does and what is different)

* **Instances are part of the collision tree.** Halo 2 places crates, railings, pillars as instances of small object-space collision trees. They are sunk into the
  level's tree (`h2_collision.py Merge`: into the empty leaves they touch, clipped by convex cells, the instance's surfaces listed in the new leaves) because
  OpenCE's mover (`.dcm`) and the plane stack read one tree. The cheaper route (80 B two-sided sheets) is 571 KB for Lockout and the mover would never see them.
  Checked: the merged tree equals the union of level and instances on 15,000 sample points of Lockout (4 boundary points differ) and 31,000 of the other three (0).
* **Breakable surfaces are plain solid** (flag 8 dropped): a glass pane does not break. **Footstep material is NONE** on every surface: the Halo 2 collision
  materials are shader references and a name map to the Halo CE material types is not written (silent footsteps until it is).
* **Textures: the base map only.** Per shader template the base bitmap is a known position (`h2_shader_roles.py`, 26 templates over the four maps, none guessed):
  no bump, detail, illumination, reflection or water shader. A light panel (base black) uses its illumination map as the picture. Alpha-tested templates are
  material kind 3, glass kind 1, plasma kind 2. Three materials have no texture (a sky dome, two water shaders).
* **Lightmap baked into vertex colour** as Halo CE does (`convert_bsp.py`): the page (P8 through the group palette) sampled at the vertex's second uv, times
  `LM_GAIN` 1.6 (Halo CE's; the Halo 2 value waits for a boot, `--lm-gain`). Instances that are lit per vertex take the 3 byte RGB of their geometry bucket (sizes
  match the instances exactly on three maps; the order inside a bucket and the Ivory Tower leading slack are hypotheses). No lightmap-edge triangle splitting
  (Halo CE splits where the lightmap changes), so large floors are lit at their corners only.
* **No PVS** (`.dcv`): the Halo 2 visibility data (`sbsp +0x54`) is not decoded; the runtime draws by portals and the frustum. **Sky**: every cluster says sky 0, the
  host map's first sky; the host's own sky draws (her order: "host CE sky first").
* **Arena rule.** The render census misses most Halo 2 floors, so `arena_bake.py --h2` reads the floors from the collision, one level band round the starts' height, on
  a 0.5 wu grid. **Lockout is small**: about 40 wu^2 of floor joined to the start at Halo CE's clearances (corridors and stairs, 4 starts, 20 ring spots, 23 spawn spots, no vehicle
  ground). It is an interior arena, not an open one.
* **Objects (H2b P7, `h2_objects.py`).** The scenario's scenery, machines and crates (palms, bushes, concrete chunks, crates, barrels, Zanzibar's big wheel, house gate, flywheels and
  blades) are scenario placements, not BSP: each model is read as stored (the bind pose: the wheel and gate stay as the model has them, "static stand-ins"), permutation 0 of every region,
  the third of its six detail levels, and joins the DCBS as chunks of its home cluster, lit like that cluster, textured by the same shader roles. A weapon placed as scenery is left out.
  **Off by default**: the hosts are tight on RAM (Zanzibar is 1.60 MB without its objects, 2.48 MB with). `convert_h2bsp.py --objects` ALSO writes the variant `<name>.objects.{dcb,dco,dcn,h2bm}`;
  a build stages it with `H2_OBJECTS=1` (`build_map.py stage_h2_arenas`; `stage_h2_arena.py --objects`), the plain level otherwise. **Collision (H2b P9)**: the variant also writes its own `<name>.objects.dcc` / `.dcm` with the
  solids of the placed scenery and crates (each model's collision tag, `hlmt +0x0C` `coll`, read through `h2_objects.collision_tables` and merged into the level tree like the instances: Zanzibar 79 solids, +52 KB `.dcc`, +45 KB `.dcm`);
  a staged variant brings them. **Machines have none** (the wheel, gate, flywheels, blades and the crane are drawn static and walked through: their collision sits in their own nodes) and a model with moving parts
  (more than one node) is left out of the crates' too. The orientation is OpenCE's
  Halo 1 euler routine assumed for Halo 2: checked by resting (the model's lowest point is within 0.3 wu of the floor under it for 76 of the 101 placements, the rest are mounted or hung
  things). One crate model of Lockout (the lift tube) has a vertex format that is not read and is reported, not placed.
* The sky tag and the Halo 2 audio are not converted.

## 4. Wired (H2b P6, P8) and what is left

LOCKOUT is ARENA pick 12, ZANZIBAR 13, MIDSHIP 14 and IVORY TOWER 15 (`firefight.h FF_PICK_H2`, `FF_PICKS` 16, `ff_pick_names`; `menu.h MENU_FF_ARENAS` 16, `menu_draw.c` names, card notes and HIGH SCORES suffix). They are
free-play ARENA rows like HIGH GROUND: no OUTPOST contract names it yet (`opm_of_pick(12)` and `(13)` are -1; `opm_arenas` is not touched, the linear MISSIONS chain of
[OUTPOST_MISSIONS.md](OUTPOST_MISSIONS.md) section 2 gives a WAR GAMES contract its `bsp_pick` 12).

* **Rows.** `src/firefight_arenas.h` holds four Halo 2 rows (hosts c40 and b30 for each map), baked by `arena_bake.py` from `assets_build/h2/<name>` (`python tools/assets/convert_h2bsp.py lockout.map --out assets_build/h2/lockout`,
  the same for `zanzibar.map`; needs her maps; add `--objects` for the objects variant). Zanzibar's row has 4 starts, 20 ring spots, 24 spawn spots, 6 vehicle spots and 12 drive points. `arena_bake.py --check` compares the whole table when that folder exists and the Halo CE part alone when it does not; a rewrite without the folder is refused
  (it would drop the Halo 2 rows).
* **Staging.** `build_map.py stage_h2_arenas(host, dst)` runs at the end of `stage_map` (campaign map folders c40, b30) and of `stage_firefight_host` (`ffc40` on disc 1): `stage_h2_arena.stage()`
  puts `bsp/lockout.*` beside the host's own BSPs, splices the host's biped rows into the `.dcm`, and merges the Halo 2 textures into the host's `bitmaps.pak`. Without `assets_build/h2/lockout`
  nothing is staged and `level.c firefight_bsp_arena_find` (it opens `bsp/<name>.dcb`) simply does not offer the arena.
* **Tag ids.** The Halo 2 texture ids are synthetic (default 50000); `stage_h2_arena.py` refuses an id below the host's tag count or at 65,536 and over.
* **Rules.** The arena plays by PURGATORY's rules (`arena` 0: music, ring, spawn circle), Halo's own gravity (`level.c`, every BSP arena), the barrier 22 wu out like the other pieces. The row has 4 starts, 20 ring spots and 23
  spawn spots (`tests/firefight_arena_test.c` allows a Halo 2 row fewer than 24: `level.c` walks `spawn_count`).

## 5. What no boot has proven (the dev image she boots)

* That `level.c` loads the staged BSP as an arena at all (`firefight_bsp_arena_find`), and the frame rate (Lockout 204 chunks, 14.5k triangles).
* The mover on the merged collision (`.dcm`): walking on stairs and ramps, crates and railings solid, no snagging at the instance seams; the old mover is the fallback if the `.dcm` is refused.
* Texture VRAM (0.14 MB VQ for Lockout, about 20 textures), the lightmap gain, vertex light of the per-vertex lit instances, the sky of cluster 0, the alpha of glass and light panels.
* Footstep sound (silent by design), `.dcv` missing (draw cost), the arena's start / spawn spots by eye.
