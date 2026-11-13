"""What a view costs: triangles, vertices, chunks, models, lights, an estimate in ms (#319). No Qt, no GL: numpy over the data the editor already loads.

The numbers mirror, as far as the editor can, what src/level.c counts in `frame_triangles` / `frame_vertices` (the "Tris N" of the game's perf overlay): world strips after the
chunk test, models per draw. EVERYTHING here is an ESTIMATE counted from data, never a measurement. What it cannot mirror (the overlay and the table say so):
  1. the portal / cluster flood: the game draws only the clusters its portal walk reaches, the editor tests every chunk box against the frustum, so indoors the world count is an
     UPPER bound (cutscenes do not use the baked chunk visibility either, src/chunkvis.h: cinema_mode draws everything the flood reaches);
  2. strip clipping at the frustum / near plane (src/level.c clip_emit adds triangles), back-faces and the per-frame vertex cap (verts_left);
  3. extra passes (detail layers, bump, matcap / env parts, the translucent second pass) are counted once;
  4. effects, decals, shadows, jets, HUD quads.
The ms estimate multiplies the vertices by the per-vertex costs of docs/PERF_NOTES.md (BSP 0.86 - 1.5 us a transformed vertex since Boot B's 35 % cut, 1.0 - 1.7 us before it; models 2.0 - 3.2 us): a range, not a prediction.
Calibration against the game is a boot job: a PARITYTEST `CINE VIEW tick N Tris T Verts V` row per camera event (Senior), compared by tests/ + the report.
"""
from __future__ import annotations

from dataclasses import dataclass, field

import numpy as np

TRANSLUCENT_KINDS = (1, 2, 3, 4, 5)   # = render.gpu.TRANSLUCENT_KINDS (a test keeps them equal; gpu.py imports GL, this module must not)
US_BSP = (0.86, 1.18, 1.5)           # microseconds per transformed BSP vertex: low / mid / high. 0.86 - 1.5 is PERF_NOTES Boot B (after the -35 % cut; 1.0 - 1.7 was Boot A). The mid value is the midpoint, not a measurement
US_MODEL = (2.0, 2.6, 3.2)            # per transformed model vertex (PERF_NOTES "Models cost 2.0-3.2 us per transformed vertex"); the mid value is the midpoint, not a measurement
BUDGET_TRIS = 6000                    # the polygon budget for 30 fps (her ruling): the table's bar and the Heavy badge
CARD_TRIS, CARD_VERTS = 2, 4          # an impostor card is one quad


@dataclass
class ViewStats:
    chunks: int = 0                   # BSP chunks inside the frustum
    chunks_total: int = 0
    world_tris: int = 0
    translucent_tris: int = 0         # of world_tris: chunks drawn in the second (translucent) pass
    world_verts: int = 0              # strip estimate: triangles + 2 per chunk
    models: int = 0                   # model meshes inside the frustum (cards not included)
    cards: int = 0
    model_tris: int = 0
    model_verts: int = 0              # transformed (skinned) vertices of the meshes
    lights: "int | None" = None       # placed dynamic lights in view (None: the editor does not have that data yet)
    far: float = 0.0                  # distance to the farthest visible chunk box (draw distance reached)
    chars: int = 0                    # character meshes in view (cards not counted)
    chars_low: int = 0                # of those, drawn at the low version (the character LOD rule, or Always low)
    tris_saved: int = 0               # triangles the low versions save against the near ones
    notes: list = field(default_factory=list)

    @property
    def tris(self):
        return self.world_tris + self.model_tris + self.cards * CARD_TRIS

    @property
    def verts(self):
        return self.world_verts + self.model_verts + self.cards * CARD_VERTS

    def cell(self) -> str:
        """'tris / verts' for a table cell (ESTIMATE like the rest)."""
        return f"{self.tris:,} / {self.verts:,}"

    @property
    def ms(self):
        """(low, mid, high) milliseconds ESTIMATE: vertices x the per-vertex costs."""
        world = self.world_verts + self.cards * CARD_VERTS
        return tuple((world * b + self.model_verts * m) / 1000.0 for b, m in zip(US_BSP, US_MODEL))

    @property
    def heavy(self):
        return self.tris > BUDGET_TRIS

    def lines(self):
        """The overlay text (fixed width, short)."""
        low, mid, high = self.ms
        lights = "-" if self.lights is None else str(self.lights)
        return [f"VIEW COST  estimate",
                f"Tris {self.tris:,}  (world {self.world_tris:,}  models {self.model_tris + self.cards * CARD_TRIS:,})",
                f"Verts {self.verts:,}   Chunks {self.chunks}/{self.chunks_total}",
                f"Models {self.models}  Cards {self.cards}  Lights {lights}",
                f"Characters {self.chars}  low {self.chars_low}  saves {self.tris_saved:,} tris (est.)",
                f"Far {self.far:,.0f} wu   ~{mid:.0f} ms ({low:.0f}-{high:.0f})" + ("   HEAVY" if self.heavy else "")]


def cell(stats) -> str:
    """ViewStats.cell(), or '-' when there are no numbers (a deleted key, a missing BSP)."""
    return "-" if stats is None else stats.cell()


