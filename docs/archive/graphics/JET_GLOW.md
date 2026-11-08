# Jets and light glows: procedural additive draw (design; plume fix section 9)

Written for: the lead, dc-halo-parity (Xbox look authority), dc-halo-graphics (Dreamcast budget authority), and the gallery owner.

Status: DESIGN. No code yet. Review asked from parity and graphics before implementation. Tracker: docs/plans/FEATURE_GAPS.md F57 (jets / volumes look) and F59 (gallery feedback).

## 1. Why

Her direction, 2026-10-30: volumes (the fade-when-parallel texture path) are not going to get us where we want. Give the Pelican / dropship / fighterbomber jets and the light cones, volumes, teleport rings and foglights the same style draw as the Cortana holo emitter and the Autumn engines: procedural, additive, colour ramp, soft falloff, shimmer. She controls the look with tuners: texture opacity, key colour push / crush, tint, length, softness, core, shimmer speed, size, per-effect on/off.

## 2. How the existing styles draw (what we copy)

All paths below are confirmed by reading the source; line numbers are in src/level.c unless noted.

- **Colour ramp (SH4DER-CORE).** third_party/sh4der-core/include/sh4der_core.h:125 `sh4der_ramp_colours(avg, white, edge, core)`: from a texture's average colour, EDGE = hue at saturation x EDGE_SAT, CORE = hue at CORE_SAT, both full value. A vertex of level k takes mix(EDGE, CORE, k^2) x k: dim parts saturated, peaks white-hot. This is the "key colour" that she wants to push or crush.
- **Per-vertex ramp draw.** third_party/sh4der-core/include/sh4der_blade.h:146 `sh4der_blade_argb_ramp(frame, edge, core, a, xyz, stride, out, out_stride, count)` packs the ramp colours with alpha `a`. Untextured, additive header (level.c sh4der_header, line ~686).
- **Cortana holo emitter.** third_party/sh4der-core/include/sh4der_holo.h: a chest core at a fixed bind point. Load time: per-vertex weight 0..63 from bind distance (`sh4der_holo_weights`). Per frame: a 64-entry colour table from breath (`sh4der_holo_prepare`). Per vertex: one table lookup (`sh4der_holo_argb`). Body alpha-blended, texture modulated. No clock, no flicker term, no vertex movement (the file says so). Constants SH4DER_HOLO_* at sh4der_holo.h:24-33.
- **Autumn engine exhaust (XF_ENGINE).** level.c:3675 notes it is self-lit, not baked light. Mode at level.c:3851: `k = engine_gain * (0.86 + 0.14 * sin(fx_time * 9 + (x+y+z) * 2.3))` gives a shimmer that runs along the plume (phase follows the vertex). engine_gain is set in update_glow_time at level.c:3726 as 0.58 + 0.07 sin(t * 3.1). Applied at the call site, level.c:4301 (`space_engine_shader`).
- **Current jets (volumes path, being retired as the look).** facing_fade_vertices (level.c:9864) does a per-vertex |N.V| fade for additive parts with TEXANIM_FADE_PARALLEL. This is what the Xbox fade-mode does (OpenCE rasterizer_xbox_transparent_geometry.c:2769-2782, combiner constant 0x05), but it draws the baked texture, which looked like flat white planks in gallery-17 (screenshot images/29.png vs Xbox images/30.png). Owner: graphics. We do not delete it; see section 6.

## 3. The new draw (proposed)

New files, nothing in them shared with the volumes code:

