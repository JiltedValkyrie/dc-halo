"""The map editor's OpenGL renderer: BSP with its baked light, textured models, impostor cards, entity-id picking, outlines.

One class drives both the interactive ViewportWidget and the headless snapshot tool, so a PNG shows exactly what the editor
shows. Needs a current OpenGL 3.3 core context for everything except the pure-CPU setters.

What is drawn (all of it matches what the Dreamcast does, see docs/DCE_MAP_EDITOR.md):
  - models  the catalog's models.pak mesh, first permutation per region, idle pose; shade = 0.45 + 0.55 n.sun (level.c draw_part),
            (0.65 + 0.35 n.sun) * 1.3 in a cutscene on the a10_space BSP (level.c:1853)
  - cards   the baked cel nearest to the eye, camera-facing quad pulled toward the eye (level.c draw_cards, render/cards.py).
            A Card request the model cannot meet (static atlas missing, scripted clips incomplete) is what the game does: it
            falls back to its model (level.c resolve_card_requests / impostor_card_representation), vehicles included. A card
            the editor itself cannot load is the red NO CARD quad so it can be found
  - BSP     baked vertex light x texture, culled per chunk AABB; no brightness lift unless asked (bsp_floor)
  - context a cutscene's static .pl props (Entity.context): drawn like any entity but with no pick id, label or bounds
  - detail  the geometry the detail choice picks (Entity.draw_lod: 'Always low' draws the far version, src/level.c draws lod1);
            show['detail'] 'high' / 'low' previews every model at one level instead
  - removed a placement or spawn removed from the game (Entity.disabled) is a translucent ghost (GHOST_ALPHA), still pickable
  - hidden  a cutscene actor or context prop hidden in cutscenes (Entity.cutscene_hidden) is a ghost too, and game view drops it
            so it can be put back; the game does not draw it at all
Depth is reverse-Z on a 32 bit float buffer when ARB_clip_control exists (near 0.02 wu, far 20 000 wu need it).
"""
import time

import numpy as np
from OpenGL import GL

from . import shaders as S
from .cards import card_quads
from .geometry import aabbs_visible, frustum_planes, project_points, spheres_visible
from ..catalog import READY
from .. import charlod
from .gpu import (INSTANCE_DTYPE, INSTANCE_STRIDE, TRANSLUCENT_KINDS, BspGL, Targets, TextureStore, marker_mesh, mesh_from_model,
                  voidp)

VIEW_MODES = ("lit", "unlit", "wireframe", "representation")
MODE_INDEX = {m: i for i, m in enumerate(VIEW_MODES)}
MISSING_BITMAP = 0xFFFFFFFE
REP_MODEL = (0.46, 0.56, 0.72)
REP_CARD = (1.0, 0.55, 0.12)
WIRE_MODEL = (0.55, 0.78, 1.0)
WIRE_BSP = (0.36, 0.40, 0.48)
WIRE_CARD = (1.0, 0.62, 0.2)
SELECT_COLOR = (1.0, 0.55, 0.05)
HOVER_COLOR = (1.0, 0.92, 0.55)
MAX_CARDS = 4096
UNUSED_DIM = 0.4            # rows the campaign never loads (biped / vehicle .pl rows) are drawn at this brightness
GHOST_ALPHA = 0.3           # opacity of a thing removed from the game (not in the build; drawn so it can be found and put back)
DETAIL_PREVIEWS = ("chosen", "high", "low")
SPACE_SHADE = (0.65, 1.3)   # (ambient, gain) of a model in a cutscene on the a10_space BSP (level.c:1853-1855)
MODEL_SHADE = (0.45, 1.0)


def cutscene_hidden(e) -> bool:
    """A cutscene does not draw it: a hidden actor, or a hidden .pl prop drawn as cutscene dressing (gameplay still draws it)."""
    return bool(getattr(e, "cutscene_hidden", False)) and (e.source == "cutscene" or bool(getattr(e, "context", False)))


def ghosted(e) -> bool:
    """Translucent: removed from the game (not for context props, which are never removed rows), or hidden in this cutscene."""
    return (bool(getattr(e, "disabled", False)) and not e.context) or cutscene_hidden(e)


class EntRec:
    """Renderer-side facts about one entity: what it draws as and its world sphere."""
    __slots__ = ("index", "entity", "id", "kind", "gkey", "mat", "centre", "radius", "lmin", "lmax", "card", "note", "dim", "ghost")

    def __init__(self, index, entity, kind, gkey, mat, centre, radius, lmin, lmax, card=None, note="", dim=False, ghost=False):
        # every record has a pick id: a click selects a context prop (to hide it in cutscenes); pick_rect leaves them out
        self.index, self.entity, self.id = index, entity, index + 1
        self.kind, self.gkey, self.mat = kind, gkey, mat
        self.centre, self.radius, self.lmin, self.lmax, self.card = centre, radius, lmin, lmax, card
        self.note = note          # why it is not drawn as asked (card fallback) or what differs from the game (static idle view)
        self.dim = dim            # a row the campaign never loads
        self.ghost = ghost        # removed from the game: translucent


def _convex_hull(points):
    """Counter-clockwise convex hull (Andrew's monotone chain) of (n,2) points; a list of (x, y)."""
    pts = sorted({(float(p[0]), float(p[1])) for p in np.asarray(points).reshape(-1, 2)})
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


class GroupDraw:
    __slots__ = ("mesh", "offset", "count", "sel", "dim", "ghost")

    def __init__(self, mesh, offset, count, sel, dim=False, ghost=False):
        self.mesh, self.offset, self.count, self.sel, self.dim, self.ghost = mesh, offset, count, sel, dim, ghost


class Frame:
    """Everything that depends on the camera, computed once and used by the colour pass and the id pass."""

    def __init__(self):
        self.groups = []
        self.trans = []            # (distance, tag, payload) back-to-front candidates
        self.cards = []            # (distance, first quad, rec, tex key, placeholder)
        self.bsp_opaque = {}       # material -> [(first index, count)]
        self.bsp_trans = []        # (distance, chunk)
        self.visible = None
        self.sig = None


