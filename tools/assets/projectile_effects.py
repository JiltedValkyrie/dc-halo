"""Projectiles whose own detonation effect the runtime starts.

The port draws every explosion with one fixed fireball (src/level.c fx_blast). A projectile in
DETONATION_EFFECT_PROJECTILES also starts its own detonation effect where it bursts. The effect
is read from the projectile's tag. export_weapons.py keeps that effect's tag per projectile
(weapons.bin version 20). export_attachments.py bakes the effect into every map that has the
projectile. src/level.c projectile_effect_start runs it through the scripted effect path.
Projectile tag paths as the tag names them.

OpenCE: items/projectiles.c:1358 reads definition->projectile.effect, the detonation effect index;
:1438-1439 starts it with effect_new_unattached_from_markers at the burst.
"""

DETONATION_EFFECT_PROJECTILES = (
    "vehicles\\wraith\\wraith mortar",
)
