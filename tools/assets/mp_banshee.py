#!/usr/bin/env python3
"""MULTIPLAYER: Halo CE campaign vehicles in the hosted Halo 2 arenas (mp_maps.MP_H2_HOSTED, tracker F-MMP-BANSHEE, F-MMP-WRAITH, #589):
the Banshee (from b30) and the Wraith (from b40), in the arenas ARENAS lists.

  python tools/assets/mp_banshee.py --map bloodgulch [--assets assets_build]

The step is the build's `vehicle-imports` step of a host (mp_maps.mp_step_commands). It runs last in the host's build: after every
vehicles-<arena> step (export_vehicles_h2.py writes vehicles_<arena>.bin with the arena's spawns; the imported types are not in it yet) and after
every step that rewrites models.pak, bitmaps.pak, anims.pak, tagindex.bin, vehicles.bin, vehcoll.pak, vehfeat.pak and weapons.bin.

Each vehicle is copied ONCE from its campaign map (its built files only; the Wraith's seat entry also reads the donor cache map, see seat_entry),
however many arenas place it. Its rows, by file:
  models.pak, bitmaps.pak, anims.pak, tagindex.bin, models.json, bitmaps.json (shared by every arena of the host)
      rows APPENDED under new tag numbers: the vehicle's model (mode tag), the bitmaps its shaders and detail layers name, its animation rows
      (the graph, the vehicle row and the rig row of the model), the tag rows of its vehicle, graph, model, physics, collision and gun, and its
      projectiles' models with their bitmaps. A bitmap the host already has under the same name and with the same row is reused. Every other row
      of these files is written back byte for byte, so the other arenas read the same data.
  per arena in ARENAS, its own files (only that arena loads them, map_mp_t arena in src/map.c):
  vehicles_<arena>.bin
      rewritten: the host's types and physics rows byte for byte, the arena's imported types appended in ARENAS order (their tables rebased onto
      the host's), the placements from export_vehicles_h2.py kept (they name each type by the index it gets here: EXTRA_TYPES).
  vehcoll_<arena>.pak, vehfeat_<arena>.pak
      new files: the host's collision rows plus each imported type's row (rows are per vehicle type in palette order).
  weapons_<arena>.bin
      new file: the host's weapons.bin with each imported vehicle's gun, its triggers, projectiles, the damage, response, spatter and sound rows
      they name, and one mount and one vfire row per gun, all appended at the end of each table. Every existing index keeps its value.
  sidecar vehicle_imports.json (host folder)
      the tag rows, model and animation keys this run wrote, so the next run removes exactly those rows before it writes them again. A rerun
      gives identical files.

Effects (DEPARTURE, see the report): an imported vehicle's effect tags (effe, cont, jpt!) get tag rows only. Their data is not copied: the runtime
keeps their tag numbers in wpn_effect_t (weapon.h) and reads only sound words, a contrail flag and the damage numbers of those records. The
vehicle's own attachments (contrails, lights, engine loops, the partial damage effect) live in the shared bsp/<bsp>.att and vehsfx.bin. Those
files are read by every arena, so they are not written here.

Sound words that the host's tagindex lacks are appended as tag rows (snd!, names listed in the sidecar); the sound data is a later step.
The HUD tag of the gun (wphi) is dropped (weapon record W_HUD set to none) because the runtime reads wphi data from tags.pak, which is not copied.
"""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import custom_models as cust  # noqa: E402
import collision_parts as cparts  # noqa: E402
import convert_object_collision as coc  # noqa: E402
import export_vehicles as ev  # noqa: E402
import export_weapons as ew  # noqa: E402
import mp_h2_guns as guns  # noqa: E402
import mp_h2_weapons as mh  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xFFFFFFFF
NO_DAMAGE, NO_SPATTER, NO_BODY = 0xFF, 0xFF, 0xFFFF
# The imported vehicles, in import order (their tag rows are appended in this order; an arena lists them in the same order, so its mounts stay sorted
# by vehicle tag, src/weapon.c).
#   seat_entry: (biped, seat label) whose enter clip gives the seat's entry point when the player biped has none (F-MMP-WRAITH, DEPARTURE: the CE Wraith's
#   only seat has an Elite enter clip only; the seat is cleared of DCVH_SEAT_NOT_ENTERABLE so players and bots get in and out with no clip).
VEHICLES = {
    "banshee": {"donor": "b30", "name": "Banshee", "type": "vehicles\\banshee\\banshee", "gun": "vehicles\\banshee\\banshee gun", "seat_entry": None},
    "wraith": {"donor": "b40", "name": "Wraith", "type": "vehicles\\wraith\\wraith", "gun": "vehicles\\wraith\\wraith mortar",
               "seat_entry": ("characters\\elite\\elite", "wraith-driver")},
}
import mp_maps  # noqa: E402
ARENAS = mp_maps.MP_VEHICLE_ARENAS   # hosted Halo 2 arena -> the imported vehicles its spawns get (export_vehicles_h2.EXTRA_TYPES is made from it)
HOST, ARENA, DONOR = "bloodgulch", "containment", "b30"
TYPE_PATH = VEHICLES["banshee"]["type"]
GUN_PATH = VEHICLES["banshee"]["gun"]
SIDECAR = "vehicle_imports.json"
LEGACY_SIDECARS = ("wraith_triplicate.json", "banshee_containment.json")   # the one-vehicle steps' sidecars, latest first: a rerun removes their rows too
CE_KINDS = 8                  # the campaign's player kinds (weapon.h WPN_CE_TYPES): a vehicle weapon's vfire row is its index - 8 in the donor (no Halo 2 kinds)
WPN_TYPES = CE_KINDS + len(guns.GUNS)   # the host's kinds: the campaign's eight, then the Halo 2 kinds of mp_h2_guns (weapon.h WPN_TYPES)
DAMAGE_SIZE = struct.calcsize(ew.DAMAGE)
LIMITS = {"vehicle_weapons": 8, "mounts": 12, "triggers": 48, "projectiles": 32, "responses": 116, "damages": 52, "spatter": 128}   # src/weapon.c, multiplayer ELF
WEAPON_VERSION = ew.VERSION
TRIGGER_HEAD = struct.calcsize(ew.TRIGGER)
TRIGGER_SIZE = TRIGGER_HEAD + 2 * struct.calcsize(ew.EFFECT)
PROJECTILE_SIZE = struct.calcsize(ew.PROJECTILE)
RESPONSE_SIZE = struct.calcsize(ew.RESPONSE)
SPATTER_SIZE = struct.calcsize(ew.SPATTER)
SPATTER_LINK_PER_PROJECTILE = 26   # weapon.h WPN_SPATTER_COLUMNS x 2 bytes (default, potential) per column
MOUNT_SIZE = struct.calcsize(ew.MOUNT)
AIFIRE_SIZE = struct.calcsize(ew.AIFIRE)
WEAPON_SIZE = struct.calcsize(ew.WEAPON)
MAT_RESPONSE_COUNT = 33     # the projectile's material response indices (export_weapons PROJECTILE "33B3x")
RESPONSE_SOUND_AT = 48      # RESPONSE "<5B3x10f3I": the three sound words (default, potential, detonation) at byte 48
PROJECTILE_RESPONSE_AT = 43  # value index of the first material response in the PROJECTILE record (Rec flattening)
DATA_CLASSES = ("mode", "bitm", "vehi", "antr", "coll", "phys")   # rows whose data this step writes: never reused from the host