class Renderer:
    SUN = S.SUN

    def __init__(self, samples=4):
        self.samples = samples
        self.catalog = None
        self.bsp = None
        self._auto_lod = (np.zeros(3), 12.0, False)   # Detail preview 'auto': the eye, the Character LOD distance and the triangle-line state of the last frame
        self._auto_sig = None
        self.entities = []
        self.selection = set()
        self.hover = None
        self.mode = "lit"
        self.show = {"grid": True, "bsp": True, "labels": "selected", "bounds": False, "cards_as_cards": True,
                     "game_view": False, "context": True, "cinematic": False, "detail": "auto", "cost": True, "char_lod": 12.0}
        self.texture_budget = 0.05  # seconds of texture decode/upload per frame; the rest streams in over the next frames
        self.pilot = False          # looking through a cinematic camera: no grid or axes, the picture is what the game draws
        self.exposure = 1.0
        self.bsp_floor = 0.0        # 0: the baked light as the Dreamcast draws it. The game's own floor is 0.10 and only exists in campaign
                                    # walk mode (level.c:215 flash_active); 0.45 is the old 'editor assist' lift. The window picks per view.
        self.texture_source = "pak"  # 'pak': the Dreamcast's textures; 'auto': the full-resolution exports when present
        self._verdicts = {}         # (model tag, scene) -> (verdict, reason) of a Card request, see _card_verdict
        self.recs = []
        self.rec_by_key = {}
        self._dirty_entities = True
        self._entity_version = 0
        self._cpu_version = -1
        self._flags_dirty = True
        self._flags_rows = 1
        self.ready = False
        self.reverse_z = False
        self.targets = None
        self.stats = {}
        self.gl_info = ""
        self._frame = None
        self._id_sig = None
        self._meshes = {}
        self._bsp_gl = None
        self._bsp_gl_src = None
        self._tex_pending = False
        self._ids_partial = False

    # ------------------------------------------------------------------------------------------------ content setters
    def set_catalog(self, catalog):
        self._verdicts.clear()
        if catalog is not self.catalog:
            self.catalog = catalog
            self._dirty_entities = True
            self._entity_version += 1
            if self.ready:
                self.textures.set_catalog(catalog)
                self._drop_meshes()

    def set_environment(self, bsp):
        self.bsp = bsp
        self._id_sig = None

    def set_entities(self, entities):
        self.entities = list(entities)
        self._dirty_entities = True
        self._entity_version += 1

    def set_selection(self, keys):
        keys = set(keys)
        if keys != self.selection:
            self.selection = keys
            self._flags_dirty = True
            self._id_sig = None

    def set_hover(self, key):
        if key != self.hover:
            self.hover = key
            self._flags_dirty = True

    def set_view_mode(self, mode):
        if mode not in MODE_INDEX:
            raise ValueError(f"unknown view mode {mode!r} (one of {VIEW_MODES})")
        self.mode = mode

    def set_show(self, **kw):
        for k, v in kw.items():
            if k in ("exposure", "bsp_floor"):
                if v is not None:
                    setattr(self, k, float(v))
                continue
            if k == "texture_source":
                if v not in ("pak", "auto"):
                    raise ValueError(f"texture_source is 'pak' or 'auto', not {v!r}")
                self.texture_source = v
                if self.ready:
                    self.textures.set_source(v)
                self._id_sig = None
                continue
            if k not in self.show:
                raise TypeError(f"unknown show option {k!r}")
            if k == "labels":
                v = {True: "selected", False: "off"}.get(v, v)    # True: selected + hovered; "all": every label
            if k == "detail" and v not in DETAIL_PREVIEWS:
                raise ValueError(f"detail preview is one of {DETAIL_PREVIEWS}, not {v!r}")
            self.show[k] = v
        if "cards_as_cards" in kw or "context" in kw or "detail" in kw or "game_view" in kw:   # game view drops hidden actors
            self._dirty_entities = True
            self._entity_version += 1

    def key_of(self, entity_id):
        return self.recs[entity_id - 1].entity.key if 0 < entity_id <= len(self.recs) else None

    # ------------------------------------------------------------------------------------------------ GL lifecycle
    def initialize(self):
        """Compile programs and create the fixed buffers. Call once with the context current."""
        ver = GL.glGetString(GL.GL_VERSION)
        ren = GL.glGetString(GL.GL_RENDERER)
        self.gl_info = f"{ren.decode() if isinstance(ren, bytes) else ren}  GL {ver.decode() if isinstance(ver, bytes) else ver}"
        self.reverse_z = self._init_clip_control()
        try:
            self.samples = max(1, min(int(self.samples), int(GL.glGetIntegerv(GL.GL_MAX_SAMPLES))))
        except Exception:  # noqa: BLE001
            pass
        self.textures = TextureStore(self.catalog)
        self.textures.source = self.texture_source
        D = ("MODEL",)
        self.p_model = S.Program(S.SURFACE_VS, S.SURFACE_FS, D, "model")
        self.p_model_id = S.Program(S.SURFACE_VS, S.SURFACE_FS, D + ("PICK",), "model-id")
        self.p_bsp = S.Program(S.SURFACE_VS, S.SURFACE_FS, ("BSP",), "bsp")
        self.p_bsp_id = S.Program(S.SURFACE_VS, S.SURFACE_FS, ("BSP", "PICK"), "bsp-id")
        self.p_card = S.Program(S.CARD_VS, S.CARD_FS, (), "card")
        self.p_card_id = S.Program(S.CARD_VS, S.CARD_FS, ("PICK",), "card-id")
        self.p_sky = S.Program(S.FULLSCREEN_VS, S.SKY_FS, (), "sky")
        self.p_present = S.Program(S.FULLSCREEN_VS, S.PRESENT_FS, (), "present")
        self.p_outline = S.Program(S.FULLSCREEN_VS, S.OUTLINE_FS, (), "outline")
        self.p_grid = S.Program(S.GRID_VS, S.GRID_FS, (), "grid")
        self.p_lines = S.Program(S.LINES_VS, S.LINES_FS, (), "lines")
        self.empty_vao = int(GL.glGenVertexArrays(1))
        self.inst_vbo = int(GL.glGenBuffers(1))
        # cards: dynamic vertex stream (4 per quad) + a static index pattern for MAX_CARDS quads
        self.card_dtype = np.dtype([("p", "<f4", 3), ("uv", "<f4", 2), ("r", "<f4", 4), ("id", "<u4")])
        self.card_vao = int(GL.glGenVertexArrays(1))
        self.card_vbo = int(GL.glGenBuffers(1))
        self.card_ibo = int(GL.glGenBuffers(1))
        GL.glBindVertexArray(self.card_vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.card_vbo)
        stride = self.card_dtype.itemsize
        for loc, size, off in ((0, 3, 0), (1, 2, 12), (2, 4, 20)):
            GL.glEnableVertexAttribArray(loc)
            GL.glVertexAttribPointer(loc, size, GL.GL_FLOAT, GL.GL_FALSE, stride, voidp(off))
        GL.glEnableVertexAttribArray(3)
        GL.glVertexAttribIPointer(3, 1, GL.GL_UNSIGNED_INT, stride, voidp(36))
        quad = np.array([0, 2, 1, 1, 2, 3], np.uint32)
        index = (np.arange(MAX_CARDS, dtype=np.uint32)[:, None] * 4 + quad[None, :]).reshape(-1)
        GL.glBindBuffer(GL.GL_ELEMENT_ARRAY_BUFFER, self.card_ibo)
        GL.glBufferData(GL.GL_ELEMENT_ARRAY_BUFFER, index.nbytes, index, GL.GL_STATIC_DRAW)
        GL.glBindVertexArray(0)
        # grid: one quad (in units of the extent), z axis line
        self.grid_vao = int(GL.glGenVertexArrays(1))
        self.grid_vbo = int(GL.glGenBuffers(1))
        GL.glBindVertexArray(self.grid_vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.grid_vbo)
        quad2 = np.array([-1, -1, 1, -1, -1, 1, 1, -1, 1, 1, -1, 1], np.float32)
        GL.glBufferData(GL.GL_ARRAY_BUFFER, quad2.nbytes, quad2, GL.GL_STATIC_DRAW)
        GL.glEnableVertexAttribArray(0)
        GL.glVertexAttribPointer(0, 2, GL.GL_FLOAT, GL.GL_FALSE, 8, voidp(0))
        GL.glBindVertexArray(0)
        self.line_vao = int(GL.glGenVertexArrays(1))
        self.line_vbo = int(GL.glGenBuffers(1))
        GL.glBindVertexArray(self.line_vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.line_vbo)
        GL.glEnableVertexAttribArray(0)
        GL.glVertexAttribPointer(0, 3, GL.GL_FLOAT, GL.GL_FALSE, 28, voidp(0))
        GL.glEnableVertexAttribArray(1)
        GL.glVertexAttribPointer(1, 4, GL.GL_FLOAT, GL.GL_FALSE, 28, voidp(12))
        GL.glBindVertexArray(0)
        self.flags_tex = int(GL.glGenTextures(1))
        self.marker = marker_mesh()
        self.ready = True
        self._dirty_entities = True

    def _init_clip_control(self):
        try:
            from OpenGL.GL.ARB.clip_control import glClipControl, glInitClipControlARB
            if glInitClipControlARB():
                self._clip_control = glClipControl
                return True
        except Exception:  # noqa: BLE001
            pass
        try:
            from OpenGL.GL.VERSION.GL_4_5 import glClipControl
            maj = int(GL.glGetIntegerv(GL.GL_MAJOR_VERSION))
            minor = int(GL.glGetIntegerv(GL.GL_MINOR_VERSION))
            if (maj, minor) >= (4, 5):
                self._clip_control = glClipControl
                return True
        except Exception:  # noqa: BLE001
            pass
        return False

    def dispose(self):
        if not self.ready:
            return
        self._drop_meshes()
        if self._bsp_gl is not None:
            self._bsp_gl.dispose()
            self._bsp_gl = None
        self._bsp_gl_src = None
        self._id_sig = None
        self._frame = None
        self.marker.dispose()
        self.textures.dispose()
        if self.targets is not None:
            self.targets.dispose()
            self.targets = None
        for p in (self.p_model, self.p_model_id, self.p_bsp, self.p_bsp_id, self.p_card, self.p_card_id, self.p_sky,
                  self.p_present, self.p_outline, self.p_grid, self.p_lines):
            p.delete()
        GL.glDeleteVertexArrays(4, [self.empty_vao, self.card_vao, self.grid_vao, self.line_vao])
        GL.glDeleteBuffers(5, [self.inst_vbo, self.card_vbo, self.card_ibo, self.grid_vbo, self.line_vbo])
        GL.glDeleteTextures(1, [self.flags_tex])
        self.ready = False

    def invalidate(self):
        """Forget every GPU copy of catalog data (models, textures, card atlases, the BSP) after the catalog reloaded, e.g. when
        a card was just baked. Needs the context current; the next frame uploads again."""
        self._verdicts.clear()        # a bake changes what a Card request can be
        if not self.ready:
            return
        self._drop_meshes()
        self.textures.clear()
        if self._bsp_gl is not None:
            self._bsp_gl.dispose()
            self._bsp_gl, self._bsp_gl_src = None, None
        self._entity_version += 1
        self._dirty_entities = True
        self._id_sig = None

    def _drop_meshes(self):
        for m in self._meshes.values():
            if m is not None and m is not self.marker:
                m.dispose()
        self._meshes.clear()
        self._dirty_entities = True

    # ------------------------------------------------------------------------------------------------ entity preparation
    def _mesh(self, gkey):
        if gkey in self._meshes:
            return self._meshes[gkey]
        mesh = None
        if gkey == ("marker",):
            mesh = self.marker
        elif self.catalog is not None:
            tag, variant, cinematic, lod = gkey
            try:
                mesh = mesh_from_model(self.catalog.model(tag, variant, lod, cinematic=cinematic))
            except Exception:  # noqa: BLE001  (not in models.pak / unreadable: the entity shows a marker)
                mesh = None
        self._meshes[gkey] = mesh
        return mesh

    def _prepare(self):
        if not self._dirty_entities:
            return
        self._dirty_entities = False
        recs, groups, cards = [], {}, {}
        for i, e in enumerate(self._drawn_entities()):
            mat = np.asarray(e.matrix(), np.float64)
            scale = float(e.scale) or 1.0
            tag = e.model_tag
            gk = ("marker",)
            lmin, lmax = self.marker.bmin, self.marker.bmax          # a model that is not in the build shows a marker cube
            if tag is not None and self.catalog is not None:
                cand = (int(tag), int(e.variant or 0), e.source == "cutscene", self.draw_lod(e))
                mesh = self._mesh(cand)
                if mesh is not None:
                    gk, lmin, lmax = cand, mesh.bmin, mesh.bmax
            card, note = None, ""
            verdict = "ok"
            if e.shown_as == "card" and self.show["cards_as_cards"] and tag is not None and self.catalog is not None:
                verdict, why = self._card_verdict(e)
                if verdict == "degrade":      # what the game does with an unsatisfiable request: the model, never a hole
                    note = f"falls back to the model: {why}"
            if verdict != "degrade" and e.shown_as == "card" and self.show["cards_as_cards"] and tag is not None \
                    and self.catalog is not None:
                card = self.catalog.card(int(tag)) if verdict == "ok" else None
                if card is not None:
                    kind, gkey = "card", ("card", int(tag))
                    if e.clip_index is not None or e.clip:
                        note = "static idle view; the game draws the baked animation card for this clip"
                    if gk == ("marker",):      # the model itself is not in the build: box the card instead
                        c = np.asarray(card.centre, np.float64)
                        lmin, lmax = c - card.half * 0.7, c + card.half * 0.7
                else:
                    kind, gkey = "nocard", ("nocard",)    # a card the editor cannot show: a red NO CARD quad, never a silent model
            else:
                kind, gkey = ("model" if gk != ("marker",) else "marker"), gk
            mk = getattr(e, "marker", None) if e.source == "gameplay" else None
            if mk is not None:
                if mk.layer == "triggers":      # a trigger volume: a wireframe box in the overlay, never a GL mesh
                    kind, gkey = "volume", ("volume",)
                    lmin, lmax = np.asarray(mk.lmin, np.float64), np.asarray(mk.lmax, np.float64)
                elif kind == "marker":          # door / point / event: the marker cube, bounds from the marker
                    lmin, lmax = np.asarray(mk.lmin, np.float64), np.asarray(mk.lmax, np.float64)
            centre_local = (lmin + lmax) * 0.5
            radius = float(np.linalg.norm(lmax - lmin) * 0.5) * scale
            if kind == "card":
                radius = max(radius, float(card.half) * 1.6 * scale)
            centre = mat[:3, :3] @ centre_local + mat[:3, 3]
            dim = e.source == "placement" and not e.in_campaign and not e.context
            ghost = ghosted(e)
            rec = EntRec(i, e, kind, gkey, mat, centre, max(radius, 0.05), np.asarray(lmin), np.asarray(lmax), card, note, dim,
                         ghost)
            recs.append(rec)
            if kind in ("model", "marker"):
                groups.setdefault((gkey, dim, ghost), []).append(i)
            elif kind == "card":
                cards.setdefault(gkey, []).append(i)
        self.recs = recs
        self.rec_by_key = {r.entity.key: r for r in recs}
        n = len(recs)
        self._centres = np.array([r.centre for r in recs], np.float64).reshape(n, 3)
        self._radii = np.array([r.radius for r in recs], np.float64)
        self._ids = np.array([r.id for r in recs], np.uint32).reshape(n)
        mat16 = np.zeros((n, 16), np.float32)
        for r in recs:
            mat16[r.index] = r.mat.T.reshape(16)   # columns, as GLSL mat4 reads four vec4s
        self._mat16 = mat16
        self._groups = {k: np.array(v, np.int64) for k, v in groups.items()}
        self._card_groups = {k: np.array(v, np.int64) for k, v in cards.items()}
        self._nocard = np.array([r.index for r in recs if r.kind == "nocard"], np.int64)
        self._flags_dirty = True
        self._id_sig = None

    def view_cost(self, camera):
        """viewstats.ViewStats of this camera for what the renderer holds (BSP, drawn entities, the Detail preview): the overlay's numbers. ESTIMATE (tools/mapeditor/viewstats.py
        says what it cannot mirror). Cached per pose and per entity set, so a still camera costs nothing."""
        from .. import viewstats
        key = (tuple(np.round(camera.position, 3)), round(camera.yaw, 5), round(camera.pitch, 5), round(camera.roll, 5), round(camera.fov, 5), round(camera.aspect, 4),
               getattr(self, "_entity_version", 0), id(self.bsp), bool(self.show["bsp"]), self.show.get("detail"), bool(self.show["context"]), bool(self.show["game_view"]), len(self.entities), self._auto_lod[2], round(float(self.show.get("char_lod") or 0), 2))
        hit = getattr(self, "_cost_cache", None)
        if hit is not None and hit[0] == key:
            return hit[1]

        stats = viewstats.view_stats(camera, self.bsp, self._drawn_entities(), self._cost_model_of, self.draw_lod, bool(self.show["bsp"]))
        self._cost_cache = (key, stats)
        return stats

    def draw_lod(self, e) -> int:
        """Geometry level to draw for an entity. show['detail']: 'auto' (the default) = the game's character LOD rule at the current eye (charlod.lod_for: past the Character LOD distance, or
        over the triangle line; a hero, a movie star and a card stay as they are; the instance's Always high / Always low wins), 'chosen' = what you chose per thing (Entity.draw_lod: far
        only for 'Always low' on a model the game does not keep in full detail), 'high' / 'low' = every model at one level."""
        preview = self.show.get("detail", "auto")
        if preview == "high":
            return 0
        if preview == "low":
            return 0 if getattr(e, "full_detail", False) else 1
        if preview == "auto":
            eye, distance, over_line = self._auto_lod
            return charlod.lod_for(e, eye, distance, over_line)
        return int(getattr(e, "draw_lod", 0) or 0)

    def _refresh_auto_lod(self, camera):
        """Detail preview 'auto': decide which characters are low for this camera, and re-prepare the instances only when that set changes (a still camera costs nothing). The triangle line
        uses the view's own estimate (viewstats), which has no 30 frame hold and counts the frustum only: an ESTIMATE of the game's last-frame rule."""
        if self.show.get("detail") != "auto":
            return
        distance = float(self.show.get("char_lod") or charlod.DEFAULT_DISTANCE)
        eye = np.array(camera.position, np.float64)
        entities = self._drawn_entities()
        over_line = False
        if len(entities) and any(charlod.is_character(e) and e.model_tag is not None for e in entities):
            from .. import viewstats
            self._auto_lod = (eye, distance, False)
            stats = viewstats.view_stats(camera, self.bsp, entities, self._cost_model_of, self.draw_lod, bool(self.show["bsp"]))
            over_line = stats.tris > charlod.TRIS_ON
        lows = frozenset(e.key for e in entities if charlod.lod_for(e, eye, distance, over_line))
        self._auto_lod = (eye, distance, over_line)
        signature = (lows, id(self.entities), len(self.entities))
        if signature != self._auto_sig:
            self._auto_sig = signature
            self._dirty_entities = True
            self._entity_version = getattr(self, "_entity_version", 0) + 1

    def _cost_model_of(self, e, lod):
        try:
            return self.catalog.model(int(e.model_tag), int(e.variant or 0), lod, e.source == "cutscene") if self.catalog is not None else None
        except (KeyError, ValueError):
            return None

    def _drawn_entities(self):
        """The entities to draw: everything, minus the context props when they are switched off, minus what the cutscene
        hides in game view (the game does not draw it)."""
        out = self.entities if self.show["context"] else [e for e in self.entities if not e.context]
        if self.show["game_view"]:
            out = [e for e in out if not cutscene_hidden(e)]
        return out

    def _card_verdict(self, e):
        """What the Dreamcast does with a Card request for this entity: ('ok' | 'degrade', reason).
        src/impostor.c impostor_card_verdict: a card is shown only when its static atlas is resident and every scripted clip of the
        model in this scene is (catalog.card_status READY); otherwise it is drawn as its model, vehicles included
        (level.c resolve_card_requests, impostor_card_representation)."""
        scene = e.scene if e.source == "cutscene" else None
        key = (int(e.model_tag), scene)
        hit = self._verdicts.get(key)
        if hit is None:
            hit = ("ok", "")
            status = getattr(self.catalog, "card_status", None)
            if status is not None:
                try:
                    st = status(int(e.model_tag), scene)
                except Exception:  # noqa: BLE001 - unknown model: the plain card path decides
                    st = None
                if st is not None and st.state != READY:
                    hit = ("degrade", st.reason)
            self._verdicts[key] = hit
        return hit

    @property
    def space_shot(self):
        """A cutscene on the a10_space BSP: the game lights its models with the lifted formula (level.c:1853-1855)."""
        return bool(self.show["cinematic"] and self.bsp is not None and getattr(self.bsp, "name", "") == "a10_space")

    # ------------------------------------------------------------------------------------------------ bounds helpers
    def entity_bounds(self, keys=None):
        """(centre, radius) enclosing the entities `keys` (all when None), or None. Context props only count when asked for by key."""
        self._prepare_if_possible()
        recs = [self.rec_by_key[k] for k in keys if k in self.rec_by_key] if keys is not None else \
            [r for r in self.recs if not r.entity.context]
        if not recs:
            return None
        lo = np.min([r.centre - r.radius for r in recs], axis=0)
        hi = np.max([r.centre + r.radius for r in recs], axis=0)
        c = (lo + hi) * 0.5
        return c, float(max(np.linalg.norm(r.centre - c) + r.radius for r in recs))

    def scene_bounds(self):
        """(centre, radius) of the visible BSP and the entities, or None when the scene is empty."""
        parts = []
        eb = self.entity_bounds()
        if eb is not None:
            parts.append((eb[0] - eb[1], eb[0] + eb[1]))
        if self.bsp is not None and self.show["bsp"]:
            parts.append((np.asarray(self.bsp.bounds_min, np.float64), np.asarray(self.bsp.bounds_max, np.float64)))
        if not parts:
            return None
        lo = np.min([p[0] for p in parts], axis=0)
        hi = np.max([p[1] for p in parts], axis=0)
        return (lo + hi) * 0.5, float(np.linalg.norm(hi - lo) * 0.5)

    def focus_bounds(self):
        """(centre, radius) for a first framing: the entities standing inside the shown BSP (a space shot's bombers 450 wu away
        would zoom the level out of sight), else the BSP, else every entity."""
        self._prepare_if_possible()
        if self.bsp is not None and self.show["bsp"]:
            lo = np.asarray(self.bsp.bounds_min, np.float64) - 2.0
            hi = np.asarray(self.bsp.bounds_max, np.float64) + 2.0
            inside = [r for r in self.recs if not r.entity.context and (r.centre >= lo).all() and (r.centre <= hi).all()]
            if inside:
                keys = [r.entity.key for r in inside]
                return self.entity_bounds(keys)
            return (lo + hi) * 0.5, float(np.linalg.norm(hi - lo) * 0.5)
        return self.entity_bounds()

    def _prepare_if_possible(self):
        """Entity records for CPU-only queries (bounds, labels): never touches GL, so it works without a current context.
        The full GPU preparation (`_prepare`) replaces them at the next frame."""
        if self._dirty_entities and self._cpu_version != self._entity_version:
            self._prepare_cpu()
            self._cpu_version = self._entity_version

    def _prepare_cpu(self):
        """Bounds for callers without a GL context (frame_selection before the widget initialised): positions only."""
        recs = []
        for i, e in enumerate(self._drawn_entities()):
            mat = np.asarray(e.matrix(), np.float64)
            radius = 0.5
            lmin, lmax = np.zeros(3), np.zeros(3)
            kind = "model"
            mk = getattr(e, "marker", None) if e.source == "gameplay" else None
            if mk is not None and (mk.layer == "triggers" or e.model_tag is None):
                lmin, lmax = np.asarray(mk.lmin, np.float64), np.asarray(mk.lmax, np.float64)
                radius = float(np.linalg.norm(lmax - lmin) * 0.5)
                kind = "volume" if mk.layer == "triggers" else "marker"
            elif e.model_tag is not None and self.catalog is not None:
                try:
                    m = self.catalog.model(int(e.model_tag), int(e.variant or 0), self.draw_lod(e), cinematic=e.source == "cutscene")
                    lmin, lmax = m.bounds_min.astype(np.float64), m.bounds_max.astype(np.float64)
                    radius = float(np.linalg.norm(lmax - lmin) * 0.5) * float(e.scale or 1.0)
                except Exception:  # noqa: BLE001
                    pass
            centre = mat[:3, :3] @ ((lmin + lmax) * 0.5) + mat[:3, 3]
            recs.append(EntRec(i, e, kind, None, mat, centre, max(radius, 0.05), lmin, lmax,
                               ghost=ghosted(e)))
        self.recs = recs
        self.rec_by_key = {r.entity.key: r for r in recs}

    # ------------------------------------------------------------------------------------------------ targets
    def _ensure_targets(self, w, h):
        t = self.targets
        if t is None or t.width != w or t.height != h:
            if t is not None:
                t.dispose()
            self.targets = Targets(w, h, self.samples)    # samples were clamped to GL_MAX_SAMPLES in initialize
            self._id_sig = None

    def _update_flags(self):
        if not self._flags_dirty:
            return
        self._flags_dirty = False
        n = len(self.recs) + 1
        rows = max(1, (n + 1023) // 1024)
        arr = np.zeros(rows * 1024, np.uint8)
        for k in self.selection:
            r = self.rec_by_key.get(k)
            if r is not None and r.id:
                arr[r.id] |= 1
        if self.hover is not None:
            r = self.rec_by_key.get(self.hover)
            if r is not None and r.id:
                arr[r.id] |= 2
        GL.glActiveTexture(GL.GL_TEXTURE1)
        GL.glBindTexture(GL.GL_TEXTURE_2D, self.flags_tex)
        GL.glPixelStorei(GL.GL_UNPACK_ALIGNMENT, 1)
        GL.glTexImage2D(GL.GL_TEXTURE_2D, 0, GL.GL_R8, 1024, rows, 0, GL.GL_RED, GL.GL_UNSIGNED_BYTE, arr)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MIN_FILTER, GL.GL_NEAREST)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAG_FILTER, GL.GL_NEAREST)
        GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAX_LEVEL, 0)
        GL.glPixelStorei(GL.GL_UNPACK_ALIGNMENT, 4)
        GL.glActiveTexture(GL.GL_TEXTURE0)

    # ------------------------------------------------------------------------------------------------ per-frame data
    def _bsp_buffers(self):
        if self.bsp is None:
            return None
        if self._bsp_gl_src is not self.bsp:
            if self._bsp_gl is not None:
                self._bsp_gl.dispose()
            self._bsp_gl = BspGL(self.bsp)
            self._bsp_gl_src = self.bsp
        return self._bsp_gl

    def _matrices(self, camera, aspect):
        view = camera.view_matrix()
        proj_std = camera.projection_matrix(aspect, False)
        vp_std = proj_std.astype(np.float64) @ view.astype(np.float64)
        if self.reverse_z:
            vp_draw = camera.projection_matrix(aspect, True).astype(np.float64) @ view.astype(np.float64)
        else:
            vp_draw = vp_std
        return view, vp_std, vp_draw

    def _build_frame(self, camera, width, height, viewport):
        self._prepare()
        vx, vy, vw, vh = viewport if viewport else (0, 0, width, height)
        aspect = vw / max(vh, 1)
        view, vp_std, vp_draw = self._matrices(camera, aspect)
        sig = (vp_std.tobytes(), (vx, vy, vw, vh), (width, height), self._entity_version, self.mode == "wireframe",
               bool(self.show["bsp"]), id(self.bsp), id(self.catalog))
        f = Frame()
        f.sig = sig
        f.vp_std, f.vp_draw, f.view = vp_std, vp_draw, view
        f.viewport, f.size, f.aspect = (vx, vy, vw, vh), (width, height), aspect
        f.eye = np.array(camera.position, np.float64)
        f.axes = (camera.right(), camera.up(), camera.forward())
        planes = frustum_planes(vp_std)
        n = len(self.recs)
        vis = spheres_visible(planes, self._centres, self._radii) if n else np.zeros(0, bool)
        f.visible = vis
        # -- model instances ------------------------------------------------------------------------------------
        chunks, cursor = [], 0
        for (gkey, dim, ghost), idxs in self._groups.items():
            sel = idxs[vis[idxs]]
            mesh = self._mesh(gkey) if gkey != ("marker",) else self.marker
            if mesh is None or not len(sel):
                continue
            arr = np.zeros(len(sel), INSTANCE_DTYPE)
            arr["m"] = self._mat16[sel]
            arr["id"] = self._ids[sel]
            f.groups.append(GroupDraw(mesh, cursor * INSTANCE_STRIDE, len(sel), sel, dim, ghost))
            chunks.append(arr)
            if mesh.has_translucent and not ghost:     # a ghost draws all its batches in the ghost pass
                d = np.linalg.norm(self._centres[sel] - f.eye, axis=1)
                for k in range(len(sel)):
                    for b in mesh.batches:
                        if b.kind in TRANSLUCENT_KINDS:
                            f.trans.append((float(d[k]), "model", (f.groups[-1], k, b)))
            cursor += len(sel)
        if chunks:
            inst = np.concatenate(chunks)
            GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.inst_vbo)
            GL.glBufferData(GL.GL_ARRAY_BUFFER, inst.nbytes, inst, GL.GL_STREAM_DRAW)
        # -- cards -------------------------------------------------------------------------------------------------
        quads = []
        for gkey, idxs in self._card_groups.items():
            sel = idxs[vis[idxs]]
            if not len(sel):
                continue
            card = self.recs[sel[0]].card
            pos = np.array([self.recs[i].mat[:3, 3] for i in sel])
            scl = np.array([float(self.recs[i].entity.scale or 1.0) for i in sel])
            rot = np.array([self.recs[i].entity.rotation_matrix() for i in sel])
            corners, cel, rects, valid = card_quads(f.eye, f.axes, card, pos, rot, scl, camera.near)
            for j, i in enumerate(sel):
                if valid[j]:
                    quads.append((i, corners[j], rects[j], gkey[1], card, False))
        for i in self._nocard:
            if not vis[i]:
                continue
            r = self.recs[i]
            right, up, _ = f.axes
            c, h = r.centre, max(r.radius, 0.15)
            corners = np.array([c - right * h + up * h, c + right * h + up * h, c - right * h - up * h,
                                c + right * h - up * h])
            quads.append((i, corners, np.array([0.0, 0.0, 1.0, 1.0]), None, None, True))
        quads = quads[:MAX_CARDS]
        if quads:
            verts = np.zeros(len(quads) * 4, self.card_dtype)
            uvc = np.array([[0.0, 0.0], [1.0, 0.0], [0.0, 1.0], [1.0, 1.0]])
            for q, (i, corners, rect, tag, card, placeholder) in enumerate(quads):
                v = verts[q * 4:q * 4 + 4]
                v["p"] = corners
                v["r"] = rect
                v["id"] = self.recs[i].id
                if placeholder:
                    v["uv"] = uvc
                else:
                    v["uv"][:, 0] = np.where(uvc[:, 0] > 0, rect[2], rect[0])
                    v["uv"][:, 1] = np.where(uvc[:, 1] > 0, rect[3], rect[1])
                c = corners.mean(axis=0)
                f.cards.append((float(np.linalg.norm(c - f.eye)), q, self.recs[i], tag, placeholder))
            GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.card_vbo)
            GL.glBufferData(GL.GL_ARRAY_BUFFER, verts.nbytes, verts, GL.GL_STREAM_DRAW)
        for item in f.cards:
            f.trans.append((item[0], "card", item))
        # -- BSP chunks ----------------------------------------------------------------------------------------------
        bg = self._bsp_buffers() if self.show["bsp"] else None
        f.bsp = bg
        if bg is not None and bg.bsp.chunk_count:
            b = bg.bsp
            cv = aabbs_visible(planes, b.chunk_min, b.chunk_max)
            order = np.nonzero(cv)[0]
            order = order[np.argsort(bg.first[order], kind="stable")]
            opaque = {}
            for c in order:
                kind = int(bg.kind[c])
                if kind in TRANSLUCENT_KINDS and self.mode != "wireframe":
                    near = np.clip(f.eye, b.chunk_min[c], b.chunk_max[c])
                    f.bsp_trans.append((float(np.linalg.norm(near - f.eye)), int(c)))
                    f.trans.append((f.bsp_trans[-1][0], "bsp", int(c)))
                    continue
                lst = opaque.setdefault(int(bg.material[c]), [])
                first, count = int(bg.first[c]), int(bg.count[c])
                if lst and lst[-1][0] + lst[-1][1] == first:
                    lst[-1] = (lst[-1][0], lst[-1][1] + count)
                else:
                    lst.append((first, count))
            f.bsp_opaque = opaque
        f.trans.sort(key=lambda item: -item[0])
        return f

    # ------------------------------------------------------------------------------------------------ state helpers
    def _begin_state(self, vp_rect):
        vx, vy, vw, vh = vp_rect
        GL.glViewport(vx, vy, vw, vh)
        GL.glEnable(GL.GL_SCISSOR_TEST)
        GL.glScissor(vx, vy, vw, vh)
        if self.reverse_z:
            self._clip_control(0x8CA1, 0x935F)    # GL_LOWER_LEFT, GL_ZERO_TO_ONE
            GL.glDepthFunc(GL.GL_GEQUAL)
            GL.glClearDepth(0.0)
        else:
            GL.glDepthFunc(GL.GL_LEQUAL)
            GL.glClearDepth(1.0)
        GL.glEnable(GL.GL_DEPTH_TEST)
        GL.glDepthMask(GL.GL_TRUE)
        GL.glFrontFace(GL.GL_CCW)
        GL.glDisable(GL.GL_BLEND)
        GL.glDisable(GL.GL_CULL_FACE)
        GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_FILL)
        self._cull = False
        self._blend = None
        self._depth_write = True

    def _end_state(self):
        if self.reverse_z:
            self._clip_control(0x8CA1, 0x935E)    # restore GL_NEGATIVE_ONE_TO_ONE for Qt's own drawing
        GL.glDepthFunc(GL.GL_LESS)
        GL.glClearDepth(1.0)
        GL.glDepthMask(GL.GL_TRUE)
        GL.glDisable(GL.GL_DEPTH_TEST)
        GL.glDisable(GL.GL_CULL_FACE)
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glDisable(GL.GL_BLEND)
        GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_FILL)
        GL.glBindVertexArray(0)
        GL.glUseProgram(0)
        GL.glActiveTexture(GL.GL_TEXTURE1)
        GL.glBindTexture(GL.GL_TEXTURE_2D, 0)
        GL.glActiveTexture(GL.GL_TEXTURE0)
        GL.glBindTexture(GL.GL_TEXTURE_2D, 0)
        GL.glBindSampler(0, 0)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, 0)

    def _cull_state(self, on):
        if on != self._cull:
            self._cull = on
            (GL.glEnable if on else GL.glDisable)(GL.GL_CULL_FACE)
            if on:
                GL.glCullFace(GL.GL_BACK)

    def _blend_state(self, mode):
        """None | 'alpha' | 'add' | 'multiply' (frame * fragment, level.c kind 5) with depth writes off while blending."""
        if mode == self._blend:
            return
        self._blend = mode
        if mode is None:
            GL.glDisable(GL.GL_BLEND)
            self._depth_mask(True)
        elif mode == "multiply":
            GL.glEnable(GL.GL_BLEND)
            GL.glBlendFunc(GL.GL_DST_COLOR, GL.GL_ZERO)
            self._depth_mask(False)
        else:
            GL.glEnable(GL.GL_BLEND)
            GL.glBlendFunc(GL.GL_SRC_ALPHA, GL.GL_ONE if mode == "add" else GL.GL_ONE_MINUS_SRC_ALPHA)
            self._depth_mask(False)

    def _depth_mask(self, on):
        if on != self._depth_write:
            self._depth_write = on
            GL.glDepthMask(GL.GL_TRUE if on else GL.GL_FALSE)

    # ------------------------------------------------------------------------------------------------ material binding
    def _bind_material(self, prog, kind, two_sided, bitmap, clamp, wire, ids):
        """Set the uniforms/texture of one batch. -> False when the batch is not drawn (DC skips untextured non-glass)."""
        if bitmap is None or bitmap == 0xFFFFFFFF:
            if kind != 4:
                return False
            state = 1
        elif bitmap == MISSING_BITMAP:
            state = 2
        else:
            tex = self.textures.bitmap(bitmap)
            if tex is None:            # load deferred to a later frame (budget): redraw soon
                self._tex_pending = True
                if ids:                # the id pass only needs the silhouette: draw it untextured, but do not cache the buffer
                    self._ids_partial = True
                    state = 1
                elif kind != 4:
                    return False       # hold the batch back this frame
                else:
                    state = 1
            elif tex == 0:
                state = 2              # the build has no such bitmap: magenta checker, so it is noticed
            else:
                state = 0
                self.textures.bind(tex, clamp)
        prog.i("uTexState", state)
        prog.i("uKind", kind)
        self._cull_state(not two_sided and not wire)
        if ids:
            self._blend_state(None)
        elif wire:
            self._blend_state(None)
        elif kind in (1, 3, 4):
            self._blend_state("alpha")
        elif kind == 2:
            self._blend_state("add")
        elif kind == 5:
            self._blend_state("multiply")
        else:
            self._blend_state(None)
        return True

    def _surface_uniforms(self, prog, vp, rep, wire_color):
        prog.use()
        prog.mat4("uVP", vp)
        prog.i("uMode", MODE_INDEX[self.mode])
        prog.v3("uRep", rep)
        prog.v3("uWire", wire_color)
        prog.v3("uSun", self.SUN)
        prog.f("uExposure", self.exposure)
        prog.f("uDim", 1.0)
        prog.f("uAlpha", 1.0)
        prog.f("uFloor", self.bsp_floor)
        amb, gain = SPACE_SHADE if self.space_shot else MODEL_SHADE
        prog.f("uAmb", amb)
        prog.f("uGain", gain)
        prog.i("uTex", 0)

    # ------------------------------------------------------------------------------------------------ passes
    def _draw_bsp(self, f, ids=False):
        bg = f.bsp
        if bg is None:
            return
        prog = self.p_bsp_id if ids else self.p_bsp
        self._surface_uniforms(prog, f.vp_draw, REP_MODEL, WIRE_BSP)
        wire = self.mode == "wireframe"
        GL.glBindVertexArray(bg.vao)
        b = bg.bsp
        for m, ranges in f.bsp_opaque.items():
            mat = b.materials[m]
            if ids and mat.kind in TRANSLUCENT_KINDS:
                continue
            if not self._bind_material(prog, mat.kind, mat.two_sided, mat.bitmap, bg.clamp[m], wire, ids):
                continue
            for first, count in ranges:
                GL.glDrawElements(GL.GL_TRIANGLES, count, GL.GL_UNSIGNED_INT, voidp(first * 4))
        self.stats["bsp_chunks"] = sum(len(r) for r in f.bsp_opaque.values()) + len(f.bsp_trans)

    def _draw_bsp_chunk(self, f, chunk):
        bg = f.bsp
        b = bg.bsp
        m = int(bg.material[chunk])
        mat = b.materials[m]
        prog = self.p_bsp
        self._surface_uniforms(prog, f.vp_draw, REP_MODEL, WIRE_BSP)
        GL.glBindVertexArray(bg.vao)
        if self._bind_material(prog, mat.kind, mat.two_sided, mat.bitmap, bg.clamp[m], False, False):
            GL.glDrawElements(GL.GL_TRIANGLES, int(bg.count[chunk]), GL.GL_UNSIGNED_INT, voidp(int(bg.first[chunk]) * 4))

    def _draw_models(self, f, ids=False):
        prog = self.p_model_id if ids else self.p_model
        self._surface_uniforms(prog, f.vp_draw, REP_MODEL, WIRE_MODEL)
        wire = self.mode == "wireframe"
        calls = 0
        for g in f.groups:
            if g.ghost and not ids and not wire:
                continue                     # drawn translucent after everything else (_draw_ghosts)
            mesh = g.mesh
            prog.f("uDim", UNUSED_DIM if g.dim else 1.0)
            GL.glBindVertexArray(mesh.vao)
            mesh.point_instances(self.inst_vbo, g.offset)
            for b in mesh.batches:
                if not ids and b.kind in TRANSLUCENT_KINDS and not wire:
                    continue
                if not self._bind_material(prog, b.kind, b.two_sided, b.bitmap, b.clamp, wire, ids):
                    continue
                GL.glDrawElementsInstanced(GL.GL_TRIANGLES, b.count, GL.GL_UNSIGNED_INT, voidp(b.offset), g.count)
                calls += 1
        prog.f("uDim", 1.0)
        self.stats["model_draws"] = calls
        self.stats["model_instances"] = sum(g.count for g in f.groups)

    def _draw_ghosts(self, f):
        """Things removed from the game: every batch at GHOST_ALPHA, blended, no depth writes (what is behind shows through)."""
        ghosts = [g for g in f.groups if g.ghost]
        if not ghosts:
            return
        prog = self.p_model
        self._surface_uniforms(prog, f.vp_draw, REP_MODEL, WIRE_MODEL)
        prog.f("uAlpha", GHOST_ALPHA)
        for g in ghosts:
            mesh = g.mesh
            prog.f("uDim", UNUSED_DIM if g.dim else 1.0)
            GL.glBindVertexArray(mesh.vao)
            mesh.point_instances(self.inst_vbo, g.offset)
            for b in mesh.batches:
                if not self._bind_material(prog, b.kind, b.two_sided, b.bitmap, b.clamp, False, False):
                    continue
                self._blend_state("alpha")
                GL.glDrawElementsInstanced(GL.GL_TRIANGLES, b.count, GL.GL_UNSIGNED_INT, voidp(b.offset), g.count)
        prog.f("uAlpha", 1.0)
        prog.f("uDim", 1.0)
        self._blend_state(None)

    def _draw_model_item(self, f, group, k, batch):
        prog = self.p_model
        self._surface_uniforms(prog, f.vp_draw, REP_MODEL, WIRE_MODEL)
        mesh = group.mesh
        prog.f("uDim", UNUSED_DIM if group.dim else 1.0)
        GL.glBindVertexArray(mesh.vao)
        mesh.point_instances(self.inst_vbo, group.offset + k * INSTANCE_STRIDE)
        if self._bind_material(prog, batch.kind, batch.two_sided, batch.bitmap, batch.clamp, False, False):
            GL.glDrawElementsInstanced(GL.GL_TRIANGLES, batch.count, GL.GL_UNSIGNED_INT, voidp(batch.offset), 1)

    def _draw_card(self, f, item, ids=False, prog=None):
        _, q, rec, tag, placeholder = item
        prog = prog or (self.p_card_id if ids else self.p_card)
        prog.f("uDim", UNUSED_DIM if rec.dim else 1.0)
        prog.f("uAlpha", GHOST_ALPHA if rec.ghost and not ids else 1.0)
        if placeholder:
            prog.i("uPlaceholder", 1)
        else:
            prog.i("uPlaceholder", 0)
            tex = self.textures.atlas(tag, rec.card)
            self.textures.bind(tex, True)
            side = self.textures.size(("atlas", int(tag)))[0]
            prog.f("uTexel", 1.0 / max(side, 1))
        GL.glDrawElements(GL.GL_TRIANGLES, 6, GL.GL_UNSIGNED_INT, voidp(q * 6 * 4))

    def _card_program(self, f, ids):
        prog = self.p_card_id if ids else self.p_card
        prog.use()
        prog.mat4("uVP", f.vp_draw)
        prog.i("uMode", MODE_INDEX[self.mode])
        prog.v3("uRep", REP_CARD)
        prog.v3("uWire", WIRE_CARD)
        prog.f("uExposure", self.exposure)
        prog.i("uTex", 0)
        GL.glBindVertexArray(self.card_vao)
        self._cull_state(False)
        return prog

    def _draw_sky(self, f, camera):
        self.p_sky.use()
        inv = np.linalg.inv(f.vp_std)
        self.p_sky.mat4("uInvVP", inv)
        self.p_sky.v3("uHorizon", (0.50, 0.58, 0.67))
        self.p_sky.v3("uZenith", (0.13, 0.19, 0.31))
        self.p_sky.v3("uGround", (0.10, 0.11, 0.13))
        GL.glDisable(GL.GL_DEPTH_TEST)
        GL.glBindVertexArray(self.empty_vao)
        GL.glDrawArrays(GL.GL_TRIANGLES, 0, 3)
        GL.glEnable(GL.GL_DEPTH_TEST)

    def _draw_grid(self, f, camera):
        eye = f.eye
        fade = float(min(max(150.0, abs(eye[2]) * 40.0 + 150.0), 6000.0))
        extent = fade * 1.25
        self.p_grid.use()
        self.p_grid.mat4("uVP", f.vp_draw)
        self.p_grid.v3("uEye", (eye[0], eye[1], eye[2]))
        self.p_grid.f("uExtent", extent)
        self.p_grid.f("uFade", fade)
        self._blend_state("alpha")
        self._cull_state(False)
        GL.glEnable(GL.GL_POLYGON_OFFSET_FILL)
        GL.glPolygonOffset(1.0, 1.0) if self.reverse_z else GL.glPolygonOffset(-1.0, -1.0)   # toward the eye either way
        GL.glBindVertexArray(self.grid_vao)
        GL.glDrawArrays(GL.GL_TRIANGLES, 0, 6)
        GL.glDisable(GL.GL_POLYGON_OFFSET_FILL)
        # the Z axis (blue)
        line = np.zeros(2, dtype=[("p", "<f4", 3), ("c", "<f4", 4)])
        line["p"] = ((0, 0, -fade), (0, 0, fade))
        line["c"] = (0.25, 0.45, 1.0, 0.8)
        self.p_lines.use()
        self.p_lines.mat4("uVP", f.vp_draw)
        GL.glBindVertexArray(self.line_vao)
        GL.glBindBuffer(GL.GL_ARRAY_BUFFER, self.line_vbo)
        GL.glBufferData(GL.GL_ARRAY_BUFFER, line.nbytes, line, GL.GL_STREAM_DRAW)
        GL.glDrawArrays(GL.GL_LINES, 0, 2)
        self._blend_state(None)

    def _draw_scene(self, f, camera):
        t = self.targets
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, t.ms_fbo)
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glClearColor(0.0, 0.0, 0.0, 1.0)
        GL.glClear(GL.GL_COLOR_BUFFER_BIT)
        self._begin_state(f.viewport)
        GL.glClear(GL.GL_DEPTH_BUFFER_BIT | GL.GL_COLOR_BUFFER_BIT)
        wire = self.mode == "wireframe"
        if wire:
            GL.glClearColor(0.055, 0.06, 0.07, 1.0)
            GL.glClear(GL.GL_COLOR_BUFFER_BIT)
        else:
            self._draw_sky(f, camera)
        if wire:
            GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_LINE)
        self._draw_bsp(f)
        self._draw_models(f)
        if wire:
            GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_FILL)
        if self.show["grid"] and not self.show["game_view"] and not self.pilot:
            self._draw_grid(f, camera)
        # translucent: back to front across glass/alpha/additive model batches, BSP chunks and cards
        if wire:
            GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_LINE)
        for dist, tag, payload in f.trans:
            if tag == "model":
                if wire:
                    continue
                self._draw_model_item(f, *payload)
            elif tag == "bsp":
                self._draw_bsp_chunk(f, payload)
            else:
                prog = self._card_program(f, False)
                self._blend_state(None if wire else "alpha")
                self._draw_card(f, payload, False, prog)
        GL.glPolygonMode(GL.GL_FRONT_AND_BACK, GL.GL_FILL)
        self._blend_state(None)
        if not wire:
            self._draw_ghosts(f)
        # resolve the multisampled scene
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glBindFramebuffer(GL.GL_READ_FRAMEBUFFER, t.ms_fbo)
        GL.glBindFramebuffer(GL.GL_DRAW_FRAMEBUFFER, t.res_fbo)
        GL.glBlitFramebuffer(0, 0, t.width, t.height, 0, 0, t.width, t.height, GL.GL_COLOR_BUFFER_BIT, GL.GL_NEAREST)

    def _draw_ids(self, f):
        t = self.targets
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, t.id_fbo)
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glClearBufferuiv(GL.GL_COLOR, 0, np.zeros(4, np.uint32))
        self._begin_state(f.viewport)
        GL.glClear(GL.GL_DEPTH_BUFFER_BIT)
        GL.glDisable(GL.GL_BLEND)
        self._ids_partial = False
        self._draw_bsp(f, ids=True)
        self._draw_models(f, ids=True)
        if f.cards:
            prog = self._card_program(f, True)
            self._blend_state(None)
            for item in f.cards:
                self._draw_card(f, item, True, prog)
        self._id_sig = None if self._ids_partial else f.sig

    def _ensure_ids(self, f):
        if self._id_sig != f.sig:
            self._draw_ids(f)

    def _draw_outline(self, f):
        t = self.targets
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, t.res_fbo)
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glDisable(GL.GL_DEPTH_TEST)
        GL.glViewport(0, 0, t.width, t.height)
        GL.glEnable(GL.GL_BLEND)
        GL.glBlendFunc(GL.GL_SRC_ALPHA, GL.GL_ONE_MINUS_SRC_ALPHA)
        p = self.p_outline
        p.use()
        p.i("uIds", 2)
        p.i("uFlags", 1)
        p.v3("uSelColor", SELECT_COLOR)
        p.v3("uHoverColor", HOVER_COLOR)
        GL.glActiveTexture(GL.GL_TEXTURE2)
        GL.glBindTexture(GL.GL_TEXTURE_2D, t.id_tex)
        GL.glBindSampler(2, 0)
        GL.glActiveTexture(GL.GL_TEXTURE1)
        GL.glBindTexture(GL.GL_TEXTURE_2D, self.flags_tex)
        GL.glBindSampler(1, 0)
        GL.glBindVertexArray(self.empty_vao)
        GL.glDrawArrays(GL.GL_TRIANGLES, 0, 3)
        GL.glActiveTexture(GL.GL_TEXTURE2)
        GL.glBindTexture(GL.GL_TEXTURE_2D, 0)
        GL.glActiveTexture(GL.GL_TEXTURE0)
        GL.glDisable(GL.GL_BLEND)

    def _present(self, target_fbo, width, height):
        t = self.targets
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, target_fbo)
        GL.glDisable(GL.GL_SCISSOR_TEST)
        GL.glDisable(GL.GL_DEPTH_TEST)
        GL.glDisable(GL.GL_BLEND)
        GL.glViewport(0, 0, width, height)
        self.p_present.use()
        self.p_present.i("uImage", 0)
        GL.glActiveTexture(GL.GL_TEXTURE0)
        GL.glBindTexture(GL.GL_TEXTURE_2D, t.res_tex)
        GL.glBindSampler(0, 0)
        GL.glBindVertexArray(self.empty_vao)
        GL.glDrawArrays(GL.GL_TRIANGLES, 0, 3)

    # ------------------------------------------------------------------------------------------------ public drawing
    def render(self, camera, target_fbo, width, height, viewport=None):
        """Draw the scene into `target_fbo` (0 or a widget FBO), `width` x `height` device pixels. `viewport` = (x, y, w, h) in
        GL window coordinates (origin bottom left) restricts the 3D view (the 4:3 cinematic letterbox)."""
        t0 = time.perf_counter()
        width, height = max(int(width), 1), max(int(height), 1)
        self.textures.begin_frame(self.texture_budget)
        self._tex_pending = False
        self._ensure_targets(width, height)
        self._refresh_auto_lod(camera)
        f = self._build_frame(camera, width, height, viewport)
        self._frame = f
        self._update_flags()
        self._draw_scene(f, camera)
        if self.selection or self.hover:
            self._ensure_ids(f)
            self._draw_outline(f)
        self._present(target_fbo, width, height)
        self._end_state()
        self.stats["ms"] = (time.perf_counter() - t0) * 1000.0
        self.stats["entities_visible"] = int(f.visible.sum()) if f.visible is not None else 0
        return f

    @property
    def needs_redraw(self):
        """True while textures are still streaming in (the caller should schedule another frame)."""
        return self.textures.pending or self._tex_pending

    def read_pixels(self):
        """The last rendered frame (the resolve FBO) as an RGBA uint8 array (h, w, 4), top row first."""
        t = self.targets
        GL.glBindFramebuffer(GL.GL_READ_FRAMEBUFFER, t.res_fbo)
        GL.glReadBuffer(GL.GL_COLOR_ATTACHMENT0)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 1)
        data = GL.glReadPixels(0, 0, t.width, t.height, GL.GL_RGBA, GL.GL_UNSIGNED_BYTE)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 4)
        arr = np.frombuffer(data, np.uint8) if isinstance(data, (bytes, bytearray)) else np.asarray(data, np.uint8)
        return np.ascontiguousarray(arr.reshape(t.height, t.width, 4)[::-1])

    # ------------------------------------------------------------------------------------------------ picking
    def _id_frame(self, camera, width, height, viewport):
        """Make sure the id buffer matches this camera. -> frame."""
        width, height = max(int(width), 1), max(int(height), 1)
        self.textures.begin_frame(3600.0)       # picking must see every surface: no texture streaming budget
        self._ensure_targets(width, height)
        self._refresh_auto_lod(camera)
        f = self._build_frame(camera, width, height, viewport)
        self._frame = f
        if self._id_sig != f.sig:
            self._draw_ids(f)
            self._end_state()
        return f

    def _read_ids(self, x0, y0, w, h):
        t = self.targets
        GL.glBindFramebuffer(GL.GL_READ_FRAMEBUFFER, t.id_fbo)
        GL.glReadBuffer(GL.GL_COLOR_ATTACHMENT0)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 1)
        data = GL.glReadPixels(int(x0), int(y0), int(w), int(h), GL.GL_RED_INTEGER, GL.GL_UNSIGNED_INT)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 4)
        arr = np.frombuffer(data, np.uint32) if isinstance(data, (bytes, bytearray)) else np.asarray(data, np.uint32)
        return arr.reshape(-1)

    def pick(self, camera, x, y, width, height, viewport=None):
        """Entity key under the device pixel (x, y), y down, or None. Exact: reads the id buffer rendered with the same camera."""
        self._id_frame(camera, width, height, viewport)
        gy = int(height) - 1 - int(y)
        if not (0 <= int(x) < int(width) and 0 <= gy < int(height)):
            return None
        ids = self._read_ids(x, gy, 1, 1)
        return self.key_of(int(ids[0])) if len(ids) and ids[0] else None

    def depth_point(self, camera, x, y, width, height, viewport=None):
        """World point under the device pixel (x, y), y down, from the depth of the id pass (the BSP and every entity); None for sky."""
        f = self._id_frame(camera, width, height, viewport)
        gy = int(height) - 1 - int(y)
        if not (0 <= int(x) < int(width) and 0 <= gy < int(height)):
            return None
        t = self.targets
        GL.glBindFramebuffer(GL.GL_READ_FRAMEBUFFER, t.id_fbo)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 1)
        data = GL.glReadPixels(int(x), gy, 1, 1, GL.GL_DEPTH_COMPONENT, GL.GL_FLOAT)
        GL.glPixelStorei(GL.GL_PACK_ALIGNMENT, 4)
        d = float(np.frombuffer(data, np.float32)[0] if isinstance(data, (bytes, bytearray)) else np.asarray(data, np.float32).reshape(-1)[0])
        if (d <= 0.0) if self.reverse_z else (d >= 1.0):
            return None                                    # the clear value: nothing was drawn there
        vx, vy, vw, vh = f.viewport
        clip = np.array([2.0 * (int(x) + 0.5 - vx) / vw - 1.0, 2.0 * (gy + 0.5 - vy) / vh - 1.0,
                         d if self.reverse_z else 2.0 * d - 1.0, 1.0])
        w = np.linalg.solve(f.vp_draw, clip)
        return w[:3] / w[3] if abs(w[3]) > 1e-12 else None

    def pick_rect(self, camera, x0, y0, x1, y1, width, height, viewport=None):
        """Keys of every entity with at least one visible pixel inside the device rectangle (y down)."""
        self._id_frame(camera, width, height, viewport)
        xa, xb = sorted((int(x0), int(x1)))
        ya, yb = sorted((int(y0), int(y1)))
        xa, xb = max(xa, 0), min(xb, int(width) - 1)
        ya, yb = max(ya, 0), min(yb, int(height) - 1)
        if xb < xa or yb < ya:
            return set()
        ids = self._read_ids(xa, int(height) - 1 - yb, xb - xa + 1, yb - ya + 1)
        found = np.unique(ids)
        return {self.key_of(int(i)) for i in found if i and not self.recs[int(i) - 1].entity.context}   # a drag never sweeps up the props

    def pick_volume(self, camera, x, y, width, height, viewport=None):
        """Trigger volumes are not in the id buffer (wireframes): the nearest one whose projected box holds the device
        pixel (x, y), or None. CPU only."""
        self._prepare_if_possible()
        keys = [r.entity.key for r in self.recs if r.kind == "volume"]
        if not keys:
            return None
        info = self.screen_boxes(camera, width, height, viewport, keys=keys)
        best, best_d = None, None
        for key, d in info.items():
            if not d["ok"].all():
                continue
            c = d["corners"]
            if not (c[:, 0].min() <= x <= c[:, 0].max() and c[:, 1].min() <= y <= c[:, 1].max()):
                continue
            # inside the convex hull of the projected corners (half-plane test on the hull edges)
            hull = _convex_hull(c)
            inside = all((hull[(i + 1) % len(hull)][0] - hull[i][0]) * (y - hull[i][1]) -
                         (hull[(i + 1) % len(hull)][1] - hull[i][1]) * (x - hull[i][0]) >= -1e-6 for i in range(len(hull)))
            if not inside:
                continue
            dist = float(np.hypot(d["anchor"][0] - x, d["anchor"][1] - y))
            if best_d is None or dist < best_d:
                best, best_d = key, dist
        return best

    def project(self, camera, points, width, height, viewport=None):
        """World points (n,3) -> (n,3) device pixels (x, y down, clip w) with the overlay's projection."""
        vx, vy, vw, vh = viewport if viewport else (0, 0, width, height)
        aspect = vw / max(vh, 1)
        vp = camera.projection_matrix(aspect, False).astype(np.float64) @ camera.view_matrix().astype(np.float64)
        return project_points(vp, np.asarray(points, np.float64).reshape(-1, 3), vw, vh, vx, height - vy - vh)

    # ------------------------------------------------------------------------------------------------ overlay data
    def screen_boxes(self, camera, width, height, viewport=None, keys=None):
        """For labels and bounds ticks: {key: dict(corners (8,2) px y down, ok (8,) bool in front, anchor (x, y), rec)}.
        Pixel coordinates are in the same device pixels as the id buffer."""
        self._prepare_if_possible()
        vx, vy, vw, vh = viewport if viewport else (0, 0, width, height)
        aspect = vw / max(vh, 1)
        vp = camera.projection_matrix(aspect, False).astype(np.float64) @ camera.view_matrix().astype(np.float64)
        out = {}
        recs = [self.rec_by_key[k] for k in keys if k in self.rec_by_key] if keys is not None else self.recs
        recs = [r for r in recs if not r.entity.context]
        if not recs:
            return out
        n = len(recs)
        lo = np.array([r.lmin for r in recs], np.float64)
        hi = np.array([r.lmax for r in recs], np.float64)
        bits = np.array([[i & 1, (i >> 1) & 1, (i >> 2) & 1] for i in range(8)], np.float64)       # (8,3)
        local = lo[:, None, :] + (hi - lo)[:, None, :] * bits[None, :, :]                           # (n,8,3)
        mats = np.array([r.mat for r in recs])
        world = np.einsum("nij,nkj->nki", mats[:, :3, :3], local) + mats[:, None, :3, 3]
        centres = np.array([r.centre for r in recs])
        radii = np.array([r.radius for r in recs])
        top_world = centres + np.stack([np.zeros(n), np.zeros(n), radii], axis=1)
        y0 = height - vy - vh
        p = project_points(vp, world.reshape(-1, 3), vw, vh, vx, y0).reshape(n, 8, 3)
        anchors = project_points(vp, centres, vw, vh, vx, y0)
        tops = project_points(vp, top_world, vw, vh, vx, y0)
        for i, r in enumerate(recs):
            out[r.entity.key] = {"corners": p[i, :, :2], "ok": p[i, :, 2] > 1e-4,
                                 "anchor": (float(anchors[i, 0]), float(anchors[i, 1])),
                                 "top": (float(tops[i, 0]), float(tops[i, 1])), "front": bool(anchors[i, 2] > 1e-4),
                                 "rec": r}
        return out
