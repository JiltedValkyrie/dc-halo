# Dreamcast visual wins: verified claims + implementation plan

2026-10-20 audit. Later user explicitly requested native PVR bump replacement and OFF residency fix; implementation now documented in docs/archive/graphics/DETAIL_MAPS.md and PERF_NOTES.md. Earlier deferred-bump decision below is historical.

User latest evidence: GPU usually ~10%, maximum seen 35%. Treat as user observation, not new measured capture. Old 6-10% number belongs to Boot A (`docs/PERF_NOTES.md:45`), not latest boot. GPU headroom real; extra geometry still costs CPU transform/submit. GPU percentage alone cannot isolate vertex transform from animation, visibility, submission or simulation.

User explicitly allows invented graphics here: compensate Dreamcast sacrifices with cheap visual improvements. Thus artistic grade/cards allowed within this work. Keep OpenCE source behavior separate from deliberate port choices. Existing M8 phase order and boot gates remain; this plan supplements `PERF_PLAN.md`, does not silently replace it.

## Claim audit

| Grok idea | Verified result / decision |
| --- | --- |
| Anisotropic + trilinear: one flag | Wrong as proposed. Installed KOS exposes nearest, bilinear, trilinear pass 1 and pass 2; no anisotropic selector. No verified one-flag anisotropic route. Trilinear needs complementary passes, extra submissions and correct blending. Keep bilinear baseline; park full-world trilinear. Do not claim hardware universally incapable of anisotropy from API absence. |
| Dither on | Already on. `level_pvr_start` and `menu_pvr_start` choose RGB565. Installed KOS `video.c:302-307,359` enables dither for RGB565; `pvr_init_shutdown.c:156` leaves framebuffer config to video setup. No game override found. No visual gain from adding redundant enable call. |
| Mip bias | Real low-CPU candidate. Current headers use KOS normal bias. PVR uses encoded positive factors 0.25..3.75, normal 1.00, not signed Xbox-style LOD numbers. Only mipmapped textures benefit. Sharper sampling can INCREASE shimmer; bias cannot restore detail lost to texture caps or compression. Calibrate direction/strength on actual output before choosing defaults. |
| Palette swaps | Hardware supports palettes; current pak/runtime does not. `pvr_format` only handles 1555/565/4444 plus VQ. Needs converter, format, loader and palette ownership work. PAL8 halves raw 16-bit texel storage, but can be larger than existing VQ (one index per 2x2 texel block plus codebook). Four 256-entry palettes share 1024-entry hardware palette RAM; format/global updates and in-flight frames need care. Not first patch. |
| Fullscreen multiply grade | Feasible: one untextured four-vertex strip, two triangles; no RTT or texture allocation. Fullscreen fill/blending still costs GPU. RGB factors <=1 only darken/tint; cannot brighten, lift black or implement true contrast/desaturation grading. User permits invented palette here. Candidate, neutral default until comparison. |
| Eight light cards | Feasible bounded geometry, not zero CPU. Selection, projection, clipping, occlusion and fades matter. PVR depth can hide a card behind opaque geometry but does not implement smooth source visibility/occlusion fading. Auto-sort removes an explicit CPU depth sort for suitable TR content; overdraw and tile/list work remain. No 'stack freely' promise. |
| Offset-colour specular | Hardware supports texture result + interpolated offset RGB. Already used by `sheen_chunk` / `sheen_part`; PVR does not compute lighting vectors or specular response. Per-vertex colour work stays CPU. Existing BASIC reflection slowdown and caching fix documented in PERF_NOTES. Extend selectively only after measuring. |
| Heroes-only real reflections | Sensible optional port tradeoff, not a description of current code. World FULL already filters reflective materials, distance and vertex budget; not whole BSP unconditionally. Visor remains real reflection path; current ring sheen is a deliberately cheap additive mask. Preserve current controls first. |
| Punch-through foliage | Valid hardware technique; not free. PT list currently disabled. New list consumes OPB/tile memory and needs material routing, alpha threshold, depth semantics and all video-mode checks. PERF_PLAN explicitly defers migration; keep deferred unless measured problem warrants revisiting. Glass/shields/smoke keep their appropriate blend modes. |
| No bloom/shadow-map RTT | Agree for this batch. Reduced-resolution RTT previously measured slower; that experiment is not proof every possible RTT effect always loses. No new RTT allocation needed here. |
| No modifier-volume actor shadows | Keep present soft shadows. CPU extrusion/list cost plausible. 'Break on bumpy BSP' not established hardware limitation; no verified evidence for blanket claim. |
| No per-pixel bump because GPU cannot | Reason wrong. KOS includes native `PVR_TXRFMT_BUMP`, `pvr_pack_bump`, and a working bumpmap example. This is not Xbox programmable DOT3/cubemap shading. Tangent/light setup, texture memory and extra compositing make it separate work. Keep current relief approximation for this batch. |
| Keep near detail only | Agree with bounded detail work; already distance-gated. Extra passes still submit vertices. No new every-wall pass. |

