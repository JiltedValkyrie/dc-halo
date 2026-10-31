#!/usr/bin/env python3
"""Imported actors: user-made models that join the disc build next to the retail ones (dce-map-editor File > Import actor).

  python tools/assets/custom_models.py [--map a10] [--library DIR]     # the `custom-models` build step

An actor package (`.dcactor`, a zip) holds `actor.json`, `model.obj` and `textures/*.png`. Importing it copies it into the
LIBRARY (`assets_editable/dce-map-editor/library/`, git-ignored user data) and gives it stable new tag numbers; the actor then
exists for every map, scene and save of this project. What an instance does with it (which spawn, placement or cutscene actor
uses it, and its card / draw distance / variant) is the profile's business, per instance, and is never stored in the library.

This step APPENDS the library to the already built a10 files, so it needs neither the retail map nor the converters:
  models.pak      + a DCMD per actor (nodes and markers of the rig donor, one region, one part per material, skinning copied from
                    the nearest donor vertex, as import_3d.py does for hand-decimated models)
  bitmaps.pak     + one texture per material (the converter's own VQ / twiddled encoder, at most 128 px)
  anims.pak       + the donor's DCAR rig record under the new model tag (the animation graph is the donor's)
  tagindex.bin    + class and name rows so the runtime finds the names (mode / bitm)
  models.json, bitmaps.json  + rows, so the editor and the campaign / cinematic converters know the models
It is idempotent: every tag from the library's first tag up is dropped first, so the converters may run before or after it
and the result is the same. Retail entries stay byte for byte (re-packed, same contents).

Tags: the library numbers its own models and bitmaps from `first_tag` (the number of retail tags, 3357 for a10) up, never
reusing one (a removed actor leaves a gap row), always below 65536: cutscene, scripted card and animation keys pack the model
tag into 16 bits. Names: `<donor family>\\custom\\<name>`: the donor's family keeps swap lists and runtime name rules (character,
vehicle) right; the `\\custom\\` part keeps the card baker away (no retail tag behind it).

OpenCE has no such thing: this is a Dreamcast / modding departure the user asks for (docs/archive/build/DCE_MAP_EDITOR.md).
"""
from __future__ import annotations

import io
import json
import re
import struct
import sys
import zipfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import convert_models as cm  # noqa: E402
import import_3d as i3  # noqa: E402
import jiggle_weights as jw  # noqa: E402
import body_weights as bw  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
LIBRARY_VERSION = 1
MAX_TAG = 65535
NO_BITMAP = 0xFFFFFFFF
CUSTOM_MARK = "\\custom\\"
PACKAGE_FORMAT = 1
MAX_SIDE = 128
SHADER_RAIN = 4   # shader flags bit 2 (src/level.c MODEL_SHADER_RAIN); bits 0 / 1: two sided / numeric digits
SHADER_GLINT = 128   # shader flags bit 7 (src/level.c MODEL_SHADER_GLINT): a part-less glint tile drawn as one quad at marker 'body'
EXTRA_ROLES = {"rain": SHADER_RAIN, "glint": SHADER_GLINT}   # actor.json extras "role" (default rain) -> the shader flag
# The hair loop (h2_cortana.hair_overlay, package hair.json): a part-less, bitmap-less shader record with flag bit 19 (src/level.c
# MODEL_SHADER_HAIR) whose permutation u16 is the HAIR section's blob offset / 32. Bits 0..7 are all taken; 19 is used nowhere else.
SHADER_HAIR = 1 << 19
HAIR_MAGIC = b"HAIR"
HAIR_VERSION = 1
HAIR_MAX_NODES = 4
HAIR_MAX_SAMPLES = 256


def hair_section(text: str, node_count: int) -> bytes:
    """A package's hair.json -> the DCMD HAIR section (src/level.c load_model_hair):
      'HAIR', version u16, node count u16, sample count u16, period ms u16, cap cos u16 (cos(cap / 2) x 32767: the runtime refuses a key
      with |w| under it), pad u16; per node 16 B: DCMD node u16, pad u16, pivot f32 x3 (bind model space); then per node its keys,
      int16 x y z w (/32767) each, in the anim_mat_from convention (h2_cortana.hair_overlay)."""
    try:
        data = json.loads(text)
        period, cap = int(data["period_ms"]), float(data["cap_deg"])
        nodes = [(int(n["node"]), [float(c) for c in n["pivot"]], np.array(n["keys"], np.int64)) for n in data["nodes"]]
    except (ValueError, KeyError, TypeError) as error:
        raise CustomModelError(f"hair.json is not valid: {error}") from error
    if data.get("format") != 1 or not 0 < len(nodes) <= HAIR_MAX_NODES or not 0 < period < 65536 or not 0.0 < cap < 90.0:
        raise CustomModelError("hair.json: format 1, 1..4 nodes, a period of 1..65535 ms and a cap under 90 degrees")
    samples = len(nodes[0][2])
    cap_cos = int(np.floor(np.cos(np.radians(cap) / 2.0) * 32767.0))
    for node, pivot, keys in nodes:
        if not 0 <= node < node_count or len(pivot) != 3:
            raise CustomModelError(f"hair.json: node {node} is not a node of the rig ({node_count}) or its pivot is not x y z")
        if keys.shape != (samples, 4) or not 1 < samples <= HAIR_MAX_SAMPLES or np.abs(keys).max() > 32767:
            raise CustomModelError(f"hair.json: node {node} needs {samples} keys of 4 int16 (2..{HAIR_MAX_SAMPLES})")
        if np.abs(keys[:, 3]).min() < cap_cos:
            raise CustomModelError(f"hair.json: node {node} turns past its {cap} degree cap")
    out = HAIR_MAGIC + struct.pack("<5H2x", HAIR_VERSION, len(nodes), samples, period, cap_cos)
    out += b"".join(struct.pack("<H2x3f", node, *pivot) for node, pivot, _k in nodes)
    out += b"".join(keys.astype("<i2").tobytes() for _n, _p, keys in nodes)
    return out
