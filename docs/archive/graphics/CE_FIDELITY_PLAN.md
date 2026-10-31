# Fit more Halo CE into Halo DCE: 14-item plan

## Context

User list of 14 gaps (red alert lights, steam/fire, screen glow, animated textures, glass, shadows, SA2 hero shadows, splashes, Warthog sounds, gun sounds + needler, a30 opening dark, a30 Banshees frozen, all vehicles, x10 Autumn cutscene). 14 research agents traced OpenCE + port; two skeptics per item checked 13 of them (x10 skeptics cut short). Raw reports: workflow journal `wf_c63c1680-5f3`.

Big finding: most items share **one missing OpenCE mechanism: object attachments** (`objects.c attachments_new`: ligh / pctl / effe / lsnd on a model marker). Port exports placements as model + transform only, so lights, steam, fire, screen light never exist. Build once, many items fall.

Rules kept: OpenCE authoritative, SH4ZAM math, read `PERF_PLAN.md` before render work, README Video settings + `docs/CONTROLS.md` + `menu.c video_presets` change together, build `out/halo-dce-dev.cdi`, user boots, never promote alone.

## User rulings (2026-10-21, this plan)

1. **Settings: pack into existing rows, no HALOCFG grow.** New values inside existing bytes:
   - OBJECT LIGHTING: Simple / Lightmap / **Lightmap + lights** (new value 2 = dynamic lights).
   - PARTICLES: 32 / 64 / 128 / **Xtreme** (new index 3: OpenCE emitter counts, splashes for all). Today Fidelity = Xtreme = index 2 (`menu.c:61-62`); Xtreme preset moves to 3. `VIDEO_PARTICLE_COUNT` 3 → 4.
   - OBJECT SHADOWS byte: low bits count (0/4/8/16), high bits style (DISC / CAST / VOLUME). Check `settings.c:117-132` migration keeps old saves.
2. **Modifier volumes reopened: ground + self-shadow.** Overrides `docs/archive/graphics/DC_VISUAL_WINS_PLAN.md:90` ("shadow volumes deferred"): record the ruling there. 7b self-shadow is a labelled departure (OpenCE objects never receive object shadows).
3. **Screen glow: OpenCE only.** Real ligh light + senv self-illum. No invented card (keeps 2026-10-20 card rejection).
4. **Autumn: reverse 2026-10-18 ruling.** Split a10_space lightmap every tier + per-pixel lightmap layer on Fidelity/Xtreme.

## Root causes (short)