## Evidence checked

Project paths, current checkout:

- `src/level.c:85,106`: normal/FSAA PVR configs; PT list absent.
- `src/level.c:528` `pvr_format`, `:538` `make_headers`: formats, bilinear/mipmap flags, blend variants, offset-colour detail fade.
- `src/level.c:1725` `sheen_chunk`, `:4885` `sheen_part`: CPU-computed sheen; cached world path.
- `src/level.c:4749-4754`: visor reflection header and mip chain, explicitly intended to reduce shimmer.
- `src/level.c:6663` `draw_world_reflections`: FULL only, distance/material/vertex gates.
- `src/level.c:7210` `level_pvr_start`, `:7227` `menu_pvr_start`: RGB565 setup; `:7799-7802`: table fog uploads.
- `src/level.c:7622`: ring additive sheen-mask adaptation, not a true ocean reflection pass.
- `tools/assets/convert_bitmaps.py` `convert_tag`, `vq_encode`, `pack_pak`: existing conversion/format pipeline.
- `docs/PERF_NOTES.md:681-712`: reflection costs, BASIC slowdown and cache response. `:756` onward: FSAA pending validation; test combinations, do not assume old GPU headroom survives every setting.

Installed KOS root: `<KallistiOS>`.

- `kernel/arch/dreamcast/hardware/video.c` `vid_set_mode_ex`, `vid_set_dithering`: dither default above.
- `kernel/arch/dreamcast/include/dc/pvr.h:91-106`: mip bias encodings. `hardware/pvr/pvr_prim.c:182`: normal default; `:79`: header packing.
- `kernel/arch/dreamcast/include/dc/pvr/pvr_header.h:120-137`: offset RGB and two trilinear modes.
- `examples/dreamcast/pvr/bumpmap/bump.c:95-112,185`: native bump setup and packed lighting parameters.

