#!/usr/bin/env python3
"""Export a PRIVATE native-to-DCE content sidecar, never upload it or source maps.

Pinned native contract: OpenCE 899219cc, native source tags retain salted IDs.
Reads local files only; sends no ready/loaded/synced message. All DCTI classes
and paths must equal the source map, and every converted damage definition and
projectile damage relationship must match the actual source, not just JSON.
The resulting hashes identify LOCAL bytes; v41 and v42 do not attest the peer's map.
Do not run on the frame thread. No assets are baked or modified.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
REVISION = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
HEADER = struct.Struct("<4sHH6I32s32s32s")
TAG = struct.Struct("<II4s")
DAMAGE = struct.Struct("<II")
PROJECTILE = struct.Struct("<6I")
NONE = 0xffffffff
MAX_TAGS, MAX_DAMAGES, MAX_PROJECTILES = 65535, 48, 32


PORT_APPENDED_TAGS = frozenset({("snd!", "sound\\sfx\\ui\\grunt_birthday_party")})   # tools/assets/fanfare_audio.py NAME


VEHICLE_IMPORTS = "vehicle_imports.json"   # the host's mp_banshee.py sidecar (bake folder)


def vehicle_import_rows(map_name):
    """The tag rows a host's vehicle-imports step appended for its Halo 2 arenas (mp_banshee.py)."""
    if not map_name:
        return frozenset()
    path = ROOT / "assets_build" / map_name / VEHICLE_IMPORTS
    if not path.is_file():
        return frozenset()
    added = json.loads(path.read_text(encoding="utf-8"))["tags_added"]
    return frozenset((cls, name) for _tag, cls, name in added)


TURRET_KEY = "h_turret_ap"   # tools/assets/mp_h2_weapons.py TURRET_KEY
TURRET_HULL_COLUMN = 5       # mp_h2_weapons.MAT_TURRET_HULL: metal hollow, used by the turret alone
DAMAGE_MODIFIERS = 8         # byte offset of a damage record's 33 material modifiers (f32 each)


def turret_hull_bytes(map_name):
    """The bytes of a damage record the port rewrites on a host that carries the Halo 2 turret
    (mp_h2_weapons.ce_hull_column): its hull column. Empty on any other map."""
    if not map_name:
        return range(0)
    path = ROOT / "assets_build" / map_name / VEHICLE_IMPORTS
    if not path.is_file():
        return range(0)
    if TURRET_KEY not in json.loads(path.read_text(encoding="utf-8")).get("vehicles", []):
        return range(0)
    start = DAMAGE_MODIFIERS + 4 * TURRET_HULL_COLUMN
    return range(start, start + 4)


def without(record, columns):
    """`record` with the bytes at `columns` zeroed, for a compare that skips them"""
    out = bytearray(record)
    for k in columns:
        out[k] = 0
    return bytes(out)


def port_appended_tags(map_name=None):
    """Every row the port may append past the retail rows: the fanfare, the `weap` row of each
    Halo 2 gun (mp_h2_assets.ensure_weapon_tag, on a host of a Halo 2 arena) and the host's
    imported vehicle rows. The sidecar's own records still name retail tags only (export checks
    each against the source map), so nothing of Halo 2 reaches a crossplay peer."""
    sys.path.insert(0, str(ROOT / "tools/assets"))
    import mp_h2_assets
    import mp_h2_guns
    guns = {("weap", mp_h2_assets.weapon_path(g)) for g in mp_h2_guns.GUNS}
    return PORT_APPENDED_TAGS | guns | vehicle_import_rows(map_name)


def tagindex_rows(data):
    if len(data) < 8 or data[:4] != b"DCTI":
        raise ValueError("bad DCTI header")
    count, = struct.unpack_from("<I", data, 4)
    base = 8 + count * 12
    if not 0 < count <= MAX_TAGS or base > len(data):
        raise ValueError("bad DCTI count")
    rows = []
    for i in range(count):
        cls, off, flags = struct.unpack_from("<4sII", data, 8 + i * 12)
        if off < base or off >= len(data) or flags & ~1:
            raise ValueError("bad DCTI row")
        end = data.find(b"\0", off)
        if end < 0:
            raise ValueError("unterminated DCTI path")
        rows.append((cls[::-1].decode("latin1"), data[off:end].decode("latin1")))
    return rows


