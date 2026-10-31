# Far scenery handoff correction (2026-10-28)

Confirmed bug: `level.c draw_models` started the far scenery tier at 85% of
OBJECT DISTANCE, but `xfar_draw` gave it full opacity until its outer fade.
The real mesh faded over an already visible replacement. The outer reach was
fixed at 50 world units (152 m). A twice-the-slider reach was tried and dropped
(her ruling 2026-10-28: no double-distance change).

`xfar_reach` is the fixed `XFAR_WU` (50 wu, 152 m), capped by the world far clip.
`xfar_alpha` multiplies the complement of the real mesh fade by the far tier's
own outer fade. Trees and replacement rock/prop meshes use the same alpha:
approaching from outside, they fade in over the outermost 15% of the 50 wu
reach, then fade out as the original mesh fades in over its last 15%.
Small props retaining their own mesh reach XFAR_WU and use the outer fade
without submitting a duplicate. Where OBJECT DISTANCE is 50 wu or more (55 wu,
FAR) there is no far tier. FIREFIGHT, cutscenes,
missing replacement assets, debug exclusions and vertex reserves retain their
existing rules.

OpenCE trace rechecked through OPENCE_SOURCE: `render/render_objects.c`
`render_object_list` calls `object_get_level_of_detail_pixels`, which projects
the bounding sphere (movie stars return REAL_MAX), then calls `render_model`.
`models/models.c render_model` selects geometry using `detail_cutoff_pixels`
(1046-1051). OpenCE does not supply this crossed-card handoff. This remains the
existing Dreamcast adaptation for limited vertex throughput and memory; the
correction changes only replacement distance and opacity, not simulation or
collision. Replacement silhouettes remain different from OpenCE's original meshes.

SH4ZAM checked: use `shz_fminf` for reach clipping and existing `reach_fade`
(`shz_sqrtf`, `shz_invf`) for both ramps; no new vector or interpolation loop.

Validation: `test_object_distance.py` compiles actual reach/fade functions and
checks inner fade endpoints/midpoint, the fixed 50 wu reach, outer fade midpoint/end,
world clipping, 55 wu and FAR (no far tier), retained small-prop meshes and shared mesh/card alpha wiring.
No numbered image built or emulator booted; a30 and a50 visual checks remain.