def view_planes(camera):
    """Six frustum planes of an EditorCamera, the matrix the renderer culls with (render.geometry.frustum_planes of the standard projection * view)."""
    from .render.geometry import frustum_planes
    return frustum_planes(camera.view_projection().astype(np.float64))


def world_stats(planes, bsp, eye):
    """(chunks visible, total, tris, translucent tris, strip-vertex estimate, far distance) of a catalog.Bsp for the frustum `planes`."""
    from .render.geometry import aabbs_visible
    total = int(bsp.chunk_count)
    if not total:
        return 0, 0, 0, 0, 0, 0.0
    visible = aabbs_visible(planes, bsp.chunk_min, bsp.chunk_max)
    index = np.nonzero(visible)[0]
    if not len(index):
        return 0, total, 0, 0, 0, 0.0
    tris = np.asarray(bsp.chunk_index_count, np.int64)[index] // 3
    kinds = np.array([bsp.materials[int(m)].kind if int(m) < len(bsp.materials) else 0 for m in np.asarray(bsp.chunk_material)[index]])
    translucent = np.isin(kinds, TRANSLUCENT_KINDS)
    far = float(np.max(np.linalg.norm(bsp.chunk_max[index] - np.asarray(eye, np.float64), axis=1)))
    return int(len(index)), total, int(tris.sum()), int(tris[translucent].sum()), int(tris.sum() + 2 * len(index)), far


def model_stats(planes, entities, model_of, draw_lod=lambda e: 0, characters=None):
    """(meshes, cards, mesh triangles, mesh vertices) of the entities whose bounding sphere is in the frustum. `model_of(entity, lod)` -> a catalog.ModelData or None.
    Gameplay markers and volumes are not drawn by the game: skipped. A card is one quad. `characters`: a dict that receives chars / low / saved (the character LOD rule's effect, #321)."""
    from .render.geometry import spheres_visible
    from .charlod import is_character
    meshes = cards = tris = verts = 0
    for e in entities:
        if e.model_tag is None or e.source == "gameplay" or getattr(e, "context", False):
            continue
        card = e.shown_as == "card"
        data = model_of(e, 0 if card else draw_lod(e))
        if data is None:
            continue
        m = np.asarray(e.matrix(), np.float64)
        lo, hi = np.asarray(data.bounds_min, np.float64), np.asarray(data.bounds_max, np.float64)
        centre = m[:3, :3] @ ((lo + hi) / 2.0) + m[:3, 3]
        radius = float(np.linalg.norm(hi - lo) / 2.0) * (float(e.scale) or 1.0)
        if not spheres_visible(planes, [centre], [radius])[0]:
            continue
        if card:
            cards += 1
        else:
            meshes += 1
            tris += int(data.triangle_count)
            verts += int(len(data.positions))
            if characters is not None and is_character(e):
                characters["chars"] = characters.get("chars", 0) + 1
                if draw_lod(e) == 1:
                    near = model_of(e, 0)
                    characters["low"] = characters.get("low", 0) + 1
                    characters["saved"] = characters.get("saved", 0) + max(0, int(near.triangle_count) - int(data.triangle_count) if near is not None else 0)
    return meshes, cards, tris, verts


def view_stats(camera, bsp, entities, model_of, draw_lod=lambda e: 0, show_bsp=True):
    """The ViewStats of an EditorCamera looking at a catalog.Bsp (or None) and a list of Entities. bsp None or show_bsp False: no world numbers."""
    planes = view_planes(camera)
    s = ViewStats()
    if bsp is not None and show_bsp:
        s.chunks, s.chunks_total, s.world_tris, s.translucent_tris, s.world_verts, s.far = world_stats(planes, bsp, camera.position)
    chars = {}
    s.models, s.cards, s.model_tris, s.model_verts = model_stats(planes, entities, model_of, draw_lod, chars)
    s.chars, s.chars_low, s.tris_saved = chars.get("chars", 0), chars.get("low", 0), chars.get("saved", 0)
    return s


def stats_at(timeline, catalog, camera, bsp_index, tick, model_of, draw_lod=lambda e: 0):
    """ViewStats of an EditorCamera at `tick` of a cutscene timeline: the BSP `bsp_index` and the actors alive then."""
    tick = min(max(0.0, float(tick)), float(timeline.ticks))
    return view_stats(camera, catalog.bsp(int(bsp_index)), timeline.entities_at(tick), model_of, draw_lod)


def key_rows(timeline, catalog, make_camera, model_of, draw_lod=lambda e: 0):
    """One row per camera keyframe of a cutscene timeline: {tick, bsp, duration, stats} at the key's own pose (where the shot arrives), entities as they are at that tick.
    `make_camera(CameraState)` -> an EditorCamera (apply_camera_state, 4:3). A scene with no camera events: []."""
    rows = []
    for event in timeline.camera_events:
        state = timeline.camera_at(event.tick + max(0.0, event.duration))
        if state is None:
            continue
        camera = make_camera(state)
        bsp = catalog.bsp(event.bsp)
        entities = timeline.entities_at(min(event.tick + max(0.0, event.duration), timeline.ticks))
        rows.append({"tick": int(event.tick), "bsp": int(event.bsp), "duration": float(event.duration), "arrive": float(event.tick + max(0.0, event.duration)),
                     "stats": view_stats(camera, bsp, entities, model_of, draw_lod)})
    return rows