Public cross-check: [KOS header source](https://kos-docs.dreamcast.wiki/pvr__header_8h_source.html), [KOS texture context](https://kos-docs.dreamcast.wiki/group__pvr__ctx__texture.html). Installed source governs actual build.

OpenCE root: `<OpenCE checkout>/source`.

- `interface/interface.c:683-732` passes tag/script/zoom/flashlight-controlled screen-effect parameters through `rasterizer_screen_effect`; `rasterizer/rasterizer.c:1007` forwards to `_rasterizer_screen_effect`; `rasterizer/xbox/rasterizer_xbox_screen_effect.c:554-582` gates convolution, enhancement, desaturation and video effects. This does NOT establish Grok's fixed tungsten/sun/purple sky palette. Proposed grade deliberately invented, user-authorized.
- `structures/structure_lens_flares.c` `structure_lens_flares_place` -> `build_structure_lens_flares` (`:142-165`); `:235-270` selects shader-authored flare references and spacing, skips absent references. `render/render.c:418` invokes `rasterizer_lens_flares_draw` after screen fog. Confirms authored flare sources, not eight nearest arbitrary lights. Runtime occlusion/size/fade trace still required before claiming source-faithful flare implementation.
- `rasterizer/xbox/rasterizer_xbox_water.c:1015-1025`: water ripple LOD bias comes from shader data. `shader_transparent_generic_preprocessor.c:430-432` rejects nonzero bias on that transparent-map route. No evidence for universal negative weapon/visor bias policy; proposed policy is Dreamcast adaptation.
- `rasterizer/xbox/rasterizer_xbox_environment.c` reflection/specular paths and current port comments establish separate material-driven reflection work. No source mandate for heroes-only reflections. Retain existing adaptation unless measurements justify changing it.

## Implementation sequence

### V0: fresh comparison baseline, no visual change

Follow current M8 boot progression. User boots current dev image; record identical scene/camera/settings before candidate changes: PoA corridor with grazing floor, weapon close-up, fog/sky gradient, reflective room, foliage and FX-heavy firefight. Record frame/worst ms, GPU ms (also %), BSP/models/other/wait, transformed/submitted vertices, VTX and RAM/VRAM peaks. Include 1X and 2X AA where available. Log user results in `docs/PERF_NOTES.md`; never invent boot numbers.

Dither needs no patch. If banding remains, determine source: low-bit/compressed texture, vertex lighting, fog table or final framebuffer. Final dither cannot reconstruct already-quantized texture gradients.

### V1: material-role mip-bias experiment, small effort

1. Inventory mip flags and shared bitmap uses for world, weapon base, visor environment and UI. Keep UI/non-mipmapped assets unchanged. One bitmap can serve several roles: do not mutate its shared header globally for a weapon-only effect.
2. Add bounded role-specific header variants or patch a local header copy at draw setup. Touch `make_headers`, model base/reflection header selection as needed; avoid per-vertex branches and texture duplication. Preserve blend/fog/specular bits.
3. Compare normal 1.00 with adjacent encoded 0.75 and 1.25 candidates. Establish which direction sharpens on target; do not map signed LOD values by guess. Retain normal visor initially because existing chain fixes shimmer. Test weapon sharpening and world stability independently.
4. Ship only visible improvement without worse motion shimmer or repeatable CPU/frame regression. If neither candidate helps, keep normal; no obligation to ship a placebo.

### V2: cheap grade prototype, small effort

1. Add untextured multiply quad using source DESTCOLOR, destination ZERO, depth writes off, fog off, explicit final overlay depth/order. Four submitted vertices, no transforms, textures or RTT. Validate ordering against autosorted world TR, first-person weapon, HUD, menus, letterbox, screen flashes and fades; call order alone does not guarantee TR order.
2. Keep neutral identity RGB=(1,1,1); prototype mild authored PoA/outdoor/Covenant RGB multipliers as deliberate art choices. Select from map/sky metadata, never arbitrary filename substrings. Default unknown maps to identity. Start world+weapon grade before HUD; user comparison decides palette strength.
3. Grade necessarily also multiplies already-rendered fog/sky. Check black crush, colour readability, dark rooms and additive plasma. If multiply cannot achieve desired warmth without losing detail, reject that palette; do not silently add RTT or more passes.
4. First compare identity vs one mild PoA palette with all other settings fixed. Keep palettes data-driven. No promise all three looks ship without visual review.

### V3: small authored light-card experiment, medium effort, conditional

Only after V1/V2 and M8 measurements leave room. Export existing flare markers/shader colour/size data where possible. For invented practical lights, author explicit metadata rather than infer every emissive surface as a lamp. Reuse a suitable resident sprite, or account for one shared small texture.

Cap eight visible candidates (32 vertices/16 triangles), bounded selection with hysteresis to avoid popping. Apply cluster/frustum/distance gates before projection; depth-test opaque occlusion, clip near plane, disable depth writes, preserve source blend intent. Source-visibility fading needs a separately budgeted solution; avoid unbounded new collision rays. Check wall leakage and partial occlusion. Reuse existing muzzle/plasma FX where present; never double their brightness accidentally. Check SH4ZAM APIs before any new vector/interpolation math.

### Later only, each with separate gate

- Selective existing sheen reuse on one small weapon/material: preserve masks; profile per-vertex cost and interactions with offset-colour fades. No blanket metal-prop enable.
- Hero trilinear experiment only if sampling V1 fails and extra submits fit. Cache transformed vertices where safe, still count second-pass TA bytes and GPU work. No BSP-wide rollout.
- Palettes only after real asset-size report proves net gain over current VQ, including mip chains/palette management. No arbitrary palette animation unless authored or deliberately designed.
- PT foliage remains outside approved M8 work; reopen only for observed correctness/GPU problem with explicit memory accounting. Native bump/RTT/shadow volumes remain deferred. **Overridden for shadow volumes (project ruling 2 of `docs/archive/graphics/CE_FIDELITY_PLAN.md`, 2026-10-21): modifier volumes reopened, ground shadows + hero self-shadow (Phase H, `src/shadow_volume.c`, `docs/archive/campaign/CAMPAIGN_PRESENTATION.md` "Shadow volumes").**

## Checks and delivery

Separate V1 and V2 commits/boot comparisons; V3 conditional. Build only `out/halo-dce-dev.cdi`; user boots, user approves promotion. No emulator launch by agent.

Run meaningful affected host checks and required project suite when implementation lands. Add format/role-isolation tests only where logic warrants them; screenshot/motion boot checks establish visual result. Acceptance: visible gain, no repeatable frame-time regression beyond baseline variation, no new allocation failures/list overflow, no broken fog/HUD/blends, no worse weapon shimmer. Reject any candidate failing those gates.

Any exposed option/default/preset change must update `README.md` Video settings, `docs/CONTROLS.md`, menu hints and `video_presets`/`video_apply_options` together. No final numeric preset until measured comparison. Record invented graphics as authorized Dreamcast art choices, not OpenCE fidelity.