| # | Item | Why broken today |
|---|---|---|
| 1 | Red alert light | No dynamic lights. Alert light = mach 1730 (19 a10/x10 rows), spins via `devices.c:237-243`, ligh 1739 never exported. CORRECTED by phase B2 (tags read): OpenCE's wall light does NOT sweep: ligh 1739's gel yaw / pitch / roll function is `one` (no turn) and scenery / devices never reconnect lights (objects.c:3866), so the walls get two still gel spots. The spin seen on Xbox is the LENS FLARE (ligh 1737, not dynamic, read at the moving `lens flare` markers each frame): the port has no lens flare renderer yet (left). A light whose marker is missing falls back to node 0 (objects.c:1952-1990), not a build error. |
| 2 | Steam / fire | pctl/effe attachments dropped, emitter scenery is an invisible marker mesh, `fx.c` one-shot only. a10: 22 burning_flame + blam_steam_1/2, cryo_explosion_steam_1, blam_steam_flame_1. Cryo opening is a10a gameplay, not cinema mode. |
| 3 | Screen glow | Display (model 1704: 10 additive sotr, 1 alpha sotr, 1 sgla) has a 1 wu blue ligh 1722; nothing reads it. OpenCE screens are unlit (`shaders.c:250-345`), port room-shades them (`level.c:4848`). `convert_bsp.py` drops senv self-illum. |
| 4 | Animated textures | Converters drop `map_animation`; uv = uv*scale only. OpenCE = per-frame UV transform from periodic functions incl. r_center rotate (`shader_texture_animation_evaluate`). Banshee shaders static by data. |
| 5 | Glass | Flat 28% wash, fixed colour, no Fresnel; reflection paths skip kind 4 (`level.c:7506, :5383, :3085`); no cube/tints exported. |
| 6 | Oval shadows | Box footprint on model axes, slid along slanted vector onto one plane (`shadow.c:42-63`). |
| 7 | SA2 shadows | SA2 = small closed cheap-shadow prims per limb (feet, hands, head), one global intensity, no light dir. Port has no OP_MOD list. FP Chief is never a placement: hero shadows show in cutscenes and seated only. |
| 8 | Splashes | Footstep port played sound half of `material_effect_new`, dropped effect half; vehicle slip effects dropped. CE foot tags carry an effect on water only; dust/sparks come from vehicle tyres. b30 keeps only materials 7, 28 (sand under 1%). a30/b30 actors have no foot table (`export_footsteps.py:61 AI_MAPS`). |
| 9 | Warthog sounds | Solver computes suspension shift and dv, throws away. Tags 1407/1408 in a30 sfx_common, never played. No vehicle damage. |
| 10 | Silent guns, white needles | `sfx_areas.py` reach walk misses needler (b30), rocket (c10, d20), shotgun (d20). Preload skips projectile/impact/AI-only sounds; hunter falls back to pistol pop (`level.c:10597`). Plasma charging effect and needler super-combine detonation sound not exported. Needle = invented magenta streak (from SPEC.md:140); real needle model 2602 IS converted (a30 models.json) but unused. |
| 11 | a30 opening dark | Sky drew first map (star mask). Fix in 2026-10-21 image, **boot pending** (rule "picture is last map" still HYPOTHESIS: stages chain). a30 is dusk by data. Fire = item 2 (9 smoldering_debris within 3 wu of the pod, 54 on map, pod_of_death smoke, intro_pod retro rockets). Missing: `observer_check_penetration`, near clip op. |
| 12 | a30 Banshees frozen | Pass Banshees end path in HOVER until pass_mouth; mid Banshees never ordered. No pilot AI, no vehicle weapon, no hull hit volume. Engine loop stays on. |
| 13 | All vehicles | Warthog, Ghost (solver G1, wiring G2), Scorpion (tank solver 9c P5b) and scripted ships coded, none booted. Missing: player Banshee flight, Wraith AI mortar aim, solids, rider clips, jets, damage/wrecks past the first slices (docs/archive/feature/VEHICLES.md). Caps raised: `VEHICLE_TYPES_MAX 12` (`level.c:7081`), `VEHICLE_MAX 36` (`vehicle.h:17`). |
| 14 | x10 Autumn | Hull = a10_space BSP, drawn, but unsplit per-vertex lightmap: 44-65% hull verts near black on black sky. Ring-only opening shot is OpenCE-correct. No Covenant ships in x10 (battle_start never called). |

## Phases (one boot each, order bisects)

**Phase 0 — boot, no code.** User boots image 2bbf003 (13:22): a30 opening sky (11), a30 vehicle stack, x10 shot ~tick 600 with VERBOSE (14). Plus a 1-volume modifier test image for Phase H (does Demul draw cheap shadow?).

**Phase A — quick fixes (S/M).**
- A1 guns: `sfx_areas.py` roots = every weap in `export_weapons.ORDER`, every actv in palette, their proj; build fails when a weapons.json sound (`fire`/`misfire`/`empty`, fp, melee, projectile, response, grenade) is unassigned. Export super-combine detonation + charging effect sounds. `level.c` preload (~:12114): AI triggers, projectile/response/grenade sounds. Rebuild sfx all maps; check AICA budget per BSP.
- A2 needle: draw real model 2602 (`needler luminous`, additive) + `needler contrail` sheet trail; keep streak as fallback (sheet upload failure sticks per BSP, `level.c:6787-6792`). Stuck needles static glow (OpenCE), drop invented pulse.
- A3 Warthog: `vehicle.c` keep OpenCE events (shift > 0.3, |dv| > 0.02, gain (dv-0.02)*45.45); `vehsound.c` one-shot path; `vehicle_audio.py` DCVF v2 shot table, tags in per-BSP `vehc<n>` block (no re-bake).
- A4 shadows DISC/CAST: `shadow.c` circle basis rho = max(hx,hy) for bipeds (vehicles keep box); DISC straight down (Performance/Balanced, departure), CAST along OpenCE vector (Fidelity). Feather tune. Style in OBJECT SHADOWS high bits.
- A5 a30 opening: compile `cinematic_set_near_clip_distance` (`campaign.c:493` validator range); port `observer_check_penetration` for relative camera (no rotation change: OpenCE eye = centre + raw point).

