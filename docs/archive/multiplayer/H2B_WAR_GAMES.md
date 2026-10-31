# H2b: Halo 2 multiplayer maps as OUTPOST arenas (WAR GAMES)

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no Halo 2. What each Halo 2 layout is, how sure we are, and which `default.xbe` function or which data
check says so is kept in the Halo 2 decomp clone (`<Halo 2 decomp checkout>`, branch `dce-notes`, `docs/dce_notes/h2_mp_bsp.md` and
`addresses/h2_mp_bsp.csv`). This file is the pipeline, the numbers and the list of what no boot has proven. The plan it serves: [docs/archive/outpost/OUTPOST_MISSIONS.md](../outpost/OUTPOST_MISSIONS.md) section 5.

## 1. Pipeline (all PC side; nothing here runs on the Dreamcast)

Her four maps (read only, from her Halo 2 disc image through `tools/audio/xiso.py`): `lockout.map`, `midship.map`, `cyclotron.map` (Ivory Tower), `zanzibar.map`.
Put them in `export/h2/maps` (git-ignored) or name the folder in the environment key `DCE_H2_MAPS` (`os.pathsep` separated; `shared.map` is read from `export/h2/maps`). `DCE_H2_MAPS` is set
per machine, never committed: no path to her maps goes into the repo, and her disc maps are not copied into it.

```
python tools/assets/convert_h2bsp.py lockout.map --out <dir>          # geometry, textures, lightmap, collision
python tools/assets/arena_bake.py --h2 <dir> --h2-hosts c40,b30 --h2-pick 12 --out <header>   # the arena's starts, ring, spawns
python tools/assets/stage_h2_arena.py <dir> <staged host folder>      # into disc/c40 (or ffc40): bsp files, the arena's texture pak, mover rows
```

| step | tool | writes |
|---|---|---|
| read | `tools/assets/h2bsp.py` | nothing (the reader: clusters, instances, collision, portals, materials, lightmap pages, geometry buckets) |
| convert | `tools/assets/convert_h2bsp.py` (+ `h2_shader_roles.py`, `h2_collision.py`) | `<n>.dcb` DCBS v6, `.dco`, `.dcn`, `.h2bm` (DCBM pak of the base maps), `.dcc` DCCB v4, `.dcm` DCMF, `.h2b.json` (report, PC only) |
| bake | `tools/assets/arena_bake.py --h2` | a header with the `ff_bsp_arena_t` rows (one per host) |
| stage | `tools/assets/stage_h2_arena.py` | `<host>/bsp/<n>.{dcb,dco,dcn,dcc,dcm,h2bm}` (the host's `bitmaps.pak` untouched) |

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
[docs/archive/outpost/OUTPOST_MISSIONS.md](../outpost/OUTPOST_MISSIONS.md) section 2 gives a WAR GAMES contract its `bsp_pick` 12).

* **Rows.** `src/firefight_arenas.h` holds four Halo 2 rows (hosts c40 and b30 for each map), baked by `arena_bake.py` from `assets_build/h2/<name>` (`python tools/assets/convert_h2bsp.py lockout.map --out assets_build/h2/lockout`,
  the same for `zanzibar.map`; needs her maps; add `--objects` for the objects variant). Zanzibar's row has 4 starts, 20 ring spots, 24 spawn spots, 6 vehicle spots and 12 drive points. `arena_bake.py --check` compares the whole table when that folder exists and the Halo CE part alone when it does not; a rewrite without the folder is refused
  (it would drop the Halo 2 rows).
* **Staging.** `build_map.py stage_h2_arenas(host, dst)` runs at the end of `stage_map` (campaign map folders c40, b30) and of `stage_firefight_host` (`ffc40` on disc 1): `stage_h2_arena.stage()`
  puts `bsp/lockout.*` beside the host's own BSPs, splices the host's biped rows into the `.dcm`, and copies the arena's own texture pak to `bsp/lockout.h2bm` (the host's `bitmaps.pak` is not touched). Without `assets_build/h2/lockout`
  nothing is staged and `level.c firefight_bsp_arena_find` (it opens `bsp/<name>.dcb`) simply does not offer the arena.
