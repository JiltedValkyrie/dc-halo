# dc-halo visual-wins audit: final ranked report

Scope: read-only audit of "free GPU tricks", offline bake quality and CPU reclaim. Nothing was booted or measured by any agent. Every cost is an estimate. Each item says what a boot must measure. All builds go to `out/halo-dce-dev.cdi`, and the user boots. SH4ZAM is named per item. Where it says "not applicable", the work is offline Python or a header bit, and SH4ZAM has no equivalent.

Labels: **[R]** restores a real Xbox/OpenCE feature. **[I]** invented art. **[O]** offline quality (zero runtime). **[C]** CPU reclaim (no visual change by itself).

## Executive summary

1. There is no big free GPU trick left. The GPU is about 10% busy but the game is CPU-bound and VRAM-bound. The real wins are offline bake quality, a few missing OpenCE features, and CPU reclaim.
2. **Biggest thing left on the table (screenshots):** the texture pipeline. The most-seen PoA walls are stored as ARGB4444 (16 levels per channel) even though their alpha is never read, and every 565 VQ texture has 5-bit green.
3. **Biggest thing left on the table (motion):** the port has no frame pacing. OpenCE has an adaptive vblank lock; the port free-runs.
4. Top 5 moves:
   - (a) Opaque base maps to RGB565 plus the VQ/pack encoder fixes. Same bytes, zero runtime, +6 to +11 dB on the main walls.
   - (b) A pacing probe first, then vblank-quantised game time plus actor/vehicle motion smoothing.
   - (c) Draw the map's pre-placed decals (about 424 on a10) and fix the static waterfalls and coolant drain.
   - (d) Lens flares, phase 1 (alert-light sweep and corona), with a CPU visibility scalar. OpenCE does not depth-test flares.
   - (e) Measure and right-size the TA buffers (up to about 1 MiB more texture pool at 640x480), then spend the pool on cutscene hero textures.
5. Corrections to the earlier audit:
   - `docs/archive/graphics/DC_VISUAL_WINS_PLAN.md:17,72-76` says a multiply cannot brighten. It can: `level.c:745-761` and `:8233-8236` already ship DESTCOLOR/DESTCOLOR (2ab).
   - `GP_MAX_STEPS=2` is not a Dreamcast departure. OpenCE clamps frame dt to 1/15 s (`main.c:2752-2759`), which gives at most 2 ticks. The real departure is the port's 0.1 s dt clamp (`level.c:14832`).
6. Several round-1 claims did not survive checking: "truncation darkens every texture", "no re-transform on a second TR pass" (false across lists), "depth test replaces the Xbox flare occlusion query", "PVR vertical filter helps progressive output".
7. The texel-expansion rule is unverified. Whether the PVR expands 565/4444 by bit replication or zero fill is not in KOS. A boot ramp-texture test settles it. It does not change the ranking of the encoder fixes.

## Suggested build order (respects PERF_PLAN and the dev-image rule)

Read `docs/plans/PERF_PLAN.md` before any perf, render, anim or culling change (AGENTS.md). Log boot results in `docs/PERF_NOTES.md`.

- **Image 0, instrumentation only (no behaviour change).**
  - PACE-2 histogram.
  - TA peak and OPB events (T3).
  - Per-tag lazy upload log.
  - Read the existing POSE "inside" counter.
  - Host-side pre-check scripts (see Tier 1 and 2).
- **Image 1, offline bake.** One pak rebuild for all maps. Old encoder stays behind a flag for A/B. Bundle: B1, B2, B3, B4. Pak diffs are large (every texture changes). Keep a byte-compare harness.
- **Image 2, small runtime fidelity.** R1 to R6, and the Tier 1 CPU-reclaim items.
- **Image 3, pacing,** after the Image 0 histogram.
- **Image 4+, content,** one per image: decals, lens flares, water, planar fog (a30 only), stars, ACT-TEX256.

Every option that changes player-visible video behaviour must update `README.md` "Video settings", `docs/CONTROLS.md`, the menu hint text and `menu.c` `video_presets`/`video_apply_options` together. Promote to `halo-dce.cdi` only when the user says so.

---

## TIER 1: do now (small, certain, near-free)

### B1. Opaque-only base maps: ARGB4444 to RGB565  [O]
- **What:** Base maps used only as kind-0 senv/soso materials are stored as 4444 because their Xbox DXT alpha is not 255. The OP list ignores texel alpha (`pvr_prim.c:152-168`: OP gets ONE/ZERO and MODULATE). 565 has the same bytes and 2x to 4x more levels.
- **Player sees:** Less banding and a slightly brighter look on PoA corridor walls and trims. Side effect: fading kind-0 bodies drawn via `t->tr` become uniformly translucent instead of mottled by dead alpha.
- **Measured offline:** With the existing trainer, steel 31.2 to 39.9 dB, tech rack plate 30.5 to 41.6, panel scuff 33.8 to 40.7, panel generic 32.3 to 39.1. With the B2 encoder, up to 44 to 52 dB on some maps.
- **Scope (verifier recount):**
  - a10: 26 bitmaps, 272 KB.
  - b30: 17 bitmaps, 128 KB.
  - a30: 11 bitmaps, 83 KB.
  - c10: 9 bitmaps, 68 KB.
  - Total 4444 "default" maps run 63 to 79 per map. Most are NOT flippable. Soso kind 3 (alpha cuts) and blended senv must stay.
- **Where:** `tools/assets/convert_bitmaps.py` `convert_tag` (about :737-745). New `opaque_base_table`, built like `bump_alpha_table` / `vehicle_table` (import `convert_bsp` for `base_map`, `convert_bsp.py:262-284`).
- **Rules:**
  - Classify per reference field, not per bitmap, with a generic all-tag walker. None exists today.
  - Exclude: SELF_ILLUM, ALPHA_FROM_BUMP, tint-with-alpha, RIPPLES, SKY_COMPOSITES, env/sheen sets, senv type blended or blended-base-specular, senv "tested", soso decal or alpha_cuts, and any bitmap also used by glass, particles, HUD, card or additive users.
  - Set alpha to 255 BEFORE `mip_chain` (Pillow premultiplies RGBA on resize; measured 1 to 1.5 level difference otherwise).
  - Do not re-read converted alpha for `mean_alpha`; it reads the source tag (`convert_bsp.py:339-346`).
- **Cost:** CPU 0, GPU 0, VRAM 0 (byte-identical sizes). Estimate; sizes are structural.
- **Gate:** None needed (offline). Print an old-fmt vs new-fmt diff report per map.
- **Boot compares:** PoA corridor banding and brightness (walls get less dark); no decal/glass/monitor turned opaque; TEX row unchanged.
- **SH4ZAM:** not applicable. **Effort:** M (walker plus report). **Win:** 3 to 4.

### B2. VQ and pack encoder fixes  [O]
- **What:**
  - `unpack_vec` halves 565 green (`:430`) and `vq_encode` writes `c*2` (`:577`), so every 565 VQ codebook entry has even green. White decodes to 255,251,255 (magenta cast; confirmed by several agents).
  - `pack_pixels` truncates (`:416-423`).
  - `kmeans` uses random init with no empty-cluster reseed (`:543`, `:551`).
- **Fix:**
  - Cluster in common float units, keep 6-bit green, round the codebook once.
  - Round with `round(v*31/255)`, `*63/255`, `*15/255` with clamp (never `+4>>3`, which overflows at 252 to 255).
  - Use k-means++ seeding and reseed dead clusters from the worst-error vector.
  - Fix the 4444 codebook `c/2` truncation (`:581-582`).
  - Keep `fixed_px` entry 0 (detail grey) and the 1x1/2x2 index quirk.
  - Exclude detail and bump maps from rounding (grey 0x7F: 123/125/123 under truncation; rounding gives r16 g31 b16, a tint).
  - Emit a per-texture PSNR line.