KINDS = {"opaque": 0, "alpha": 1, "additive": 2, "alpha_tested": 3, "glass": 4, "multiply": 5}


class CustomModelError(ValueError):
    """An actor package or the library cannot be used; str(error) says what to fix."""


def clean(name: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.+-]+", "_", str(name)).strip("_") or "actor"


def default_library() -> Path:
    import cutscene_profiles as cp
    return cp.PROJECT / "library"


# --------------------------------------------------------------------------------------------------------------- library
class Library:
    """library.json plus one folder per actor. `first_tag` is fixed when the library is created (the retail tag count)."""

    def __init__(self, directory: Path | None = None):
        self.dir = Path(directory) if directory else default_library()
        self.path = self.dir / "library.json"
        self.data = {"version": LIBRARY_VERSION, "first_tag": None, "next_tag": None, "actors": []}
        if self.path.is_file():
            loaded = json.loads(self.path.read_text(encoding="utf-8"))
            if loaded.get("version") != LIBRARY_VERSION:
                raise CustomModelError(f"unsupported actor library version in {self.path}")
            self.data = loaded

    @property
    def actors(self) -> list:
        return self.data["actors"]

    def exists(self) -> bool:
        return self.path.is_file()

    def get(self, key) -> dict | None:
        """By id, name or model tag."""
        for a in self.actors:
            if key in (a["id"], a["name"], a["tag"]):
                return a
        return None

    def donor_of(self, tag: int) -> int | None:
        a = self.get(int(tag))
        return a["donor_tag"] if a else None

    def start(self, retail_tags: int):
        if self.data["first_tag"] is None:
            self.data["first_tag"] = self.data["next_tag"] = int(retail_tags)
        elif int(retail_tags) > self.data["first_tag"]:
            raise CustomModelError(f"the build now has {retail_tags} retail tags but the library starts at tag "
                                   f"{self.data['first_tag']}: the library's tags would collide; rebuild the library")

    def allocate(self, count: int) -> int:
        first = self.data["next_tag"]
        if first + count - 1 > MAX_TAG:
            raise CustomModelError(f"the actor library is full (tags are limited to {MAX_TAG})")
        self.data["next_tag"] = first + count
        return first

    def save(self):
        self.dir.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.data, indent=1) + "\n", encoding="utf-8")
        tmp.replace(self.path)

    def remove(self, key) -> dict | None:
        """Drop an actor from the library (its tags stay burnt: saved profiles never point at a reused tag)."""
        import shutil
        a = self.get(key)
        if a is None:
            return None
        self.data["actors"] = [x for x in self.actors if x["id"] != a["id"]]
        shutil.rmtree(self.dir / a["id"], ignore_errors=True)
        self.save()
        return a


# --------------------------------------------------------------------------------------------------------------- pak files
def _read_rows(data: bytes, magic: bytes, row: struct.Struct, name: str):
    if len(data) < 8 or data[:4] != magic:
        raise CustomModelError(f"{name} is not a {magic.decode()} file; rebuild it")
    count, = struct.unpack_from("<I", data, 4)
    if 8 + count * row.size > len(data):
        raise CustomModelError(f"{name} has a truncated table")
    return [row.unpack_from(data, 8 + i * row.size) for i in range(count)]


def read_models(data: bytes) -> list:
    """[(tag, blob)]"""
    return [(t, data[o:o + s]) for t, o, s in _read_rows(data, b"DCMP", struct.Struct("<III"), "models.pak")]


def write_models(rows) -> bytes:
    return _write_simple(b"DCMP", rows)


def read_anims(data: bytes) -> list:
    return [(k, data[o:o + s]) for k, o, s in _read_rows(data, b"DCAP", struct.Struct("<III"), "anims.pak")]


def write_anims(rows) -> bytes:
    return _write_simple(b"DCAP", rows)


def _write_simple(magic: bytes, rows) -> bytes:
    head = (8 + 12 * len(rows) + 31) & ~31
    table, blobs = bytearray(magic + struct.pack("<I", len(rows))), bytearray()
    for key, blob in rows:
        blobs += b"\0" * (-len(blobs) % 32)
        table += struct.pack("<III", key, head + len(blobs), len(blob))
        blobs += blob
    return bytes(table) + b"\0" * (head - len(table)) + bytes(blobs)


BITMAP_ROW = struct.Struct("<IIIHHHBBBBH8x")


def read_bitmaps(data: bytes) -> list:
    """[(tag, data_index, ow, oh, side, fmt, flags, mips, blob, height)]; height 0 is a side x side square"""
    out = []
    for idx, off, size, ow, oh, side, fmt, flags, mips, di, height in _read_rows(data, b"DCBM", BITMAP_ROW, "bitmaps.pak"):
        out.append((idx, di, ow, oh, side, fmt, flags, mips, data[off:off + size], height))
    return out


def write_bitmaps(rows) -> bytes:
    head = (8 + 32 * len(rows) + 31) & ~31
    table, blobs = bytearray(b"DCBM" + struct.pack("<I", len(rows))), bytearray()
    for idx, di, ow, oh, side, fmt, flags, mips, blob, *height in rows:
        blobs += b"\0" * (-len(blobs) % 32)
        table += BITMAP_ROW.pack(idx, head + len(blobs), len(blob), ow, oh, side, fmt, flags, mips, di, height[0] if height else 0)
        blobs += blob
    return bytes(table) + b"\0" * (head - len(table)) + bytes(blobs)


