# Sprite-like draws: distance caps and fill (audit 2026-10-30, code read, nothing booted)

hardware report: on a50 (Truth and Reconciliation) and c10 outdoors "sprites visible from forever far away", with a low frame rate there. Every draw of a flat glow, halo, sprite or cross-quad in `src/level.c`,
its distance cap, its per-frame count, and what OpenCE does. No cap was missing in the sense of "unbounded", but several caps are far or are not OpenCE's; nothing was changed (no measurement without hardware).

| draw (function) | distance cap | per-frame cap | OpenCE rule | verdict |
|---|---|---|---|---|
| lens flares of placed lights (`draw_lens_flares`, :15820) | the lens's own `far_fade`, 60 wu when it has none; its cluster must be visible | the nearest 8, 4 vertices each | rasterizer_lights.c :532-644: far_fade cut, strength clamp((depth - far) / (near - far)) | as OpenCE (the 60 wu fallback is a port cap); no occlusion query: the PVR depth test hides what a wall covers, glass / water do not hide it |
| vehicle lights (`vlight_glow_row`) | headlights fade 6 wu, taillights 50 wu (the lens tag's near / far fade) | up to 8 markers a light, 13-vertex halo each, no frame cap except `verts_left` | same fade (rasterizer_lights.c :984-994) | OpenCE's numbers |
| a50 gravity lift halos (`draw_lift_halos`, :15769) | `LIFT_REACH` 120 wu (horizontal), cluster visible | 16 halos x 54 vertices a lift, no fill cap | the particles' `fade end size` 4 px (the grav_lift_particles tag): radius 0.65 wu is hidden beyond about 150 wu at 640 px | near OpenCE's; the halos are far bigger than the 1.3 wu sprites close up (fill, below) |
| placement halos from the map editor profile (`placement_halo_draw`, :13673) | none of its own: the placement's object reach / cluster / frustum culling | 16-rim disc (48 vertices) each, `verts_left` guard | not OpenCE (user departure) | **no distance cap or fill cap**: a halo is drawn as far as its placement is |
| attachment emitters' sprites (`att_update`, `draw_fx`) | emitter reach by PARTICLES tier 15 / 25 / 40 wu, Xtreme 0 = the far clip, cluster visible; each sprite: the tag's `fade end size` cut in pixels | 4 / 8 / 16 emitters, Xtreme every emitter in a visible cluster; FX_FILL_SCREENS 3 screens of tagged sprite area | render_particles.c :321: diameter > lod_cutoff, no distance cap | as OpenCE at Xtreme; the fill budget is the port's |
| gameplay particles, scorches, blood (`draw_fx` untagged, `draw_decals`) | the far clip and the frustum only; a decal has no distance fade (age only) | pool sizes (`FX_MAX`, `FX_DECAL_MAX`), `verts_left` | decals: rasterizer_xbox_decals, no distance cap either | lifetime bounded |
| XFAR cross-quads / far-far meshes (`xfar_on`) | the far-far reach `XFAR_WU` 50 wu for the mesh form, cross-quads to the far clip (`reach: mesh / xfar / clip` row) | the object budget (`xfar_budget_skipped`) | OpenCE draws the real mesh out to the far clip | the port's own far representation: this is a sprite-like draw that reaches the far clip by design |
| sh4der halos (Cortana, the sword's bloom, blade glow) | on-screen only | a few | not OpenCE | gameplay only for Cortana and the sword |
| sun glow (`sun_glow.h`) | the sky: at infinity | 1 | OpenCE draws a sun lens flare | one quad |
| FIREFIGHT loot beacons (`draw_loot_beacons`) | `FFL_REACH` | `FFL_MAX` | not OpenCE | FIREFIGHT only |

Findings (nothing clearly broken, three things worth a decision; none changed):
1. **Placement halos have no distance cap** (`placement_halo_draw` runs for every placement that passed reach culling). On a50 and c10 outdoors the editor profile may place many; each is 48 vertices of
   additive fill at any range. A cap such as OpenCE's particle rule (hide below about 4 px, fade from 5) or the lens-flare far fade of the lamp it stands for would be safe: proposal `halo diameter in
   pixels < 4: skip`.
2. **Lift halos** are 16 big feathered discs a lift (0.9 wu radius against the 0.65 wu sprites), 120 wu reach: cheap in vertices, expensive in fill close up (it is the fill the PERF notes measured for the
   150 sprites). A fill cap like FX_FILL_SCREENS for halos would bound it.
3. **Cross-quads reach the far clip** (as OpenCE draws the mesh to the far clip): that is likely what reads as "sprites from forever far". The row `XFAR cross-quads ...` in VERBOSE shows how many are drawn;
   the DRAW DISTANCE / dynamic reach already scales them (`xfar_reach`).

What I need from her (a screenshot decides it): one outdoor a50 or c10 frame with VERBOSE on (the `XFAR` row and the `ENERGY ... FILL sprites ... EMIT ...` row) and what the far sprites look like (flat round glows = halos
or flares; cross-shaped trees / rocks = cross-quads; billboards of smoke = particles). The frame cost on a50 exterior and c10 exteriora cannot be re-measured off hardware.
