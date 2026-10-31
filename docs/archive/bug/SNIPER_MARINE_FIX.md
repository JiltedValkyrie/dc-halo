# Sniper trail and a30 Marine graph repair

2026-10-28. Source checked through OPENCE_SOURCE. No image made or booted.

## Sniper

Confirmed: `items/projectiles.c:projectile_new` finds the projectile's
contrail attachment. `effects/contrails.c:contrails_update` calls
`contrail_update_points`, which advances each point through its hold and
transition times. The a30 `weapons\sniper rifle\sniper` cont tag uses
viewer-facing alpha blending and `weapons\sniper rifle\bitmaps\sniper contrail`.
Its states are gold (width 0.025), grey (0.04375), transparent white (0.0875).
Transition times are 0.15 and 0.875 seconds; the grey hold is 0.1–0.35 seconds.
These widths are engine world units, recorded here for implementation audit.

The previous player tracer was a moving 1.2-unit gold segment, lasting 0.07
seconds. The sniper now leaves a persistent ribbon along the hitscan's actual
endpoint, for player and AI shots, including FIREFIGHT. SH4ZAM `shz_lerpf`
handles the colour and width transitions. Other weapons retain their tracers.

Dreamcast adaptation: reuse the bounded 24-entry tracer pool and the resident
smoke atlas; one quad per trail instead of allocating the tag's 250 points per
second and consuming the 128-particle impact/smoke pool. The grey hold uses its
0.225-second midpoint, giving 1.25 seconds total. No gameplay RNG draws added.
The trail appears along the hitscan immediately; no point physics, bitmap
repeats, irregular smoke silhouette or progressive point generation is ported.
This is an approximation, not a complete OpenCE contrail renderer.

## Marines

Confirmed: `objects/objects.c:object_new` assigns the animation graph from
`object_definition->object.animation_graph.index`, independently of the mesh.
`units/units.c:unit_animation_set_state` resolves locomotion and seat clips
against that graph. a30's armored Marine and wounded `sitting_1` biped share
model 347, but use different graphs. The latter has five pose clips, no walk.

The existing Dreamcast model-to-graph map supports one default graph per mesh.
The scenario palette's last entry used to win: sitting_1 replaced the normal
Marine graph for every armored Marine. Preserve the first placed default,
which is the normal Marine, and retain the existing canonical-biped overrides.
The rebaked a30 report maps armored Marines to the normal 128-clip graph,
with armed and unarmed walk clips. This fixes the shared-mesh contamination;
per-biped wounded idle graphs remain an existing renderer limitation. Wounded
pose fidelity needs separate per-instance graph support, not another global
mesh override. Boarding and extraction still need visual boot verification.

Checks: actor-palette regression includes a shared-mesh collision and the baked
a30 armed/unarmed walk slots. Weapon/gameplay host suite and touched SH4 objects
compiled successfully. No emulator launched.