* **Tag ids.** The Halo 2 texture ids are synthetic, one block of 1000 per arena (`convert_h2bsp.py TAG_BASES`: Lockout 50000, Zanzibar 51000, Midship 52000, Ivory Tower 53000;
  all four share one host's tag space, and one shared default made every map after the first a clash); `stage_h2_arena.py` refuses an id below the host's tag count, one the host's `bitmaps.pak` holds, or 65,536 and over.
* **Textures in FIREFIGHT only (her rule: our additions cost the campaign no RAM).** `level.c h2_arena_textures_prepare` opens `bsp/<name>.h2bm` only in a FIREFIGHT run on that arena and
  appends its 20 to 41 entries after the host's (`pad[1]` `H2_PAK_MARK`: `upload_texture` reads them from that file; closed in `unload_assets`). A merge into the host's `bitmaps.pak` would have
  added 118 resident index entries (about 241 B each: `entries` + `textures` + `hud_keep`), about 28 KB on every c40 and b30 campaign load, against c40's 29 KB headroom.
* **Rules.** The arena plays by PURGATORY's rules (`arena` 0: music, ring, spawn circle), Halo's own gravity (`level.c`, every BSP arena), the barrier 22 wu out like the other pieces. The row has 4 starts, 20 ring spots and 23
  spawn spots (`tests/firefight_arena_test.c` allows a Halo 2 row fewer than 24: `level.c` walks `spawn_count`).

## 5. What no boot has proven (the dev image she boots)

* That `level.c` loads the staged BSP as an arena at all (`firefight_bsp_arena_find`), and the frame rate (Lockout 204 chunks, 14.5k triangles).
* The mover on the merged collision (`.dcm`): walking on stairs and ramps, crates and railings solid, no snagging at the instance seams; the old mover is the fallback if the `.dcm` is refused.
* Texture VRAM (0.14 MB VQ for Lockout, about 20 textures), the lightmap gain, vertex light of the per-vertex lit instances, the sky of cluster 0, the alpha of glass and light panels.
* Footstep sound (silent by design), `.dcv` missing (draw cost), the arena's start / spawn spots by eye.

## 6. Boot-prep checklist (the build session, then her boot)

**Inputs.** Her four maps (`lockout.map`, `zanzibar.map`, `midship.map`, `cyclotron.map` = Ivory Tower) in `export/h2/maps` (git-ignored; `shared.map` must be there too) or in a folder named by
`DCE_H2_MAPS`. A copy of the four already extracted from her disc image sits in `<scratch>\outpost_h2bsp\maps`.

**Convert (PC only, once per map; 15 to 40 s each, any order, before staging).** From the repo root, with a Python that has numpy and Pillow:

```
python tools/assets/convert_h2bsp.py lockout.map   --out assets_build/h2/lockout
python tools/assets/convert_h2bsp.py zanzibar.map  --out assets_build/h2/zanzibar
python tools/assets/convert_h2bsp.py midship.map   --out assets_build/h2/midship
python tools/assets/convert_h2bsp.py cyclotron.map --out assets_build/h2/cyclotron
```

Plain levels, no objects: that is the dev image. (`--objects` only for the objects build: also `H2_OBJECTS=1` at stage time.) Each folder then holds `<name>.dcb .dco .dcn .dcc .dcm .h2bm .h2b.json`
(`.h2b.json` is PC only). If a folder is missing the build stages nothing for that map and `level.c` does not offer it: the ARENA row is the check.

**Check the collision.** `python tools/assets/h2_collision_check.py lockout.map zanzibar.map midship.map cyclotron.map` probes each map's footprint every 0.5 wu (rays down, and 1 wu sideways at 0.5 and 1.2 wu over each floor) against the Halo 2 source collision (level plus instances) and lists every floor or wall the converted leaf does not list a surface for (one the player falls or walks through). Expect 0 to 5 misses a map (four in Zanzibar are the Halo 2 level's own).

**Check the table.** `python tools/assets/arena_bake.py --check` must say `current` (it bakes the eight Halo 2 rows from those four folders; the Halo CE rows need `assets_build/disc`).
Then `python -m unittest tests.test_h2bsp tests.test_convert_h2bsp tests.test_h2_collision tests.test_stage_h2_arena` (needs her maps) and `tests/test_firefight_arena.py`.

