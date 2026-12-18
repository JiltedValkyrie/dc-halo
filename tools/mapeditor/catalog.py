"""Catalog: everything the editor can show, loaded lazily from assets_build/a10.

  cat = Catalog.open(workspace)            # AssetsMissing (a human message with the commands) when files are absent
  cat.models[tag] -> ModelInfo             # the 76 models.pak rows
  cat.model(tag, variant=0) -> ModelData   # numpy mesh, idle-posed, first permutation per region, near LOD
  cat.texture(bitmap_tag) -> RGBA | None
  cat.card(tag) -> CardData | None         # the real baked impostor atlas + cel table
  cat.card_status(tag, scene=None) -> CardStatus
  cat.bsp(name_or_index) -> BspData
  cat.placements(bsp_index=None) -> [Entity]
  cat.timeline('x10') -> CutsceneTimeline  (timeline.py)

OpenCE evidence for what is drawn how (AGENTS.md): placements are scenario_object_datum rows (scenario_definitions.h:73-85)
created by object_new_from_scenario (objects/objects.c:4065-4110); their orientation is
vectors3d_from_euler_angles3d -> matrix4x3_rotation_from_angles (math/matrix_math.c:656-686); the Dreamcast draws the first
permutation per region (src/level.c:1857-1874, region_permutation).
"""
import functools
import json
import math
import os
import re
import struct
import threading
import time
from collections import OrderedDict
from dataclasses import dataclass, field, replace
from pathlib import Path

import numpy as np

from . import ensure_asset_tools
from . import formats as F
from . import paths as P

ensure_asset_tools()
import convert_placements as CP  # noqa: E402  (the .pl membership rule the editor must show)

KIND_NAMES = ("scenery", "biped", "vehicle", "equipment", "weapon", "machine", "control", "light_fixture")
# inventory.json block name, palette name, object-names type string ('device machine' is the scenario's machine type)
_INVENTORY = (("scenery", "scenery", "scenery palette"), ("biped", "bipeds", "biped palette"),
              ("vehicle", "vehicles", "vehicle palette"), ("equipment", "equipment", "equipment palette"),
              ("weapon", "weapons", "weapon palette"), ("machine", "machines", "machine palette"),
              ("control", "controls", "control palette"))
TYPE_TO_KIND = {"scenery": "scenery", "biped": "biped", "vehicle": "vehicle", "equipment": "equipment", "weapon": "weapon",
                "device machine": "machine", "machine": "machine", "device control": "control", "control": "control",
                "device light fixture": "light_fixture", "light fixture": "light_fixture"}
KIND_ID = {name: i for i, name in enumerate(KIND_NAMES)}
VEHICLE_PREFIXES = ("vehicles\\", "scenery\\vehicles\\")

READY, NEEDS_STATIC_BAKE, NEEDS_SCRIPTED_BAKE, EXCLUDED, HERO_UNBAKED = (
    "READY", "NEEDS_STATIC_BAKE", "NEEDS_SCRIPTED_BAKE", "EXCLUDED", "HERO_UNBAKED")
STATIC_ATLAS_BYTES = {512: 91574, 256: 26038}     # impostors.pak blob sizes (docs/IMPOSTORS.md)
SCRIPTED_CLIP_BYTES = 92150
HEROES = ("characters\\captain\\", "characters\\cyborg\\")   # bake_scripted_impostors.py:36
SMALL_RADIUS = 0.25                                           # bake_impostors.SMALL_RADIUS
TEXTURE_CACHE_BYTES = 192 * 1024 * 1024


def _locked(method):
    """Serialise cache fills: a viewport may ask for a BSP on a worker thread while the UI thread asks for a model."""
    @functools.wraps(method)
    def wrapper(self, *args, **kwargs):
        with self._lock:
            return method(self, *args, **kwargs)
    return wrapper


def name_key(text):
    """A material's file name for the shared 'all maps' rule (same as tools/assets/reflection_materials.name_key): the part after the
    last slash, lowercase, without a trailing '(material N)'. Takes a shader path, a BSP key '<index>:<path>' or a row label."""
    text = str(text)
    m = re.match(r"\d+:(.*)$", text, re.S)
    if m:
        text = m.group(1)
    text = text.replace("/", "\\").rsplit("\\", 1)[-1].lower()
    return re.sub(r"\s*\(material \d+\)\s*$", "", text).strip()


def all_maps_path(root):
    """The shared rules file (tools/assets/reflection_materials.global_file_path)."""
    return Path(root) / "assets_editable" / "dce-map-editor" / "reflection_all_maps.json"


def is_vehicle_name(name):
    return any(name.startswith(p) for p in VEHICLE_PREFIXES)


def context_entities(placements, actors, radius_sq=0.01):
    """The BSP's static .pl props a cutscene draws around its actors (src/level.c load_models + cinematic_models).

    The campaign runtime loads every .pl row except biped and vehicle ones (level.c:1646, `in_campaign` here), keeps them all in
    the placement list during a cinematic (static_placement_count, level.c:1742 / 4253) and hides only a row whose model equals an
    actor's model within sqrt(0.01) = 0.1 wu of it (level.c:4282-4284). Returns the surviving rows flagged `context=True`;
    `actors` are the entities of the tick (profile model swaps already applied)."""
    by_model = {}
    for a in actors:
        if a.model_tag is not None:
            by_model.setdefault(int(a.model_tag), []).append(a.position)
    out = []
    for p in placements:
        if not p.in_campaign or p.model_tag is None or p.disabled:   # a row removed from the game is not in the .pl at all
            continue
        near = by_model.get(int(p.model_tag), ())
        if any((p.position[0] - q[0]) ** 2 + (p.position[1] - q[1]) ** 2 + (p.position[2] - q[2]) ** 2 < radius_sq for q in near):
            continue
        out.append(replace(p, context=True))
    return out


# ------------------------------------------------------------------------------------------------------------ entity
@dataclass
class Entity:
    key: str
    source: str                      # 'cutscene' | 'placement'
    label: str
    kind: str
    model_tag: "int | None"
    model_name: str
    position: tuple
    rotation: tuple                  # yaw, pitch, roll radians (Halo scenario convention)
    scale: float = 1.0
    variant: int = 0
    bsp: "int | None" = None
    bsp_name: "str | None" = None
    scene: "str | None" = None
    object_index: "int | None" = None
    block_index: "int | None" = None
    clip: "str | None" = None
    clip_frame: "float | None" = None
    default_shown_as: str = "model"  # what the port does with no override (the model, for every kind)
    override: "str | None" = None    # None | 'mesh' | 'card' as stored in the working profile
    # extras (all defaulted; the SPEC fields above are the contract)
    script_created: bool = False     # placement_flags bit 0 'not automatic': OpenCE creates it only from a script
    draw_off: bool = False           # placements: profile draw_off, 'Draw: off (still in game)': loaded and solid, never drawn in gameplay
    name_index: "int | None" = None   # placements: the scenario object-names row (None: no name), shown by the Details ID rows
    placement_flags: int = 0         # placements: the scenario placement flags word (bit 0 not automatic)
    parent_object: "int | None" = None   # cutscene attachment parent (object index) when attached at this tick
    clip_index: "int | None" = None
    clip_frames: "int | None" = None
    in_campaign: bool = True         # placements: the campaign runtime loads it (not biped/vehicle .pl rows, which it skips)
    context: bool = False            # drawn as scene dressing only (a cutscene's static .pl props): never picked, listed or labelled
    cull_distance: "float | None" = None   # placements: profile draw-distance override in wu (None = the port's default reach)
    disabled: bool = False           # placements / spawns: profile 'disabled' (left out of the build)
    lod: "str | None" = None         # profile detail choice: None Auto | 'high' | 'low' (src/level.c placement_t.lod)
    cutscene_hidden: bool = False    # actors / placements: profile cutscene_hidden (a cutscene does not draw it)
    offset: tuple = (0.0, 0.0, 0.0)  # actors / placements: profile offset in wu, ALREADY added to position by State.resolve
    yaw_offset: int = 0              # actors / placements: profile yaw_offset in degrees, ALREADY added to rotation[0] by State.resolve
    halo: "dict | None" = None       # placements only: profile glow disc (cp.normalize_halo's dict), or None
    marker: object = None           # gameplay entities (source 'gameplay'): tools/mapeditor/gameplay.py Marker
    full_detail: bool = False        # a hero model or a cutscene movie star: the game always draws its high version

    @property
    def draw_lod(self) -> int:
        """The geometry the game draws for the detail choice: 1 (far) for 'low' unless the game keeps it in full detail."""
        return 1 if self.lod == "low" and not self.full_detail else 0

    @property
    def shown_as(self):
        if self.source != "cutscene" and self.kind in ("machine", "control"):
            return "model"   # never a card (cutscene_profiles.NEVER_CARD_KINDS), whatever an old profile says
        return {"card": "card", "mesh": "model", None: self.default_shown_as}[self.override]

    def matrix(self):
        """4x4 model-to-world matrix, column vectors (`M @ (x, y, z, 1)`), scale folded into the 3x3 part.

        OpenCE convention (math/matrix_math.c:656-686 matrix4x3_rotation_from_angles; columns forward/left/up, see
        formats.opence_rotation) - deliberately NOT src/level.c rotation(). A gameplay marker with its own frame (a trigger
        volume: basis columns and origin) returns that instead."""
        if self.marker is not None and getattr(self.marker, "matrix", None) is not None:
            return np.array(self.marker.matrix, np.float64)
        m = np.eye(4)
        if self.world_relative_pose():
            # #288: the idle clip's node 0 is in WORLD space, so the actor's placement position and facing are not applied on top (they were, which drew d20 x20's captain at
            # placement + node 0 = twice the position). What the port draws (Senior's rule, src/level.c cinematic_models): the Offset moves it, and its yaw turns it about the
            # actor's BASE (the scenario placement), not the world origin: x' = R (x - base) + base + offset. `position` is already base + offset (State.resolve).
            rot = F.opence_rotation(math.radians(self.yaw_offset), 0.0, 0.0) * self.scale
            base = np.asarray(self.position, np.float64) - np.asarray(self.offset, np.float64)
            m[:3, :3] = rot
            m[:3, 3] = base + np.asarray(self.offset, np.float64) - rot @ base
            return m
        m[:3, :3] = F.opence_rotation(*self.rotation) * self.scale
        m[:3, 3] = self.position
        return m

    def world_relative_pose(self):
        """A cutscene actor posed by its idle clip (no ANIMATION clip chosen) whose idle clip is world relative: drawn at the world pose of node 0, not at its placement."""
        return (self.source == "cutscene" and self.clip_index is None and self.model_tag is not None and self.marker is None and bool(_WORLD_RELATIVE[0](int(self.model_tag))))

    def rotation_matrix(self):
        return F.opence_rotation(*self.rotation)


