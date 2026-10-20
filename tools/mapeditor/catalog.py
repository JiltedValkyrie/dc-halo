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
created by object_new_from_scenario (objects/objects.c:3911-3956); their orientation is
vectors3d_from_euler_angles3d -> matrix4x3_rotation_from_angles (math/matrix_math.c:656-686); the Dreamcast draws the first
permutation per region (src/level.c:1857-1874, region_permutation).
"""
import functools
import json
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
    parent_object: "int | None" = None   # cutscene attachment parent (object index) when attached at this tick
    clip_index: "int | None" = None
    clip_frames: "int | None" = None
    in_campaign: bool = True         # placements: the campaign runtime loads it (not biped/vehicle .pl rows, which it skips)
    context: bool = False            # drawn as scene dressing only (a cutscene's static .pl props): never picked, listed or labelled
    cull_distance: "float | None" = None   # placements: profile draw-distance override in wu (None = the port's default reach)
    disabled: bool = False           # placements / spawns: profile 'disabled' (left out of the build)
    lod: "str | None" = None         # profile detail choice: None Auto | 'high' | 'low' (src/level.c placement_t.lod)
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
        m[:3, :3] = F.opence_rotation(*self.rotation) * self.scale
        m[:3, 3] = self.position
        return m

    def rotation_matrix(self):
        return F.opence_rotation(*self.rotation)


# ------------------------------------------------------------------------------------------------------ data classes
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
class Catalog:
    def __init__(self, paths, optional_missing=()):
        self.paths = paths
        self.warnings = P.optional_hints(optional_missing)
        self._optional_missing = list(optional_missing)
        self.use_placements_json = True   # False: always derive placements straight from inventory.json
        self._lock = threading.RLock()
        self._reset()
        t = time.time()
        rows = F.load_json(paths.file("models.json"), [])
        self.models = {int(r["tag"]): ModelInfo(int(r["tag"]), r["name"], r.get("nodes", 0), r.get("regions", 0),
                                                r.get("perms", 0), r.get("markers", 0), r.get("parts", 0),
                                                r.get("vertices", 0), r.get("triangles", 0), r.get("bytes", 0),
                                                list(r.get("shaders", []))) for r in rows}
        self.open_seconds = time.time() - t

    @classmethod
    def open(cls, workspace=None):
        """Open the editor catalog. Raises paths.AssetsMissing (str(e) lists the exact commands) when required assets are absent."""
        root = P.workspace_root(workspace)
        paths = P.Paths(root)
        t = time.time()
        optional = P.check_assets(paths)
        cat = cls(paths, optional)
        cat.open_seconds = time.time() - t
        return cat

    def _reset(self):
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
        self._lod_levels = {}
        self._bsp_boxes = {}
        self._trees = None
        self._bsp_names = None
        self._object_models = {}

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
        rows = F.load_json(self.paths.file("models.json"), [])
        self.models = {int(r["tag"]): ModelInfo(int(r["tag"]), r["name"], r.get("nodes", 0), r.get("regions", 0),
                                                r.get("perms", 0), r.get("markers", 0), r.get("parts", 0),
                                                r.get("vertices", 0), r.get("triangles", 0), r.get("bytes", 0),
                                                list(r.get("shaders", []))) for r in rows}

    def close(self):
        for p in (self._model_pak, self._impostor_pak, self._scripted_pak, self._bitmap_pak, self._tags):
            if p is not None:
                p.close()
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
        return self._pak("_model_pak", "models.pak", b"DCMP")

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

    # -- textures ------------------------------------------------------------------------------------------------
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
        png = self._exported().get(int(bitmap_tag)) if source in ("auto", "export") and index == 0 else None
        if png is not None:
            from PIL import Image
            with Image.open(png) as im:
                img = np.asarray(im.convert("RGBA")).copy()
        if img is None and source != "export":
            img = self.bitmap_pak.decode(int(bitmap_tag), index)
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
                    not_automatic=bool(row.get("not placed", 0) & 1),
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
                      script_created=bool(d.get("not_automatic")))

    def _load_placements(self):
        """All placements once: placements.json (written by the placements build step) when present, else straight from
        inventory.json. Both give the same Entity list; ids are (kind, block index) = the scenario block order."""
        if self._placements is not None:
            return
        rows = None
        pj = self.paths.placements_json
        if self.use_placements_json and pj.exists():
            rows = _rows_from_placements_json(json.loads(pj.read_text(encoding="utf-8")), self)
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
        BSP: those that belong to it (.bsp set); without: every one once. Empty when campaign/a10.dccp is not built."""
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
    def script_objects(self):
        """{scenario object name: {'create', 'destroy'}} the mission scripts of the campaign package create or destroy
        (tools/mapeditor/gameplay.py script_objects). Empty when campaign/a10.dccp is not built."""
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
                                      ["python tools/assets/build_a10.py --only campaign-runtime,cinematics"])
            self._cinematics = F.parse_dcci(path.read_bytes())
        return self._cinematics

    @property
    def scenes(self):
        return list(F.SCENES)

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
                        not_automatic=bool(r.get("not_automatic", flags & 1)), bsps=bsps, in_campaign=r.get("in_campaign")))
    return out