def read_tagindex(data: bytes) -> list:
    """[(class4 bytes (reversed fourcc), name str, flags)]"""
    if len(data) < 8 or data[:4] != b"DCTI":
        raise CustomModelError("tagindex.bin is not a DCTI file; rebuild it (export_tags.py)")
    count, = struct.unpack_from("<I", data, 4)
    out = []
    for i in range(count):
        cls, off, flags = struct.unpack_from("<4sII", data, 8 + 12 * i)
        end = data.index(b"\0", off)
        out.append((cls, data[off:end].decode("latin-1"), flags))
    return out


def write_tagindex(rows) -> bytes:
    base = 8 + 12 * len(rows)
    table, names = bytearray(b"DCTI" + struct.pack("<I", len(rows))), bytearray()
    for cls, name, flags in rows:
        table += struct.pack("<4sII", cls, base + len(names), flags)
        names += name.encode("latin-1") + b"\0"
    return bytes(table) + bytes(names)


# --------------------------------------------------------------------------------------------------------------- OBJ
def parse_obj_materials(text: str) -> dict:
    """OBJ text -> {material name: dict(v, vt, vn, faces)} in import_3d.weld's shape. Polygons are fanned into triangles;
    faces before any usemtl belong to 'default'. Object names do not matter (unlike import/3d, any mesh can be imported)."""
    v, vt, vn, groups, cur = [], [], [], {}, "default"
    for line in text.splitlines():
        t = line.split()
        if not t or t[0].startswith("#"):
            continue
        k = t[0]
        if k == "v" and len(t) >= 4:
            v.append([float(x) for x in t[1:4]])
        elif k == "vt" and len(t) >= 3:
            vt.append([float(x) for x in t[1:3]])
        elif k == "vn" and len(t) >= 4:
            vn.append([float(x) for x in t[1:4]])
        elif k == "usemtl":
            cur = " ".join(t[1:]) or "default"
        elif k == "f" and len(t) >= 4:
            corners = []
            for tok in t[1:]:
                f = (tok.split("/") + ["", ""])[:3]
                corners.append(tuple((int(x) - 1 if int(x) > 0 else len(a) + int(x)) if x else -1
                                     for x, a in zip(f, (v, vt, vn))))
            faces = groups.setdefault(cur, [])
            for i in range(1, len(corners) - 1):
                faces.append((corners[0], corners[i], corners[i + 1]))
    if not v or not groups:
        raise CustomModelError("model.obj has no geometry (needs v lines and f faces)")
    arr = [np.array(a, np.float32) if a else None for a in (v, vt, vn)]
    return {name: dict(v=arr[0], vt=arr[1], vn=arr[2], faces=f) for name, f in groups.items() if f}


# --------------------------------------------------------------------------------------------------------------- textures
def encode_image(img, max_side: int = MAX_SIDE) -> dict:
    """PIL RGBA image -> the bitmaps.pak entry fields, with the converter's own encoder (convert_bitmaps.convert_tag). max_side: the
    largest side (MAX_SIDE; apply_preferred_models.GAMEPLAY_SIDE_PREFERRED raises it for one package texture, never above 256)."""
    from PIL import Image
    img = img.convert("RGBA")
    side = cbm.side_for(img.width, img.height, max_side)
    a = np.asarray(img)[..., 3]
    if a.min() >= 250:
        fmt = cbm.FMT_565
    elif ((a < 8) | (a > 247)).mean() > 0.98:
        fmt = cbm.FMT_1555
    else:
        fmt = cbm.FMT_4444
    levels = cbm.mip_chain(img, side)
    px = [cbm.pack_pixels(np.asarray(level), fmt) for level in levels]
    flags = cbm.F_TWIDDLE | (cbm.F_MIPS if len(levels) > 1 else 0)
    if side >= 32:
        blob = cbm.vq_encode(px, fmt)
        flags |= cbm.F_VQ
    else:
        blob = cbm.raw_encode(px) if len(levels) > 1 else cbm.twiddled_bytes(px[0])
    return dict(ow=img.width, oh=img.height, side=side, fmt=fmt, flags=flags, mips=len(levels), blob=blob)


def flat_image(rgb=(200, 200, 200)):
    from PIL import Image
    return Image.new("RGBA", (8, 8), (*rgb, 255))


# --------------------------------------------------------------------------------------------------------------- DCMD
def donor_parts(blob: bytes) -> dict:
    """The sections of a DCMD blob a custom model borrows: node and marker bytes, marker names, all vertices."""
    if len(blob) < 96 or blob[:4] != b"DCMD":
        raise CustomModelError("rig donor is not a DCMD model")
    nn, nmk = struct.unpack_from("<2H", blob, 4)
    nv, ni = struct.unpack_from("<2I", blob, 20)
    offs = struct.unpack_from("<9I", blob, 36)
    markers = [blob[offs[3] + 68 * i: offs[3] + 68 * (i + 1)] for i in range(nmk)]
    unique, seen = [], set()
    for mk in markers:
        name = mk[:32]
        if name not in seen:
            seen.add(name)
            unique.append(mk[:34] + b"\xff\xff" + mk[36:])   # one region, one permutation: the marker is always present
    return dict(nodes=blob[offs[0]:offs[0] + 44 * nn], node_count=nn, markers=b"".join(unique), marker_count=len(unique),
                verts=np.frombuffer(blob, cm.VOUT, nv, offs[7]))