- **Measured offline (host PSNR, unmeasured on hardware):** mean +1.1 dB (max +2.5) on 30 textures with one harness, up to +2.8 dB on 40 with another. About 85% of VQ error is the 256-code limit and cannot be bought back.
- **Dropped sub-ideas:** weighting level 0 3x (0 to +0.3 dB at level 0, harmful once texcap drops the top mip); perceptual channel weights (no gain); more k-means iterations (no gain with k-means++); auto-raw for bad textures (VRAM-starved; raw maps are not shrinkable).
- **Honest size:** subtle polish. The framebuffer dither cannot fix texture steps (`docs/archive/graphics/DC_VISUAL_WINS_PLAN.md:14,63`).
- **Where:** `convert_bitmaps.py:416-433, 527-602`. `pack_pixels`/`vq_encode` have about 12 other callers: `bake_impostors.py:407`, `bake_scripted_impostors.py:130`, `cortana_card.py:123`, `convert_video.py:43-44`, `custom_models.py:260-263`, `tools/mapeditor/formats.py:616`. Add a quality flag; re-run `tests/test_assets.py`, `test_vehicle_textures.py`, `test_mapeditor_core.py`.
- **Cost:** 0 runtime. Build time up (about 0.1 to 0.4 s per 128 px texture).
- **Boot compares:** A/B bright-neutral textures (magenta gone), steel/panel walls, sky, overall brightness; TINT_GAIN and VEHICLE_LUMA_FLOOR may need a nudge.
- **SH4ZAM:** not applicable. **Effort:** S. **Win:** 2.

### B3. Title scene and loading art: dither plus 565 for opaque parts  [O]
- **What:** Title textures are all ARGB4444 and truncated (`extract-menu-graphics.py:23-29,107-113`; `scene.c:64`). The space texture has only 13 red levels. Opaque OP/additive/multiply parts (tex 0, 3, 4, 5, 6) can be 565. Keep 4444 for the two alpha overlays (tex 1, 2). Loading art is truncated 565 (`convert_loading.py:16-18`).
- **Player sees:** Smoother title sky/ring gradients and loading art. These are the first screens a viewer sees.
- **Where:**
  - Converters: rounding plus serpentine Floyd-Steinberg on non-VQ outputs, colour channels only. Path is `tools/extract-menu-graphics.py`, not `tools/assets/`.
  - Runtime (565 part only): per-texture format flag in `scene.bin` (DCS2 or a dim-word bit) and `scene.c` `make_header` (`:61-73`).
- **Rule:** `scene.c:100` rejects an unknown magic, so ship `scene.c` and `scene.bin` in the same dev image or the 3D title silently disappears.
- **Validate:** judge on a boot, not PSNR (dither lowers PSNR). Bilinear magnification enlarges grain.
- **Cost:** 0 CPU, GPU, VRAM (same sizes). **SH4ZAM:** not applicable.
- **Effort:** S for dither alone, M with the 565 switch. **Win:** 3 with 565, 2 for dither only.
- **Logo:** leave it alone. It is 4:3-only 1:1, needs alpha, and the bake size varies by mode.

### B4. Post-mip alpha bleed for cut-out textures  [O]
- **What:** Pillow's RGBA resize already premultiplies (`mip_chain` is fine), but it returns (0,0,0,0) under alpha 0 at every resized level. Bilinear then pulls black into foliage/grate edges. DXT1 punch-through also decodes to black. Fix: after `mip_chain`, bleed opaque RGB into texels that will pack as transparent (1555: a<128; 4444: a<16).
- **Reuse:** `bake_impostors.bleed()` (`:354-370`, 4-neighbour spread), but remove the `np.roll` wrap for non-tiling sheets.
- **Optional:** coverage-preserving alpha scale per mip for 1555 fences/leaves; the real thinning cause is 1-bit alpha re-thresholding.
- **Pre-check before building:** read-only script counting texels with a<8 and max(rgb)>16 per kind-3 texture on the decoded source. Not yet run. Cards already bleed at level 0.
- **Drop:** premultiplied-mip rework (done), 4444 alpha dither (breaks under VQ).
- **Cost:** 0 runtime. **SH4ZAM:** not applicable. **Effort:** S. **Win:** 1 to 2.

### R1. HUD/menu text: texel-exact  [R]
- **What:** `hud.c:69-70` maps 15 texels over a 16 px quad (19 over 20), offset 0.5 in, with a BILINEAR header. OpenCE blits glyphs 1:1 (`text/draw_string.c:519-598`).
- **Fix:** On the exact path (k=1, aspect=1, hud_scale=1), snap the quad origin to integers, use NEAREST, and bias UVs by +0.25 texel (not edge-exact; this survives either pixel-centre convention). Under AA 2X the quad is 2x wide, so NEAREST is exact too.
- **Scope:** Only the small font and resident pause menu (k=1 via 2/3 x SIZE_BOOST) benefit now. Pickup messages need `MESSAGE_SCALE` 0.7 to 2/3 (`hud_game.c:23`). Also review `level.c:11043` (0.7), `:11044` (0.6) and the right-justified chapter title (`hud_game.c:971-973`). Title/main menu text is CPU-composited and unaffected.
- **Keep BILINEAR** for widescreen and 320x240.
- **Cost:** 0. Optional reclaim: direct `pvr_dr_target` glyph quads; under 0.2 ms, not worth a project. **SH4ZAM:** no glyph helper.
- **Boot compares:** zoomed screenshots at AA OFF and AA 2X. The PVR sampling convention is unverified.
- **Effort:** S. **Win:** 2.

### R2. A10 cutscene letterbox: 60 px bars with 1 s slide  [R]
- **What:** `level.c:11042-11043` draws fixed 44 px bars. OpenCE uses 0.125 x viewport height, ramped over 1 s (`cutscene/cinematics.c:296-353`); the compiled-campaign path already does (`hud_game.c:943-958`).
- **Fix:** Local amount ramp in the cinema branch, drawn with `rect()` (full-width rects skip the squeeze). Do not route through `hud_game_screen`; it does not run in cinema_mode. Title at y=450 stays inside a 60 px bar. Slide-out is unreachable (cinema_mode ends with the scene).
- **Dropped:** shrinking `frustum_y` to cull behind the bars. Outcode runs after the transform; cinema actors skip object cull; moving the guard band from 2.0x to 1.5x adds `clip_emit` work.
- **Cost:** 0. **Effort:** S. **Win:** 2.

### R3. Loading screen: 1:1 text and widescreen squeeze  [I/R]
- **What:** Text is a 512x128 texture drawn 1.25x with FILTER_NONE (`loading.c:134-136`). There is no widescreen squeeze, so 16:9 stretches the 4:3 art.
- **Fix:**
  - Text `quad(64,184,512,128)`, NEAREST only at integer 1x/2x (else bilinear). Re-lay the panel (banner overshoots by about 4 px).
  - Add an aspect getter for `hud.c`'s static `aspect`. Apply the squeeze to art and text only, not the background, panel or bar.
- **Dropped:** stride-texture art (the KOS header must be 1024 wide, UVs 0.625, and it can fail alloc late in a load) and the OpenCE wipe/pulse (port progress is non-monotonic per stage).
- **Cost:** 0 (disc-bound). **Effort:** S. **Win:** 2.

### R4. Waterfalls and coolant drain: stop drawing the static mask  [R]
- **What:** a30 `waterfall_*`/`river_*` and d20 `coolant_drain` are `schi` with 3 maps (static mask, then the same picture twice with v slides). `base_map` takes map 0, a white alpha-0.84 mask (by code reading; not seen on screen). `texanim.py:135` skips them. About 3,470 triangles in 2 maps.
- **Step 1 (cheap):** In `convert_bsp.base_map` and `texanim.drawn_map` (keep tests equal), for a level `schi` whose map 0 is a static alpha-replicate mask and whose maps 1 and 2 share a bitmap, draw map 1. The existing texanim path then applies scale (1,2), offset 0.5 and the v slide. Single layer, no new TA bytes. Alpha mean 0.56 vs OpenCE 0.81 may look thin.
- **Guard:** Do not widen `surf_scroll` to schi for models. The `torpedo bridge` schi device model (a30/c10) would lose its texanim animation.
- **Step 2 (optional, after boot):** Two-layer surf path (mask in vertices, two alpha layers). Do NOT bake a x2 gain: the product 2ab already averages about 0.48. Use per-shader speeds, a square 128 px mipped texture, and update README/CONTROLS (b30-only wording). Also check TR bin overflow (16 under AA 2X; the drain is 2,608 triangles x2) and equal-z tie order.
- **Departure:** OpenCE is mask x 2 x A x B (a product).
- **Cost:** step 1 about 0; step 2 about 0.6 to 0.9 ms worst case on d20 (estimate). **SH4ZAM:** nothing needed.
- **Effort:** S (step 1), M (step 2). **Win:** 3.