**Stage.** The normal `build_map.py --stage` runs (`stage_h2_arenas` is called for the hosts c40 and b30 and for `ffc40`): after it `disc*/c40/bsp`, `disc*/b30/bsp` and `disc1/ffc40/bsp` each hold
`lockout.*`, `zanzibar.*`, `midship.*`, `cyclotron.*` (each with its `.h2bm`, about 0.8 MB together); the host's `bitmaps.pak` is byte-identical to a build without them. A log line `Halo 2 arena <name> not staged into ...` means the host had
no biped rows (no `.dcm` in its `bsp/`) or the tag ids clash: read it, do not ship. Sizes to expect per host (plain): Lockout 0.88 MB dcb + 0.36 MB collision, Zanzibar 1.6 + 0.86, Midship 0.62 + 0.47,
Ivory Tower 1.99 + 0.50 (all plus their textures); the four together are about 8.1 MB per host that carries them (textures included), so about 16 MB on disc 1 (b30 and ffc40) and 8 MB on disc 2 (c40): **check the disc size budget before the image**.
Measured by staging into copies of the staged c40 and b30 (2026-10-26): BSP files 1.31 + 2.60 + 1.15 + 2.64 MB (Lockout, Zanzibar, Midship, Ivory Tower) and the four `.h2bm` 0.85 MB, 8.5 MB per host.

**Main RAM.** Campaign: none (the host's `bitmaps.pak` is unchanged, the `.h2bm` is never opened). FIREFIGHT: the arena's BSP alone (the largest, Ivory Tower, 2.6 MB of files, is smaller than
c40's own c40_b, 3.6 MB) plus its texture entries (41 x about 241 B, 10 KB at most).

**Boot checks (hers), every map.** FIREFIGHT, FIGHT row either side, ARENA row lists the four war games after the host's own; START each with the DEBUG INFO panel on:

| map | what to look at | what would be wrong |
|---|---|---|
| LOCKOUT | stairs and ramps climb without snagging, crates and railings are solid, light panels glow, snow floor and cool blue sky light outside, warm brown inside; the serial line `LOADRAM` after the BSP | sticking on stair edges, walking through crates, black or white walls (lightmap gain 1.6 is Halo CE's: say too dark / too bright), BSP not found log |
| ZANZIBAR | the beach, seawall, ramps and decks; the Warthog and Ghost drive on the beach (6 spots); the ocean plane has NO texture (a flat colour: expected); no wheel / gate / crane (the plain level has none) | palms and chunks missing is expected (objects variant only); a vehicle stuck on spawn; frame rate under 20 on open views |
| MIDSHIP | pillar, ramps, glass and light panels, glass blends (156 transparent parts); tight lanes, 24 spawn spots | glass drawn opaque or missing, z-fight flicker on the panels, frame drops with many panels in view |
| IVORY TOWER | the plaza, pool, concrete blocks; foliage (alpha tested) and hedges; stairs | frame rate (estimate 20-30 fps plaza, 15-20 across the park; FRAME RATE 60 will not hold), foliage drawn as black boxes (alpha kind 3), RAM: a failed load log |

**Read on the serial log, every map:** `LOADRAM <KB> free` rows (c40 is the tightest map: its campaign headroom is 29 KB; in FIREFIGHT only the arena BSP is loaded, so expect more, say the number), the `H2 ARENA <name>: <n> textures` line after the texture index (20, 34, 23, 41; missing = the `.h2bm` was not staged, the walls draw untextured), the `FIREFIGHT arena:` lines
(spots used, `not on this disc` means the staging failed), `VERBOSE MOVE` rows for the mover (the OpenCE mover `.dcm` must load: `OpenCE mover off` or `old mover` in the log means it was refused, then collision still
works through `.dcc` but stairs may feel different), TEX rows for VRAM (Ivory Tower 0.28 MB and Zanzibar 0.23 MB of base maps are the largest), and the HIGH SCORES row after a run (the arena's name in the suffix).

**Known gaps she will see (all listed above):** silent footsteps, no bump / detail / illumination / glass reflection / water, objects off, the wheel, gate, flywheels, blades and crane absent, Lockout and Midship are interiors
of about 40 and 70 square wu of floor (small arenas), no PVS (`.dcv`), sky of the host.