def encode(tags, damage_ids, projectiles, hashes):
    """Pure format writer; callers must establish provenance before using it."""
    if not 0 < len(tags) <= MAX_TAGS or len(damage_ids) > MAX_DAMAGES or len(projectiles) > MAX_PROJECTILES:
        raise ValueError("content exceeds fixed runtime bounds")
    if len(hashes) != 3 or any(len(h) != 32 for h in hashes):
        raise ValueError("three SHA256 digests required")
    body = bytearray()
    by_id = {}
    for i, (native_id, dce_index, cls) in enumerate(tags):
        if native_id == NONE or native_id & 0xffff != i or dce_index != i or len(cls) != 4 or any(c < 32 or c > 126 for c in cls):
            raise ValueError("tag index/class mismatch")
        by_id[native_id] = cls
        body += TAG.pack(native_id, i, cls)
    if len(set(damage_ids)) != len(damage_ids):
        raise ValueError("duplicate damage identity")
    if len({row[0] for row in projectiles}) != len(projectiles):
        raise ValueError("duplicate projectile identity")
    for i, native_id in enumerate(damage_ids):
        if by_id.get(native_id) != b"jpt!":
            raise ValueError("damage definition is not a native jpt! tag")
        body += DAMAGE.pack(native_id, i)
    for i, (native_id, ids) in enumerate(projectiles):
        if by_id.get(native_id) != b"proj" or len(ids) != 4 or any(j != NONE and j not in damage_ids for j in ids):
            raise ValueError("invalid projectile damage relationship")
        body += PROJECTILE.pack(native_id, *ids, i)
    return HEADER.pack(b"OCCT", 1, HEADER.size, len(tags), len(damage_ids), len(projectiles),
                       zlib.crc32(body), HEADER.size + len(body), 0, *hashes) + body


def decode(data):
    """Strict host reader, also used to validate export before writing."""
    if len(data) < HEADER.size:
        raise ValueError("truncated content header")
    magic, version, size, nt, nd, np, crc, total, reserved, *hashes = HEADER.unpack_from(data)
    if (magic, version, size, reserved) != (b"OCCT", 1, HEADER.size, 0) or total != len(data):
        raise ValueError("bad content header")
    if not 0 < nt <= MAX_TAGS or nd > MAX_DAMAGES or np > MAX_PROJECTILES:
        raise ValueError("bad content counts")
    if size + nt * TAG.size + nd * DAMAGE.size + np * PROJECTILE.size != total:
        raise ValueError("bad content size")
    if zlib.crc32(data[size:]) != crc:
        raise ValueError("content CRC mismatch")
    tags = [TAG.unpack_from(data, size + i * TAG.size) for i in range(nt)]
    off = size + nt * TAG.size
    damage = []
    for i in range(nd):
        native, record = DAMAGE.unpack_from(data, off + i * DAMAGE.size)
        if record != i:
            raise ValueError("bad damage record")
        damage.append(native)
    off += nd * DAMAGE.size
    projectiles = []
    for i in range(np):
        native, *rest = PROJECTILE.unpack_from(data, off + i * PROJECTILE.size)
        if rest.pop() != i:
            raise ValueError("bad projectile record")
        projectiles.append((native, rest))
    if encode(tags, damage, projectiles, hashes) != data:
        raise ValueError("noncanonical sidecar")
    return dict(tags=tags, damage=damage, projectiles=projectiles,
                hashes=[h.hex() for h in hashes], bytes=total, crc=crc)