# ------------------------------------------------------------------------------------------------------ data classes
_WORLD_RELATIVE = [lambda tag: False]   # set by Catalog.__init__: model tag -> its idle clip is world relative (#288), what Entity.matrix reads


@dataclass
class ModelInfo:
    tag: int
    name: str
    nodes: int = 0
    regions: int = 0
    perms: int = 0
    markers: int = 0
    parts: int = 0
    vertices: int = 0
    triangles: int = 0
    bytes: int = 0
    shaders: list = field(default_factory=list)

    @property
    def short(self):
        return self.name.split("\\")[-1]

    @property
    def vehicle(self):
        return is_vehicle_name(self.name)


@dataclass
class Material:
    index: int
    shader_tag: int
    permutation: int
    kind: int                  # 0 opaque 1 alpha 2 additive 3 alpha tested 4 glass
    bitmap: "int | None"       # base bitmap tag (None: untextured, e.g. glass tint)
    two_sided: bool
    numeric: bool = False      # weapon ammo / compass digit plate (picks the bitmap by value)

    @property
    def kind_name(self):
        return F.SHADER_KINDS[self.kind] if self.kind < len(F.SHADER_KINDS) else "opaque"


@dataclass
class ModelPart:
    region: int
    region_name: str
    perm: int
    perm_name: str
    material: int              # index into ModelData.materials
    index_start: int           # into ModelData.indices
    index_count: int
    cinematic_only: bool = False


@dataclass
class Batch:
    material: int
    index_start: int
    index_count: int


@dataclass
class ModelData:
    tag: int
    name: str
    variant: int
    lod: int
    positions: np.ndarray      # (V,3) float32, model space, idle pose when `posed`
    normals: np.ndarray        # (V,3) float32 unit
    uvs: np.ndarray            # (V,2) float32; texture row 0 (top of the RGBA array) is v = 0, use as is with GL_REPEAT
    indices: np.ndarray        # (I,) uint32 triangle list (CCW front, right-handed), sorted by material
    parts: list
    materials: list
    batches: list              # one Batch per material, contiguous ranges of `indices`
    bounds_min: np.ndarray
    bounds_max: np.ndarray
    radius: float
    posed: bool
    cinematic: bool = False
    bind_world: "np.ndarray | None" = None   # (N,4,4) node bind matrices
    pose_world: "np.ndarray | None" = None   # (N,4,4) idle pose node matrices, None without a rig

    @property
    def vertex_count(self):
        return len(self.positions)

    @property
    def triangle_count(self):
        return len(self.indices) // 3

    @property
    def center(self):
        return (self.bounds_min + self.bounds_max) * 0.5

    def node_matrix(self, node):
        """World matrix of a node as the Dreamcast attaches things (level.c cinematic_mount: bind pose unless the parent animates)."""
        world = self.pose_world if self.pose_world is not None else self.bind_world
        if world is None or not 0 <= node < len(world):
            return np.eye(4)
        return world[node]