def fourcc(name):
    """The class word of a tagindex row: the fourcc reversed (custom_models.read_tagindex keeps it so)."""
    return name.encode("latin-1")[::-1]


def cls_name(raw):
    return raw[::-1].decode("latin-1")


class Tags:
    """Tag numbers of the host. A donor tag (class, name in b30's tagindex) maps to the host's number: `new` for a row whose data this step
    writes (the host must not have it), `ident` for a row the runtime only names or compares (reused when the host has the same class and name)."""

    def __init__(self, rows, donor):
        self.rows = [tuple(r) for r in rows]
        self.where = {}
        for i, (c, n, _f) in enumerate(self.rows):
            self.where.setdefault((c, n), i)
        self.donor = donor
        self.added = []
        self.memo = {}
        self.reused = []
        self.host_bitmaps = {}   # host bitmaps.pak rows by tag (run() fills it): a same-named bitmap is reused only when its row is identical

    def _append(self, cls, name):
        tag = len(self.rows)
        self.rows.append((cls, name, 1))
        self.where[(cls, name)] = tag
        self.added.append((tag, cls, name))
        return tag

    def new(self, donor_tag):
        if donor_tag in self.memo:
            return self.memo[donor_tag]
        cls, name, _f = self.donor[donor_tag]
        if (cls, name) in self.where:
            raise ValueError(f"the host tagindex already has {cls_name(cls)} {name!r}: the Banshee's rows must be new (rebuild {HOST})")
        tag = self._append(cls, name)
        self.memo[donor_tag] = tag
        return tag

    def ident(self, donor_tag):
        if donor_tag == NONE:
            return NONE
        if donor_tag in self.memo:
            return self.memo[donor_tag]
        cls, name, _f = self.donor[donor_tag]
        if (cls, name) in self.where:
            tag = self.where[(cls, name)]
            self.reused.append((cls_name(cls), name))
        else:
            tag = self._append(cls, name)
        self.memo[donor_tag] = tag
        return tag


class Pieces:
    """What this run writes into the shared host files: rows appended after the host's own, in the order they are made."""

    def __init__(self):
        self.models, self.model_json = [], []
        self.bitmaps, self.bitmap_json = [], []
        self.anims = []
        self.model_memo, self.bitmap_memo = {}, {}


def bitmap_rows_by_tag(rows):
    """bitmaps.pak rows grouped by tag: a tag has one row per data index (bitmaps.json's data list), so the group is a list, in file order."""
    out = {}
    for r in rows:
        out.setdefault(r[0], []).append(r)
    return out


def load_donor(donor_dir):
    d = Path(donor_dir)
    tagindex = cust.read_tagindex((d / "tagindex.bin").read_bytes())
    bitmaps = bitmap_rows_by_tag(cust.read_bitmaps((d / "bitmaps.pak").read_bytes()))
    return {
        "dir": d, "tagindex": tagindex,
        "models": dict(cust.read_models((d / "models.pak").read_bytes())),
        "bitmaps": bitmaps,
        "anims": cust.read_anims((d / "anims.pak").read_bytes()),
        "models_json": {r["tag"]: r for r in json.loads((d / "models.json").read_text(encoding="utf-8"))},
        "bitmaps_json": {r["tag"]: r for r in json.loads((d / "bitmaps.json").read_text(encoding="utf-8"))},
        "vehicles": ev.unpack((d / "vehicles.bin").read_bytes()),
        "vehcoll": (d / "vehcoll.pak").read_bytes(),
        "vehfeat": (d / "vehfeat.pak").read_bytes(),
        "weapons": (d / "weapons.bin").read_bytes(),
    }


def donor_tag(donor, cls, name):
    hit = [i for i, (c, n, _f) in enumerate(donor["tagindex"]) if c == fourcc(cls) and n == name]
    if len(hit) != 1:
        raise ValueError(f"{DONOR}: {len(hit)} {cls} tags named {name!r}")
    return hit[0]


# ---------------------------------------------------------------------------------------------------------------- models and bitmaps

def import_bitmap(donor, tags, pieces, bitmap):
    """One bitmap of the donor: its bitmaps.pak row (the pixels as they are) under a new tag, and its bitmaps.json row. A bitmap the host
    already has under the same name (the Wraith's shared bitmaps) is used as it is, when its row is identical; any other difference stops the step."""
    if bitmap in pieces.bitmap_memo:
        return pieces.bitmap_memo[bitmap]
    if bitmap not in donor["bitmaps"]:
        raise ValueError(f"{DONOR}: bitmap tag {bitmap} is not in bitmaps.pak")
    rows = donor["bitmaps"][bitmap]
    host_tag = tags.where.get((fourcc("bitm"), donor["tagindex"][bitmap][1]))
    if host_tag is not None:
        same = [r[1:] for r in tags.host_bitmaps.get(host_tag, [])] == [tuple(r[1:]) for r in rows]
        if not same:
            raise ValueError(f"the host bitmap {donor['tagindex'][bitmap][1]!r} differs from {DONOR}'s: not reused")
        tags.reused.append(("bitm", donor["tagindex"][bitmap][1]))
        pieces.bitmap_memo[bitmap] = host_tag
        return host_tag
    new = tags.new(bitmap)
    for row in rows:
        pieces.bitmaps.append((new,) + tuple(row[1:]))
    if bitmap in donor["bitmaps_json"]:
        pieces.bitmap_json.append(dict(donor["bitmaps_json"][bitmap], tag=new))
    pieces.bitmap_memo[bitmap] = new
    return new