# Limb skinning for a replacement model whose arms and legs are not where the donor's are. Copying the nearest donor vertex's weights
# (the default) gives a vertex the bones of whatever donor vertex is closest, so a limb of another shape picks up the wrong bones and
# the elbows and knees twist. `chains` are the donor's limbs, root bone first; each bone is a segment from its node to the next one
# of the chain (the last continues past its node by `reach`); `root` is the torso bone the first segment blends into at the joint; `torso`
# are the other bones' segments, which only compete for a vertex (a vertex nearer to one keeps the donor's weights). Indices are donor
# node numbers; the tables below are for the retail biped rigs, which share their node order within a model.
LIMB_SKIN = {
    "characters\\cortana\\cortana": dict(   # bip01 pelvis 0, l/r thigh 1/2, spine 3, l/r calf 4/5, spine1 6, l/r clavicle 7/10, l/r foot 8/11, neck 9, head 12,
        chains=[([1, 4, 8, 13], 0), ([2, 5, 11, 15], 0), ([14, 17, 35, 39], 7), ([16, 18, 36, 40], 10)],   # l/r toe0 13/15, l/r upperarm 14/16, l/r forearm 17/18, l/r hand 35/36, l/r finger0 39/40
        torso=[(0, 3), (3, 6), (6, 9), (9, 12), (6, 7), (7, 14), (6, 10), (10, 16)], reach=0.008),
}
BLEND = 0.35   # share of a segment next to a joint that blends into the neighbouring bone (50 / 50 at the joint)


def node_world(nodes: bytes, count: int) -> np.ndarray:
    """Bind-pose world position of every node (parent before child, as the converter writes them)."""
    mats = []
    for i in range(count):
        parent, tx, ty, tz, qx, qy, qz, qw = struct.unpack_from("<h6x3f4f", nodes, 44 * i)
        n2 = qx * qx + qy * qy + qz * qz + qw * qw
        s = 2.0 / n2 if n2 > 1e-12 else 0.0
        m = np.eye(4)   # the standard rotation of the conjugate quaternion (anim.c mat_from)
        m[:3, :3] = np.array([[1 - s * (qy * qy + qz * qz), s * (qx * qy + qw * qz), s * (qx * qz - qw * qy)],
                              [s * (qx * qy - qw * qz), 1 - s * (qx * qx + qz * qz), s * (qy * qz + qw * qx)],
                              [s * (qx * qz + qw * qy), s * (qy * qz - qw * qx), 1 - s * (qx * qx + qy * qy)]])
        m[:3, 3] = (tx, ty, tz)
        mats.append(m if parent < 0 else mats[parent] @ m)
    return np.array([m[:3, 3] for m in mats])


def segment_distance(points: np.ndarray, a: np.ndarray, b: np.ndarray):
    """Distance from every point to segment a-b and the position along it (0..1)."""
    ab = b - a
    length2 = float(ab @ ab)
    t = np.clip(((points - a) @ ab) / length2, 0.0, 1.0) if length2 > 1e-12 else np.zeros(len(points))
    return np.linalg.norm(points - (a + t[:, None] * ab), axis=1), t


def apply_limb_skin(nodes: bytes, count: int, pos: np.ndarray, out: np.ndarray, spec: dict) -> int:
    """Re-skin the vertices nearest to a limb bone of `spec` by distance to the bone segments; -> how many."""
    world = node_world(nodes, count)
    pts = pos.astype(np.float64)
    segments = []   # (bone, chain, index in chain, a, b)
    for c, (chain, _root) in enumerate(spec["chains"]):
        for j, bone in enumerate(chain):
            a = world[bone]
            if j + 1 < len(chain):
                b = world[chain[j + 1]]
            else:
                d = a - world[chain[j - 1]]
                b = a + d / max(float(np.linalg.norm(d)), 1e-9) * spec["reach"]
            segments.append((bone, c, j, a, b))
    for bone, nxt in spec["torso"]:
        segments.append((bone, -1, 0, world[bone], world[nxt]))
    dist = np.empty((len(segments), len(pts)))
    along = np.empty_like(dist)
    for s, (_bone, _c, _j, a, b) in enumerate(segments):
        dist[s], along[s] = segment_distance(pts, a, b)
    best = dist.argmin(axis=0)
    changed = 0
    for i in range(len(pts)):
        bone, c, j, _a, _b = segments[best[i]]
        if c < 0:
            continue   # the torso, head or a clavicle is nearest: the donor's weights stay
        chain, root = spec["chains"][c]
        t = float(along[best[i], i])
        other, share = bone, 0.0
        if t < BLEND:
            other, share = (chain[j - 1] if j > 0 else root), 0.5 * (1.0 - t / BLEND)
        elif t > 1.0 - BLEND and j + 1 < len(chain):
            other, share = chain[j + 1], 0.5 * (1.0 - (1.0 - t) / BLEND)
        out["n0"][i], out["n1"][i] = bone, other
        out["w"][i] = int(round((1.0 - share) * 32767))
        changed += 1
    return changed


def read_skin(text: str, donor_blob: bytes) -> np.ndarray:
    """A package's skin.json -> (N, 3) int rows [n0, n1, w] per OBJ `v` (donor node indices, n0's share 0..32767).
    The package names its nodes; they must be the donor's, in the donor's order (h2_cortana.py writes the H1 Cortana's)."""
    try:
        data = json.loads(text)
        rows = np.array(data["vertices"], np.int64).reshape(-1, 3)
    except (ValueError, KeyError, TypeError) as error:
        raise CustomModelError(f"skin.json is not valid: {error}") from error
    nn, = struct.unpack_from("<H", donor_blob, 4)
    if len(data.get("nodes", ())) != nn:
        raise CustomModelError(f"skin.json names {len(data.get('nodes', ()))} nodes, the rig donor has {nn}")
    if len(rows) and (rows[:, :2].min() < 0 or rows[:, :2].max() >= nn or rows[:, 2].min() < 0 or rows[:, 2].max() > 32767):
        raise CustomModelError("skin.json has a node index or weight out of range")
    return rows