### R5. Slide speed 0.7 factor  [R]
- **What:** OpenCE's periodic table scales time by 25.6 into 1024 entries holding 28 cycles, so one slide ramp lasts period/0.7 s (`periodic_functions.c:256,424,440`). `objfunc.c:110` and `texanim.h:19-20` already apply it. Converter-side rates (`_slide_speed` `convert_bsp.py:187-205`, `sky_composite_period` `:163`) do not. b30 waves and b30/d40 cloud drift run 1.43x too fast (cloud tile 42.9 s, not 30 s).
- **Fix as a runtime constant, not a converter change:** `level.c:10827` `gp->slide = 0.7f/(period*scale)`; multiply row speeds at `level.c:2270-2271`. This keeps whole-second `sky_composite_period` valid and needs no BSP rebuild. Update `tests/test_sky_stage.py` only if you change the converter.
- **Note:** `fx_time` is wall clock (pauses do not stop it); `texanim_t` is game time. Optional switch.
- **Cost:** 0. **SH4ZAM:** `shz_fmodf` already used. **Effort:** S. **Win:** 1.

### R6. FX alpha/colour scale by atmospheric fog (not the PVR fog bit)  [R]
- **What:** OpenCE fogs sprites (`render_sprite.c:269` has no no_fog bit). For alpha-blend it scales the sprite's ALPHA by (1-fog) (`transparent_geometry.c:1851-1854`); for add it scales rgb toward black (`:1867-1870`).
- **Fix:** In `draw_fx`, `keep = 1 - sat(atmofog_density_clipped(...vz))` multiplied into alpha (blend) or rgb (additive). No header changes. `vz` is already computed at `level.c:8700`. Extend to streaks/tracers; exclude decals (neutral grey fade) and cinema_mode (`draw_fx` returns early).
- **Why not `PVR_FOG_TABLE`:** it tints toward the fog colour at full alpha, and a baked TABLE header goes stale on fog-free maps.
- **Cost:** about 25 to 40 us per frame at 256 particles (estimate). **SH4ZAM:** `shz_divf`/`shz_saturatef` already inside `atmofog.c`.
- **Effort:** S. **Win:** 1.

### I1. Instrumentation image (decision data for Tier 2)  [C]
- **PACE-2 probe:**
  - Use the existing `pvr_get_stats` call (`level.c:10989-10991`): `dv = vbl_count - prev`; bucket 1/2/3/4/5+; alternation %; `frame_last_time` is already the flip-to-flip interval (vblank-quantised); `rnd_last_time` is GPU ms.
  - No custom vblank handler. Skip the first flip after `pvr_init` (the field starts at 0) and intervals above 5 vblanks.
  - Derive the vblank period from the mode (NTSC/VGA 16.68 ms, PAL 20 ms). Show it on an existing VERBOSE row. Land it before any pacing work.
- **T3 TA buffers:**
  - KOS enables ISP/OPB out-of-memory events only under `PVR_RENDER_DBG` (`pvr_init_shutdown.c:138-148`), and never hooks `PARAM_OUTOFMEM`. So `asic_evt_set_handler` alone does nothing. Call `asic_evt_enable(code, ASIC_IRQ_DEFAULT)` after `pvr_init`, chain the old handler, count in the IRQ, print later.
  - Do not read `PVR_TA_OPB_POS` at frame end (the TA is re-inited in the same IRQ chain); units are unverified (KOS prints `<<2`).
  - A VTX max equal to the buffer size means saturated, not a peak.
  - Log VTX KB with the submitted-vertex count to learn real bytes per vertex.
- **Lazy uploads (C5):** Log tag, size and ms inside `texture_for_scope` when `!loading_textures`.
  - Free fix in the same change: `upload_texture` does `read_at` before `pvr_mem_malloc` (`level.c:687-698`). A failed lazy upload on a full pool pays a GD-ROM seek and read and then discards it. Allocate first.
  - Likely lazy suspects: the six FX sheets (`fx_sheet_ready` `:8258`), tag fx sprites, HUD bitmaps not kept. Preload the FX sheets if they fit `FIT_SLACK`. A prefetch thread is rejected (G1 semaphore contention with music).
  - `pvr_txr_load_dma` is not the lever; the SQ copy is already cheap against the seek.
- **Cost:** about 0. **SH4ZAM:** not applicable. **Effort:** S. **Win:** 0 to 2 (gates the rest).

### Tier 1 CPU reclaim (all [C], win 0 to 1; do per PERF_PLAN)
- **SUB1-lite:** In `draw_chunk`'s detail branch (`level.c:2660-2700`), skip `shz_vec3_magnitude`, `detail_fade_at` and `detail_fade_colour` when `lm_uv_mode`, `pfog_mode` or `si_mode` is set, because `lm_layer_fill`, `pfog_fill` and `si_fill` overwrite them (in si mode keep the uv). Hoist `pfog_mode`, `bump_parameters`, `detail_offset_n`, `draw_alpha` into `strip_ctx` locals (`strip_send` reloads globals after the pvr_dr_commit `"memory"` clobber, `sq.h:112-117`).
  - Do not add per-transformed-vertex colour packing; `PERF_NOTES.md:1848-1850` rules it out.
  - Do not skip the colour fill: `emit`/`clip_emit` read `v[5..7]` (`level.c:1797`).
  - SM_CONST send mode is valid for `strip_send` only (`lm`/`si` constants, up to 1 to 2.3 ms at the full 18,000 budget on a10_space Fidelity/Xtreme, estimate).
  - Extend `tests/bsp_stream_test.c` with an lm/si driver first; it has none today.
- **MOD1 (skinned only):** Add `oc = inside ? 0 : outcode_k(...)` in `part_vertices` (`level.c:5413`) using the existing node-sphere verdict (`pose_cull_setup` passes `want_inside = show_stats>=2`). Read the POSE `inside` counter from Image 0 before coding.
  - Expected saving is 5 to 11% of the vertex loop (estimate), about 0.5 to 2 ms at the bridge.
  - Keep `xf_out = 0` stored (env/matcap/glass/dyn read it).
  - Skip the triangle-loop change (not worth a second loop copy).
  - Check the compiled asm so the ternary is not if-converted. The icache is 8 KB (`PERF_NOTES.md:1244`).
- **C2-lite:** Hoist `xf`, `xf_out`, `xf_scr`, `xf_argb` and the `c->light` bases into `__restrict` locals in `part_vertices`. Check the asm (the `uint8_t` store to `xf_out` aliases everything). Only split passes if spills remain.
- **C1 (movca):** `shz_dcache_alloc_line` on first-writer loops only: `part_vertices` (`xf_scr` even i, `xf_argb` (i&7)==0), the loop at `level.c:5953-5960`, and BSP `xf_argb_exact`.
  - Do NOT touch env/ring/matcap/glass loops (they read-modify-write `xf_scr[i*4+2]`).
  - Pad both allocations to a multiple of 32 B at `level.c:1453-1454` and `:15635-15636`, or movca writes stale garbage past the array.
  - Expect 0.2 to 0.6 ms (estimate, unmeasured). Keep a `#define` for A/B.
- **dyn_chunk early-out (L1-A):** Test d2 per light before decoding the octahedral normal (`dynlight_shade` accepts an unnormalised normal); keep `dyn_world_left -= c->vertex_count` as is (the 1500 cap is a user ruling). The saving is only the decode/normalise for rejected vertices (about 25 to 40 cycles each, estimate). SH4ZAM: `shz_vec3_dot` (`shz_vector.h:475`), `shz_inv_sqrtf`.
- **SORT:** Replace the callback `qsort` (`level.c:10388`, `:7321`) with an inline packed `(float bits<<16)|index` sort. Gain 0.2 to 0.5 ms; ties differ from newlib's unstable order, so it is not bit-exact. Leave `chunk_key_cmp` for `populate_actors` (-1.0f keys). SH4ZAM has no sort.
- **Draw_fx constants:** Use the existing `scr_cx/cy/sx/sy` (`level.c:1773`) instead of recomputing per vertex (`:8780-8781`). Use `shz_vec3_dot` instead of the hand dots.
- **Do not bother** here: `shz_sq_memcpy32_1` vertex copies, XMTRX `to_camera`, sprite prim, sky rotation, DMA (see the rejection list).