def import_model(donor, tags, pieces, model):
    """A donor model (mode tag): its DCMD blob under a new tag, the shader tags renamed, every bitmap of its shaders and detail layers imported.
    The DCMD layout is convert_models.py's: shader 16 B (tag u32 @0, base bitmap u32 @8), detail 20 B (bitmap u32 @0) at the table @72 / @76."""
    if model in pieces.model_memo:
        return pieces.model_memo[model]
    blob = donor["models"].get(model)
    if blob is None:
        raise ValueError(f"{DONOR}: model tag {model} is not in models.pak")
    mb = bytearray(blob)
    version = struct.unpack_from("<H", mb, 18)[0]
    if version != 2:
        raise ValueError(f"{DONOR}: model {model} is DCMD version {version}; this step reads version 2 (texanim layers are not copied)")
    new = tags.new(model)
    nshaders = struct.unpack_from("<H", mb, 12)[0]
    shaders_at = struct.unpack_from("<9I", mb, 36)[4]
    for k in range(nshaders):
        at = shaders_at + 16 * k
        shader_tag, perm, kind, base, flags = struct.unpack_from("<IHHII", mb, at)
        base = import_bitmap(donor, tags, pieces, base) if base != NONE else NONE
        struct.pack_into("<IHHII", mb, at, tags.ident(shader_tag) if shader_tag != NONE else NONE, perm, kind, base, flags)
    detail_at, detail_count = struct.unpack_from("<II", mb, 72)
    for k in range(detail_count):
        at = detail_at + 20 * k
        bitmap, = struct.unpack_from("<I", mb, at)
        if bitmap != NONE:
            struct.pack_into("<I", mb, at, import_bitmap(donor, tags, pieces, bitmap))
    # the env section (env_reflect.env_entry, 56 B per shader, header @80 / @84): its cube bitmap in word 0 and a mask bitmap in the last word's bits 8..31.
    # The tier section (header @88) holds geometry indices only (convert_models.py layout note): copied as it is.
    env_at, env_count = struct.unpack_from("<II", mb, 80)
    for k in range(env_count if env_at else 0):
        at = env_at + 56 * k
        cube, = struct.unpack_from("<I", mb, at)
        if cube != NONE:
            struct.pack_into("<I", mb, at, import_bitmap(donor, tags, pieces, cube))
        ext, = struct.unpack_from("<I", mb, at + 52)
        mask = ext >> 8
        if mask and mask != 0xFFFFFF:
            struct.pack_into("<I", mb, at + 52, (ext & 0xFF) | import_bitmap(donor, tags, pieces, mask) << 8)
    pieces.models.append((new, bytes(mb)))
    if model in donor["models_json"]:
        pieces.model_json.append(dict(donor["models_json"][model], tag=new))
    pieces.model_memo[model] = new
    return new


def import_anims(donor, pieces, antr_donor, antr_new, model_donor, model_new):
    """The animation rows of the Banshee: every anims.pak row keyed by its antr (graph, vehicle rows: kind | antr) or by its model (rig rows:
    kind | model, the plain model key for the DCAR rig). The key's kind prefix stays; the tag number changes. A DCAR rig names its graph (antr)
    in its second word (animation rig, export_vehicles / skull_model.py layout), which is renamed too."""
    picked = []
    for key, blob in donor["anims"]:
        kind, low = key & 0xF0000000, key & 0x0FFFFFFF
        if low == antr_donor:
            new_low = antr_new
        elif low == model_donor:
            new_low = model_new
        else:
            continue
        data = bytearray(blob)
        if data[:4] == b"DCAR" and struct.unpack_from("<I", data, 4)[0] == antr_donor:
            struct.pack_into("<I", data, 4, antr_new)
        pieces.anims.append((kind | new_low, bytes(data)))
        picked.append(kind | new_low)
    return picked


# ---------------------------------------------------------------------------------------------------------------- vehicles