def export(source, tagindex, weapons, info, definitions=None, map_name=None):
    # Import converter schemas lazily: format/unit tests need no private data.
    sys.path.insert(0, str(ROOT / "tools/assets"))
    import halotags as ht
    import export_weapons as ew
    if definitions is not None:
        ht.DEFS = Path(definitions)
        ht.SCHEMA = None
    m = ht.HaloMap(source)
    expected = [(t.cls, t.path) for t in m.tags]
    rows = tagindex_rows(tagindex)
    # Rows the port appends past the retail count (the skull fanfare sound, the Halo 2 guns' `weap` rows: port_appended_tags) have no source tag; the retail prefix must
    # still match row for row, so every native id / index in the sidecar keeps its DCTI position. The runtime checks the DCTI bytes by hash, not by count.
    appended = port_appended_tags(map_name) if len(rows) > len(expected) else PORT_APPENDED_TAGS
    if rows[:len(expected)] != expected or any(r not in appended for r in rows[len(expected):]):
        raise ValueError("complete source/DCTI class/path mapping differs")
    # v18, v19 and v20 add shock, card and detonation effect tag rows to the sounds block, not read here;
    # v15..v17 (#424) change the percep
    # record, a response record's pad bytes and a trigger byte; the blocks read below (header
    # offsets 36..68, projectile 200 B, damage 164 B, link 4 B) are as in v14
    version = struct.unpack_from("<H", weapons, 4)[0] if len(weapons) >= 6 else 0
    if len(weapons) < 164 or weapons[:4] != b"DCWP" or not 14 <= version <= 20:
        raise ValueError("requires verified weapons.bin v14..v20")
    count, = struct.unpack_from("<H", weapons, 36)
    projoff, = struct.unpack_from("<I", weapons, 40)
    dmgoff, linkoff = struct.unpack_from("<II", weapons, 56)
    ndamage, = struct.unpack_from("<H", weapons, 68)
    h2_off, = struct.unpack_from("<I", weapons, 160)
    if h2_off:   # a host of a Halo 2 arena: the Halo 2 guns' projectile and damage records follow the retail ones (tools/assets/mp_h2_weapons.py); the sidecar covers the retail prefix only
        if len(info.get("damage", [])) > ndamage or len(info.get("projectiles", [])) > count:
            raise ValueError("JSON/binary count mismatch")
        count, ndamage = len(info.get("projectiles", [])), len(info.get("damage", []))
    if count > MAX_PROJECTILES or ndamage > MAX_DAMAGES:
        raise ValueError("weapon tables exceed runtime bounds")
    if len(info.get("damage", [])) != ndamage or len(info.get("projectiles", [])) != count:
        raise ValueError("JSON/binary count mismatch")
    for offset, n, stride in ((projoff, count, 200), (dmgoff, ndamage, 164), (linkoff, count, 4)):
        if offset < 164 or offset + n * stride > len(weapons):
            raise ValueError("truncated weapon table")

    def tag(row, cls):
        index = row.get("tag")
        if not isinstance(index, int) or not 0 <= index < len(m.tags):
            raise ValueError("bad JSON tag index")
        t = m.tags[index]
        if t.cls != cls or t.path != row.get("path"):
            raise ValueError("JSON/source class/path mismatch")
        return t

    hull = turret_hull_bytes(map_name)
    damage_ids = []
    for i, row in enumerate(info["damage"]):
        t = tag(row, "jpt!")
        # Independently regenerate this single definition from SOURCE fields;
        # no map bake, collision mesh or aggregate converter run is performed.
        d = ew.Damages()
        d.add(ht.Dep(t.cls, t.path, t.id, t))
        got = weapons[dmgoff + i * 164:dmgoff + (i + 1) * 164]
        if without(d.records[0], hull) != without(got, hull):
            raise ValueError("source/converted damage definition mismatch")
        damage_ids.append(t.id)
    if len(set(damage_ids)) != len(damage_ids):
        raise ValueError("duplicate converted damage identity")
    claimed_damage = set()

    def check_binding(slot, dep):
        expected_id = dep.tag.id if dep else NONE
        if slot != 255 and not 0 <= slot < ndamage:
            raise ValueError("invalid converted damage slot")
        actual_id = damage_ids[slot] if slot != 255 else NONE
        if actual_id != expected_id:
            raise ValueError("source/converted damage binding mismatch")
        if slot != 255:
            claimed_damage.add(slot)

    projectiles = []
    for i, row in enumerate(info["projectiles"]):
        t = tag(row, "proj")
        if struct.unpack_from("<I", weapons, projoff + i * 200)[0] != t.index:
            raise ValueError("source/converted projectile identity mismatch")
        slots = list(weapons[linkoff + i * 4:linkoff + (i + 1) * 4])
        if slots != row.get("damage_effects") or any(k != 255 and k >= ndamage for k in slots):
            raise ValueError("JSON/binary projectile relationship mismatch")
        p = t.node
        deps = (p["impact damage"], p["attached detonation damage"],
                ew.effect_damage(p["effect"]), ew.effect_damage(p["super detonation"]))
        native_ids = [d.tag.id if d else NONE for d in deps]
        if native_ids != [damage_ids[k] if k != 255 else NONE for k in slots]:
            raise ValueError("source/converted projectile damage relationship mismatch")
        for slot, dep in zip(slots, deps):
            check_binding(slot, dep)
        projectiles.append((t.id, native_ids))
    # A definition's bytes alone do not prove its identity: two jpt! tags may
    # have identical fields. Prove ALL remaining slots through actual source
    # dependencies and binary consumers, including melee and vehicle collision.
    weaponoff, = struct.unpack_from("<I", weapons, 16)
    meleeoff, = struct.unpack_from("<I", weapons, 76)
    if weaponoff < 164 or weaponoff + len(ew.ORDER) * 208 > len(weapons) or meleeoff < 164 or meleeoff + len(ew.ORDER) * 40 > len(weapons):
        raise ValueError("truncated weapon/melee table")
    for i, path in enumerate(ew.ORDER):
        weapon_id, = struct.unpack_from("<I", weapons, weaponoff + i * 208)
        slots = weapons[meleeoff + i * 40 + 32:meleeoff + i * 40 + 34]
        try:
            t = m.tag("weap", path)
        except KeyError:
            if weapon_id != NONE or slots != b"\xff\xff":
                raise ValueError("missing weapon has converted melee")
            continue
        if weapon_id != t.index:
            raise ValueError("source/converted weapon order mismatch")
        for slot, field in zip(slots, ("player melee damage", "player melee response")):
            check_binding(slot, t.node[field])
    vehicle_collision, = struct.unpack_from("<H", weapons, 96)
    falling = m.find("matg")[0].node["falling damage"]
    # This header uses 0xffff for absence, rather than the byte slot's 0xff.
    check_binding(255 if vehicle_collision == 65535 else vehicle_collision,
                  falling[0]["vehicle collision damage"] if len(falling) else None)
    if claimed_damage != set(range(ndamage)):
        raise ValueError("unproved converted damage identity")
    result = encode([(t.id, t.index, t.cls.encode("latin1")) for t in m.tags], damage_ids, projectiles,
                    [hashlib.sha256(b).digest() for b in (source, tagindex, weapons)])
    decode(result)
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source-map", required=True, type=Path)
    p.add_argument("--tagindex", required=True, type=Path)
    p.add_argument("--weapons", required=True, type=Path)
    p.add_argument("--weapons-json", required=True, type=Path)
    p.add_argument("--definitions", type=Path)
    p.add_argument("--output", required=True, type=Path)
    a = p.parse_args()
    # Exclusive creation: never overwrite private evidence or an existing file.
    if a.output.exists():
        p.error("output exists; choose a new private evidence path")
    data = export(a.source_map.read_bytes(), a.tagindex.read_bytes(), a.weapons.read_bytes(),
                  json.loads(a.weapons_json.read_text()), a.definitions)
    with a.output.open("xb") as f:
        f.write(data)
    v = decode(data)
    print(json.dumps(dict(native_revision=REVISION, tags=len(v["tags"]), damage=len(v["damage"]),
                          projectiles=len(v["projectiles"]), bytes=len(data),
                          sha256=hashlib.sha256(data).hexdigest(), local_hashes=v["hashes"],
                          evidence="Local content mapping only; not peer attestation or runtime acceptance.")))


if __name__ == "__main__":
    main()