- `src/jet_glow.h` / `src/jet_glow.c`: the tuning struct, the defaults, and the draw.
- Tuning struct `jet_glow_t`: opacity (0..1, alpha of the ramp), key gain (push), key gamma (crush: gamma > 1 pulls the mids dark), tint (rgb multiplier), length (world units, along the axis), softness (falloff power across the radius), core (white-hot centre weight), speed (shimmer clock scale; 0 holds still), size (radius scale), on/off.
- Shape: a cone or a camera-facing quad strip from `origin` along `dir`, `length` long, `radius` wide at the nozzle (the LARGER end of the authored plume, parity 2026-10-30). The far end does NOT taper to 0: it is authored at 0.57-0.65 of the nozzle radius (jet 0.57, hover 0.65), and the plume vanishes by fading. Vertices carry a level k: 1 at the nozzle centre, falling to the rim and the far end. Level goes through the ramp (section 2) and the tuner gain / gamma, then the per-vertex shimmer from XF_ENGINE (sin along the length, phase from the vertex position).
- Draw: `void jet_glow_draw(const jet_glow_t *g, const float origin[3], const float dir[3], float length, float radius, float level, uint32_t tick)`. `level` (0..1) comes from the caller's own gain (engine thrust, ENERGY, hover, light on). `tick` drives shimmer. Output: one additive strip, no texture (or the existing soft texture modulated by the ramp if she wants it; decided after her look test).
- Defaults (parity's measurements on the Xbox crop, 2026-10-30): hot spot white-pink (rgb about 0.58-0.71 / 0.53-0.66 / 0.55-0.69, saturation 0.07-0.09); plume body lavender-blue (about 0.53/0.55/0.65 at the top, 0.42/0.48/0.57 mid; saturation 0.19-0.26, hue 219-230); pale lower part (0.68/0.73/0.77, saturation 0.12). So the ramp EDGE is low-saturation lavender (about 0.2-0.25), CORE near white with a pink tint, not a strongly saturated edge.
- Width: half-max width falls mildly from 101 to 68 px over the plume, with soft feathered sides (consistent with the 0.57-0.65 tip ratio).
- Streak: the Xbox plume has fine vertical streaks over the soft gradient. A pure per-vertex ramp reads smoother than the original. OPEN: add a faint streak or refuse. This is a look change, so it needs her say-so before it is built.
- Exact tuner numbers are set by a look test on the gallery; the defaults go in jet_glow.c with the tuner ranges.

## 4. Call sites

One call per jet / light part from the existing code path (level.c, owned by graphics for the game renderer). The new code is called from a single line guarded by `jet_knob(GH_...)` on/off, so the gallery tuners and the game share the same defaults. No change to facing_fade_vertices. The lead reviews the call sites.

## 5. Budgets (graphics' numbers, 2026-10-30; graphics reviews against these)

- **Vertices.** The translucent list shares LIST_VERTEX_BUDGET. vlight_halo is 13 vertices / 18 triangles per light and checks `verts_left`; a glow does the same: `verts_left -= 3 * triangles`, `frame_vertices += 3 * triangles`, `frame_triangles += triangles`. Cap one glow at about 60 vertices, at most 16 glows a frame (Pelican: 4 jets + 2 hover; fighterbomber: 2-4 engines), nearest first. Skip a glow when `verts_left < 12 + cost`.
- **Fill.** Additive geometry costs PVR fill, not vertices. A large near glow can cost as much as 100 sprites (PERF_NOTES "Particle fill budget"; FX_FILL_SCREENS 3.0 screens of tagged sprites). Clamp the on-screen radius like LIFT_DISC_MAX_PX (160 px), or count the glow's screen area against a fill budget.
- **Draw state.** sh4der_header; additive; depth tested, no depth write; in the translucent FX group of draw_list, after draw_vehicle_lights. No textures, no extra passes, no new VRAM.
- **Math.** SH4ZAM only (shz_*), no libm in per-vertex loops. Shimmer from the tick with shz_sincos and an fmod wrap (the -mfsca overflow note in draw_projectiles).
- **Gates.** Never in a10's baked scenes (cinema and MAP_A10). CPERF_OFF(CP_LIGHTS), like the other lights. CHK counters: `chk_jets` and a new `chk_glow`, incremented per glow drawn.
- **Level source.** Live vehicles: vehicles.v[], v->flags, seat_power. Cutscene actors: texanim object values (ta_values, A out = hover, B out = thrust; level.c texanim_object). Both are needed. DECIDED by her (2026-10-30, via lead): BOTH, gameplay vehicles first, then cutscene actors. Graphics exposes `jet_level_for(placement)` covering both sources, gameplay first.
- **Nozzle positions.** The Pelican model has no nozzle marker, only the part names `hover thrusters` and `jet thrusters`. Origin and axis come from the part's vertex bounds at load, stored per model. Graphics built this as `jet_nozzles_of(model)` in level.c (up to 8 nozzles per model: origin, unit axis, length, radius, node, fade_src). RESOLVED by parity (2026-10-30, from the Pelican model data: 12 plume meshes, the larger-radius end is nearer the hull centroid in all 12): the nozzle is the LARGER end, as graphics' helper takes it. The first draft of this doc had it backwards.
- **Radius clamp.** On-screen radius clamped to 160 px (as LIFT_DISC_MAX_PX), so a glow filling the screen costs at most about one screen of additive fill.
- **Level value.** `jet_level_for(placement, out[2])` in level.c: out[0] = hover (texanim A), out[1] = thrust (texanim B), both 0..1. Serves gameplay vehicles (vehicle sound state) and cutscene actors (clip / recording, texanim_object). Returns the larger.
- **Graphics' review (2026-10-30):** section 5 budgets acceptable as written. About 210 vertices for 16 glows, about 0.2-0.4 ms CPU at 1.0-1.7 us per vertex, no VRAM, no texture, no extra pass. Fill is the one real risk; handled by the radius clamp above.

## 6. What happens to the volumes path

- DECIDED by her (2026-10-30, via lead): KEEP the facing_fade (fade-when-parallel) path for the Pelican and fighterbomber jets as a TOGGLE in the tuners, so she can compare the two looks. Nothing is deleted.
- The new glow draw is the default look once built; the toggle selects the old look.

## 7. Parity and graphics review questions

- Parity (2026-10-30): SIGN-OFF on shape (with the 0.57-0.65 tip ratio), colour (with the lower edge saturation in section 3), nozzle end (LARGER). Streak: add or refuse, still open (her call). Depth: the Xbox core sits in a dark recess in the hull, so the core is depth tested against the hull (the planned additive, depth-tested, no-depth-write state); check in the gallery.
- Graphics: are the vertex, fill, VRAM and frame-time budgets in section 5 acceptable? Give numbers if not.

## 8. Not done in this design

- No change to OpenCE behaviour: the look is a Dreamcast approximation of the Xbox fade-mode; the departure reason is the Dreamcast fill / VRAM budget (volumes texture look rejected by her, procedural draw per her direction). Recorded as a DEPARTURE in the tracker when built.
- No image build, no gallery-18. Gallery code changes follow the bake rules in LEADAGENT.md (rebuild gallery.pak, a10 stage-only, devmode, verify_build_inputs, tell dc-halo-vmu "gallery current").

## 9. Plume fix (2026-11-08, her pick: the pillars; CODED, JET_GLOW_ENABLED 1: ON in b8 by her order, her boot decides, 0 brings the textured plume back)

- Why it was broken (F111): level.c jet_nozzles_of boxed a whole plume part, which holds all 4 pods (nodes 3-6), on all 4 LOD geoms: one nozzle the size of the Pelican.
- Nozzles now (src/jet_glow.c jet_glow_part_nozzles, level.c jet_nozzles_of glue): geom 0 only; one nozzle a vertex node (pod); origin = centre of the end with the larger cross section; axis = the line between the two end centres; kept only when the fade source's thruster marker (A 'hover thrusters', B 'jet thrusters', bind pose) is within JET_GLOW_MARKER_NEAR 0.35 wu of the nozzle end. All or nothing a part: a refused part keeps its textured plume.
- Data (tests/test_jet_nozzles.py on the baked models.pak): Pelican 8 nozzles on every map (hover len 1.14 r 0.15-0.22, jet len 0.64-0.70 r 0.13-0.15), the marker sits at the larger end on 8 of 8 (0.09-0.20 wu). Refused: warthog chain gun blur (fade D), a30 / c10 torpedo bridge, fighterbomber afterburners (one part across both engines; follow-up). Dropship: no fade-source part.
- Build: 3 rings (ax 0, 0.5, 1); level (1 - ax)^softness, middle ring 0.5^softness (libm powf once a knob change); far ring 0. The disc (nozzle ring) 0.75 and the facing fade |cos(ring normal, view ray)| scale the alpha only. One wrapped strip a band: 52 vertices a glow, 416 a Pelican. Hover plumes x JET_GLOW_HOVER_LENGTH 0.85.
- Look: Gouache's verdict 2026-11-08 = variant E: opacity 0.85, softness 0.5 (middle ring 0.71), belly 0.85 (his first numbers 0.6 / 2.3 / 0.5 erased the plume; taken back). Defaults live in two slider rows (gallery_ui.h), jet_glow_defaults and JET_GLOW_HOVER_LENGTH.
- Departure: OpenCE draws lens flares at the Pelican's 14 thruster markers (the 'pelican afterburn' ligh); the plume is the port's look, her pick 2026-11-08. The flare route is kept as the alternative (FEATURE_GAPS F57).