def append_vehicle(host, donor, tags, model_new, antr_new, type_path=TYPE_PATH):
    """host: ev.unpack of the host's types (the arena file's base), donor: ev.unpack of the donor's vehicles.bin. The imported type is appended
    after the host types; its tables are copied from the donor's slices and rebased (first_point ... first_sphere, camera tracks, the seat's
    weapon tag). Returns the new model dict (ev.pack input)."""
    k = next((i for i, t in enumerate(donor["types"]) if t["path"] == type_path), None)
    if k is None:
        raise ValueError(f"donor vehicles.bin: no vehicle type {type_path}")
    t = dict(donor["types"][k])
    p0, w0, s0, e0, sp0, tr0 = len(host["points"]), len(host["powered"]), len(host["suspension"]), len(host["seats"]), len(host["spheres"]), len(host["camera_tracks"])
    pts = donor["points"][t["first_point"]:t["first_point"] + t["point_count"]]
    pw = donor["powered"][t["first_powered"]:t["first_powered"] + t["powered_count"]]
    sus = donor["suspension"][t["first_susp"]:t["first_susp"] + t["susp_count"]]
    seats = [dict(s) for s in donor["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]]
    sph = donor["spheres"][t["first_sphere"]:t["first_sphere"] + t["sphere_count"]]
    used = sorted({s["camera_track"] for s in seats if s["camera_track"] >= 0})
    track_at = {old: tr0 + i for i, old in enumerate(used)}
    for s in seats:
        s["camera_track"] = track_at.get(s["camera_track"], -1)
        s["weapon_tag"] = tags.ident(s["weapon_tag"])
    t.update(path=type_path, vehi_tag=tags.new(t["vehi_tag"]), model_tag=model_new, antr_tag=antr_new, phys_tag=tags.new(t["phys_tag"]),
             coll_tag=tags.new(t["coll_tag"]) if t["coll_tag"] != NONE else NONE,
             first_point=p0, first_powered=w0, first_susp=s0, first_seat=e0, first_sphere=sp0)
    out = dict(host)
    out["types"] = list(host["types"]) + [t]
    out["physics"] = list(host["physics"]) + [donor["physics"][k]]
    out["points"] = list(host["points"]) + pts
    out["powered"] = list(host["powered"]) + pw
    out["suspension"] = list(host["suspension"]) + sus
    out["seats"] = list(host["seats"]) + seats
    out["spheres"] = list(host["spheres"]) + sph
    out["camera_tracks"] = list(host["camera_tracks"]) + [donor["camera_tracks"][old] for old in used]
    return out, len(host["types"])


def seat_entry_offset(donor_map, biped, label, donor_dir):
    """The entry point of seat `label` for `biped` (its enter clip's root at frame 0, OpenCE units.c unit_get_seat_entrance_point), read from the donor
    cache map and its built anims, as export_vehicles.collect does for the player biped. None when the biped has no enter clip for the seat."""
    import anim_lib as al
    import convert_anims as ca
    import halotags as htg
    from convert_collision import read_pak
    m = htg.load_map(donor_map)
    pak = read_pak(Path(donor_dir))
    b = next((t for t in m.tags if t.cls == "bipd" and t.path == biped), None)
    if b is None or not b.node["animation graph"]:
        raise ValueError(f"{donor_map}: no biped {biped} with an animation graph")
    antr = b.node["animation graph"].tag
    anims = al.load_antr(pak[antr.index][1])[1]
    seat = next((s for s in antr.node["units"] if (s["label"] or "").lower() == label.lower()), None)
    if seat is None:
        return None
    _clips, enter = ca.seat_clips(seat, ca.usable_index(anims))
    return ca.seat_enter_root(anims, enter)


def open_seats(model, index, label, offset):
    """The seats of type `index` named `label`: DCVH_SEAT_NOT_ENTERABLE cleared and the entry point set (seat_entry). Returns how many."""
    t = model["types"][index]
    n = 0
    for s in model["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]:
        if (s["label"] or "").lower() == label.lower():
            s["flags"] &= ~ev.SEAT_NOT_ENTERABLE
            s["enter_offset"] = tuple(float(x) for x in offset)
            n += 1
    return n


def base_model(cont, host):
    """The arena file with only the host's rows (a rerun finds the imported type from its last run; it is cut off here)."""
    out = dict(cont)
    for key in ("types", "physics", "points", "powered", "suspension", "seats", "spheres", "camera_tracks"):
        out[key] = list(cont[key][:len(host[key])])
    if [t["path"] for t in out["types"]] != [t["path"] for t in host["types"]]:
        raise ValueError("the arena's vehicles file does not start with the host's types (rebuild it with export_vehicles_h2.py)")
    out["materials"] = host["materials"]
    return out


# ---------------------------------------------------------------------------------------------------------------- vehcoll and vehfeat

def read_coll(pak, feat):
    """-> (type rows (first_part, part_count), parts [(to_node rows, blob, extra...)], feature blobs) of a vehcoll.pak / vehfeat.pak pair."""
    magic, version, types, _pad = struct.unpack_from("<4s3I", pak, 0)
    if magic != b"DCVC" or version != 1:
        raise ValueError("vehcoll.pak: not a DCVC version 1 file")
    rows = [struct.unpack_from("<2I", pak, 16 + 8 * i) for i in range(types)]
    fmagic, fversion, nfeat, _fpad = coc.FEAT_HEADER.unpack_from(feat, 0)
    if fmagic != coc.FEAT_MAGIC or fversion != coc.FEAT_VERSION:
        raise ValueError("vehfeat.pak: not a feature file of the current version")
    head = 16 + 8 * types
    fmt = cparts.PART_DOOR
    parts = []
    for i in range(nfeat):
        v = fmt.unpack_from(pak, head + fmt.size * i)
        matrix = (tuple(v[0:4]), tuple(v[4:8]), tuple(v[8:12]))
        blob = pak[v[12]:v[12] + v[13]]
        parts.append((matrix, blob, v[14], v[15], *v[16:22]))
    feats = []
    for i in range(nfeat):
        at, size = struct.unpack_from("<II", feat, coc.FEAT_HEADER.size + 8 * i)
        feats.append(feat[at:at + size])
    return rows, parts, feats


def write_coll(rows, parts, feats):
    head = struct.pack("<4s3I", b"DCVC", 1, len(rows), 0) + b"".join(struct.pack("<2I", *r) for r in rows)
    table, pad, body = cparts.pack_parts(parts, len(head) + len(parts) * cparts.PART_DOOR.size, cparts.PART_DOOR)
    pak = head + table + pad + body
    at = coc.FEAT_HEADER.size + 8 * len(feats)
    ftable, fbody = b"", b""
    for blob in feats:
        ftable += struct.pack("<II", at + len(fbody), len(blob))
        fbody += blob + b"\0" * (-len(blob) % 4)
    feat = coc.FEAT_HEADER.pack(coc.FEAT_MAGIC, coc.FEAT_VERSION, len(feats), 0) + ftable + fbody
    return pak, feat


def append_coll(host_pak, host_feat, donor, donor_type):
    """The host's rows and parts, then the donor's row for the Banshee (its parts copied; b30's Banshee has none, see the sidecar).
    Returns ((vehcoll.pak bytes, vehfeat.pak bytes), parts of the Banshee)."""
    hrows, hparts, hfeats = read_coll(host_pak, host_feat)
    drows, dparts, dfeats = read_coll(donor["vehcoll"], donor["vehfeat"])
    if len(drows) != len(donor["vehicles"]["types"]):
        raise ValueError(f"{DONOR} vehcoll.pak has {len(drows)} rows for {len(donor['vehicles']['types'])} vehicle types")
    first, count = drows[donor_type]
    new_rows = list(hrows) + [(len(hparts), count)]
    new_parts = list(hparts) + dparts[first:first + count]
    new_feats = list(hfeats) + dfeats[first:first + count]
    return write_coll(new_rows, new_parts, new_feats), count


# ---------------------------------------------------------------------------------------------------------------------- weapons

def split_weapons(data):
    """-> (header dict, record blocks by name through the percep block, the tail: the Halo 2 trailer and its sections, bytes)."""
    h = dict(zip(mh.HEADER_NAMES, struct.unpack_from(mh.HEADER, data, 0)))
    if h["magic"] != b"DCWP" or h["version"] != WEAPON_VERSION:
        raise ValueError(f"weapons.bin is not version {WEAPON_VERSION}")
    end = h["h2_off"] or len(data)
    offs = [h[n + "_off"] for n in mh.BLOCKS] + [end]
    if offs[0] != mh.HEADER_SIZE or any(a > b for a, b in zip(offs, offs[1:])):
        raise ValueError("weapons.bin: the blocks are not in order")
    blocks = {n: bytes(data[a:b]) for n, a, b in zip(mh.BLOCKS, offs, offs[1:])}
    return h, blocks, bytes(data[end:])


def rows(block, size):
    return [block[i:i + size] for i in range(0, len(block), size)]


def append_weapons(host_bytes, donor, donor_gun_tag, tags, pieces):
    """The host's weapons.bin with the Banshee's gun appended. donor: load_donor()'s dict (its weapons.bin, models, bitmaps).
    Returns (bytes, report dict)."""
    h, hb, tail = split_weapons(host_bytes)
    dh, db, _dtail = split_weapons(donor["weapons"])
    if dh["h2_off"] != 0 or dh["weapon_count"] != CE_KINDS + dh["vehicle_weapon_count"]:
        raise ValueError("b30 weapons.bin is not a campaign file (no Halo 2 kinds) with vehicle weapons after the eight kinds")
    dws = rows(db["weapon"], WEAPON_SIZE)
    gun = next((i for i, r in enumerate(dws) if mh.Rec(ew.WEAPON, r).get(mh.W_TAG) == donor_gun_tag), None)
    if gun is None or gun < CE_KINDS:
        raise ValueError(f"b30 weapons.bin has no vehicle weapon with tag {donor_gun_tag}")
    gr = mh.Rec(ew.WEAPON, dws[gun])
    first, count = gr.get(mh.W_FIRST), gr.get(mh.W_TRIGGERS)
    dtrig = rows(db["trigger"], TRIGGER_SIZE)[first:first + count]
    dproj_index = [mh.Rec(ew.TRIGGER, t[:TRIGGER_HEAD]).get(mh.T_PROJ_DEF) for t in dtrig]
    if len(set(dproj_index)) != len(dproj_index):
        raise ValueError("two triggers name one projectile")
    dproj = rows(db["projectile"], PROJECTILE_SIZE)
    ddmg_rows = rows(db["damage"], (dh["projdmg_off"] - dh["damage_off"]) // dh["damage_count"])
    dresp = rows(db["response"], RESPONSE_SIZE)
    dspat = rows(db["spatter"], SPATTER_SIZE)
    dsound = [struct.unpack_from("<I", db["sound"], 4 * i)[0] for i in range(len(db["sound"]) // 4)]
    dmount = [r for r in rows(db["mount"], MOUNT_SIZE) if mh.Rec(ew.MOUNT, r).get(1) == gun]
    if len(dmount) != 1:
        raise ValueError("b30 weapons.bin: the Banshee's gun has no mount row")
    dvfire = rows(db["vfire"], AIFIRE_SIZE)[gun - CE_KINDS]

    # host counts: the new records take the next index of each table
    hw0 = h["weapon_count"]
    ht0, hp0 = h["trigger_count"], h["projectile_count"]
    hd_rows = rows(hb["damage"], (h["projdmg_off"] - h["damage_off"]) // h["damage_count"])
    hr_rows = rows(hb["response"], RESPONSE_SIZE)
    hs_rows = rows(hb["spatter"], SPATTER_SIZE)
    if h["vehicle_weapon_count"] + 1 > LIMITS["vehicle_weapons"] or h["mount_count"] + 1 > LIMITS["mounts"] or ht0 + len(dtrig) > LIMITS["triggers"] \
            or hp0 + len(dproj_index) > LIMITS["projectiles"]:
        raise ValueError("the Banshee does not fit the multiplayer weapon tables (src/weapon.c limits)")

    def sound(tag):
        return tags.ident(tag)

    def map_damage(i):
        if i == NO_DAMAGE:
            return NO_DAMAGE
        raw = ddmg_rows[i]
        if raw in hd_rows:
            return hd_rows.index(raw)
        if raw in new_damage:
            return h["damage_count"] + new_damage.index(raw)
        new_damage.append(raw)
        return h["damage_count"] + len(new_damage) - 1

    def map_response(i):
        raw = bytearray(dresp[i])
        for at in (RESPONSE_SOUND_AT, RESPONSE_SOUND_AT + 4, RESPONSE_SOUND_AT + 8):
            struct.pack_into("<I", raw, at, sound(struct.unpack_from("<I", raw, at)[0]))
        raw = bytes(raw)
        pool = hr_rows + new_response
        if raw in pool:
            return pool.index(raw)
        new_response.append(raw)
        return len(pool)

    def map_spatter(i):
        if i == NO_SPATTER:
            return NO_SPATTER
        raw = dspat[i]
        pool = hs_rows + new_spatter
        if raw in pool:
            return pool.index(raw)
        if len(pool) >= LIMITS["spatter"]:
            raise ValueError("more than 128 spatter rows (src/weapon.h WPN_MAX_SPATTER)")
        new_spatter.append(raw)
        return len(pool)

    new_damage, new_response, new_spatter = [], [], []
    trig_out, trig_sound_out, proj_out, projdmg_out, links_out, proj_sound_out = [], [], [], [], [], []
    report = {"gun": {"tag": donor_gun_tag, "index": hw0}, "triggers": [], "projectiles": [], "effects": []}
    proj_new = {p: hp0 + j for j, p in enumerate(dproj_index)}

    # the gun's record
    wr = mh.Rec(ew.WEAPON, dws[gun])
    wr.set(mh.W_TAG, tags.ident(donor_gun_tag))
    wr.set(mh.W_FIRST, ht0)
    if wr.get(mh.W_FP_MODEL) != NONE or wr.get(mh.W_FP_ANIMS) != NONE or wr.get(mh.W_AMMO_EQ) != NONE or wr.get(mh.W_MELEE_DAMAGE) != NONE:
        raise ValueError("the Banshee gun has a first person model, an ammo item or a melee damage: not copied by this step")
    dropped_hud = wr.get(mh.W_HUD)
    wr.set(mh.W_HUD, NONE)
    report["hud_dropped"] = dropped_hud
    for field in (mh.W_PICKUP_SOUND, mh.W_ZOOM_IN_SOUND, mh.W_ZOOM_OUT_SOUND):
        wr.set(field, sound(wr.get(field)))
    for i in range(ew.FP_COUNT):
        wr.set(mh.W_SOUNDS + i, sound(wr.get(mh.W_SOUNDS + i)))
    wr.set(mh.W_READY, tags.ident(wr.get(mh.W_READY)))
    wr.set(mh.W_OVERHEATED, tags.ident(wr.get(mh.W_OVERHEATED)))
    charge = wr.get(64)
    wr.set(64, sound(charge))
    if wr.get(mh.W_MODEL) != NONE:
        wr.set(mh.W_MODEL, import_model(donor, tags, pieces, wr.get(mh.W_MODEL)))
    weapon_out = bytes(wr.buf)

    # triggers and their effects
    for j, t in enumerate(dtrig):
        tr = mh.Rec(ew.TRIGGER, t[:TRIGGER_HEAD])
        tr.set(mh.T_PROJ_DEF, proj_new[dproj_index[j]])
        donor_damage = tr.get(mh.T_DAMAGE)
        tr.set(mh.T_DAMAGE, tags.ident(donor_damage))
        effects = bytearray(t[TRIGGER_HEAD:])
        for e in range(2):
            er = mh.Rec(ew.EFFECT, bytes(effects[e * struct.calcsize(ew.EFFECT):(e + 1) * struct.calcsize(ew.EFFECT)]))
            for i in range(3):
                if er.get(i) != NONE:
                    report["effects"].append(tags.donor[er.get(i)][1])
                er.set(i, tags.ident(er.get(i)))
            for i in range(3, 6):
                er.set(i, sound(er.get(i)))
            er.set(6, tags.ident(er.get(6)))
            effects[e * struct.calcsize(ew.EFFECT):(e + 1) * struct.calcsize(ew.EFFECT)] = er.buf
        trig_out.append(bytes(tr.buf) + bytes(effects))
        trig_sound_out.append(struct.pack("<I", sound(dsound[first + j])))
        report["triggers"].append({"index": ht0 + j, "projectile": dproj_index[j], "damage": tags.donor[donor_damage][1] if donor_damage != NONE else None})

    # projectiles: records, responses, damages, spatter links and the super detonation sound
    for j, p in enumerate(dproj_index):
        pr = mh.Rec(ew.PROJECTILE, dproj[p])
        proj_tag_donor = pr.get(0)
        pr.set(0, tags.ident(proj_tag_donor))
        if pr.get(36) != NONE:
            pr.set(36, import_model(donor, tags, pieces, pr.get(36)))
        if pr.get(37) != NONE:
            report["effects"].append(tags.donor[pr.get(37)][1])
        pr.set(37, tags.ident(pr.get(37)))
        pr.set(38, sound(pr.get(38)))
        pr.set(39, sound(pr.get(39)))
        for i in range(MAT_RESPONSE_COUNT):
            pr.set(PROJECTILE_RESPONSE_AT + i, map_response(pr.get(PROJECTILE_RESPONSE_AT + i)))
        proj_out.append(bytes(pr.buf))
        dpd = db["projdmg"][4 * p:4 * p + 4]
        projdmg_out.append(bytes(map_damage(x) for x in dpd))
        links_out.append(bytes(map_spatter(x) for x in db["spatter_link"][SPATTER_LINK_PER_PROJECTILE * p:SPATTER_LINK_PER_PROJECTILE * (p + 1)]))
        proj_sound_out.append(struct.pack("<I", sound(dsound[dh["trigger_count"] + p])))
        report["projectiles"].append({"index": hp0 + j, "donor_tag": proj_tag_donor, "tag": tags.donor[proj_tag_donor][1]})

    # the vehicle weapon's mount and its fire row
    mr = mh.Rec(ew.MOUNT, dmount[0])
    mr.set(0, tags.new(mr.get(0)))
    mr.set(1, hw0)
    if h["mount_count"] and mh.Rec(ew.MOUNT, rows(hb["mount"], MOUNT_SIZE)[-1]).get(0) >= mr.get(0):
        raise ValueError("the host's mounts are not sorted by vehicle tag (src/weapon.c)")
    vr = mh.Rec(ew.AIFIRE, dvfire)
    if vr.get(1) != NO_BODY:
        raise ValueError("the Banshee's fire row names a body: not copied by this step")
    vr.set(0, tags.ident(vr.get(0)))

    # the sound block: the trigger words after the host's, the super detonation words at the end
    sound_out = hb["sound"][:4 * ht0] + b"".join(trig_sound_out) + hb["sound"][4 * ht0:] + b"".join(proj_sound_out)

    counts = dict(weapon=h["weapon_count"] + 1, trigger=ht0 + len(trig_out), projectile=hp0 + len(proj_out),
                  response=h["response_count"] + len(new_response), damage=h["damage_count"] + len(new_damage),
                  spatter=h["spatter_count"] + len(new_spatter), mount=h["mount_count"] + 1, vehicle_weapon=h["vehicle_weapon_count"] + 1)
    if counts["response"] > LIMITS["responses"] or counts["damage"] > LIMITS["damages"] or counts["spatter"] > LIMITS["spatter"]:
        raise ValueError(f"the Banshee exceeds the tables: {counts}")
    nb = dict(hb)
    nb["weapon"] = hb["weapon"] + weapon_out
    nb["trigger"] = hb["trigger"] + b"".join(trig_out)
    nb["projectile"] = hb["projectile"] + b"".join(proj_out)
    nb["response"] = hb["response"] + b"".join(new_response)
    nb["damage"] = hb["damage"] + b"".join(new_damage)
    nb["projdmg"] = hb["projdmg"] + b"".join(projdmg_out)
    nb["spatter_link"] = hb["spatter_link"] + b"".join(links_out)
    nb["spatter"] = hb["spatter"] + b"".join(new_spatter)
    nb["sound"] = sound_out
    nb["mount"] = hb["mount"] + bytes(mr.buf)
    nb["vfire"] = hb["vfire"] + bytes(vr.buf)
    h2 = dict(h)
    h2.update(weapon_count=counts["weapon"], trigger_count=counts["trigger"], projectile_count=counts["projectile"], response_count=counts["response"],
              damage_count=counts["damage"], spatter_count=counts["spatter"], mount_count=counts["mount"], vehicle_weapon_count=counts["vehicle_weapon"])
    at = mh.HEADER_SIZE
    for name in mh.BLOCKS:
        h2[name + "_off"] = at
        at += len(nb[name])
    h2["h2_off"] = at
    out = struct.pack(mh.HEADER, *[h2[n] for n in mh.HEADER_NAMES]) + b"".join(nb[n] for n in mh.BLOCKS) + tail
    report.update(counts=counts, weapon_index=hw0, mount_weapon=hw0, new_responses=len(new_response), new_damages=len(new_damage), new_spatter=len(new_spatter),
                  bytes=len(out), added_bytes=len(out) - len(host_bytes))
    return out, report


# ---------------------------------------------------------------------------------------------------------------------- checks

def check_weapons(data):
    """A Python mirror of src/weapon.c weapon_defs_load for the blocks this step writes: the header, the block sizes against the counts, every
    index inside its table, the limits, the tail untouched in length."""
    h, b, tail = split_weapons(data)
    limits = {"trigger_count": LIMITS["triggers"], "projectile_count": LIMITS["projectiles"], "response_count": LIMITS["responses"],
              "damage_count": LIMITS["damages"], "spatter_count": LIMITS["spatter"], "mount_count": LIMITS["mounts"], "vehicle_weapon_count": LIMITS["vehicle_weapons"]}
    for k, lim in limits.items():
        if h[k] > lim:
            raise ValueError(f"{k} {h[k]} > {lim}")
    if h["weapon_count"] != WPN_TYPES + h["vehicle_weapon_count"]:
        raise ValueError("weapon_count is not the player kinds plus the vehicle weapons")
    sizes = {"weapon": (WEAPON_SIZE, h["weapon_count"]), "trigger": (TRIGGER_SIZE, h["trigger_count"]), "projectile": (PROJECTILE_SIZE, h["projectile_count"]),
             "response": (RESPONSE_SIZE, h["response_count"]), "spatter": (SPATTER_SIZE, h["spatter_count"]), "mount": (MOUNT_SIZE, h["mount_count"]),
             "vfire": (AIFIRE_SIZE, h["vehicle_weapon_count"]), "sound": (4, h["trigger_count"] + h["projectile_count"]), "projdmg": (4, h["projectile_count"]),
             "spatter_link": (SPATTER_LINK_PER_PROJECTILE, h["projectile_count"]), "percep": (60, h["variant_count"])}
    for name, (size, count) in sizes.items():
        if len(b[name]) != size * count:
            raise ValueError(f"{name} block is {len(b[name])} B, {count} rows of {size} B")
    if len(b["damage"]) != DAMAGE_SIZE * h["damage_count"]:
        raise ValueError(f"damage block {len(b['damage'])} B for {h['damage_count']} rows of {DAMAGE_SIZE} B")
    for i, t in enumerate(rows(b["trigger"], TRIGGER_SIZE)):
        tr = mh.Rec(ew.TRIGGER, t[:TRIGGER_HEAD])
        if tr.get(mh.T_PROJ_DEF) != NO_BODY and tr.get(mh.T_PROJ_DEF) >= h["projectile_count"]:
            raise ValueError(f"trigger {i} names projectile {tr.get(mh.T_PROJ_DEF)} of {h['projectile_count']}")
    for i, r in enumerate(rows(b["weapon"], WEAPON_SIZE)):
        wr = mh.Rec(ew.WEAPON, r)
        if wr.get(mh.W_FIRST) + wr.get(mh.W_TRIGGERS) > h["trigger_count"]:
            raise ValueError(f"weapon {i}: triggers {wr.get(mh.W_FIRST)}+{wr.get(mh.W_TRIGGERS)} past {h['trigger_count']}")
    for i, r in enumerate(rows(b["projdmg"], 4)):
        if any(x != NO_DAMAGE and x >= h["damage_count"] for x in r):
            raise ValueError(f"projdmg {i} names a damage row past {h['damage_count']}")
    for i, r in enumerate(rows(b["mount"], MOUNT_SIZE)):
        mr = mh.Rec(ew.MOUNT, r)
        if not WPN_TYPES <= mr.get(1) < h["weapon_count"]:
            raise ValueError(f"mount {i} names weapon {mr.get(1)}")
    return h


# ---------------------------------------------------------------------------------------------------------------------- the run

def undo_all(host_dir):
    """Removes the rows of the previous run, and of the older one-vehicle steps (LEGACY_SIDECARS, latest first: their rows sit at the end of the
    tagindex in that order). An old sidecar is marked undone, not removed."""
    undo_previous(host_dir, SIDECAR)
    for name in LEGACY_SIDECARS:
        if undo_previous(host_dir, name) is not None:
            (host_dir / name).write_text(json.dumps({"undone": True}), encoding="utf-8")


def undo_previous(host_dir, sidecar=SIDECAR):
    """Removes the rows of the previous run (the sidecar's list): tag rows at the end of the tagindex, the models, bitmaps and anims they wrote."""
    side = host_dir / sidecar
    if not side.is_file():
        return None
    prev = json.loads(side.read_text(encoding="utf-8"))
    if prev.get("undone"):
        return None
    ti_path = host_dir / "tagindex.bin"
    ti = cust.read_tagindex(ti_path.read_bytes())
    added = [(int(t), fourcc(c), n) for t, c, n in prev["tags_added"]]
    if added and all(t < len(ti) and ti[t][0] == c and ti[t][1] == n for t, c, n in added) and len(ti) == max(t for t, _c, _n in added) + 1:
        ti = ti[:min(t for t, _c, _n in added)]
        ti_path.write_bytes(cust.write_tagindex(ti))
    tags = {int(t) for t, _c, _n in added}
    mtags = set(prev.get("models", []))
    btags = set(prev.get("bitmaps", []))
    keys = {int(k) for k in prev.get("anims", [])}
    if (host_dir / "models.pak").is_file():
        (host_dir / "models.pak").write_bytes(cust.write_models([r for r in cust.read_models((host_dir / "models.pak").read_bytes()) if r[0] not in mtags]))
    if (host_dir / "bitmaps.pak").is_file():
        (host_dir / "bitmaps.pak").write_bytes(cust.write_bitmaps([r for r in cust.read_bitmaps((host_dir / "bitmaps.pak").read_bytes()) if r[0] not in btags]))
    if (host_dir / "anims.pak").is_file():
        (host_dir / "anims.pak").write_bytes(cust.write_anims([r for r in cust.read_anims((host_dir / "anims.pak").read_bytes()) if r[0] not in keys]))
    for name, drop in (("models.json", mtags), ("bitmaps.json", btags)):
        p = host_dir / name
        if p.is_file():
            p.write_text(json.dumps([r for r in json.loads(p.read_text(encoding="utf-8")) if r.get("tag") not in drop], indent=1), encoding="utf-8")
    return prev


def host_arenas(host):
    """The ARENAS rows of the hosted Halo 2 arenas of `host` (mp_maps.MP_H2_ALL), in ARENAS order."""
    return {a: v for a, v in ARENAS.items() if mp_maps.MP_H2_ALL.get(a) == host}


def import_vehicle(key, donor, rows, host_bitmaps, host_weapons, host_vehicles, donor_dir):
    """Every shared row of vehicle `key` (VEHICLES), once: its model, graph, type, gun and projectiles get their tag numbers here, appended after
    `rows`. The arenas' own files reuse them (append_vehicle / append_weapons find them in the memo). Returns the vehicle's state."""
    cfg = VEHICLES[key]
    tags = Tags(rows, donor["tagindex"])
    tags.host_bitmaps = host_bitmaps
    pieces = Pieces()
    vtype = next((t for t in donor["vehicles"]["types"] if t["path"] == cfg["type"]), None)
    if vtype is None:
        raise ValueError(f"{cfg['donor']}: no vehicle type {cfg['type']}")
    gun = donor_tag(donor, "weap", cfg["gun"])
    model_new = import_model(donor, tags, pieces, vtype["model_tag"])
    antr_new = tags.new(vtype["antr_tag"])
    anim_keys = import_anims(donor, pieces, vtype["antr_tag"], antr_new, vtype["model_tag"], model_new)
    append_vehicle(host_vehicles, donor["vehicles"], tags, model_new, antr_new, cfg["type"])   # the type's tag rows (vehicle, physics, collision, seat gun)
    _w, wreport = append_weapons(host_weapons, donor, gun, tags, pieces)                       # the gun's, its projectiles' and its mount's
    entry = None
    if cfg["seat_entry"]:
        biped, label = cfg["seat_entry"]
        offset = seat_entry_offset(cfg["donor"], biped, label, donor_dir)
        if offset is None:
            raise ValueError(f"{cfg['donor']}: {biped} has no enter clip for seat {label!r}")
        entry = (label, offset, biped)
    return {"key": key, "cfg": cfg, "donor": donor, "tags": tags, "pieces": pieces, "model": model_new, "antr": antr_new, "anims": anim_keys,
            "gun": gun, "donor_type": donor["vehicles"]["types"].index(vtype), "entry": entry, "weapons": wreport,
            "model_donor": vtype["model_tag"]}


def run(host_dir, assets):
    """Every imported vehicle the host's arenas name, once into the shared files, then each arena's own files. An arena whose vehicles_<arena>.bin
    is not built (a Map Pack map the builder has not got) is skipped. Returns the sidecar dict."""
    host_dir, assets = Path(host_dir), Path(assets)
    undo_all(host_dir)
    arenas = {a: v for a, v in host_arenas(host_dir.name).items() if (host_dir / f"vehicles_{a}.bin").is_file()}
    for a, vs in arenas.items():
        if list(vs) != [k for k in VEHICLES if k in vs]:
            raise ValueError(f"ARENAS {a}: list the vehicles in VEHICLES order (the mounts stay sorted by vehicle tag)")
    needed = [k for k in VEHICLES if any(k in vs for vs in arenas.values())]
    host_vehicles = ev.unpack((host_dir / "vehicles.bin").read_bytes())
    host_weapons = (host_dir / "weapons.bin").read_bytes()
    host_pak, host_feat = (host_dir / "vehcoll.pak").read_bytes(), (host_dir / "vehfeat.pak").read_bytes()
    rows = cust.read_tagindex((host_dir / "tagindex.bin").read_bytes())
    bitmap_rows = cust.read_bitmaps((host_dir / "bitmaps.pak").read_bytes())
    donors, state = {}, {}
    for k in needed:
        d = VEHICLES[k]["donor"]
        if d not in donors:
            donors[d] = load_donor(assets / d)
        s = import_vehicle(k, donors[d], rows, bitmap_rows_by_tag(bitmap_rows + [p for v in state.values() for p in v["pieces"].bitmaps]),
                           host_weapons, host_vehicles, assets / d)
        rows = list(s["tags"].rows)
        state[k] = s

    report = {}
    for a, vs in arenas.items():
        model = base_model(ev.unpack((host_dir / f"vehicles_{a}.bin").read_bytes()), host_vehicles)
        pak, feat, weapons = host_pak, host_feat, host_weapons
        types, seats = [], []
        for j, k in enumerate(vs):
            s = state[k]
            before = len(s["tags"].added)
            model, index = append_vehicle(model, s["donor"]["vehicles"], s["tags"], s["model"], s["antr"], s["cfg"]["type"])
            if index != len(host_vehicles["types"]) + j:
                raise ValueError(f"{a}: the {s['cfg']['name']} type is {index}, export_vehicles_h2 placed it at {len(host_vehicles['types']) + j}")
            if s["entry"]:
                label, offset, biped = s["entry"]
                if open_seats(model, index, label, offset) != 1:
                    raise ValueError(f"the {s['cfg']['name']} has no seat {label!r}")
                seats.append({"type": index, "seat": label, "entry_from": biped, "enter_offset": list(offset)})
            (pak, feat), _parts = append_coll(pak, feat, s["donor"], s["donor_type"])
            weapons, _wr = append_weapons(weapons, s["donor"], s["gun"], s["tags"], s["pieces"])
            if len(s["tags"].added) != before:
                raise ValueError(f"{a}: the {s['cfg']['name']} took new tag rows after its import")
            types.append({"vehicle": k, "type": index, "placements": sum(1 for p in model["placements"] if p["type"] == index)})
        h = check_weapons(weapons)
        blob = ev.pack(model)
        if ev.pack(ev.unpack(blob)) != blob:
            raise ValueError(f"vehicles_{a}.bin does not read back to the same bytes")
        (host_dir / f"vehicles_{a}.bin").write_bytes(blob)
        (host_dir / f"vehcoll_{a}.pak").write_bytes(pak)
        (host_dir / f"vehfeat_{a}.pak").write_bytes(feat)
        (host_dir / f"weapons_{a}.bin").write_bytes(weapons)
        report[a] = {"types": types, "seats_opened": seats, "vehicles_bytes": len(blob), "vehcoll_bytes": len(pak), "vehfeat_bytes": len(feat),
                     "weapons_bytes": len(weapons), "weapons_added_bytes": len(weapons) - len(host_weapons),
                     "counts": {n: h[n] for n in ("weapon_count", "trigger_count", "projectile_count", "response_count", "damage_count", "spatter_count",
                                                  "mount_count", "vehicle_weapon_count")}}

    # the shared files: the host's rows, then every imported vehicle's rows, in import order
    pieces = [state[k]["pieces"] for k in needed]
    mkeys = {r[0] for p in pieces for r in p.models}
    bkeys = {r[0] for p in pieces for r in p.bitmaps}
    keys = {k for p in pieces for k, _b in p.anims}
    models = [r for r in cust.read_models((host_dir / "models.pak").read_bytes()) if r[0] not in mkeys] + [r for p in pieces for r in p.models]
    bitmaps = [r for r in bitmap_rows if r[0] not in bkeys] + [r for p in pieces for r in p.bitmaps]
    anims = [r for r in cust.read_anims((host_dir / "anims.pak").read_bytes()) if r[0] not in keys] + [r for p in pieces for r in p.anims]
    (host_dir / "models.pak").write_bytes(cust.write_models(models))
    (host_dir / "bitmaps.pak").write_bytes(cust.write_bitmaps(bitmaps))
    (host_dir / "anims.pak").write_bytes(cust.write_anims(anims))
    (host_dir / "tagindex.bin").write_bytes(cust.write_tagindex(rows))
    mj = [r for r in json.loads((host_dir / "models.json").read_text(encoding="utf-8")) if r.get("tag") not in mkeys]
    bj = [r for r in json.loads((host_dir / "bitmaps.json").read_text(encoding="utf-8")) if r.get("tag") not in bkeys]
    (host_dir / "models.json").write_text(json.dumps(mj + [r for p in pieces for r in p.model_json], indent=1), encoding="utf-8")
    (host_dir / "bitmaps.json").write_text(json.dumps(bj + [r for p in pieces for r in p.bitmap_json], indent=1), encoding="utf-8")

    vehicles = {}
    for k in needed:
        s = state[k]
        bitmap_bytes = {}
        for r in s["pieces"].bitmaps:
            bitmap_bytes[r[0]] = bitmap_bytes.get(r[0], 0) + len(r[8])
        reused_bytes = {}
        for cls, name in s["tags"].reused:
            if cls == "bitm":
                tag = s["tags"].where[(fourcc("bitm"), name)]
                reused_bytes[name] = sum(len(r[8]) for r in s["tags"].host_bitmaps.get(tag, []))
        mjson = s["donor"]["models_json"].get(s["model_donor"]) or {}
        vehicles[k] = {"donor": s["cfg"]["donor"], "model": {"tag": s["model"], "dcmd_bytes": len(dict(s["pieces"].models)[s["model"]]),
                                                             "vertices": mjson.get("vertices"), "triangles": mjson.get("triangles"),
                                                             "bitmap_bytes": bitmap_bytes, "bitmap_reused_bytes": reused_bytes},
                       "weapons": s["weapons"], "snd_appended": [n for _t, c, n in s["tags"].added if c == fourcc("snd!")],
                       "tags_reused_effect_or_sound": sorted({f"{c} {n}" for c, n in s["tags"].reused})}
    side = {
        "host": host_dir.name, "arenas": report, "vehicles": vehicles,
        "tags_added": [[t, cls_name(c), n] for k in needed for t, c, n in state[k]["tags"].added],
        "models": [r[0] for p in pieces for r in p.models], "bitmaps": sorted(bkeys), "anims": [a for k in needed for a in state[k]["anims"]],
        "rows": {"tagindex": len(rows), "models": len(models), "bitmaps": len(bitmaps), "anims": len(anims)},
    }
    (host_dir / SIDECAR).write_text(json.dumps(side, indent=1), encoding="utf-8")
    return side


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--map", default=HOST)
    ap.add_argument("--assets", default=None, help="folder holding the map folders (default: this project's assets_build)")
    a = ap.parse_args(argv)
    base = Path(a.assets) if a.assets else ROOT / "assets_build"
    if not base.is_absolute():
        base = ROOT / base
    side = run(base / a.map, base)
    for arena, r in side["arenas"].items():
        print(f"mp_banshee: {arena} in {a.map}: " + ", ".join(f"{t['vehicle']} type {t['type']} x{t['placements']}" for t in r["types"])
              + f"; weapons_{arena}.bin {r['weapons_bytes']} B, damage effects {r['counts']['damage_count']} of {LIMITS['damages']}")
    if not side["arenas"]:
        print(f"mp_banshee: {a.map}: no arena with imported vehicles is built")
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