TIER_ORDER = ("performance", "balanced", "fidelity")   # geometry order of a package with detail tiers (lod0 = Performance)


def build_blob(donor_blob: bytes, groups: dict, materials: dict, bitmap_of: dict, limb_skin: dict | None = None,
               skin: np.ndarray | None = None, tiers: dict | None = None, extras: list | None = None, jiggle: bool = False, body_motion: bool = False,
               hair: bytes | None = None) -> tuple:
    """-> (DCMD blob, stats). `groups` from parse_obj_materials; `materials` {name: {kind, two_sided}}; `bitmap_of` {material: tag}.
    The mesh must stand in the donor's bind pose and scale (export writes it that way). `limb_skin` (LIMB_SKIN row): skin the limbs by
    bone distance instead of copying the nearest donor vertex. `skin` (read_skin): the package's own bones per OBJ vertex, used as is.
    `tiers` {"performance": (groups, skin), "balanced": (groups, skin)}: OBJECT DETAIL versions (src/level.c hero_tier). The model then
    has three geometries: Performance (near and far, lod0 / lod1), Balanced and Fidelity (`groups`) through the tier table at header @88
    (convert_models.py layout: per permutation s16 balanced, s16 fidelity). `extras` [(bitmap tag, kind[, role])]: part-less shaders after
    the others, flagged by role (EXTRA_ROLES, default "rain"): SHADER_RAIN (bit 2) the runtime's code rain tile (src/level.c MODEL_SHADER_RAIN),
    SHADER_GLINT (bit 7) the glint tile. `jiggle`: write the chest weights
    (jiggle_weights.chest_weights, CHEST MOTION) into the vertex pad byte; only for additive or alpha (cortana2) parts (the pad byte is the reflection /
    detail mask elsewhere),
    and stats["jiggle"] lists the weighted vertices per geometry. `body_motion` adds a separate sparse hip/hair channel
    at part +36 (PART_BODY_MOTION); existing vertex/pad/index bytes are unchanged. Signed by body_weights.VERSION.
    `hair` (hair_section bytes): the HAIR section, last, 32 B aligned, named by a part-less shader record (SHADER_HAIR, permutation = offset / 32)."""
    donor = donor_parts(donor_blob)
    dv = donor["verts"]
    if not len(dv):
        raise CustomModelError("rig donor has no vertices to copy skinning from")
    sets = [(t, *tiers[t]) for t in TIER_ORDER[:2]] + [("fidelity", groups, skin)] if tiers else [("fidelity", groups, skin)]
    welded_sets = []
    for tier, tier_groups, tier_skin in sets:
        welded = []
        for name, obj in sorted(tier_groups.items()):
            pos, uv, nrm, tris, vi = i3.weld(obj, with_vi=True)
            if not len(tris):
                continue
            if len(pos) > 65535:
                raise CustomModelError(f"material {name!r} has {len(pos)} vertices (max 65535 per part)")
            if tier_skin is not None and vi.max() >= len(tier_skin):
                raise CustomModelError(f"{tier} skin has {len(tier_skin)} vertices, its OBJ uses vertex {vi.max() + 1}")
            welded.append((name, pos, uv, nrm, tris, vi))
        if not welded:
            raise CustomModelError(f"{tier} model has no usable triangles")
        welded_sets.append((tier, welded, tier_skin))
    every = [w for _t, welded, _s in welded_sets for w in welded]
    all_uv = np.concatenate([w[2] for w in every if w[2] is not None]) if any(w[2] is not None for w in every) else None
    us = vs = 1.0
    if all_uv is not None:
        us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
        vs = max(1.0, float(np.ceil(np.abs(1.0 - all_uv[:, 1]).max())))
    V, I, parts, shaders, geoms, tier_stats = [], [], [], [], [], []
    jig_counts = []
    body_channels = []
    vcount = icount = 0
    for tier, welded, tier_skin in welded_sets:
        first_part, first_index, first_vertex = len(parts), icount, vcount
        jig_here = 0
        for name, pos, uv, nrm, tris, vi in welded:
            out = np.zeros(len(pos), cm.VOUT)
            out["p"] = pos
            near = i3.nearest(dv["p"].astype(np.float32), pos.astype(np.float32))
            for k in ("n0", "n1", "w"):
                out[k] = dv[k][near]
            if tier_skin is not None:
                out["n0"], out["n1"], out["w"] = tier_skin[vi, 0], tier_skin[vi, 1], tier_skin[vi, 2]
            elif limb_skin:
                skinned = apply_limb_skin(donor["nodes"], donor["node_count"], pos, out, limb_skin)
                print(f"  limb skin: {skinned} of {len(pos)} vertices of {name!r} skinned by bone distance")
            if nrm is not None:
                length = np.linalg.norm(nrm, axis=1, keepdims=True)
                out["n"] = np.clip(np.rint(nrm / np.where(length > 0, length, 1) * 127), -127, 127).astype(np.int8)
            else:
                out["n"] = dv["n"][near]
            if uv is not None:
                out["uv"] = np.clip(np.rint(np.stack([uv[:, 0] / us, (1.0 - uv[:, 1]) / vs], -1) * 32767), -32768, 32767).astype(np.int16)
            mat = materials.get(name, {})
            if jiggle:
                weights = jw.chest_weights(pos, out["n0"])
                if weights.any() and mat.get("kind") not in ("additive", "alpha"):   # alpha: the cortana2 hologram (docs/archive/graphics/SH4DER_CORTANA.md)
                    raise CustomModelError(f"material {name!r} has chest weights but is not additive or alpha: its vertex pad byte would be read as a mask")
                out["pad"] = weights
                jig_here += int((weights > 0).sum())
            two = bool(mat.get("two_sided"))
            flat, weak = cm.orient(out, [int(i) for i in tris.reshape(-1)], not two)
            sides = int(two or weak > 0.25 * max(1, len(flat) // 3))
            shader = len(shaders)
            shaders.append((NO_BITMAP, 0, KINDS.get(mat.get("kind", "opaque"), 0) if isinstance(mat.get("kind"), str) else int(mat.get("kind", 0)),
                            bitmap_of.get(name, NO_BITMAP), sides))
            channel = bw.weights(pos, out["n0"], tris) if body_motion else np.zeros(0, np.uint8)
            if not channel.any():
                channel = np.zeros(0, np.uint8)
            ids = np.flatnonzero(channel).astype("<u2")
            packet = struct.pack("<H", len(ids)) + ids.tobytes() + channel[ids].tobytes() if len(ids) else b""
            body_channels.append(packet + b"\0" * (len(packet) & 1))
            parts.append((shader, bw.PART_BODY_MOTION if len(channel) else 0, vcount, len(out), icount, len(flat), pos.mean(axis=0)))
            V.append(out)
            I.append(np.array(flat, np.uint16))
            vcount += len(out)
            icount += len(flat)
        geoms.append((first_part, len(parts) - first_part))
        tier_stats.append(dict(tier=tier, triangles=(icount - first_index) // 3, vertices=vcount - first_vertex))
        jig_counts.append(dict(tier=tier, vertices=jig_here))
    for extra in extras or []:
        tag, kind, role = (*extra, "rain")[:3]
        if role not in EXTRA_ROLES:
            raise CustomModelError(f"extra texture role {role!r} is not one of {sorted(EXTRA_ROLES)}")
        shaders.append((NO_BITMAP, 0, KINDS[kind] if isinstance(kind, str) else int(kind), tag, EXTRA_ROLES[role]))
    hair_shader = None
    if hair:
        hair_shader = len(shaders)
        shaders.append((NO_BITMAP, 0, KINDS["additive"], NO_BITMAP, SHADER_HAIR))   # permutation: the offset / 32, filled in below
    Va, Ia = np.concatenate(V), np.concatenate(I)
    if len(Va) > 1 << 20:
        raise CustomModelError("model is too large")
    name32 = cm.name32
    sec = {
        "nodes": donor["nodes"],
        "regions": name32("default") + struct.pack("<HH4x", 0, 1),
        "perms": name32("base") + struct.pack("<hhHHIh2x", 0, 0, 0, donor["marker_count"], 0, 0),
        "markers": donor["markers"],
        "shaders": b"".join(struct.pack("<IHHII", *s) for s in shaders),
        "geoms": b"".join(struct.pack("<HH4x", f, c) for f, c in geoms),
        "parts": b"".join(struct.pack("<hHIIII3f8x", sh, fl, fv, nv, fi, ni, *c) for sh, fl, fv, nv, fi, ni, c in parts),
        "vertices": Va.tobytes(),
        "indices": Ia.astype("<u2").tobytes(),
    }
    order = ["nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices"]
    if tiers:
        sec["tier"] = struct.pack("<hh", 1, 2)   # the one permutation: Balanced geometry 1, Fidelity geometry 2
        order.append("tier")
    if any(body_channels):
        sec["body_motion"] = b"".join(body_channels)
        order.append("body_motion")
    if hair:
        sec["hair"] = hair
        order.append("hair")
    pos_, offs = 96, []
    for k in order:
        pos_ = (pos_ + 31) & ~31
        offs.append(pos_)
        pos_ += len(sec[k])
    header = b"DCMD" + struct.pack("<8H2I2f9I", donor["node_count"], donor["marker_count"], 1, 1, len(shaders), len(geoms), len(parts), 1,
                                   len(Va), len(Ia), us, vs, *offs[:9])
    blob = bytearray(header)
    for k, o in zip(order, offs):
        blob += b"\0" * (o - len(blob))
        blob += sec[k]
    if tiers:
        blob[88:96] = struct.pack("<II", offs[order.index("tier")], 1)
    if any(body_channels):
        cursor = offs[order.index("body_motion")]
        for i, channel in enumerate(body_channels):
            if channel:
                struct.pack_into("<I", blob, offs[6] + i * 40 + 36, cursor)
                cursor += len(channel)
    if hair:
        at = offs[order.index("hair")]
        if at % 32 or at // 32 > 0xFFFF:
            raise CustomModelError(f"the hair section at {at} cannot be named by a u16 offset / 32")
        struct.pack_into("<H", blob, offs[4] + hair_shader * 16 + 4, at // 32)

    base = tier_stats[0]   # triangles / vertices: the base geometry (lod0), as convert_models reports a hero model
    stats = dict(nodes=donor["node_count"], regions=1, perms=1, markers=donor["marker_count"], parts=len(parts),
                 vertices=base["vertices"], triangles=base["triangles"], bytes=len(blob))
    if tiers:
        stats["tiers"] = tier_stats[1:]
    if jiggle:
        stats["jiggle"] = jig_counts
    if body_motion:
        stats["body_motion_bytes"] = sum(map(len, body_channels))
        stats["body_motion_version"] = bw.VERSION
    if hair:
        stats["hair_bytes"] = len(hair)
    return bytes(blob), stats


# --------------------------------------------------------------------------------------------------------------- packages
def read_package(path: Path) -> dict:
    """Open a .dcactor (zip) or an unpacked folder -> dict(meta, obj text, textures {path: bytes})."""
    path = Path(path)
    if path.is_dir():
        files = {str(p.relative_to(path)).replace("\\", "/"): p.read_bytes() for p in path.rglob("*") if p.is_file()}
    else:
        try:
            with zipfile.ZipFile(path) as z:
                files = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
        except (zipfile.BadZipFile, OSError) as error:
            raise CustomModelError(f"{path.name} is not an actor package (zip): {error}") from error
    for need in ("actor.json", "model.obj"):
        if need not in files:
            raise CustomModelError(f"{path.name}: {need} is missing")
    try:
        meta = json.loads(files["actor.json"].decode("utf-8"))
    except ValueError as error:
        raise CustomModelError(f"{path.name}: actor.json is not valid JSON: {error}") from error
    if meta.get("format") != PACKAGE_FORMAT:
        raise CustomModelError(f"{path.name}: unsupported actor package format {meta.get('format')!r}")
    for mat, info in (meta.get("materials") or {}).items():
        tex = (info or {}).get("texture")
        if tex and (tex not in files or tex.startswith(("/", "..")) or ".." in tex.split("/")):
            raise CustomModelError(f"{path.name}: material {mat!r} names texture {tex!r} that is not in the package")
    return dict(meta=meta, obj=files["model.obj"].decode("utf-8", "replace"), files=files)


def write_package(dest: Path, meta: dict, obj_text: str, textures: dict) -> Path:
    """textures {relative path: PNG bytes}. Writes a zip."""
    meta = dict(meta, format=PACKAGE_FORMAT)
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(dest, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("actor.json", json.dumps(meta, indent=1))
        z.writestr("model.obj", obj_text)
        for rel, data in sorted(textures.items()):
            z.writestr(rel, data)
    return dest


def import_package(path: Path, library: Library, root: Path, *, name: str | None = None, donor: str | int | None = None) -> dict:
    """Add a package to the library (copies it, numbers its tags) and return the library record, with the package's
    `settings` under 'settings' (the caller applies them to the instances it chooses). `root` = assets_build/<map> (the rig
    donor is looked up in its models.json / anims.pak). Does not touch the built paks: call apply() afterwards."""
    pkg = read_package(path)
    meta = pkg["meta"]
    groups = parse_obj_materials(pkg["obj"])
    info = json.loads((root / "models.json").read_text(encoding="utf-8"))
    by_name = {m["name"]: m["tag"] for m in info if "error" not in m}
    by_tag = {m["tag"]: m["name"] for m in info if "error" not in m}
    retail = len(read_tagindex((root / "tagindex.bin").read_bytes()))
    library.start(min(retail, library.data["first_tag"] or retail))
    want = donor if donor is not None else meta.get("donor")
    donor_tag = want if isinstance(want, int) and want in by_tag else by_name.get(str(want))
    if donor_tag is None or donor_tag >= library.data["first_tag"]:
        raise CustomModelError(f"rig donor {want!r} is not a retail model of this build; choose one (grunt, elite, marine...)")
    wanted_name = clean(name or meta.get("name") or Path(path).stem)
    taken = {a["name"] for a in library.actors}
    unique, n = wanted_name, 2
    while unique in taken:
        unique, n = f"{wanted_name}_{n}", n + 1
    family = by_tag[donor_tag].split("\\")[0]
    materials = {m: (meta.get("materials") or {}).get(m) or {} for m in groups}
    tags = library.allocate(1 + len(materials))
    actor_id = f"{tags}_{unique}"
    folder = library.dir / actor_id
    (folder / "textures").mkdir(parents=True, exist_ok=True)
    (folder / "model.obj").write_text(pkg["obj"], encoding="utf-8")
    mats, bitmap_tags = {}, {}
    for i, (mat, spec) in enumerate(sorted(materials.items())):
        tex = spec.get("texture")
        stored = None
        if tex:
            stored = f"textures/{clean(mat)}.png"
            (folder / stored).write_bytes(pkg["files"][tex])
        mats[mat] = {"texture": stored, "kind": spec.get("kind", 0), "two_sided": bool(spec.get("two_sided"))}
        bitmap_tags[mat] = tags + 1 + i
    record = {"id": actor_id, "name": unique, "tag": tags, "family": family, "model_name": f"{family}{CUSTOM_MARK}{unique}",
              "donor_tag": donor_tag, "donor_name": by_tag[donor_tag], "materials": mats, "bitmap_tags": bitmap_tags,
              "imported_from": str(meta.get("origin") or "")}
    library.actors.append(record)
    library.save()
    (folder / "actor.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return dict(record, settings=meta.get("settings") or {})


# --------------------------------------------------------------------------------------------------------------- the step
def apply(root: Path, library: Library | None = None) -> dict:
    """Append the library to the built files of `root` (assets_build/<map>). Idempotent. Returns a report."""
    library = library or Library()
    root = Path(root)
    if not library.exists():
        return {"actors": 0, "note": "no actor library"}
    first = library.data["first_tag"]
    models = [(t, b) for t, b in read_models((root / "models.pak").read_bytes()) if t < first]
    bitmaps = [r for r in read_bitmaps((root / "bitmaps.pak").read_bytes()) if r[0] < first]
    anims = [(k, b) for k, b in read_anims((root / "anims.pak").read_bytes()) if not (k < 0x20000000 and k >= first)]   # rig records are plain tag indices; 0x20000000 DCDV, 0x40000000 arms and the graph/stance keys stay
    tagindex = read_tagindex((root / "tagindex.bin").read_bytes())
    if len(tagindex) < first:
        raise CustomModelError(f"tagindex.bin has {len(tagindex)} tags but the library starts at {first}; rebuild tags")
    tagindex = tagindex[:first]
    models_json = [m for m in json.loads((root / "models.json").read_text(encoding="utf-8")) if m.get("tag", 0) < first]
    bitmaps_json = [m for m in json.loads((root / "bitmaps.json").read_text(encoding="utf-8")) if m.get("tag", 0) < first]
    donors = {t: b for t, b in models}
    rigs = {k: b for k, b in anims}
    names = {m["tag"]: m["name"] for m in models_json if "error" not in m}
    placed = {}
    for a in sorted(library.actors, key=lambda a: a["tag"]):
        if a["donor_tag"] not in donors:
            raise CustomModelError(f"actor {a['name']!r}: rig donor tag {a['donor_tag']} is not in models.pak")
        folder = library.dir / a["id"]
        groups = parse_obj_materials((folder / "model.obj").read_text(encoding="utf-8"))
        missing = sorted(set(groups) - set(a["bitmap_tags"]))
        if missing:
            raise CustomModelError(f"actor {a['name']!r}: materials {missing} have no bitmap tag; import it again")
        from PIL import Image
        entries = {}
        for mat, tag in a["bitmap_tags"].items():
            spec = a["materials"].get(mat) or {}
            tex = folder / spec["texture"] if spec.get("texture") else None
            img = Image.open(tex).convert("RGBA") if tex and tex.is_file() else flat_image()
            enc = encode_image(img)
            entries[mat] = (tag, enc)
        blob, stats = build_blob(donors[a["donor_tag"]], groups, a["materials"], {m: e[0] for m, e in entries.items()})
        placed[a["tag"]] = (a, blob, stats, entries)
    # tagindex rows 'first'..next_tag-1: names for the used tags, an unused row for a burnt one (a removed actor)
    rows = list(tagindex)
    used = {}
    for tag, (a, blob, stats, entries) in placed.items():
        used[tag] = (b"edom", a["model_name"])
        for mat, (btag, enc) in entries.items():
            used[btag] = (b"mtib", f"custom\\{a['name']}\\{clean(mat)}")
    for tag in range(first, (max(used) + 1) if used else first):   # burnt tags below the last used one stay as filler rows
        cls, name = used.get(tag, (b"\0\0\0\0", "custom\\unused"))
        rows.append((cls, name, 1 if tag in used else 0))
    for tag, (a, blob, stats, entries) in sorted(placed.items()):
        models.append((tag, blob))
        models_json.append(dict(tag=tag, name=a["model_name"], **stats, shaders=[], custom=True, donor=a["donor_tag"]))
        rig = rigs.get(a["donor_tag"])
        if rig is not None and rig[:4] == b"DCAR":
            count = struct.unpack_from("<H", rig, 8)[0]
            if count != stats["nodes"]:
                raise CustomModelError(f"actor {a['name']!r}: donor rig maps {count} nodes, the model has {stats['nodes']}")
            anims.append((tag, rig))
        for mat, (btag, enc) in sorted(entries.items(), key=lambda kv: kv[1][0]):
            bitmaps.append((btag, 0, enc["ow"], enc["oh"], enc["side"], enc["fmt"], enc["flags"], enc["mips"], enc["blob"]))
            bitmaps_json.append({"tag": btag, "name": f"custom\\{a['name']}\\{clean(mat)}", "type": "2d textures",
                                 "usage": "default", "sequences": [], "custom": True,
                                 "data": [{"w": enc["ow"], "h": enc["oh"], "format": "a8r8g8b8", "side": enc["side"], "fmt": enc["fmt"],
                                           "flags": enc["flags"], "mips": enc["mips"], "bytes": len(enc["blob"]), "cat": "default"}]})
    if len(models) > 1024:
        raise CustomModelError(f"models.pak would hold {len(models)} models (the runtime reads at most 1024)")
    (root / "models.pak").write_bytes(write_models(models))
    (root / "bitmaps.pak").write_bytes(write_bitmaps(bitmaps))
    (root / "anims.pak").write_bytes(write_anims(anims))
    if (root / "anims_ff.pak").is_file():   # the FIREFIGHT host's whole-graph copy (convert_anims.py --out-name): the same rig records
        whole = [(k, b) for k, b in read_anims((root / "anims_ff.pak").read_bytes()) if not (k < 0x20000000 and k >= first)]
        (root / "anims_ff.pak").write_bytes(write_anims(whole + [(k, b) for k, b in anims if first <= k < 0x20000000]))
    (root / "tagindex.bin").write_bytes(write_tagindex(rows))
    (root / "models.json").write_text(json.dumps(models_json, indent=1), encoding="utf-8")
    (root / "bitmaps.json").write_text(json.dumps(bitmaps_json, indent=1), encoding="utf-8")
    report = {"actors": len(placed), "tags": {a["name"]: tag for tag, (a, *_rest) in placed.items()}}
    (root / "custom_models.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return report


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    library = Library(Path(argv[argv.index("--library") + 1])) if "--library" in argv else Library()
    root = ROOT / "assets_build" / name
    report = apply(root, library)
    if report["actors"]:
        print(f"custom-models: {report['actors']} imported actor(s): " + ", ".join(f"{n} = tag {t}" for n, t in report["tags"].items()))
    else:
        print("custom-models: " + report.get("note", "no actors in the library"))


if __name__ == "__main__":
    main()