@dataclass
class CardData:
    """A baked impostor atlas (bake_impostors.py DCIM), cels chosen exactly like src/impostor.c impostor_pick."""
    tag: int
    side: int
    grid: int
    half: float
    radius: float
    cutoff0: float
    centre: np.ndarray
    directions: np.ndarray     # (cels,3) toward the camera, model space
    right: np.ndarray
    up: np.ndarray
    bytes: int
    _dcim: object = None
    _atlas: object = None

    @property
    def cels(self):
        return len(self.directions)

    @property
    def atlas(self):
        """RGBA uint8 (side, side, 4), decoded from the pak texture (v down, cel i at grid cell (i % grid, i // grid))."""
        if self._atlas is None:
            self._atlas = self._dcim.atlas()
        return self._atlas

    def pick(self, to_camera_model):
        """Cel nearest to a model-space direction toward the camera (impostor_pick: largest dot product)."""
        return int(np.argmax(self.directions @ np.asarray(to_camera_model, np.float64)))

    def uv_rect(self, cel):
        """(u0, v0, u1, v1) of the cel in the atlas (impostor_uv), v down."""
        c = 1.0 / self.grid
        u0, v0 = (cel % self.grid) * c, (cel // self.grid) * c
        return (u0, v0, u0 + c, v0 + c)

    def cel_image(self, cel):
        c = self.side // self.grid
        x, y = (cel % self.grid) * c, (cel // self.grid) * c
        return self.atlas[y:y + c, x:x + c]

    def quad(self, position, rotation_matrix, scale, camera):
        """World corners (TL, TR, BL, BR) of the card of a placed model as level.c draw_cards builds them:
        centre = pos + R*centre*scale, cel from the camera direction in model space, extents half*scale along the cel's
        right/up. -> (corners (4,3), cel, (u0,v0,u1,v1))"""
        r = np.asarray(rotation_matrix, np.float64)
        centre = np.asarray(position, np.float64) + r @ self.centre * scale
        to_cam = r.T @ (np.asarray(camera, np.float64) - centre)
        cel = self.pick(to_cam)
        right = r @ self.right[cel]
        up = r @ self.up[cel]
        h = self.half * scale
        corners = np.array([centre - right * h + up * h, centre + right * h + up * h,
                            centre - right * h - up * h, centre + right * h - up * h])
        return corners, cel, self.uv_rect(cel)


@dataclass
class CardStatus:
    state: str
    reason: str = ""
    bytes: int = 0
    clips_have: int = 0
    clips_need: int = 0

    @property
    def ready(self):
        return self.state == READY

    @property
    def bakeable(self):
        return self.state in (NEEDS_STATIC_BAKE, NEEDS_SCRIPTED_BAKE, HERO_UNBAKED)


@dataclass
class BspMaterial:
    index: int
    shader_tag: int
    lightmap_index: int
    bitmap: "int | None"
    kind: int
    two_sided: bool

    @property
    def kind_name(self):
        return F.SHADER_KINDS[self.kind] if self.kind < len(F.SHADER_KINDS) else "opaque"


@dataclass
class BspData:
    name: str
    index: int
    bounds_min: np.ndarray
    bounds_max: np.ndarray
    start: tuple                     # player start x, y, z, yaw
    positions: np.ndarray            # (V,3) float32
    uvs: np.ndarray                  # (V,2) float32, v down like models
    colors: np.ndarray               # (V,4) uint8 RGBA: the baked per-vertex lighting (the PVR vertex colour)
    indices: np.ndarray              # (T*3,) uint32, in chunk order
    materials: list
    chunk_material: np.ndarray       # (C,) uint16
    chunk_cluster: np.ndarray        # (C,) uint16
    chunk_first_index: np.ndarray    # (C,) int64 into `indices`
    chunk_index_count: np.ndarray    # (C,) int64
    chunk_min: np.ndarray            # (C,3) float32 AABB
    chunk_max: np.ndarray
    cluster_count: int
    _batches: object = None

    @property
    def triangle_count(self):
        return len(self.indices) // 3

    @property
    def chunk_count(self):
        return len(self.chunk_material)

    def chunk_indices(self, chunk):
        a = int(self.chunk_first_index[chunk])
        return self.indices[a:a + int(self.chunk_index_count[chunk])]

    def batches(self):
        """{material index: uint32 index array} of every chunk with that material (built once)."""
        if self._batches is None:
            self._batches = {}
            for m in np.unique(self.chunk_material):
                parts = [self.chunk_indices(c) for c in np.nonzero(self.chunk_material == m)[0]]
                self._batches[int(m)] = np.concatenate(parts) if parts else np.zeros(0, np.uint32)
        return self._batches


# -------------------------------------------------------------------------------------------------------------- catalog
def _import_3d():
    from . import ensure_asset_tools
    ensure_asset_tools()
    import import_3d
    return import_3d


class Catalog:
    def __init__(self, paths, optional_missing=()):
        self.paths = paths
        self.warnings = P.optional_hints(optional_missing)
        self._optional_missing = list(optional_missing)
        self.use_placements_json = True   # False: always derive placements straight from inventory.json
        self._lock = threading.RLock()
        self._reset()
        t = time.time()
        rows = self.model_rows_json()
        self.models = {int(r["tag"]): ModelInfo(int(r["tag"]), r["name"], r.get("nodes", 0), r.get("regions", 0),
                                                r.get("perms", 0), r.get("markers", 0), r.get("parts", 0),
                                                r.get("vertices", 0), r.get("triangles", 0), r.get("bytes", 0),
                                                list(r.get("shaders", []))) for r in rows}
        self.open_seconds = time.time() - t
        _WORLD_RELATIVE[0] = self.world_relative_tag   # the entities' matrix reads the open catalog's rigs

    @classmethod
    def open(cls, workspace=None, map_id=P.DEFAULT_MAP):
        """Open the editor catalog of assets_build/<map_id>. Raises paths.AssetsMissing (str(e) lists the exact commands)
        when required assets are absent."""
        root = P.workspace_root(workspace)
        paths = P.Paths(root, map_id)
        t = time.time()
        optional = P.check_assets(paths)
        cat = cls(paths, optional)
        cat.open_seconds = time.time() - t
        return cat

    @property
    def map_id(self):
        return getattr(self.paths, "map_id", P.DEFAULT_MAP)

    def _reset(self):
        self._imported_pngs = None
        # a Halo 2 map's BSP and prop texture packs
        for p in getattr(self, "_h2_paks", {}).values():
            p.close()
        self._h2_paks = {}
        self._model_pak = self._impostor_pak = self._scripted_pak = self._bitmap_pak = self._tags = None
        self._anims = None
        self._model_cache = {}
        self._texture_cache = OrderedDict()
        self._texture_bytes = 0
        self._card_cache = {}
        self._bsp_cache = {}
        self._inventory = None
        self._impostor_rows = None
        self._scripted_rows = None
        self._clip_rows = None
        self._export_pngs = None
        self._timelines = {}
        self._cinematics = None
        self._templates = None
        self._placements = None
        self._placement_bsps = None
        self._gameplay = None
        self._script_objects = None
        self._script_creators = None
        self._lod_levels = {}
        self._model_tiers = {}
        self._bsp_boxes = {}
        self._trees = None
        self._bsp_names = None
        self._object_models = {}
        self._tag_paths = None

    def reload(self):
        """Forget every cache and reopen the files (after a bake or a rebuild)."""
        for p in (self._model_pak, self._impostor_pak, self._scripted_pak, self._bitmap_pak, self._tags):
            if p is not None:
                p.close()
        self._reset()
        required, optional = self.paths.scan()
        if required:
            raise P.AssetsMissing([(l, p) for l, p, _ in required], sorted({c for *_, c in required}))
        self._optional_missing = optional
        self.warnings = P.optional_hints(optional)
        rows = self.model_rows_json()
        self.models = {int(r["tag"]): ModelInfo(int(r["tag"]), r["name"], r.get("nodes", 0), r.get("regions", 0),
                                                r.get("perms", 0), r.get("markers", 0), r.get("parts", 0),
                                                r.get("vertices", 0), r.get("triangles", 0), r.get("bytes", 0),
                                                list(r.get("shaders", []))) for r in rows}

    def world_relative_tag(self, tag):
        """True when the model's idle clip is world relative (formats.idle_world_relative), cached per tag; False without anims.pak."""
        cache = self.__dict__.setdefault("_world_relative_cache", {})
        tag = int(tag)
        if tag not in cache:
            cache[tag] = bool(self.paths.file("anims.pak").exists() and F.idle_world_relative(tag, self.anims))
        return cache[tag]

    def close(self):
        for p in (self._model_pak, self._impostor_pak, self._scripted_pak, self._bitmap_pak, self._tags):
            if p is not None:
                p.close()
        for p in self._h2_paks.values():
            p.close()
        self._h2_paks = {}
        self._model_pak = self._impostor_pak = self._scripted_pak = self._bitmap_pak = self._tags = None

    def release_files(self):
        """Let go of every mapped file so a tool may rewrite them (Windows cannot overwrite a mapped file); they reopen on use.
        Cached meshes and textures stay valid. Call reload() afterwards when the files changed."""
        self.close()
        self._anims = None

    # -- lazily opened files ------------------------------------------------------------------------------------
    @property
    def inventory(self):
        if self._inventory is None:
            self._inventory = F.load_json(self.paths.file("campaign/inventory.json"), {})
        return self._inventory

    def _pak(self, attr, rel, magic):
        pak = getattr(self, attr)
        if pak is None:
            path = self.paths.file(rel)
            if not path.exists():
                return None
            pak = F.Pak(path, magic)
            setattr(self, attr, pak)
        return pak

    @property
    def model_pak(self):
        """The model archive: models.pak, or a Halo 2 map's <map>.objects.props.pak."""
        if self.is_h2:
            return self._pak("_model_pak", f"{self.paths.map_name}.objects.props.pak", b"DCMP")
        return self._pak("_model_pak", "models.pak", b"DCMP")

    @property
    def is_h2(self):
        return bool(getattr(self.paths, "is_h2", False))

    def model_rows_json(self):
        """The model rows the editor names models with.

        A Halo 2 map has no models.json: it gets one row per prop model in its prop pak."""
        if not self.is_h2:
            return F.load_json(self.paths.file("models.json"), [])
        pak = self.model_pak
        if pak is None:
            return []
        return [{"tag": int(tag), "name": f"halo 2 prop {int(tag) & 0xFFFF}"}
                for tag in sorted(pak.keys())]

    def _texture_paks(self):
        """The bitmap packs a texture is looked up in, in order.

        A Halo CE map has bitmaps.pak. A Halo 2 map has its BSP's <map>.h2bm and its props'
        <map>.objects.h2bm; the same tag names the same picture in both."""
        if not self.is_h2:
            return [self.bitmap_pak] if self.paths.file("bitmaps.pak").is_file() else []
        out = []
        for rel in (f"{self.paths.map_name}.h2bm", f"{self.paths.map_name}.objects.h2bm"):
            path = self.paths.file(rel)
            if not path.is_file():
                continue
            if rel not in self._h2_paks:
                self._h2_paks[rel] = F.BitmapPak(path)
            out.append(self._h2_paks[rel])
        return out

    @property
    def impostor_pak(self):
        return self._pak("_impostor_pak", "impostors.pak", b"DCIP")

    @property
    def scripted_pak(self):
        return self._pak("_scripted_pak", "campaign/scripted_impostors.pak", b"DCSP")

    @property
    def bitmap_pak(self):
        if self._bitmap_pak is None:
            self._bitmap_pak = F.BitmapPak(self.paths.file("bitmaps.pak"))
        return self._bitmap_pak

    @property
    def tags(self):
        if self._tags is None:
            self._tags = F.TagPak(self.paths.file("tags.pak"))
        return self._tags

    @property
    def anims(self):
        if self._anims is None:
            self._anims = F.bi.read_anims(self.paths.file("anims.pak"))
        return self._anims

    # -- names ---------------------------------------------------------------------------------------------------
    def model_name(self, tag):
        info = self.models.get(tag)
        return info.name if info else ""

    @property
    def bsp_names(self):
        """BSP names in scenario order (the index every cinematic BSP event and placement uses)."""
        if self._bsp_names is None and getattr(self.paths, "is_h2", False):
            self._bsp_names = [self.paths.map_name]     # a Halo 2 map is one BSP named like the map
        if self._bsp_names is None:
            rows = self.inventory.get("structure bsps", [])
            names = [r["structure bsp"]["path"].split("\\")[-1] for r in rows]
            if not names:
                index = F.load_json(self.paths.bsp / "bsp_index.json", {})
                names = [v["path"].split("\\")[-1] for v in index.values()]
            self._bsp_names = names
        return self._bsp_names

    def bsp_index(self, name_or_index):
        if isinstance(name_or_index, (int, np.integer)):
            return int(name_or_index)
        return self.bsp_names.index(name_or_index)

    # -- models --------------------------------------------------------------------------------------------------
    @_locked
    def model(self, tag, variant=0, lod=0, cinematic=False, pose=True):
        """The mesh the Dreamcast draws for a model tag: per region one permutation (first, or `variant`'s), the near LOD,
        idle pose (bake_impostors.pose: anim_find_idle frame 0 through the model's rig), shader kind / two-sided per material.

        `cinematic=True` also keeps parts flagged cinematic-only (level.c:1963 draws them in cutscenes only)."""
        key = (int(tag), int(variant), int(lod), bool(cinematic), bool(pose))
        hit = self._model_cache.get(key)
        if hit is not None:
            return hit
        pak = self.model_pak
        if pak is None or tag not in pak:
            raise KeyError(f"model tag {tag} is not in models.pak")
        d = F.parse_dcmd_blob(pak[tag])
        pieces = F.select_geometry(d, variant, lod, cinematic)
        bind = F.bind_world(d.nodes)
        if pose:
            p, n, posed = F.idle_pose(d, tag, self.anims if self.paths.file("anims.pak").exists() else {})
        else:
            p, n, posed = d.verts["p"].astype(np.float64), d.verts["n"].astype(np.float64), False
        pose_world = F.idle_node_world(tag, d.nodes, self.anims) if posed else None
        # materials in first-use order, parts sorted by material (stable) so each material is one contiguous range
        used = []
        for piece in pieces:
            if piece["shader"] not in used:
                used.append(piece["shader"])
        used.sort()
        remap = {s: i for i, s in enumerate(used)}
        materials = []
        for s in used:
            shader_tag, perm, kind, base, flags = d.shaders[s]
            materials.append(Material(remap[s], shader_tag, perm, kind, None if base == F.NO_BITMAP else int(base),
                                      bool(flags & 1), bool(flags & 2)))
        order = sorted(range(len(pieces)), key=lambda i: (remap[pieces[i]["shader"]], i))
        tris = [pieces[i]["tris"] for i in order]
        all_tris = np.concatenate(tris) if tris else np.zeros((0, 3), np.int64)
        keep = np.unique(all_tris) if len(all_tris) else np.zeros(0, np.int64)
        lookup = np.full(len(d.verts), -1, np.int64)
        lookup[keep] = np.arange(len(keep))
        positions = p[keep].astype(np.float32)
        uv = d.verts["uv"][keep].astype(np.float64) / 32767.0
        uvs = np.stack([uv[:, 0] * d.uscale, uv[:, 1] * d.vscale], 1).astype(np.float32)
        indices = lookup[all_tris].reshape(-1).astype(np.uint32)
        normals = n[keep]
        length = np.linalg.norm(normals, axis=1, keepdims=True)
        if len(keep) and (length < 1e-6).mean() > 0.5:   # the blob carries no normals: derive them from the faces
            normals = F.vertex_normals_from_faces(positions, lookup[all_tris])
        else:
            normals = np.where(length > 1e-6, normals / np.maximum(length, 1e-9), np.array([0.0, 0.0, 1.0]))
        parts, batches, cursor = [], [], 0
        for i in order:
            piece = pieces[i]
            count = len(piece["tris"]) * 3
            parts.append(ModelPart(piece["region"], piece["region_name"], piece["perm"], piece["perm_name"],
                                   remap[piece["shader"]], cursor, count, bool(piece["flags"] & F.PART_CINEMATIC_ONLY)))
            if batches and batches[-1].material == remap[piece["shader"]]:
                batches[-1].index_count += count
            else:
                batches.append(Batch(remap[piece["shader"]], cursor, count))
            cursor += count
        lo = positions.min(0) if len(positions) else np.zeros(3, np.float32)
        hi = positions.max(0) if len(positions) else np.zeros(3, np.float32)
        radius = float(np.sqrt((positions.astype(np.float64) ** 2).sum(1)).max()) if len(positions) else 0.0
        info = self.models.get(tag)
        data = ModelData(tag, info.name if info else "", variant, lod, positions, normals.astype(np.float32), uvs, indices,
                         parts, materials, batches, lo, hi, radius, posed, cinematic, bind, pose_world)
        self._model_cache[key] = data
        return data

    @_locked
    def lod_levels(self, tag):
        """2 when some permutation of the model has a far geometry that differs from its near one (DCMD perms lod1 >= 0 and
        != lod0; src/level.c draw_regions draws lod1 for its far version), else 1 (the far version is the near one)."""
        tag = int(tag)
        hit = self._lod_levels.get(tag)
        if hit is None:
            pak = self.model_pak
            if pak is None or tag not in pak:
                raise KeyError(f"model tag {tag} is not in models.pak")
            d = F.parse_dcmd_blob(pak[tag])
            hit = 2 if any(p[2] >= 0 and p[2] != p[1] for p in d.perms) else 1
            self._lod_levels[tag] = hit
        return hit

    def model_tiers(self, tag):
        """The detail tiers the model holds, as a frozenset of S.TIER_NAMES ('super low' .. 'super high'). A model with the Halo LOD
        ladder (DCMD @92 three geometries per row, src/model_tier.h HALO_LODS, the Chief): lod1 super low, lod0 low, the tier rows'
        balanced / fidelity / xtreme geometries medium / high / super high. Any other model: lod0 high, lod1 low (the per-instance
        Always high / Always low), when lod1 is a different geometry. The game's OBJECT DETAIL setting picks among the tiers."""
        tag = int(tag)
        hit = self._model_tiers.get(tag)
        if hit is None:
            pak = self.model_pak
            if pak is None or tag not in pak:
                raise KeyError(f"model tag {tag} is not in models.pak")
            hit = F.dcmd_tiers(pak[tag])
            self._model_tiers[tag] = hit
        return hit

    # -- reflections (per material, build-time opt-out: tools/assets/reflection_materials.py) --------------------
    def _tag_path(self, tag):
        """Tag path from assets_build/<map>/tag_manifest.json ('' when unknown)."""
        if self._tag_paths is None:
            doc = F.load_json(self.paths.file("tag_manifest.json"), {})
            self._tag_paths = {int(r[0]): r[2] for r in doc.get("tags", []) if len(r) >= 3}
        return self._tag_paths.get(int(tag), "")

    def _reflection_overrides(self):
        """The choices file as {'models': {...}, 'bsp': {...}}: the assets module when present, else a plain read of the same file."""
        try:
            from . import ensure_asset_tools
            ensure_asset_tools()
            import reflection_materials as rm
            return rm.load(self.map_id, self.paths.root)
        except ImportError:
            doc = F.load_json(self.paths.reflection_file, {})
            return doc if isinstance(doc, dict) else {}

    def _reflection_globals(self):
        """{name_key: bool}, read on every call: the assets module when present, else a plain read of the same file."""
        try:
            ensure_asset_tools()
            import reflection_materials as rm
            return dict(rm.load_global(self.paths.root))
        except (ImportError, AttributeError):
            doc = F.load_json(all_maps_path(self.paths.root), {})
            names = doc.get("names") if isinstance(doc, dict) else None
            return {k: v for k, v in names.items() if isinstance(v, bool)} if isinstance(names, dict) else {}

    @staticmethod
    def _reflection_scope(scope):
        if scope not in ("model", "bsp"):
            raise ValueError(f"reflection scope must be 'model' or 'bsp', not {scope!r}")
        return scope

    def _reflection_scope_key(self, scope, key):
        """The id the choices file uses: a model's tag path, a BSP's short name."""
        if self._reflection_scope(scope) == "bsp":
            return str(key)
        name = self.model_name(int(key))
        if not name:
            raise KeyError(f"model tag {key} is not in models.json")
        return name

    def _model_env_built(self, tag):
        """{shader path: min quality level} of the reflection records in the built models.pak entry."""
        pak = self.model_pak
        if pak is None or tag not in pak:
            return {}
        rows = F.parse_dcmd_env(pak[tag])
        if not any(rows):
            return {}
        d = F.parse_dcmd_blob(pak[tag])
        names = self.models[tag].shaders if tag in self.models else []
        out = {}
        for i, row in enumerate(rows):
            if row is None:
                continue
            path = self._tag_path(d.shaders[i][0]) or (names[i] if i < len(names) else "")
            if path:
                out[path] = row["min_level"]
        return out

    def _bsp_env_built(self, short):
        """{material index: shader path} of the world_env records with a cube in bsp/<short>.dcb."""
        f = self.paths.bsp / f"{short}.dcb"
        if not f.is_file():
            return {}
        env = F.read_dcb_world_env_file(f)
        idx = np.nonzero(env["cube"] != F.NO_BITMAP)[0]
        if not len(idx):
            return {}
        with open(f, "rb") as fh:
            off = struct.unpack_from("<I", fh.read(128), 64)[0]
            fh.seek(off)
            mats = np.frombuffer(fh.read(len(env) * F.BSP_MATERIAL.itemsize), F.BSP_MATERIAL)
        return {int(i): self._tag_path(int(mats[i]["shader"])) for i in idx}

    @_locked
    def reflective_materials(self, scope, key):
        """The materials of a model (scope 'model', key = tag index) or a BSP (scope 'bsp', key = short name) that reflect, or
        reflected before the user turned them off: dicts {key, label, kind, built, override, all_maps, source, effective}.

        key: the shader tag path (models) or '<material index>:<shader path>' (BSP, the converter's key, unless reflection_catalog.json names the
        material otherwise). built: the record is in the current pak / dcb. override: the choices file (True / False / None).
        all_maps: the shared rule for the material's name (True / False / None). source: 'map' | 'all_maps' | 'default', who decides.
        effective: what the next build draws (override, else the shared rule, else the built-in rule = qualified at the last convert;
        a True never adds a reflection to a material that does not qualify)."""
        scope = self._reflection_scope(scope)
        scope_key = self._reflection_scope_key(scope, key)
        doc = self._reflection_overrides()
        shared = self._reflection_globals()
        section = "models" if scope == "model" else "bsp"
        overrides = (doc.get(section) or {}).get(scope_key) or {}
        side = (F.load_json(self.paths.reflection_catalog, {}).get(section) or {}).get(scope_key) or []
        rows = {}
        if scope == "model":
            vehicle = is_vehicle_name(scope_key)
            built = self._model_env_built(int(key))
            found = [(p, True, built[p]) for p in built] + [(p, False, 0) for p in side if isinstance(p, str) and p not in built]
            for path, is_built, level in found:
                low = path.lower()
                kind = ("visor" if "visor" in low else "armor" if "armor" in low else "vehicle" if vehicle else
                        "sheen" if level == 4 else "other")
                rows[path] = dict(key=path, label=path.split("\\")[-1] or path, kind=kind, built=is_built)
        else:
            named = {}
            for e in side:
                if isinstance(e, dict) and "key" in e:
                    m = re.match(r"\s*(\d+):", str(e["key"]))
                    if m:
                        named[int(m.group(1))] = (str(e["key"]), str(e.get("label") or e["key"]))
            for i, path in self._bsp_env_built(scope_key).items():
                if i not in named and not path:   # no shader path (no tag_manifest.json) and no sidecar yet: the converter's key cannot be built, so list it after the next rebuild
                    continue
                k, label = named.get(i) or (f"{i}:{path}", f"{path.split(chr(92))[-1] or 'material'} (material {i})")
                rows[k] = dict(key=k, label=label, kind="wall", built=True)
            for e in side:
                if isinstance(e, dict) and "key" in e and str(e["key"]) not in rows:
                    rows[str(e["key"])] = dict(key=str(e["key"]), label=str(e.get("label") or e["key"]), kind="wall", built=False)
        qualified = set(rows)
        for k, v in overrides.items():
            if v is False and k not in rows:
                rows[k] = dict(key=k, label=k.split("\\")[-1] or k, kind="wall" if scope == "bsp" else "other", built=False)
        out = []
        for k, row in rows.items():
            o = overrides.get(k)
            o = o if isinstance(o, bool) else None
            a = shared.get(name_key(k))
            row["override"] = o
            row["all_maps"] = a
            row["source"] = "map" if o is not None else "all_maps" if a is not None else "default"
            row["effective"] = k in qualified and (o if o is not None else True if a is None else a)
            out.append(row)
        return out

    def set_reflection(self, scope, key, shader_key, value):
        """Record the choice (True / False / None = back to the default) in the choices file; the build applies it, rebuild separately."""
        scope_key = self._reflection_scope_key(scope, key)
        try:
            from . import ensure_asset_tools
            ensure_asset_tools()
            import reflection_materials as rm
        except ImportError as error:
            raise RuntimeError("tools/assets/reflection_materials.py is missing: reflection choices cannot be saved") from error
        rm.set_shader(self.map_id, scope, scope_key, shader_key, value, self.paths.root)

    def set_reflections(self, scope, key, changes):
        """set_reflection for many (shader_key, True | False | None) pairs in one read and one write of the choices file."""
        scope_key = self._reflection_scope_key(scope, key)
        try:
            from . import ensure_asset_tools
            ensure_asset_tools()
            import reflection_materials as rm
        except ImportError as error:
            raise RuntimeError("tools/assets/reflection_materials.py is missing: reflection choices cannot be saved") from error
        data = rm.load(self.map_id, self.paths.root)
        items = data["models" if scope == "model" else "bsp"]
        for shader_key, value in changes:
            if value is None:
                items.get(scope_key, {}).pop(shader_key, None)
                if not items.get(scope_key, True):
                    del items[scope_key]
            else:
                items.setdefault(scope_key, {})[shader_key] = bool(value)
        rm.save(self.map_id, data, self.paths.root)

    def set_all_maps(self, name, value):
        """Shared rule for every map: value True | False sets it, None removes it. The maps pick it up when they are rebuilt."""
        try:
            ensure_asset_tools()
            import reflection_materials as rm
            set_global = rm.set_global
        except (ImportError, AttributeError) as error:
            raise RuntimeError("tools/assets/reflection_materials.py is missing: shared reflection rules cannot be saved") from error
        set_global(name_key(name), value, self.paths.root)

    def set_all_maps_many(self, pairs):
        """set_all_maps for many (name, True | False | None) pairs in one write of the shared file."""
        names = self._reflection_globals()
        for name, value in pairs:
            if not name_key(name):
                raise ValueError("a shared reflection rule needs a material name")
            if value is None:
                names.pop(name_key(name), None)
            else:
                names[name_key(name)] = bool(value)
        path = all_maps_path(self.paths.root)
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_name(path.name + ".tmp")
        with open(tmp, "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps({"version": 1, "names": names}, indent=1, sort_keys=True, ensure_ascii=False) + "\n")
        os.replace(tmp, path)

    def _scan_built_items(self, map_id, name):
        """Items of a map that never got a reflection_catalog.json, found in its built models.pak and bsp .dcb:
        [dict(map, scope, key, shader_key)]. Opens a Catalog of that map and always releases it."""
        cat = Catalog(P.Paths(self.paths.root, map_id))
        out = []
        try:
            for tag, info in cat.models.items():
                for path in cat._model_env_built(tag):
                    if name_key(path) == name:
                        out.append(dict(map=map_id, scope="model", key=info.name, shader_key=path))
            index = F.load_json(cat.paths.bsp / "bsp_index.json", {})
            for v in index.values():
                short = str(v["path"]).split("\\")[-1]
                for i, path in cat._bsp_env_built(short).items():
                    if path and name_key(path) == name:
                        out.append(dict(map=map_id, scope="bsp", key=short, shader_key=f"{i}:{path}"))
        finally:
            cat.close()
        return out

    def reflection_rebuild_all_commands(self, name):
        """(argv list, notes) that rebuild every model / BSP of every map that has a material with this name: the union of the
        reflection_catalog.json sidecars (materials turned off, not built) and a scan of the built files (items converted before the
        sidecar existed). The commands are run from the project root."""
        ensure_asset_tools()
        import reflection_materials as rm
        name = name_key(name)
        root = self.paths.root
        build = Path(root) / "assets_build"
        maps = sorted((d.name for d in build.iterdir() if (d / "models.pak").is_file())) if build.is_dir() else []
        notes = []
        items = rm.affected_items(name, root, maps)
        for m in maps:   # every map is scanned too: a sidecar only lists the items converted since it existed (a10 lists a10a only)
            try:
                items += self._scan_built_items(m, name)
            except Exception as error:   # noqa: BLE001 - one unreadable map must not stop the others
                notes.append(f"{m}: skipped, its built files could not be read ({error})")
        commands, skipped = rm.apply_commands(items, root)
        notes += [f"skipped {s}" for s in skipped]
        return commands, notes

    @_locked
    def reflective_material_bitmap(self, scope, key, row_key):
        """Base bitmap tag of the material a reflection row names (a model's shader path, or a BSP's '<material index>:<path>'), or None."""
        scope = self._reflection_scope(scope)
        if scope == "model":
            tag = int(key)
            pak = self.model_pak
            if pak is None or tag not in pak:
                return None
            d = F.parse_dcmd_blob(pak[tag])
            names = self.models[tag].shaders if tag in self.models else []
            for i, shader in enumerate(d.shaders):
                if (self._tag_path(shader[0]) or (names[i] if i < len(names) else "")) == row_key:
                    return None if shader[3] == F.NO_BITMAP else int(shader[3])
            return None
        m = re.match(r"\s*(\d+):", str(row_key))
        f = self.paths.bsp / f"{key}.dcb"
        if m is None or not f.is_file():
            return None
        with open(f, "rb") as fh:
            off = struct.unpack_from("<I", fh.read(128), 64)[0]
            fh.seek(off + int(m.group(1)) * F.BSP_MATERIAL.itemsize)
            raw = fh.read(F.BSP_MATERIAL.itemsize)
        if len(raw) < F.BSP_MATERIAL.itemsize:
            return None
        base = int(np.frombuffer(raw, F.BSP_MATERIAL)[0]["base"])
        return None if base == F.NO_BITMAP else base

    def reflection_apply_command(self, scope, key):
        """argv (run from the project root) that rebuilds just this model / BSP with the current choices."""
        scope = self._reflection_scope(scope)
        import_3d = _import_3d()
        if scope == "bsp":
            return import_3d.apply_command(self.map_id, "bsp", str(key))
        return import_3d.apply_command(self.map_id, "model", self.model_name(int(key)), tag_index=int(key))

    # -- textures ------------------------------------------------------------------------------------------------
    def _imported(self):
        """{bitmap tag: Path} of the enabled imported PNG overrides (import_3d.texture_override_path), empty when none."""
        if self._imported_pngs is None:
            self._imported_pngs = {}
            try:
                import_3d = _import_3d()
                folder = import_3d.import_root(self.map_id) / "textures"
                if folder.is_dir():
                    for f in folder.glob("*.png"):
                        tail = f.stem.rsplit("_", 1)[-1]
                        path = import_3d.texture_override_path(self.map_id, f.stem) if tail.isdigit() else None
                        if path is not None:
                            self._imported_pngs[int(tail)] = Path(path)
            except Exception as error:  # noqa: BLE001 - a broken override folder must not stop the editor
                self.warnings.append(f"imported texture overrides unavailable: {error}")
        return self._imported_pngs

    @_locked
    def refresh_overrides(self):
        """Forget the cached textures and the override scan (after an import, a toggle or a revert)."""
        self._imported_pngs = None
        self._texture_cache.clear()
        self._texture_bytes = 0
        self._export_pngs = None

    @_locked
    def model_export_info(self, tag_index):
        """-> (category_dir, name) the model exports under ('characters', 'marine'), or None for an unknown tag."""
        info = self.models.get(int(tag_index)) if tag_index is not None else None
        if info is None or not info.name:
            return None
        try:
            key = _import_3d().model_dir(info.name)
        except Exception:  # noqa: BLE001
            return None
        category, _, name = key.partition("/")
        return (category, name) if name else None

    def _exported(self):
        if self._export_pngs is None:
            self._export_pngs = {}
            folder = self.paths.export_textures
            if folder.is_dir():
                for f in folder.glob("*.png"):
                    tail = f.stem.rsplit("_", 1)[-1]
                    if tail.isdigit():
                        self._export_pngs[int(tail)] = f
        return self._export_pngs

    @_locked
    def texture(self, bitmap_tag, index=0, source="auto"):
        """Decoded RGBA uint8 (H, W, 4) of a bitmap tag, row 0 at the top (v = 0), or None when it is not in the build.

        source 'auto' prefers export/3d/textures/<name>_<tag>.png (the full-resolution image) over the Dreamcast
        texture decoded from bitmaps.pak (twiddled VQ, <= 128 px); 'pak' forces the Dreamcast texture; 'export' the PNG.
        The returned array is shared (read-only): copy it before editing."""
        if bitmap_tag is None or bitmap_tag == F.NO_BITMAP:
            return None
        key = (int(bitmap_tag), index, source)
        hit = self._texture_cache.get(key)
        if hit is not None:
            self._texture_cache.move_to_end(key)
            return hit
        img = None
        png = None
        if source == "auto" and index == 0:
            png = self._imported().get(int(bitmap_tag))
        if png is None:
            png = self._exported().get(int(bitmap_tag)) if source in ("auto", "export") and index == 0 else None
        if png is not None:
            from PIL import Image
            with Image.open(png) as im:
                img = np.asarray(im.convert("RGBA")).copy()
        if img is None and source != "export":
            for pak in self._texture_paks():
                if (int(bitmap_tag), index) in pak.entries:
                    img = pak.decode(int(bitmap_tag), index)
                    break
        if img is None:
            return None
        img.flags.writeable = False                 # shared cache entry: copy before editing
        self._texture_cache[key] = img
        self._texture_bytes += img.nbytes
        while self._texture_bytes > TEXTURE_CACHE_BYTES and len(self._texture_cache) > 1:
            _, old = self._texture_cache.popitem(last=False)
            self._texture_bytes -= old.nbytes
        return img

    # -- cards ---------------------------------------------------------------------------------------------------
    @property
    def impostor_rows(self):
        if self._impostor_rows is None:
            self._impostor_rows = {int(r["tag"]): r for r in F.load_json(self.paths.file("impostors.json"), [])}
        return self._impostor_rows

    @property
    def scripted_rows(self):
        """scripted_impostors.json rows grouped {(scene index, model tag): [row, ...]}."""
        if self._scripted_rows is None:
            rows = {}
            for r in F.load_json(self.paths.file("campaign/scripted_impostors.json"), []):
                rows.setdefault((int(r["scene"]), int(r["model"])), []).append(r)
            self._scripted_rows = rows
        return self._scripted_rows

    @property
    def clip_rows(self):
        """cinematic_anims.json grouped {(scene index, model tag): [clip rows]} (the graph every card of that model needs)."""
        if self._clip_rows is None:
            self._clip_rows = {(int(r["scene"]), int(r["model"])): r.get("clips", [])
                               for r in F.load_json(self.paths.file("campaign/cinematic_anims.json"), [])}
        return self._clip_rows

    def cinematic_clip(self, scene, model_tag, clip_index):
        """-> (name, frames) of a cinematic clip index of (scene, model), or (None, None)."""
        s = F.SCENES.index(scene) if isinstance(scene, str) else int(scene)
        for c in self.clip_rows.get((s, int(model_tag)), []):
            if c.get("index") == clip_index:
                return c.get("name"), c.get("frames")
        return None, None

    @_locked
    def card(self, tag):
        """The baked static impostor of a model, or None when impostors.pak has no row for it."""
        if tag in self._card_cache:
            return self._card_cache[tag]
        pak = self.impostor_pak
        card = None
        if pak is not None and tag in pak:
            d = F.parse_dcim(pak[tag])
            card = CardData(tag, d.side, d.grid, d.half, d.radius, d.cutoff0, d.centre, d.directions, d.right, d.up,
                            d.bytes, d)
        self._card_cache[tag] = card
        return card

    @_locked
    def card_status(self, tag, scene=None):
        """Can this model be a card (in `scene` 'x10'|'x20'|'x30'|0..2|None)? READY / NEEDS_STATIC_BAKE / NEEDS_SCRIPTED_BAKE /
        EXCLUDED / HERO_UNBAKED with the reason, the VRAM bytes the card set costs and the (have, need) scripted clip count.

        Mirrors the runtime: a card needs the static atlas (impostors.pak) and, for a cutscene model that has animation
        clips in that scene, EVERY clip of its graph baked (level.c cinematic_card_complete)."""
        name = self.model_name(tag)
        if not name:
            return CardStatus(EXCLUDED, f"model tag {tag} is not in models.pak")
        row = self.impostor_rows.get(tag)
        skipped = row.get("skipped") if row else None
        prefix = next((e for e in F.bi.EXCLUDE if e in name), None)
        if skipped == "no opaque textured surface":
            return CardStatus(EXCLUDED, "no opaque textured surface: nothing to draw into a card (bake_impostors.py)")
        if skipped or prefix:
            hit = f" (path contains {prefix.strip(chr(92))!r})" if prefix else ""
            return CardStatus(EXCLUDED, f"excluded from baking{hit}: the bake_impostors.py EXCLUDE list keeps skies, planets, "
                                        "first-person rigs, Cortana, effects, markers and emitters out of the card set")
        pak = self.impostor_pak
        have_static = (tag in pak) if pak is not None else bool(row and "bytes" in row)
        static_bytes = (pak.size_of(tag) if pak is not None and tag in pak else
                        (row or {}).get("bytes") or self._estimate_static_bytes(tag))
        if not have_static:
            return CardStatus(NEEDS_STATIC_BAKE, "no static atlas in impostors.pak yet", static_bytes)
        if scene is None:
            return CardStatus(READY, "", static_bytes)
        s = F.SCENES.index(scene) if isinstance(scene, str) else int(scene)
        need = len(self.clip_rows.get((s, tag), []))
        if not need:
            return CardStatus(READY, "", static_bytes)
        have_rows = {int(r["clip"]): r for r in self.scripted_rows.get((s, tag), [])}
        wanted = {int(c["index"]) for c in self.clip_rows[(s, tag)]}
        have = len(wanted & set(have_rows))
        total = static_bytes + sum(int(r.get("bytes", SCRIPTED_CLIP_BYTES)) for k, r in have_rows.items() if k in wanted)
        if have >= need:
            return CardStatus(READY, "", total, have, need)
        total += (need - have) * SCRIPTED_CLIP_BYTES
        if any(name.startswith(h) for h in HEROES):
            return CardStatus(HERO_UNBAKED, f"{need - have} of {need} animation clips unbaked: hero models need "
                                            "bake_scripted_impostors.py --include-heroes", total, have, need)
        return CardStatus(NEEDS_SCRIPTED_BAKE, f"{need - have} of {need} animation clips of this scene are not baked", total,
                          have, need)

    def _estimate_static_bytes(self, tag):
        try:
            m = self.model(tag)
            reach = float(np.linalg.norm((m.bounds_max - m.bounds_min) * 0.5))
        except Exception:  # noqa: BLE001
            reach = 1.0
        return STATIC_ATLAS_BYTES[256 if reach < SMALL_RADIUS else 512]

    # -- BSPs ----------------------------------------------------------------------------------------------------
    @_locked
    def bsp(self, name_or_index):
        """The level geometry with its baked vertex lighting. Cached; a10a loads in ~50 ms."""
        index = self.bsp_index(name_or_index)
        if index in self._bsp_cache:
            return self._bsp_cache[index]
        name = self.bsp_names[index]
        dcb = F.read_dcb(self.paths.bsp / f"{name}.dcb")
        indices, tri_start, tri_count = F.dcb_triangles(dcb)
        v = dcb.vertices
        argb = v["argb"]
        colors = np.empty((len(v), 4), np.uint8)
        colors[:, 0] = (argb >> 16) & 255
        colors[:, 1] = (argb >> 8) & 255
        colors[:, 2] = argb & 255
        colors[:, 3] = argb >> 24
        mats = [BspMaterial(i, int(m["shader"]), int(m["lightmap"]), None if m["base"] == F.NO_BITMAP else int(m["base"]),
                            int(m["kind"]), bool(m["two_sided"])) for i, m in enumerate(dcb.materials)]
        ch = dcb.chunks
        data = BspData(name, index, dcb.lo, dcb.hi, tuple(float(x) for x in dcb.start), v["p"].astype(np.float32),
                       v["uv"].astype(np.float32), colors, indices, mats, ch["material"].astype(np.uint16),
                       ch["cluster"].astype(np.uint16), tri_start * 3, tri_count * 3, ch["lo"].astype(np.float32),
                       ch["hi"].astype(np.float32), len(dcb.clusters))
        self._bsp_cache[index] = data
        return data

    def _collision_trees(self):
        """{bsp index: collision tree} of the converted BSPs (bsp/<name>.dcc): the leaf test of convert_placements.build_pl. Empty when none is built."""
        if self._trees is None:
            self._trees = {}
            for b, name in enumerate(self.bsp_names):
                path = self.paths.bsp / f"{name}.dcc"
                if path.is_file():
                    try:
                        self._trees[b] = CP.load_collision_tree(path)
                    except (OSError, ValueError):
                        pass
        return self._trees

    def _chunk_boxes(self, index):
        if index not in self._bsp_boxes:
            self._bsp_boxes[index] = F.read_dcb_chunk_boxes(self.paths.bsp / f"{self.bsp_names[index]}.dcb")
        return self._bsp_boxes[index]

    # -- scenario objects ----------------------------------------------------------------------------------------
    def object_model(self, object_tag):
        """models.pak tag of a scenario palette object tag (scen/bipd/vehi/...) via tags.pak's Object.model, or None."""
        if object_tag not in self._object_models:
            tag = F.object_model_tag(self.tags, object_tag)
            self._object_models[object_tag] = tag if tag in self.models else None
        return self._object_models[object_tag]

    def _kind_blocks(self):
        inv = self.inventory
        return [(kind, inv.get(block, []), inv.get(palette, [])) for kind, block, palette in _INVENTORY]

    def scenario_object(self, kind, block_index):
        """One scenario placement as a dict (position, rotation, model tag, name, variant, flags) or None."""
        for k, rows, palette in self._kind_blocks():
            if k == kind and 0 <= block_index < len(rows):
                return self._object_dict(kind, block_index, rows[block_index], palette)
        return None

    def _object_dict(self, kind, index, row, palette):
        t = row.get("type", -1)
        model = None
        if 0 <= t < len(palette):
            model = self.object_model(int(palette[t]["name"]["tag_index"]) & 0xFFFF)
        names = self.inventory.get("object names", [])
        nm = row.get("name", -1)
        return dict(kind=kind, block_index=index, model_tag=model, position=tuple(row["position"]),
                    rotation=tuple(row["rotation"]), variant=int(row.get("desired permutation", 0)),
                    name=names[nm]["name"] if 0 <= nm < len(names) else None, name_index=nm,
                    not_automatic=bool(row.get("not placed", 0) & 1), placement_flags=int(row.get("not placed", 0)),
                    bsp_flags=row.get("bsp indices"))

    @property
    def cutscene_templates(self):
        """{object name index: dict} the source CREATE template of every named scenario object (build_cinematics.Compiler.__init__:
        object-names -> placement -> palette -> model tag, position/rotation, desired permutation)."""
        if self._templates is None:
            out = {}
            blocks = {k: (rows, palette) for k, rows, palette in self._kind_blocks()}
            for i, row in enumerate(self.inventory.get("object names", [])):
                kind = TYPE_TO_KIND.get(row.get("object type"))
                idx = row.get("object index", -1)
                if kind not in blocks or idx < 0:
                    continue
                rows, palette = blocks[kind]
                if idx >= len(rows) or rows[idx].get("type", -1) < 0:
                    continue
                d = self._object_dict(kind, idx, rows[idx], palette)
                d["name"] = row["name"]
                d["object_index"] = i
                if d["model_tag"] is not None:
                    out[i] = d
            self._templates = out
        return self._templates

    def _entity_from_object(self, d, bsp=None):
        kind = d["kind"]
        tag = d["model_tag"]
        name = self.model_name(tag) if tag is not None else ""
        short = name.split("\\")[-1] if name else "object"
        label = d.get("name") or f"{short} #{d['block_index']}"
        return Entity(key=f"pl:{kind}:{d['block_index']}", source="placement", label=label, kind=kind, model_tag=tag,
                      model_name=name, position=tuple(float(x) for x in d["position"]),
                      rotation=tuple(float(x) for x in d["rotation"]), scale=1.0, variant=int(d.get("variant", 0)),
                      bsp=bsp, bsp_name=self.bsp_names[bsp] if bsp is not None and bsp < len(self.bsp_names) else None,
                      block_index=d["block_index"], default_shown_as="model",
                      script_created=bool(d.get("not_automatic")),
                      name_index=d["name_index"] if d.get("name_index") is not None and d["name_index"] >= 0 else None,
                      placement_flags=int(d.get("placement_flags", 0)))

    def _h2_placement_rows(self):
        """The props of a Halo 2 map: the rows of <map>.objects.pl (DCPL, 48 B rows).

        Each row becomes a scenery placement. Each row names its model by tag."""
        path = self.paths.file(f"{self.paths.map_name}.objects.pl")
        if not path.is_file():
            return []
        rows = F.parse_dcpl(path.read_bytes())
        return [dict(kind="scenery", block_index=i, model_tag=int(r["model"]),
                     position=tuple(float(v) for v in r["pos"]),
                     rotation=tuple(float(v) for v in r["rot"]),
                     variant=0, name=None, name_index=None, not_automatic=False,
                     placement_flags=0, bsp_flags=None)
                for i, r in enumerate(rows)]

    def _load_placements(self):
        """All placements once: placements.json (written by the placements build step) when present, else straight from
        inventory.json. Both give the same Entity list; ids are (kind, block index) = the scenario block order."""
        if self._placements is not None:
            return
        rows = None
        pj = self.paths.placements_json
        if self.use_placements_json and pj.exists():
            rows = _rows_from_placements_json(json.loads(pj.read_text(encoding="utf-8")), self)
        if rows is None and self.is_h2:
            rows = self._h2_placement_rows()
        if rows is None:
            rows = []
            for kind, blocks, palette in self._kind_blocks():
                for i, row in enumerate(blocks):
                    d = self._object_dict(kind, i, row, palette)
                    if d["model_tag"] is not None:
                        rows.append(d)
        self._placements = [self._entity_from_object(d) for d in rows]
        explicit = {e.key: d.get("bsps") for e, d in zip(self._placements, rows)}
        campaign = {e.key: d.get("in_campaign") for e, d in zip(self._placements, rows)}
        # membership: placement position inside a BSP cluster AABB (union of its render chunks) +-0.5 wu (convert_placements.py,
        # what the .pl holds)
        positions = np.array([e.position for e in self._placements], np.float64).reshape(-1, 3)
        members = []
        trees = self._collision_trees()
        leaf = np.zeros((len(self.bsp_names), len(positions)), bool)   # OpenCE object_types.c: a leaf of the BSP's bsp3d holds the position
        for b, tree in trees.items():
            leaf[b] = [CP.on_bsp(tree, p) for p in positions]
        any_leaf = leaf.any(0)
        for b in range(len(self.bsp_names)):
            lo, hi = self._chunk_boxes(b)
            inside = np.zeros(len(positions), bool)
            for start in range(0, len(positions), 256):
                p = positions[start:start + 256, None, :]
                inside[start:start + 256] = ((lo - 0.5 <= p) & (p <= hi + 0.5)).all(2).any(1)
            if trees:   # the same rule as convert_placements.build_pl
                if b in trees:
                    inside &= leaf[b] | ~any_leaf
                if self.bsp_names[b] in CP.CUTSCENE_BSPS:
                    inside &= any_leaf
            members.append(inside)
        self._placement_bsps = {}
        for j, e in enumerate(self._placements):
            given = explicit.get(e.key)
            self._placement_bsps[e.key] = sorted(given) if given else [b for b in range(len(members)) if members[b][j]]
            flag = campaign.get(e.key)
            e.in_campaign = bool(flag) if flag is not None else (e.kind not in ("biped", "vehicle") and
                                                                  bool(self._placement_bsps[e.key]))
        self._members = members

    @_locked
    def placements(self, bsp_index=None):
        """Level placements as Entities. With a BSP (index or name): those whose position lies in the BSP's render chunks
        (the same test that fills that BSP's .pl, so exactly what the game draws there), each with .bsp set. Without: every
        placement once, .bsp = the first BSP that holds it (None when none does)."""
        self._load_placements()
        if bsp_index is None:
            return [replace(e, bsp=(self._placement_bsps[e.key] or [None])[0],
                            bsp_name=(self.bsp_names[self._placement_bsps[e.key][0]] if self._placement_bsps[e.key] else None))
                    for e in self._placements]
        b = self.bsp_index(bsp_index)
        return [replace(e, bsp=b, bsp_name=self.bsp_names[b]) for e in self._placements if b in self._placement_bsps[e.key]]

    def placement_bsps(self, key):
        """BSP indices a placement key belongs to (a placement near a seam is in two)."""
        self._load_placements()
        return list(self._placement_bsps.get(key, []))

    def bsps_of_point(self, pos):
        """BSP indices whose cluster boxes hold `pos` (the test convert_placements.py uses for the .pl, 0.5 wu slack)."""
        p = np.asarray(pos, np.float64).reshape(3)
        out = []
        for b in range(len(self.bsp_names)):
            try:
                lo, hi = self._chunk_boxes(b)
            except (OSError, ValueError):
                continue
            if ((lo - 0.5 <= p) & (p <= hi + 0.5)).all(1).any():
                out.append(b)
        return out

    # -- gameplay layers ----------------------------------------------------------------------------------------
    @_locked
    def gameplay(self, bsp_index=None):
        """Gameplay entities (tools/mapeditor/gameplay.py): spawns, trigger volumes, events, doors, start points. With a
        BSP: those that belong to it (.bsp set); without: every one once. Empty when the campaign package (campaign/<map>.dccp) is not built."""
        if self._gameplay is None:
            from . import gameplay as G
            try:
                self._gameplay = G.load(self)
            except Exception as error:  # noqa: BLE001 - a damaged package must not stop the editor
                self.warnings.append(f"gameplay layers unavailable: {error}")
                self._gameplay = []
        if bsp_index is None:
            return list(self._gameplay)
        b = self.bsp_index(bsp_index)
        return [replace(e, bsp=b, bsp_name=self.bsp_names[b]) for e in self._gameplay if b in e.marker.bsps]

    @_locked
    def script_creators(self):
        """{object name index: ['script: object_create', ...]} from campaign/scripts.json (readout.creators_from_scripts), or None when the file is not built."""
        if self._script_creators is None:
            path = self.paths.file("campaign/scripts.json")
            doc = F.load_json(path, None) if Path(path).is_file() else None
            from .readout import creators_from_scripts
            self._script_creators = False if doc is None else creators_from_scripts(doc, self.inventory.get("object names", []))
        return None if self._script_creators is False else self._script_creators

    def script_objects(self):
        """{scenario object name: {'create', 'destroy'}} the mission scripts of the campaign package create or destroy
        (tools/mapeditor/gameplay.py script_objects). Empty when the campaign package (campaign/<map>.dccp) is not built."""
        if self._script_objects is None:
            from . import gameplay as G
            try:
                self._script_objects = G.load_script_objects(self)
            except Exception as error:  # noqa: BLE001
                self.warnings.append(f"script object list unavailable: {error}")
                self._script_objects = {}
        return {k: set(v) for k, v in self._script_objects.items()}

    # -- cutscenes -----------------------------------------------------------------------------------------------
    @property
    def cinematics(self):
        if self._cinematics is None:
            path = self.paths.file("campaign/cinematics.bin")
            if not path.exists():
                raise P.AssetsMissing([("campaign/cinematics.bin", path)],
                                      [P.build_command(self.map_id, "campaign-runtime,cinematics")])
            self._cinematics = F.parse_dcci(path.read_bytes())
        return self._cinematics

    @property
    def scenes(self):
        """The cutscenes: none when the map has no campaign/cinematics.bin (a30, a50: only the BSP levels list)."""
        if not self.paths.file("campaign/cinematics.bin").exists():
            return []
        held = self.cinematics.scenes   # a map's bin holds only its own scenes (a30: 1, c40: 1): a saved or listed slot past them has no timeline
        return [name for i, name in enumerate(F.EDITOR_SCENES) if i < len(held) and held[i][1] > 0]

    @_locked
    def light_owners(self):
        """The placements that own a dynamic light the Dreamcast build uses, as 'kind:block' ids (assets_build/<map>/lights.json, written by the bake: export_dynamic_lights.py), or None
        when the map has not been baked with lights (the editor then lets every light-kind placement through: #299 'This light affects')."""
        cache = self.__dict__.setdefault("_light_owners", {})
        if "set" not in cache:
            path = self.paths.file("lights.json")
            doc = F.load_json(path, None) if path.exists() else None
            if isinstance(doc, dict) and isinstance(doc.get("bsps"), dict):
                cache["set"] = {row.get("placement") for bsp in doc["bsps"].values() for row in (bsp or {}).get("lights", ()) if row.get("placement")}
            else:
                cache["set"] = None
        return cache["set"]

    @_locked
    def source_cameras(self, scene):
        """The scene's UNEDITED camera keys (radians, dicts with index / tick / camera_id / bsp / eye / yaw / pitch / roll / fov / duration / relative) from campaign/cinematics_report.json
        (build_cinematics writes them before it applies the profile's camera edits), or None when the bin was built before that and the bin's own cameras are all there is (#319)."""
        cache = self.__dict__.setdefault("_source_cameras", {})
        if "report" not in cache:
            path = self.paths.file("campaign/cinematics_report.json")
            doc = F.load_json(path, None) if path.exists() else None
            cache["report"] = {row.get("slot", row.get("name")): row.get("source_cameras") for row in (doc or {}).get("scenes", []) if isinstance(row, dict)}   # #319: keyed by the editor slot (d20 captain = x20)
        return cache["report"].get(scene)

    @_locked
    def timeline(self, scene, source_defaults=True):
        """The scene's CutsceneTimeline ('x10'|'x20'|'x30'). `source_defaults=False` shows the baked bin as built (its
        model / variant / representation overrides included); the default shows the source (inventory) values."""
        from .timeline import CutsceneTimeline
        key = (scene, source_defaults)
        if key not in self._timelines:
            self._timelines[key] = CutsceneTimeline(self, scene, source_defaults)
        return self._timelines[key]


def _rows_from_placements_json(doc, catalog):
    """Tolerant reader for assets_build/a10/placements.json -> list of object dicts (same shape as Catalog._object_dict),
    or None when the file is not a placement list. Accepts a list or {'placements': [...]}; each row needs kind + block
    index ('block_index' | 'index' | id '<kind>:<n>') and a model tag ('model_tag' | 'model'); 'pos'/'position',
    'rot'/'rotation', 'name', 'variant'/'desired permutation', 'not_automatic'/'placement_flags'/'flags', 'bsps' (names or
    indices) are read when present. This is the schema tools/assets/convert_placements.py writes."""
    rows = doc.get("placements") if isinstance(doc, dict) else doc
    if not isinstance(rows, list):
        return None
    out = []
    for r in rows:
        kind, index = r.get("kind"), r.get("block_index", r.get("index"))
        if (kind is None or index is None) and isinstance(r.get("id"), str) and ":" in r["id"]:
            kind, _, tail = r["id"].partition(":")
            index = int(tail)
        if kind is None or index is None:
            continue
        kind = TYPE_TO_KIND.get(kind, kind)
        model = r.get("model_tag", r.get("model"))
        if model is None or int(model) not in catalog.models:
            continue
        flags = r.get("flags", r.get("placement_flags", 0))
        flags = flags if isinstance(flags, int) else 0
        bsps = None
        if r.get("bsps"):
            names = catalog.bsp_names
            bsps = [b if isinstance(b, int) else names.index(b) for b in r["bsps"] if isinstance(b, int) or b in names]
        out.append(dict(kind=kind, block_index=int(index), model_tag=int(model),
                        position=tuple(r.get("pos", r.get("position"))), rotation=tuple(r.get("rot", r.get("rotation", (0, 0, 0)))),
                        variant=int(r.get("variant", r.get("desired permutation", 0)) or 0), name=r.get("name") or None,
                        not_automatic=bool(r.get("not_automatic", flags & 1)), bsps=bsps, in_campaign=r.get("in_campaign"),
                        name_index=r.get("name_index"), placement_flags=flags))
    return out