**Phase B — object attachments core (L). Items 1, 2, 3, 11, 13.**
- `tools/assets/export_attachments.py`: one walk (pattern `export_vehicles.py:437-446`) per placement + scripted object: type, marker (missing marker → build error, OpenCE emits nothing), scale function, object functions → `bsp/<name>.att` + `attachments.json`. Effect `environment` vacuum never emits (`effects.c:2595-2631`).
- B1 emitters (2, 11): `fx.c` emitter ring (pctl state + creation-rate carry; effe events per tick), OpenCE radius lerp + fade, point-physics drag `t = dt*friction*r² / ((m+air)*r³)`. Attached pctl stays white (not relit). Sheets are 2 sub-bitmaps each (flame 6+3, steam 36+28): sheet model must take both. Gate on object-function activity. Cull nearest N in PVS (freeze timers off-screen = departure). New `FX_TIMED` slot for emitters. PARTICLES: 32 → 4 emitters ... Xtreme all in PVS.
- B2 dynamic lights (1, 3, + effect lights `light_new_unattached`, vehicle headlights already exported unused): `src/dynlight.c/.h` portable, frame list cap 16, OpenCE pick (2 per object, reach d < r_obj + r_light), per-vertex `colour * sat(N.L) * (1 - d²/r²)` in `part_vertices`; BSP via `world_oct_normal`. OBJECT LIGHTING value 2 only (Fidelity: objects + BSP in radius; Xtreme same + bigger BSP budget). Alert sweep: spot cone rotated by the gel yaw function (adaptation of per-pixel gel cube).
- B3 screens (3): sotr/schi parts without the lit bit drawn flat at the 2026-10-19 tuned brightness (not full white); senv self-illum side blob in `convert_bsp.py` (monitors / monitor glow bitmaps need the xiso).

**Phase C — texture animation (M). Item 4, feeds 13, 14.** 40 B texanim record: DCMD v3 (`convert_models.py`; amend `PERF_PLAN.md` Phase 10 which reserved v3), DCBS v7 side table (header has only 4 spare bytes: grow it, keep @0..@123). `src/texanim.h` OpenCE periodic functions incl. r_center rotate. Hook both BSP lists (animated senv are opaque), models, sky (`gsky_draw`). Object functions reuse `vehsound_eval_functions` / `vs_derive_flight` (jets on while a recording plays: `recorded_animations.c:747`). Decide: replace invented glows (2026-10-19) with tag functions — ask user at Phase C.

**Phase D — glass + splashes (M/L).**
- D1 glass (5): `env_reflect.py glass_env_source` (sgla cube, perp/para tints, background tint; sotr cube glass), `convert_bsp.py` kind-4 env row, `convert_models.py` kind-4 env record, `ENV_LEVEL_GLASS`. Runtime: tint pass with Fresnel alpha; Performance/Balanced matcap chrome; Fidelity/Xtreme baked sphere-map reflection, via REFLECTIONS rows.
- D2 splashes (8): `tools/assets/export_matfx.py` → `matfx.bin`; `src/matfx.c`; hooks `footstep.c emit()` (stub in footstep_test) and vehicle slip ring sized 4 ticks × awake × 9 points. Extend `AI_MAPS` to a30/b30. PARTICLES tiers: 32 player water; 64 + ridden tyres; 128 all in 10 wu; Xtreme OpenCE counts. No foot dust (not CE).