---

## TIER 2: worth a dev-image experiment

### P1. Frame pacing (after the Image 0 histogram)  [R / I]
Derived from KOS source, not measured. A render starts only after the previous frame has flipped, and the flip happens only in the vblank handler (`pvr_irq.c:78-136`). Frames therefore show for n or n+1 vblanks while sim time advances by wall-clock T. Boot B frames were 30 to 110 ms, so the wobble is likely in nearly every scene. With the double-buffered TA the CPU is mostly back-pressured at vblank multiples; the wobble is purest when CPU-bound with FP_WAIT near 0. Boot F shows wait 0.0.

- **PACE-1, vblank-quantised dt (opt-in VIDEO option "FRAME PACING"):**
  - OpenCE precedent: `main.c:2522-2855` (dt = vblank index delta x 1/60, adaptive interval, wait loop with 1 s stuck watchdog).
  - Two variants to A/B:
    - (a) Lock. Wait on a vblank count, reset state on every `pvr_init` (it zeroes `vbl_count`, `pvr_init_shutdown.c:90`). Calibrate the period after every `vid_set_mode` (PAL is 20 ms). Do not use `vid_waitvbl` (busy-spins). Prefer a semaphore from a registered vblank handler; whether handlers survive `vid_set_mode` is unverified. Costs about half a vblank of idle per frame (T=40 ms: 25 to 20 fps, but even).
    - (b) Predicted flip. dt = predicted flip vblank of this frame minus the last, with no waiting and no fps loss. Uncorrect when G/T jump. Not OpenCE.
  - Scope to the in-game loop only. Default off until the boot comparison.
  - Fixed 30 Hz ticks keep their own quantisation.
- **PACE-3, actor and corpse sub-tick interpolation:** Always on in walk_mode (no PACE-1 dependency, no "odd interval" gate). Blend prev to cur at `gameplay.accumulator*30` (as projectiles do, `level.c:8441-8451`).
  - Snap: teleport (`ai.c:244`), stuck snap (`ai.c:267`), seat hold (`level.c:14193`), spawn, death, ping yaw (`level.c:12425`), settle (`level.c:15245`); also distance greater than a threshold.
  - Animation: base.t fraction with loop-wrap and clip-start rules; fire/ping overlays still tick-stepped unless routed through the continuous path. Same lag for pos, yaw and anim, or feet slide.
  - Lag: draws up to 1 tick behind the sim, 8 to 19 cm at run speed vs hitscan truth.
  - Reverses the `PERF_NOTES.md:375` note, needs the user's ruling (AGENTS.md OpenCE rule). The OpenCE Linux port does this (`render_interpolation.c`); retail does not. Include vehicles and corpses or state why not.
  - SH4ZAM: `shz_vec3_lerp` (`shz_vector.h:523`), `shz_lerpf`, `shz_quat_lerp/nlerp` (`shz_quat.h:85-88`). CPU about 0.1 ms with 10 actors (estimate); measure FP_ANIMATION with 6-tick blends active.
- **PACE-5, drive-camera smoothness:**
  - The chase camera snaps to the tick pose in steady follow (`chasecam.c:125-126`), so the whole driver view steps at 30 Hz.
  - Extrapolate the occupied vehicle by `f=clamp(vehicle_accum*30,0,1)` using `v->vel` and `v->ang`. Use a patched stack copy of `vehicle_t`, passed to `sync_vehicle_placements`, `vehicle_camera_command` and riders. No prev state, no snap rules, no extra lag.
  - Do NOT add fields to `vehicle_t` (checkpoint cap 12288 B, `vehicle.h:19`). No quaternions (gcc ICE history, `docs/archive/feature/VEHICLES.md:132`).
  - Exclude held-pose and path-driven vehicles. Keep sim consumers (guns, runover) on the sim pose.
- **PACE-4, continuous texanim clock:** `texanim_t = texanim_ms*0.001f`. Touches only texanim-record surfaces (BSP water/ripple records, gsky cloud parts, object shaders). Surf and cloud drift already use continuous `fx_time`. Win 1.
- **PACE-6, 1/15 s dt clamp:** Faithful (`main.c:2752-2759`), but a felt change: below 15 fps look and walk speed drop to 67% of real time. Many consumers read the wall clock (`level.c:6319, 8680, 9359, 10091` …), so it is not one policy. After clamping, `dropped_ticks` goes to 0, so add a separate wall-frame counter. Needs a user ruling. Win 1.
- **PACE-7, governor:** Drop (see rejections), except possibly feeding the existing `lod_pressure`/`actor_tris_low` latches from CPU frame time. Only if the PACE-2 histogram shows many frames within 3 ms above a boundary.
- **Fix the notes:** `gameplay.h:26-31` and `PERF_NOTES.md:607-609` call `GP_MAX_STEPS=2` a Dreamcast departure. It is OpenCE-equivalent.
- **Order:** PACE-2, then PACE-5 (S) and PACE-3 (M), then PACE-1 A/B, then PACE-4.
- **Win:** 3 each for PACE-1, PACE-3 and PACE-5. They matter in motion, not in screenshots.

### T1. Right-size the TA buffers  [C → visual indirect]
- **Mechanism:** `texture_base = 2 x bank size` (`pvr_buffers.c:310`). Pool at 640x480 is 1831 KB. Sensitivity (estimates): vertex buffer 2.0 to 1.5 MiB gives +1.0 MiB; overflow 6 to 3 gives +0.44 MiB.
- **Method:** Use the Image 0 data. Step `vertex_buf_size` down to peak x 1.25 (plus room for the background polygon). Leave `LIST_VERTEX_BUDGET` at 30000. It drives `lod_pressure` (`level.c:3001-3002`), `OBJECT_VERTEX_BUDGET`, `CINEMA_WORLD_RESERVE` and `lmlayer.h:23`. Do not cut overflow below 3 without OPB event evidence. AA 2X (16/16 bins) is the highest-risk case.
- **Clarified history:** The comment "busy views overflowed 16" (`level.c:154`) is about bin size. Overflow 3 to 6 and bins 16 to 32 were one fix (commit 5ffb595).
- **Docs to update if values change:** `level.c:10221,10229,10242`, `docs/archive/campaign/CAMPAIGN_PRESENTATION.md:775`.
- **Cost:** 0 CPU or GPU. The failure mode on overflow is unverified on hardware (dropped triangles suspected).
- **SH4ZAM:** not applicable. **Effort:** S plus boot rounds. **Win:** 3 (only if the freed pool is spent).

### T2. Spend the pool: cutscene hero textures at 256 px (ACT-TEX256, rescoped)  [R-partial]
- **Why rescoped:** The 256 level is only sampled when a surface exceeds about 128 px on screen. That is cutscene close-ups (Keyes, Johnson, crew, pilot, captain) and point-blank actors, not gameplay range. On VRAM-starved maps (a30 wants about 4.3 MB against about 1.4 MB free), `fit_shrink_one` halves the largest map first and undoes it.
- **Do:**
  - Add a `CHARACTER_HIRES` list for cutscene heroes only (captain head/body, crewman, pilot, marine_armored torso/arms, Johnson, elite head/torso).
  - Run an offline 128 vs 256 PSNR first. The "within 1 dB" claim has no source, and 256 maps have 4x the blocks per codebook (64:1 vs 16:1).
  - Change the `fit_shrink_one` tie-break to prefer actor-scope maps over high-coverage walls.
  - 512x256 sources become 256x256 (half horizontal density).
- **Boot:** TEX row `shrunk`/UPFAIL on a10 bridge, hangar and an Elite fight; camera-matched cutscene screenshots.
- **Cost:** +16,384 B per promoted VQ map (about 300 KB if every family were resident; estimate).
- **Effort:** M. **Win:** 3 in cutscenes, 2 in gameplay.

