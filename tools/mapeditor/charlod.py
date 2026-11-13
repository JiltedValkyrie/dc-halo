"""The character LOD rule of the game, for the editor's Detail preview "Automatic" (#321). No Qt, no GL.

src/placement_lod.h AUTO: a model that is a character (model_t.character), is not a hero model or, in a cinematic, a movie star (Entity.full_detail), is not a card, and that the port drew
NEAR, is drawn FAR when `auto_low`: past ACTOR_LOW_DISTANCE from the camera (src/level.c, 12 wu by default; since #321 her ONE universal value: the profile key
`character_lod_distance`, baked into map.bin's pad word in 1/16 wu), or while the last frames were over the triangle line (ACTOR_TRIS_ON 5000, released under 4000 after 30 frames).
The per-instance profile choice (Always high / Always low) wins over both. A card is never changed by the rule (Always low on a card: the draw is unaffected).
Movie stars: the game exempts one only WHILE a cinematic plays. The editor shows a cutscene scene as a cinematic that is playing (Entity.full_detail is set only on cutscene actors listed as movie stars), so
the preview keeps them high in every cutscene view; a placement or spawn is never a movie star. OpenCE picks a model's level from its projected size alone (models.c:1059-1063): this distance rule is the
port's own, an existing departure (docs/PERF_NOTES.md "Character LOD").

What the editor cannot mirror (the preview and the overlay say so): the triangle line is the game's LAST FRAME'S real triangle count with a 30 frame hold; here it is the view's own
estimate (viewstats: frustum only, an upper bound, no hold), so it can trigger earlier; impostor_choose's other reasons to lower or drop a model (projected size, the object share of the
list, LOD pressure, VIDEO MORE always_far, vehicle_lod) and the extra bot / enemy rules are not part of this rule.
"""
from __future__ import annotations

import numpy as np

DEFAULT_DISTANCE = 12.0        # src/level.c ACTOR_LOW_DISTANCE (a test pins it)
DISTANCE_RANGE = (4.0, 255.0)  # wu: the editor's bound (Senior's map.bin u16 is 1/16 wu, 64 .. 4080)
TRIS_ON = 5000                 # src/level.c ACTOR_TRIS_ON
WU_METERS = 3.048              # one Halo world unit is 10 feet


def is_character(e) -> bool:
    """A character model (model_t.character): a biped whose model lives under characters\\ ."""
    return getattr(e, "kind", "") == "biped" and str(getattr(e, "model_name", "") or "").lower().replace("/", "\\").startswith("characters\\")


def auto_lowers(e, eye, distance, over_line) -> bool:
    """The trigger of the character LOD rule for one entity (placement_lod.h AUTO), before the per-instance choice: distance or the triangle line."""
    if e.model_tag is None or not is_character(e) or getattr(e, "full_detail", False) or getattr(e, "shown_as", "model") == "card":
        return False
    if over_line:
        return True
    d = np.asarray(e.position, np.float64) - np.asarray(eye, np.float64)
    return float(d @ d) > float(distance) * float(distance)


def lod_for(e, eye, distance, over_line) -> int:
    """The geometry level the game draws for an entity in AUTOMATIC preview: 1 (far) or 0 (near). Always low / Always high on the instance win (a hero or movie star stays high)."""
    if getattr(e, "shown_as", "model") == "card":
        return 0                                           # the game never changes a card: the draw is unaffected whatever the instance says
    if getattr(e, "lod", None) == "low":
        return 0 if getattr(e, "full_detail", False) else 1
    if getattr(e, "lod", None) == "high":
        return 0
    return 1 if auto_lowers(e, eye, distance, over_line) else 0