**Phase E — x10 Autumn (14).** `convert_bsp.py BSP_SPLIT_DEPTH['a10_space']` 0 → 2; Fidelity/Xtreme per-pixel lightmap layer through detail pass (7 a10_space lightmap pages VQ); restore `glory_halo` destroy at tick 440 (`build_cinematics.py:782-797`); exhaust via Phase C; shot-list test. Watch vertex budget (TA buffer ~1.92 of 2 MiB).

**Phase F — Banshees (12).** 12a hull sphere hit in `gameplay.c find_hit` (registered hook), `vehicle_t.body` (checkpoint: a50 save margin 61 B, may force SAVE_VERSION 7), pilot pass-through, existing wreck fall. 12b fighter kinematic solver + OpenCE 3D firing positions + Banshee bolt via W8 pool. Check Banshee phys radius (old vs new fighter law).

**Phase G — vehicles everywhere (13).** First raise caps (types, sound types, VEHICLE_MAX per map census). V1 vehicle weapons (weapons.bin **v6**) → V2 damage, wrecks, run-over (`objects_in_sphere`, push before damage), un-flip (`players.c:4100-4162`) → V3 slip/crash fx (D2, A3) → V4 Ghost (scout; b40 ghost 520 tris) → V5 Scorpion → V6 AI drivers (vehi flag bits 8/11-14) + `ai_vehicle_encounter` → V7 Wraith → V8 player Banshee → V9 solids into bipmove features (`objcoll_gather`) → V10 rider clips → V11 jets (Phase C + `create_ghost_effect`). Rollout a30, a50, b30, then b40..d40 modules.

**Phase H — modifier volumes (6 VOLUME, 7a, 7b).** OP_MOD bin on (`level_pvr` opb_sizes[1]), cheap-shadow bit on BSP opaque headers; one `pvr_set_shadow_scale` per frame; charge mod tris (64 B each) to the list vertex budget.
- 6 VOLUME (Xtreme): 12-tri prism per caster along shadow vector.
- 7a heroes (Fidelity: Chief, Keyes, Johnson = marine_armored variant 100; Xtreme: speaking characters; Cortana never): SA2-style closed prims from `model_bounds` node spheres (cap 14 nodes, ~280 tris), cutscenes + seated only. New `src/shadow_volume.c/.h`.
- 7b self-shadow: hero headers also get the mod bit. Departure. Check washout with armour reflections (env/matcap passes over darkened base).
- VRAM: 70 KB at 320x240 AA2X, ~262 KB at 640x480 AA2X (~15% of pool): volume style 640x480 only if VERBOSE TEX shows room.

## Still open (ask at that phase)

- Tag dump needed before B/D/F: `python tools/assets/halotags.py dump` for ligh 1737/1739/1722, mach 1730 attachments + functions, sgla 1452, emitter pctl/effe (smoldering_debris, lingering smoke, retro rockets, steam), Banshee coll 1455 / gun 1497, `poa engine exhaust` 3350.
- Phase C: keep invented glows or tag functions.
- Phase F/G: crash damage kills riders (gameplay change) — yes/no.

## Verification

- Host tests (`PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest discover -s tests`): new `test_attachments.py`, `dynlight_test.c`, emitter cases in `fx_test.c` (via `test_fx.py`), `texanim_test.c`, `test_glass_env.py`, circle cases in `shadow_test.c`, `matfx_test.c`, `shadow_volume_test.c` (closed prims, near clip covers), `test_vehicle_audio.py` v2, sfx unassigned-weapon gate, `settings_test.c` (packed bytes + old-save migration), `menu_test.c` presets; guards: a10.dccp md5, .pl hash test (`test_placement_overrides.py`).
- SH4 compile: `tools/build-game.ps1` → `out/halo-dce-dev.cdi`. User boots one phase per image; log in `docs/PERF_NOTES.md` / `docs/ROADMAP.md`.
- Docs per phase: OpenCE trace + departures (docs/archive/audio/AUDIO.md, docs/archive/campaign/CAMPAIGN_PRESENTATION.md, docs/archive/feature/VEHICLES.md, docs/archive/graphics/DETAIL_MAPS.md); README Video settings + CONTROLS.md for every new value; record rulings 2 and 4 in docs/archive/graphics/DC_VISUAL_WINS_PLAN.md / PERF_NOTES.md.