### D1. Draw the map's pre-placed decals (DECALS-BSP)  [R]
- **What:** The sbsp ships runtime decals (position, type, yaw, pitch). Census (halotags): a10 532 BSP rows across 9 BSPs (max 55 per cluster; x10hangar 59 in 2 clusters), including 171 scratches, about 94+72+45 blood, 57 grenade burns, about 40 signs. None are exported or drawn. OpenCE: `structure_runtime_decals.c:141-230`, `decals.c` (2048 max), drawn in `render.c:353-412`.
- **Player sees:** Blood trails, grenade char marks, airlock/cryo floor signs and hazard marks in the PoA.
- **Scope:** Keep blood (0.15 to 0.5 wu), burns (1.0 to 1.25 wu) and the 0.5 wu floor signs. Cull everything under about 4 px radius (scratches, small splats, 0.05 wu labels). c10/d20/b40 are not playable yet, so don't sell the Flood gore.
- **Mechanics:**
  - Exporter like `export_planar_fog.py` writes `.dcd` with precomputed world corners.
  - Draw nearest 48 via the visible cluster list.
  - TR list, depth write off, culling none.
  - Multiply = DESTCOLOR/ZERO; double multiply = DESTCOLOR/DESTCOLOR with the `DECAL_NEUTRAL` base-colour trick (4444 and 565 cannot hold 0.5); alpha blend = SRCALPHA/INVSRCALPHA with fog table ON. Component-max has no PVR blend.
  - Needs a real near-plane and guard-band clip of the quad (reuse `clip_emit`, `level.c:1877-1913`), not the vz clamp at `level.c:8808`. A 2 wu burn the player stands on breaks otherwise.
  - 64 to 128 px VQ, lazy loaded. Allow cinema_mode (`draw_decals` returns early at `level.c:8759`).
- **Risks:** TR bins are 16 under AA 2X, on floors that already carry detail, bump and fog layers. Autosort tie order vs glass and smoke is unverified. Quad floats on curved surfaces (flat quad lift 0.012 wu).
- **Cost (estimate):** transform well under 2 us per decal (XMTRX path), about 0.1 ms for 48; the cluster walk and header switches are the rest.
- **SH4ZAM:** `shz_xmtrx_load_3x4` (`shz_xmtrx.h:151`), `shz_xmtrx_transform_point3` (`:780`), `shz_invf_fsrra` (`shz_scalar.h:289`). In the same change, replace `draw_decals`' hand cross and `to_camera` with the XMTRX path.
- **Gate:** PARTICLES decal tiers (24/64/128), or a new value; update README, CONTROLS and menu.
- **Boot:** a10b (55-decal cluster) FRAME/VTX, TEX row, dropped TR primitives under AA 2X, z-fight at 3/6/12 wu.
- **Effort:** M. **Win:** 3.

### L1. Lens flares, phase 1  [R + adaptation]
Merges L2, T3, LENS-GLOW and UI7. OpenCE draws flares with Z OFF (`rasterizer_lights.c:939`, `rasterizer_xbox_widgets.c` ZENABLE from flags). Visibility is one occlusion fraction from a test disc offset toward the viewer (`:842-907`), smoothed per 30 Hz tick: up 25% when the gap is 4 or more, down 50% (`:645-712`). Reflections sit at the same view depth at `corona_position + offset*corona_axis`, `corona_axis = 2*(forward*depth - eye_to_corona)` (`:964-980, 1157-1163`). The draw function is `:923-1225`; the earlier "occlusion curve not recovered" note was wrong.
- **Port adaptation (label it):** The PVR has no occlusion query. Use one CPU sight ray per flare (`world_trace_sight`, `level.c:11778`; cost never measured) to a point pulled toward the camera by the occlusion radius, smoothed with OpenCE's law. Multiply the scalar into brightness. Draw ghost reflections with `PVR_DEPTHCMP_ALWAYS`, since per-pixel GEQUAL cuts ghosts while the lamp is visible. The corona may optionally use GEQUAL, pulled forward by the radius (the sun uses `SUN_GLOW_DEPTH`, `level.c:10951`).
- **Phase 1:** The a10/x10 alert-light flare is the documented gap (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md:1216-1222`). It needs the moving marker's per-frame pose. The port computes light poses once at bind (`level.c:6229-6283`), and machines are skipped by idle loops (`level.c:5129`); whether the node spins in the port is unverified. Then add the lens table and static flares (locklights, beacons).
- **Later:** BSP shader flares. Markers are heavily clustered (a10a/f 220 in one cluster, x10hangar 2590 in one), so precull per cluster and cap about 8 with hysteresis (V3 in `docs/archive/graphics/DC_VISUAL_WINS_PLAN.md:79-83` caps at 8).
  - The BSP fluorescent glow is faint (brightness 0.25 x tint 0.42, about +26/255 peak), so win 2 there.
  - Hazard light uses its own bitmap.
  - Effect and explosion flares are 6 to 50 wu and would double the fx explosions.
- **Keep:** the invented sun disc. OpenCE's sun-glow blur (4-pass convolve) is not portable.
- **Cost (estimate):** 1 projection per flare (draw_fx single-centre billboard, not 4 transforms). The ray cost is the unknown. TR bins 16 under AA 2X; big additive quads cost a bin entry per tile.
- **SH4ZAM:** `shz_xmtrx_transform_point3`, `shz_atan2f` (`shz_trig.h:157`), `shz_vec3_dot2` (`shz_vector.h:478`), `shz_sincosf` (`shz_trig.h:74`). `to_camera` (`level.c:8263`) is a hand-written dot loop that `shz_vec3_dot` could replace.
- **Reuse:** the `sun_tex_ready` disc texture, not `FX_SHEET_FLASH` (the user rejected a yellow flash card, `level.c:8297-8299`).
- **Gate:** an EFFECTS toggle or cheap tier, not OBJECT LIGHTING; update README, CONTROLS and menu.
- **Boot:** FXSPLIT fx ms, ray cost, TR drops at AA 2X, leaks through walls/doors, sweep motion against Xbox footage.
- **Effort:** M (alert light plus lens table), L (everything). **Win:** 3.

### W1. Water: sky colour and sun lobe in the existing XF_WATER pass  [R-partial]
Merges LQ4 and LQ7. Replace the constant `water_sky` (`level.c:2332-2339`) with an `env_probe_sample` at the flat-plane reflected direction `R=(-ex,-ey,ez)` times the tint. Add a sun-reflection lobe via `sun_glow_direction` (entries exist only for a30 and b30; c10 and d20 have none or "no flare").
- **Why not the sphere-map pass:**
  - Per-vertex sphere uv on big water quads is wrong (the reflection uv is hyperbolic in distance).
  - There is no mask on the PVR (no usable dest alpha).
  - The reflection fog keep is per-vertex only.
  - OPB pressure at AA 2X.
  - The swat cube is not in the pak (`env_cube_tags` skips swat).
- **Native-bump glint dropped:** it is Lambert-style (no exponent), nearest/no-mips on a scrolling ripple, range limited to the BUMP slider (6 wu Balanced), and the additive fade path is unverified.
- **Cost:** about 0 extra pass; vertex density of the b30 sea is unverified (may band). The 2ab ripple layer inside DETAIL DISTANCE modulates it into glitter automatically.
- **SH4ZAM:** the existing `shz_inv_sqrtf`; the up-normal skips `shz_vec3_normalize` and `world_oct_normal`.
- **Effort:** S–M. **Win:** 3. **Fidelity:** OpenCE bends a cube lookup with ripple normals; the port gets per-vertex colour and no bend.

### S1. Starfield on the a50/d20 night skies  [R + adaptation]
- **What:** OpenCE chain: sky + mask x twinkle x stars (`shader_transparent_chicago_preprocessor.c:162-198`). The port draws only the last stage (`docs/archive/campaign/MAPS.md:161`).
- **Fix:** One additive part (ONE/ONE, the `add_full` header). The stars part needs its OWN vertex rows (different tile scale: 7x on a50/d20 at 512, 18x on a30 dusk at 256), baked once into a duplicate range of `gsky.v/xv` with one extra rotation per vertex. Depth `(base index+0.5)*1e-12` like the sheen (`level.c:10896`), so it lands between sky and clouds.
- **Texture:** The 512 Y8 map is 89 KB VQ and violates the "no 512" ruling. Bake a 256 px entry with max-pool (not box, which dims 1-texel dots to 1/4). About 24 KB. Mip 1 dims a star to about 1/4.
- **Twinkle:** Baked elevation fade only, passed with argb=0 (`level.c:10564`, `10901`). Per-vertex animated colour gives patch swells, not per-star twinkle, so drop it. A real twinkle (two offset layers, opposite phases) costs 2x the submit.
- **Data:** New DCMD field for the stars tag (base-tag bits 16 to 31 are taken).
- **Reclaim in the same change:** Replace the hand 3x3 dot loop (`level.c:10871-10877`) with `shz_xmtrx_load_3x3` (`shz_xmtrx.h:188`) plus `shz_xmtrx_transform_vec3`. Beware the matrix is column-major; load the transpose or use `shz_xmtrx_load_transpose_3x3`. `view_mat` includes camera shake, so decide whether the sky should shake (axes are unshaken). Sky vertex counts are unverified (288 cap on the a10 path).
- **Cost:** under 0.3 ms (estimate). **Effort:** M. **Win:** 3 (a50 and d20 only; a30 dusk optional; b30 skip).

### G1. Brightness/tint grade quad, debug toggle first  [I]
- **Mechanism:** One untextured TR quad, DESTCOLOR blend. `src=DST=DESTCOLOR` gives `2*Cs*Cd` (identity at colour 0.5, so 0x80 = 1.004). A brighten-only form `src=DESTCOLOR, dst=ONE` gives `Cd*(1+Cs)`, with exact identity at 0.
- **Rules:**
  - Submit it FIRST in the TR list, before `draw_space_detail` (`level.c:10985`), because a quad submitted last is the one dropped on bin overflow (TR bins are 16 under AA 2X).
  - z about 500 (below `rect()` at 1000 and the HUD at 1100/2000). Default GREATER, depth write off, fog off.
  - It grades sky, fog and unlit FX too; HUD, flashes and fades stay ungraded.
  - Skip the quad when neutral. No second additive layer.
- **Use:** A player BRIGHTNESS setting or a per-map tint for models, sky and fog. A world-only tint is free at bake time (`convert_bsp.py:101`, LM_GAIN). The world is already 1.6x brighter than OpenCE and clipped (`docs/archive/campaign/CAMPAIGN_PRESENTATION.md:733`), so a "dim look" is unproven.
- **Cost (estimate):** one blended full-screen fill, about 3 ms at 640x480 and about 6 ms at AA 2X, pipelined behind the CPU. The PVR likely adds a per-pixel TR layer; measure GPU ms and TR drops.
- **Boot:** quad off vs identity 0x80 vs graded, in 640x480 AA 2X and 320x240; check identity is pixel-identical (1-LSB rounding); then A/B.
- **SH4ZAM:** not applicable. **Effort:** S (debug), M if shipped as an option (README, CONTROLS, menu, settings version). **Win:** 2.

### F1. Planar fog on a30_a only (after the a10a boot)  [R]
- Port: tools/assets/export_planar_fog.py ENABLED_MAPS (a10 only).
- Gate on the user's a10a boot of the pass cost; no measured planar-fog number exists yet (`PERF_NOTES.md` has none).
- **Maps:**
  - a30_a: 22 of 38 clusters fogged (58%), density cap 0.4, comparable to a10a at 45%.
  - c10 (about 80% of clusters) and b40/c40 (about 77 to 79%) are heavier.
  - Drop c20: c20_2, c20_3 and c20_4 resolve to no fog.
  - Drop b30, d20, d40 (water rows 0.1 wu would paint the seabed solid teal).
  - b40 and c40 look unclear (c40 fog colour near black).
- **Cost correction:** the pass re-transforms every opaque chunk unless it is in `detail_pool` (detail-textured, within reach, 8192 vertices), plus the wasted `detail_fade` sqrt, plus two `shz_sinf` per vertex (`planarfog.h:126-138`). It runs last in the TR list and stops at `verts_left <= DETAIL_RESERVE+6` nearest-first, so far fog drops first on big maps. Extra TR layer; 16-word bins under AA 2X.
- **CPU reclaim:** apply SUB1-lite's dead-fade skip; skip the v term for chunks wholly below the plane when pe=0; reuse the pool.
- **Effort:** M. **Win:** 3 (heavy maps 3 to 4 after a boot).

### E1. Per-chunk dynamic-light gating, then transient explosion lights  [C then R]
- **Key finding:** `dyn_lights_on` (`level.c:6328`, set when ANY light is in the frame) disables the BSP lazy-colour fast path (`xf_argb_exact`) for EVERY visible lit chunk (`level.c:2304`; `PERF_NOTES.md:1804-1808`). Any transient light turns the whole visible BSP onto the slow float path for its duration.
- **Step 1 (S, [C]):** Run the existing sphere-vs-box reach test (`level.c:2520-2528`) before `xform_chunk` so unreached chunks keep the fast path.
- **Step 2 (M, [R]):** Transient lights for explosions only.
  - OpenCE: `effects.c:1763-1778` `light_new_unattached`; duration is in game ticks (`object_lights.c:994-1003`); intensity `(1 - falloff(t/duration)) * scale` (`:1076-1080`).
  - Needs an exporter table (colour, radius, falloff, duration) and a transient pool.
  - Bypass the `dyn_set.light_count==0` early-out (`level.c:6299`) and the `dyn_frame.count>0` gate.
  - Safe object sentinel (`dynlight.c:337` indexes `placement[object]` when DONT_LIGHT_OWN is set).
  - Own wall-vertex budget; Xtreme is uncapped.
  - Merge into the 16-slot list by replace-farthest.
  - Radius clamp (about 3 wu) on the BSP only.
  - Gate by lighting mode (Fidelity/Xtreme only); Balanced shows nothing; the first-person rig is not covered.
- **Muzzle flash is not an effect light:** it is a weapon attachment ligh (function "b out", marker "primary trigger"), a separate WEAPON-ATTACHMENT-LIGHTS item that needs an AI-fire hook. Not an Xbox effect-light feature.
- **Win:** 2 to 3. **Effort:** S (step 1), M (step 2).

### A1. Held-weapon card lighting (ACT-CARDLIGHT phase 1)  [R]
- Cards are lit with a flat grey (`level.c:7717-7719`), so a held rifle is brighter than its owner in a dark corridor.
- **Phase 1 (nearly free):** For armed mesh actors, `capture_held` already has the computed `light` (`level.c:7477,7546`). Store an `argb` in `held_card_t` (`level.c:3181`). Also pass the lighting into `draw_weapon_mesh`'s `build_ctx` (`:7656` passes NULL).
- **Phase 2:** Far-actor cards need a `placement_lighting` call; it has never been called for card actors (the card branch `continue`s first). Costs about 10 to 30 us per card (estimate). Dropped pickups need an `objlight_object` query.
- **Cap:** The tint can only darken (PVR modulate caps at 1.0). Use `objlight_vertex_colour / fixed-sun term`, clamped; skip the plasma grenade.
- **Gate:** Balanced and up only (Performance is fixed sun, no change).
- **SH4ZAM:** `shz_vec3_dot2` inside `objlight_vertex_colour`. **Effort:** S (phase 1). **Win:** 2.

### M1. Mip D-adjust A/B (contested, speculative)  [I]
- **Known:** PVR_MIPBIAS is never set (default 1.00). The field is a multiplicative factor on D; direction (lower is sharper) is plausible but NOT verified from KOS or Sega text. Flycast maps only factors below 1.0 (0.25: -4, 0.50: -2, 0.75: -1).
- **Test:** A static file-level bias read by `make_headers` for `t->op`/`t->tr`/`add`/`add_full` only. Do not use `prim_world` (it passes the header by pointer unless fog or a modifier is on). Leave detail, bump, matcap, visor and HUD at 1.00.
- **Values:** 1.00, 0.75 and 1.25 only. Never use the 0_25/0_50 enums as "bias".
- **Why modest:** Filters are bilinear, so hard mip steps just move. AA 2X already doubles X resolution; test AA ON and OFF separately. Demul behaviour is unverified; use Flycast GL or hardware.
- **Cost:** CPU 0, VRAM 0. **Effort:** S. **Win:** 1 to 2 (maybe negative).

### B5. Sky gradient banding  [O]
- **Data:** a50/d20 night has 6 red levels; d40 doom 7; b30 clear blue is 4444 (16 levels).
- **Fix:** After B2 (green fix), try raw twiddled 565 with ordered dither for a50 night, d20 night and d40 doom: mipped, no VQ, about +15 KB for 128 px. A 256 px version would be about +110 KB.
- **b30 clear blue:** Check what its alpha does first; do not de-VQ it raw (about +150 KB).
- **Alternative:** Stretch the gradient range offline and multiply by a per-sky vertex colour (free, no format change; modulate precision unverified).
- **Dropped:** YUV422, whose mip/twiddle support is unverified.
- **Gate:** A boot screenshot showing the bands.
- **Effort:** S. **Win:** 2.

### H1. Flat native-bump layers (CPU reclaim, needs user sign-off)  [C]
- **What:** a10 `steel bump` has max tilt 0.0447 (about 1.6% shading); 38% of a10 bump-layer vertices (256,887 of 677,471) are on steel shaders. The other maps have max tilt 0.63 to 0.81 (or 0.18 to 0.24 for the subtle ones).
- **Fix:** Drop the bump layer when max tilt on the encoded 64 px S/R texels is below about 0.1. A max gate keeps the real relief maps. `panel generic bump` (max 0.074) would also be dropped, and is visually flat.
- **Saves:** per-chunk `bump_setup` (atan2, normalise, sqrt), per-vertex uv/fade/magnitude, `detail_store` copies and budget share. Also c20 flat bumps.
- **Process:** The user asked for native bump (`docs/archive/graphics/DETAIL_MAPS.md:64-100`). Dropping a layer needs their sign-off. Update README/CONTROLS wording ("skip flat maps"), `docs/archive/graphics/DETAIL_MAPS.md:52`, and `tests/test_detail_layers.py`. Leave the bump bitmap in the pak.
- **Boot:** a10 steel hull at 3 and 6 wu; VERBOSE detail chunks and BSP ms.
- **SH4ZAM:** `shz_vec3_normalize_safe`, `shz_atan2f` already used. **Effort:** S. **Win:** 1.

### V1. Resolution and video-output experiments (hardware-gated)
- **640x240 progressive mode:** KOS copy of the 320x240 entry without `VID_PIXELDOUBLE`.
  - Trades horizontal sharpness for the AA smoothing of 320 + AA 2X. The raster is the same.
  - Pool loss about 320 KB (the framebuffer rounds 240 up to 256 lines). VGA/PAL/Demul unverified; the Linux pvr2fb "broken" note is a driver timing issue.
  - Plumbing: a third RESOLUTION value (append, do not renumber), menu label/height, settings version, GPU row strings, output-pixel widths for streaks and decals.
  - Ship as an opt-in. AA-on-top costs about 2x GPU and about 287 KB more pool.
  - **Win:** 3. **Effort:** M.
- **RGB0888 on 320x240 only:** Pool loss about 320 KB. Dither is off in that mode. Texture banding stays. Never at 640x480 (-1.23 MiB). Plus an OpenCE note: the Xbox backbuffer is A8R8G8B8 (`rasterizer_xbox.c:1856`). **Win:** 1 to 2.
- **Texture supersample bit (TSP bit 12), hero headers only:** Debug toggle, real hardware only. 3 to 4x texture time by Sega's figure (unverified), stacked on AA 2X's 2x fill.
  - Helps minified mipmapped surfaces only, not weapon close-ups.
  - Patch `hdr.m2.supersampling` on a copy. Several header sends bypass `prim_world` (`level.c:6692, 9298, 6485, 6610, 9451`).
  - Flycast defines the field; whether any renderer uses it is not verified. **Win:** 2.
- **Title scene on the AA 2X config (UI5):** Not on the default struct plus `fsaa_enabled`, not `level_pvr_fsaa`.
  - Pool loss about 320 KB (OPB doubles).
  - Applies at boot and on return from a level.
  - NEAREST UI only when not widescreen.
  - Only horizontal; text/logo gain nothing.
  - Needs the gameplay AA 2X boot first (PCLIP vs 2x tile space is unverified).
  - **Win:** 2. **Effort:** M. Optional separate cleanup: strided upload (`PVR_TXRFMT_X32_STRIDE`, stride 640, header 1024) removes the row copy and about 400 KB VRAM.

---

## TIER 3: later, or needs measurement

- **T5. Detail objects (grass) on a30 (and c10 pods):** OpenCE draws them blended (SRCALPHA/INVSRCALPHA, Z test on, Z write off, `rasterizer_xbox_detail_objects.c:384-398`), so TR, not PT. About 200 to 250 sprites in view at full density (frustum-culled, about 800 to 1000 vertices); estimate 0.6 to 1.5 ms plus about 1 ms cell scan.
  - Sort each cell's instances by hash at export so thinning is a prefix.
  - Real risks: sprite pixel size/overdraw (GPU %), TR bins at AA 2X, the 4096 cap.
  - No sbsp parser exists; the exporter is the work.
  - SH4ZAM: one centre projection (or two) with screen-space half extents, like `draw_fx`; `shz_xmtrx_init_permutation_wxyz` is the real name, not `load_4x4_wxyz`.
  - **Effort:** L. **Win:** 3.
- **Trilinear (TS6 / C5):** Real Xbox feature (MIPFILTER LINEAR), but L effort and contested. Pass B in the TR list needs a vertex cache (not reusable across lists), a TR reservation decided at OP time (Pass A alone is dark), no shadows (the cutscene volumes skip TR), and ordering before lm/detail. Flycast documents two-pass trilinear as ignored, so Demul output may be wrong. Quote 0.3 to 0.5 us per replayed vertex (estimate) or full re-transform. Start with near BSP floors only; heroes last or never. Needs the user to lift the parking ruling (`docs/archive/graphics/DC_VISUAL_WINS_PLAN.md:13,88`). Do M1 first. **Win:** 3.
- **ACT-SHIELD (Elite/Chief shield flare):** `rasterizer_xbox_plasma_energy.c`, SRCALPHA/ONE additive. Xbox uses two 3D noise textures by object-space position; the port can do one 2D slice or an invented noise, so label it an approximation.
  - Cost: it re-runs the whole `part_vertices` loop (1 to 2 ms per near Elite, estimate).
  - Needs the near mesh (cards get no flare). The killing shot gives no flare, as in OpenCE.
  - Drive intensity with `objfunc_compute` from `current_shield_damage`; the 3D noise needs a slice extractor.
  - **Effort:** M–L. **Win:** 3.
- **Camouflage (CAMO-ACTIVE / T4):** a50 only. Step 1 (S, [R]): wire `shadow_intensity`'s camo arg (`level.c:8959` passes 0.0f; OpenCE `render_objects.c:815-817`). Step 2 (M–L, [I]): a ghost via `draw_fade`.
  - Needs: a flat tint (matg tint recovered in `rasterizer_xbox_active_camouflage.c:477-900`), `force_mesh` (cards are opaque), held weapon alpha, matcap suppressed, and a camo ramp (+1/120 per tick, `units.c:5657-5716`) with a damage dip.
  - The aim-assist gate (`aim_assist.c:426`) needs the user's word.
  - **Win:** 2.
- **Hit flash from `jpt!` (HIT-FLASH):** Fade is `transition_function(fade, zero_scale_factor*time_left/duration)` (`player_effects.c:792-794`). Late curves start dim: very late 0.6 starts at 0.13.
  - Needs `weapons.bin` v7 or a side table, a priority/timer state and a new ONE/INVSRCALPHA header (alpha-0 tags can reuse the additive header).
  - Keep it at z about 1000, below the HUD; the cost is about 6 ms of GPU at AA 2X.
  - Dump the real `jpt!` blocks first.
  - **Win:** 2. **Effort:** M.
- **BSP vertex-colour LSQ fit (C2):**
  - A (S): texel-centre fix `u*w-0.5` plus an opt-in hue-preserving clip. The clip darkens the brightest vertices (the user has said "too dim in lit rooms").
  - B (L): global split then fit, padding masked, clamped CG solver, a10_space excluded.
  - C: depth 0 is a separate user decision.
  - **Win:** 2.
- **Baked radiosity bump light (C6 / L4):** An OpenCE restore (lightmap pass binds the bump map, `rasterizer_xbox_environment.c:757-764`), but the user rejected static relief. A/B option behind VIDEO MORE only. Bake the finished packed K/Q word per chunk. Floor chunks lose relief with a vertical grid light. Win 2.
- **Texel-density report (C7):** The report script (read-only) is fine. Promote only `poa-tile` on a10 at most. a30/b30 promotions are undone by `fit_shrink_one`. Rectangles have no mips. **Win:** 1.
- **Coverage-priority shrink (T4 texformat):** `fit_shrink_one` picks the LARGEST map; promotion by coverage needs a priority byte in `pak_texture.pad[]` (pad[0] is used by texcap) and a changed victim rule. **Effort:** L. **Win:** 3 only if T1/T2 land.
- **Mip-parity decode (TS4):** Stored Xbox mips must be decoded, not re-sharpened (double-sharpen). M effort. Histogram of sharpen/alpha-bias first; drop if mostly 0. **Win:** 1.
- **ACT-WEAPON-SI (self-illumination):** A bake only adds contrast (modulate cannot overbright). `vehicle_bake` reads `soso["color of emitted light"]` (`convert_bitmaps.py:226`), the radiosity field, not the self-illum fields (`animation color lower/upper bound`). Check whether the existing vehicle bake is a no-op or wrong for pelican/c_dropship. The real dark-room fix is drawing the existing additive inset-lights parts unlit, which needs a ruling (the 2026-10-19 full-bright decision).
- **Hero alpha/F7 sky rotation, sky xform reclaim:** tiny; do alongside S1.
- **PROPCOL (colour cache), LAZY1, MOD2 as written:** see rejections.

---

## Contested / needs a boot to settle

| Item | What is unsettled | Boot must compare |
|---|---|---|
| M1 mip D-adjust | Direction/strength unverified; Demul unverified | 1.00/0.75/1.25 on corridor floor, far wall, rifle; 1X vs 2X; shimmer pan |
| Supersample bit | Real-HW only; cost unmeasured | GPU % with weapon view, AA on/off |
| Trilinear | Flycast ignores two-pass; look/brightness on Demul unknown | Dark chunks, TR drops, shadow leak |
| PACE-1 | Lock vs predicted-flip; Demul vblank cadence | Histogram: alternation %, fps delta, cutscene audio sync |
| Vertical filter (VO2/C3) | One verifier dropped it, one revised it. KOS commit `71de553a` (2026-08-14) removed the progressive-mode filter as "very blurry"; 480i TV already has it | Not recommended; hidden debug probe at most, real HW |
| 640x240, RGB0888 | HW/timing and VGA/PAL unverified | Picture offset, signal, pool KB |
| LQ1 step 2, dual layer | Chicago combiner is a product; equal-z tie order | Falls look, TR drops on d20 |
| Planar fog, other maps | Cost of the a10a pass is unmeasured | FP_DETAIL ms, verts_left, far fog drop |
| B4 alpha bleed | Does the decoded source already carry bleed? | Pre-check script, 5 textures |
| Flare ray cost | `world_trace_sight` cost never measured | FXSPLIT, `trace_sight` counter |
| Texel expansion rule | Replication vs zero-fill | Flat 255 / 128 / ramp texel quad vs framebuffer |
| F7 `view_mat` vs axes | Camera shake changes the sky | A/B under shake |

---

## Do not bother (so it is not re-proposed)

- **Anisotropic filtering:** not in the hardware (point, bilinear, trilinear, supersample only); OpenCE has none.
- **Palette world textures, YUV422:** VQ is 1.5 to 3x smaller; YUV422 is the same size as 565 with unverified mip support. PAL8/PAL4 HUD saves only 82 to 120 KB and needs a loader rework.
- **UV mirroring:** half-width textures cannot carry mips.
- **Per-vertex fog for height fog:** the offset alpha is already used.
- **Contrast and saturation grades:** PVR blend factors cannot do them.
- **Punch-through list:** costs 134 to 538 KB of VRAM, PT_ALPHA_REF is never written by KOS, and the "unlock detail on kind 3" claim is false (OP draws before PT). Revisit only on an observed foliage defect.
- **Sprite primitive** (draw_fx, decals, cards): the same swap on HUD pips did not move cost (`PERF_NOTES.md:176-190`); FX bucket 0.0 to 0.1 ms; decals/cards are non-parallelogram.
- **TA/vertex DMA:** no CPU saving (SQ is already async), about 3.8 MB RAM, DMA starts only at `scene_finish`, rejected in `PERF_PLAN.md:309`. The SH4ZAM `pvr_dma` example wins on in-place clipping, which this renderer does not need.
- **Per-pixel lightmaps on every BSP:** 0.7 to 1.3 MB of VRAM, plus the 18,000-vertex TR budget.
- **Light-cone and two-volume modifier volumes:** one scale register, binary state.
- **Camouflage refraction, bloom by RTT, `fb_tex`:** need render-to-texture or readback; the earlier RTT test rendered the whole world at 25% and measured slower; 640x480 non-AA only.
- **Sky/sun-glow convolution:** not portable; keep the invented disc.
- **Dcalc bit:** not exposed by KOS, passthrough unverified, low value. **UV clamp on atlas sheets:** only the whole-map needle contrail sheet; inter-sprite bleed needs half-texel rect insets (data).
- **VQ for sphere maps:** VRAM only, three runtime refusals (`ENV_SPHERE_BAD_FLAGS`, `level.c:3692`, `env_probe.c:14`).
- **Level-0-weighted VQ, auto-raw, dither before VQ, mip sharpening:** measured neutral or harmful.
- **Per-vertex rim light (L6):** the user removed offset-colour sheen ("looks stupid", `PERF_NOTES.md:1515-1530`). **Flashlight specular (L5):** no floor glint (N·V about 0.1 to 0.2 at normal view), needs a converter column.
- **Lazy-transform facing pre-pass (LAZY1):** net about 0 after the xfp_loop rewrite. Per-pixel claim of 3 ms used the pre-rewrite 1.7 us.
- **PROPCOL colour cache:** the state hazards (float `o[5..7]` for clip, dyn/head_ss/texanim post-passes) outweigh a roughly 1% gain.
- **MOD2 as written:** matcap/glass/env do not use the generic loop; the detail loop is already light; the real cost is per-triangle `emit`, unmeasured.
- **`-O3`/LTO (FLAGS, C7):** no source gives an -O2 to -O3 speed number (SH4ZAM tips are about code size vs -Os); host tests cannot validate SH4 codegen; icache 8 KB.
- **Frame governor (PACE-7) as a far-clip trim:** fog regime jumps, no effect in cutscenes, pipelined T model wrong; OpenCE has no 4-in-15 rule for quality.
- **768x480 modes, field rendering, triple buffering, temporal jitter:** rejected in the video review.
- **UI1 step B, MOD1 triangle-loop change, C3 SQ vertex copies, F7 as a standalone win, SORT coherence:** save under about 1 ms or add risk.

---

## Cross-cutting notes
- **Round-1 conclusions this audit overturned:**
  - The "darkening by truncation" story is unverified (it depends on the expansion rule).
  - "No re-transform" for a second pass is false across the OP and TR lists.
  - `surf_xf_chunk` reuse is within one list only.
  - "Cards share the converter alpha path" is true only for `mip_chain`, `pack_pixels` and `vq_encode`.
- **Stale citations:** `level.c` is being edited by peers; many line numbers drift by about 10 to 30. Re-grep function names before editing.
- **Required for every runtime item:** state the OpenCE trace (source path, function) in the change description; keep the confirmed, hypothesised and adapted parts distinct (AGENTS.md).
