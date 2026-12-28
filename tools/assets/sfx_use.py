#!/usr/bin/env python3
"""sfx/sfxuse.bin: the sounds a map's level load does NOT have to keep resident because the map cannot ask for them.

  python tools/assets/sfx_use.py --map c40 [--report]      write assets_build/<map>/sfx/sfxuse.bin and sfxuse.json (PC only)
  python tools/assets/sfx_use.py --all --report            the table for every built map, nothing written with --dry

Why (2026-10-27, campaign only): src/level.c preloads every material response permutation of every projectile
(a9ebca0) and every material's melee hit sound on EVERY map; the AICA (1728 KB) ran out, so the late blocks (footsteps) failed.
This file lists, per map, the response and the melee hit sounds that no (projectile, material) pair of that map can request.

DCSU (little endian), read by src/sfx_use.c:
  header   'DCSU' | version=1 | response_skip_count | melee_skip_count            4 x u32
  tags     response_skip_count x u32 (sound tag indices, sorted), then melee_skip_count x u32
Version 2 appends u32 kind_skip: bit k set = the player weapon kind k (export_weapons.ORDER: pistol, assault rifle, plasma pistol, plasma rifle, sniper,
shotgun, rocket launcher, needler) cannot reach the player on this map (weapon_kinds_reachable: no starting profile, no weapon palette entry, no actor
variant's weapon (units drop what they carry), no starting / netgame item collection); src/level.c then preloads none of its fire / empty / first person /
melee / zoom / charge sounds (the lead's ruling 2026-10-31, R7: a50's pistol, 37 KB). Scripts give weapons only through those (object_create of a named
scenario weapon = the palette; player_add_equipment / unit_add_equipment = a starting profile).
A tag in the response list is never requested by gameplay.c as a projectile material response (default / potential / detonation) on this map;
a tag in the melee list is never requested as a melee hit sound (level.c unit_melee_sound) on this map. The lists are separate: a sound that is
a response sound on every map and a melee sound on none appears in the melee list only. The runtime skips a sound ONLY in the loop of its own
family; every other family (fire, reload, projectile detonation, grenade, HUD, dialogue, footsteps ...) loads as before. No file = skip nothing.

Which materials a map can produce (src/gameplay.c find_hit; Halo: DCE port, OpenCE items/projectiles.c projectile_collision :1501 is the model):
  world     the material of every collision plane and every two-sided sheet of the map's collision BSPs (bsp/<bsp>.dcc, the table collision.c
            reads for coll_trace_t.material); a world hit reads hit_surface() = that material for the impact sound, and STONE (GP_MAT_STONE)
            for the response row (hit->material), so STONE is always in
  units     actor_material(): grunt, hunter armor, elite (+ shield), jackal (+ shield), flood combat form / carrier, monitor, sentinel, human
            skin; the player's cyborg armor / shield. All kept on every map (small sounds: they are flesh and shield hits), no census
  vehicles  the hull_material of vehicles.json's types (a vehicle hit reads vi.material, else STONE)
  water     WATER only when the map has water media (water.json lists a BSP): HIT_MEDIA
Every projectile of weapons.bin is kept (weapons.bin is already built from the map's own weapon palette and actors; an absent weapon is a
zeroed record). A material past the 33 rows has no row (response_for -> none). Conservative by design: a sound is skipped only when NO kept
(projectile, material) row names it. The detonation sound is kept for the world materials too (OpenCE projectiles.c:1468 reads the struck
surface's material; the port reads STONE today, and a later fidelity fix must not meet a skipped sound)."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAGIC, VERSION = b"DCSU", 2   # 2: + u32 weapon kind skip mask after the lists (bit k = WPN_* kind k, export_weapons.ORDER)
NONE = 0xFFFFFFFF
RESPONSES = 33
PROJECTILE = "<2I8f2f3f2f3fI3f6fI5f4I" + "HBB" + "33B3x"
RESPONSE = "<5B3x10f3I"
MELEE_SIZE = 40
GRENADE = "<2I2BH4f3I5fI2H2I"   # export_weapons.py GRENADE
GRENADE_SIZE = 76
MELEE_KINDS = 8          # WPN_TYPES: the melee block holds one record per player weapon kind, then the 33-material hit sound table
STONE, WATER = 2, 28
# src/gameplay.c actor_material() + the cyborg (find_hit): grunt 11, hunter armor 12, elite 14, jackal 15, jackal shield 16, flood 19,
# carrier 20, cyborg armor 21 / shield 22, human skin 24, sentinel 25, monitor 26, elite shield 30. The unit kinds a map has (actor_kinds.py
# unit_kind of every unit in weapons.json `bodies` and in campaign/runtime_audit.json `spawns`) give the actors' materials; the cyborg is always there.
CYBORG_MATERIALS = frozenset({21, 22})
KIND_MATERIALS = {   # actor_kinds.py GP_* kind -> the material(s) actor_material() can return for it (a shield-bearing kind: both)
    "GRUNT": {11}, "JACKAL": {15, 16}, "ELITE": {14, 30}, "HUNTER": {12}, "CARRIER": {20}, "MONITOR": {26},
    "CREW": {24}, "MARINE": {24}, "FLOODCOMBAT": {19, 24}, "INFECTION": {19, 24}, "SENTINEL_K": {25, 24},   # the default branch: by faction, human skin as the fall-back
}
ALL_UNITS = frozenset().union(*KIND_MATERIALS.values())


def read_weapons(path, exact_tail=False):
    """(projectile response_index rows, responses [(default, potential, detonation)], melee hit sounds[33]) of a weapons.bin."""
    data = Path(path).read_bytes()
    if data[:4] != b"DCWP":
        raise ValueError(f"{path}: not a weapons.bin")
    version, wc, tc, gc, vc, ic = struct.unpack_from("<6H", data, 4)
    offs = struct.unpack_from("<5I", data, 16)
    pc, rc = struct.unpack_from("<2H", data, 36)
    p_off, r_off = struct.unpack_from("<2I", data, 40)
    melee_off = struct.unpack_from("<I", data, 76)[0]
    psize, rsize = struct.calcsize(PROJECTILE), struct.calcsize(RESPONSE)
    projectiles = []
    for i in range(pc):
        row = struct.unpack_from(PROJECTILE, data, p_off + i * psize)
        projectiles.append(list(row[-33:] if exact_tail else row[-36:-3]))   # PC maps: 3x pad yields 0 items; vanilla keeps legacy slice
    responses = [struct.unpack_from(RESPONSE, data, r_off + i * rsize)[-3:] for i in range(rc)]
    player_kinds = wc - struct.unpack_from("<H", data, 80)[0]   # a multiplayer file's melee block has a record per Halo 2 kind too (mp_h2_weapons.py), before the material table
    melee = list(struct.unpack_from("<33I", data, melee_off + player_kinds * MELEE_SIZE)) if melee_off else [NONE] * RESPONSES
    return projectiles, responses, melee


def pinned_sounds(path, skip_kinds=0):
    """(projectile detonation / started + melee swing / damage sounds, grenade explosion / throw / pickup sounds) of a weapons.bin: src/level.c pins them at a level load
    (PRELOAD_ONCE, weapon_melee; a kind of skip_kinds not), weapons.json does not carry them. A kind with fp_ticks 0 counts too: at most a few KB over."""
    data = Path(path).read_bytes()
    if data[:4] != b"DCWP":
        raise ValueError(f"{path}: not a weapons.bin")
    grenades = struct.unpack_from("<6H", data, 4)[3]
    grenade_off = struct.unpack_from("<5I", data, 16)[2]
    pc = struct.unpack_from("<H", data, 36)[0]
    p_off = struct.unpack_from("<I", data, 40)[0]
    melee_off = struct.unpack_from("<I", data, 76)[0]
    psize = struct.calcsize(PROJECTILE)
    full = set()
    for i in range(pc):
        full.update(struct.unpack_from(PROJECTILE, data, p_off + i * psize)[38:40])   # detonation_sound, started_sound
    if melee_off:
        for k in range(MELEE_KINDS):
            if not skip_kinds >> k & 1:
                full.update(struct.unpack_from("<2I", data, melee_off + k * MELEE_SIZE))   # damage_sound, anim_sound
    once = set()
    for i in range(grenades):
        row = struct.unpack_from(GRENADE, data, grenade_off + i * GRENADE_SIZE)
        once.update((row[17], row[20], row[21]))   # explosion_sound, throw_sound, pickup_sound
    return full - {NONE}, once - {NONE}


def collision_materials(dcc):
    """The set of material types (0..31) a DCCB v4 file can report: its plane table and its two-sided sheets (convert_collision.py convert_bsp)."""
    data = Path(dcc).read_bytes()
    if data[:4] != b"DCCB":
        raise ValueError(f"{dcc}: not a DCCB")
    version, nn, pn = struct.unpack_from("<III", data, 4)
    if version < 4:
        return set()
    at = 16 + nn * 12
    at += -(nn * 12) % 16
    planes_end = at + pn * 16
    sheets = struct.unpack_from("<I", data, planes_end)[0]
    at = planes_end + 16
    found = {data[at + k * 80 + 76] for k in range(sheets) if data[at + k * 80 + 76 + 1:at + k * 80 + 80] == b"\0\0\0"}
    at += sheets * 80
    found |= set(data[at:at + pn])
    return {m for m in found if m < 32}


def map_materials(base):
    """(world material set, vehicle hull material set, water bool) for assets_build/<map>."""
    world = set()
    for dcc in sorted((base / "bsp").glob("*.dcc")):
        world |= collision_materials(dcc)
    hulls = set()
    vj = base / "vehicles.json"
    if vj.exists():
        for t in json.loads(vj.read_text(encoding="utf-8")).get("model", {}).get("types", []):
            m = t.get("hull_material")
            if isinstance(m, int) and m < RESPONSES:
                hulls.add(m)
    water = False
    wj = base / "water.json"
    if wj.exists():
        water = bool(json.loads(wj.read_text(encoding="utf-8")).get("bsps"))
    return world, hulls, water


MATERIAL_NAMES = ("dirt", "sand", "stone", "snow", "wood", "metal hollow", "metal thin", "metal thick", "rubber", "glass", "force field",
                  "grunt", "hunter armor", "hunter skin", "elite", "jackal", "jackal energy shield", "engineer skin", "engineer force field",
                  "flood combat form", "flood carrier form", "cyborg armor", "cyborg energy shield", "human armor", "human skin", "sentinel",
                  "monitor", "plastic", "water", "leaves", "elite energy shield", "ice", "hunter shield")


def unit_paths(base):
    """Every unit tag path the map can put in the field: weapons.json `bodies` (one per distinct unit of the actor variants) and the compiled
    campaign's spawn rows (campaign/runtime_audit.json), the second as a cross-check of the first."""
    paths = set()
    wjson = base / "weapons.json"
    if wjson.exists():
        paths |= {b["unit_path"] for b in json.loads(wjson.read_text(encoding="utf-8")).get("bodies", []) if b.get("unit_path")}
    audit = base / "campaign" / "runtime_audit.json"
    if audit.exists():
        paths |= {s["unit"] for s in json.loads(audit.read_text(encoding="utf-8")).get("spawns", []) if s.get("unit")}
    return paths


def unit_materials(base):
    """(materials the map's actors and the player can present to a projectile, [unknown unit paths]); an empty census means every unit kind."""
    import actor_kinds as ak
    names = {v: k for k, v in vars(ak).items() if k.startswith("GP_") and isinstance(v, int) and k[3:] in KIND_MATERIALS}
    paths = unit_paths(base)
    if not paths:
        return set(ALL_UNITS) | CYBORG_MATERIALS, []
    out = set(CYBORG_MATERIALS)
    for path in sorted(paths):
        out |= KIND_MATERIALS[names[ak.unit_kind(path)][3:]]
    return out, sorted(paths)


def body_materials(base):
    """Material type indices of weapons.json `bodies` (every unit the map's actors use + the cyborg): what a melee swing on an actor can read."""
    out = set()
    wjson = base / "weapons.json"
    if wjson.exists():
        for b in json.loads(wjson.read_text(encoding="utf-8")).get("bodies", []):
            for m in b.get("materials", []):
                if m.get("type") in MATERIAL_NAMES:
                    out.add(MATERIAL_NAMES.index(m["type"]))
            if b.get("shield_material") in MATERIAL_NAMES:
                out.add(MATERIAL_NAMES.index(b["shield_material"]))
    return out


def tag_bytes(sfx_dir):
    """{sound tag: resident bytes of its playable permutations} from sfx_areas.json (the encoded sizes); {} without the file."""
    path = sfx_dir / "sfx_areas.json"
    if not path.exists():
        return {}
    out = {}
    for group in json.loads(path.read_text(encoding="utf-8"))["groups"].values():
        for e in group["entries"]:
            if e.get("channels", 1) > 1 or e.get("samples", 0) > 65534 or e.get("loop"):
                continue
            out[e["tag"]] = out.get(e["tag"], 0) + e["size"]
    return out


def weapon_kinds_reachable(m, order):
    """(reachable kind indices, {kind: [where]}) for the export_weapons.ORDER paths: every starting profile (primary / secondary, used or not), the whole weapon
    palette (placements and named objects scripts create), every actor palette variant's weapon (dropped on death), every item collection the scenario's
    starting / netgame equipment names. A weapon tag not in the cache at all is reachable (its record is already zeroed by export_weapons)."""
    scn = m.find("scnr")[0].node
    where = {}

    def note(dep, why):
        if dep:
            path = dep.path.lower()
            for k, p in enumerate(order):
                if p.lower() == path:
                    where.setdefault(k, []).append(why)

    for p in scn["player starting profile"]:
        note(p["primary weapon"], f"profile {p['name']}")
        note(p["secondary weapon"], f"profile {p['name']}")
    for e in scn["weapon palette"]:
        note(e["name"], "weapon palette")
    for e in scn["actor palette"]:
        r = e["reference"]
        if r and "weapon" in r.tag.node.f:
            note(r.tag.node["weapon"], f"actor {r.path.split(chr(92))[-1]}")
    for block in ("starting equipment", "netgame equipment"):
        for row in scn[block]:
            for k, (off, sz, f) in row.f.items():
                dep = row[k] if f["type"] == "TagDependency" else None
                if dep and dep.cls == "itmc":
                    for perm in dep.tag.node["permutations"]:
                        note(perm["item"], f"{block} {dep.path.split(chr(92))[-1]}")
                elif dep:
                    note(dep, block)
    present = set()
    for k, p in enumerate(order):
        try:
            m.tag("weap", p)
            present.add(k)
        except KeyError:
            pass
    return {k for k in range(len(order)) if k in where or k not in present}, where


def kind_skip_mask(name, root=ROOT):
    """The version 2 mask of a map (0 when its source map cannot be read: skip nothing)."""
    try:
        import halotags as ht
        from export_weapons import ORDER
        reach, _ = weapon_kinds_reachable(ht.load_map(name), ORDER)
    except Exception:
        return 0, set(range(8))
    return sum(1 << k for k in range(len(ORDER)) if k not in reach), reach


def analyse(name, root=ROOT):
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    base = root / "assets_build" / name
    projectiles, responses, melee = read_weapons(base / "weapons.bin", exact_tail=is_pc)
    world, hulls, water = map_materials(base)
    if is_pc and WATER in world:
        water = True
    units, paths = unit_materials(base)
    kept_response_mats = {STONE} | world | units | hulls | ({WATER} if water else set())
    kept_melee_mats = world | units | body_materials(base)
    all_resp = set()
    reach = set()
    for row in projectiles:
        for m in range(RESPONSES):
            r = responses[row[m]] if row[m] < len(responses) else (NONE, NONE, NONE)
            sounds = {s for s in r if s != NONE}
            all_resp |= sounds
            if m in kept_response_mats:
                reach |= sounds
    resp_skip = sorted(all_resp - reach)
    melee_all = {s for s in melee if s != NONE}
    melee_reach = {melee[m] for m in kept_melee_mats if m < RESPONSES and melee[m] != NONE}
    melee_skip = sorted(melee_all - melee_reach)
    sizes = tag_bytes(base / "sfx")
    info = dict(map=name, world_materials=sorted(world), unit_materials=sorted(units), units=len(paths), hull_materials=sorted(hulls), water=water,
                response_tags=len(all_resp), response_skipped=len(resp_skip), melee_tags=len(melee_all), melee_skipped=len(melee_skip),
                response_bytes=sum(sizes.get(t, 0) for t in all_resp), response_saved=sum(sizes.get(t, 0) for t in resp_skip),
                melee_bytes=sum(sizes.get(t, 0) for t in melee_all), melee_saved=sum(sizes.get(t, 0) for t in melee_skip),
                response_skip=resp_skip, melee_skip=melee_skip)
    return resp_skip, melee_skip, info


def pack(resp_skip, melee_skip, kind_skip=0):
    return (MAGIC + struct.pack("<3I", VERSION, len(resp_skip), len(melee_skip)) + struct.pack(f"<{len(resp_skip) + len(melee_skip)}I", *resp_skip, *melee_skip)
            + struct.pack("<I", kind_skip))


def read(data):
    """Inverse of pack (tests): (response_skip, melee_skip, kind_skip)."""
    magic, version, rn, mn = struct.unpack_from("<4s3I", data)
    if magic != MAGIC or version != VERSION:
        raise ValueError("not a DCSU v2")
    tags = struct.unpack_from(f"<{rn + mn}I", data, 16)
    return list(tags[:rn]), list(tags[rn:]), struct.unpack_from("<I", data, 16 + 4 * (rn + mn))[0]


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--map")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--report", action="store_true")
    ap.add_argument("--dry", action="store_true", help="write nothing")
    ap.add_argument("--root", help="project root holding assets_build (default: this checkout)")
    a = ap.parse_args(argv)
    root = Path(a.root) if a.root else ROOT
    maps = sorted(p.name for p in (root / "assets_build").iterdir() if (p / "weapons.bin").exists()) if a.all else [a.map or "a10"]
    for name in maps:
        resp, melee, info = analyse(name, root)
        kinds, reach = kind_skip_mask(name, root)
        info["weapon_kind_skip"] = kinds
        info["weapon_kinds_reachable"] = sorted(reach)
        if not a.dry:
            sfx = root / "assets_build" / name / "sfx"
            sfx.mkdir(parents=True, exist_ok=True)
            (sfx / "sfxuse.bin").write_bytes(pack(resp, melee, kinds))
            (sfx / "sfxuse.json").write_text(json.dumps(info, indent=1), encoding="utf-8")   # PC only: staging copies *.bin
        if a.report or a.dry:
            print(f"{name:4} world mats {len(info['world_materials']):2} | responses {info['response_tags']:3} sounds {info['response_bytes'] / 1024:6.0f} KB -> skip "
                  f"{info['response_skipped']:3} = {info['response_saved'] / 1024:6.0f} KB | melee hits {info['melee_tags']:2} {info['melee_bytes'] / 1024:5.0f} KB -> skip "
                  f"{info['melee_skipped']:2} = {info['melee_saved'] / 1024:5.0f} KB | weapon kinds skipped {kinds:#04x}")
        else:
            print(f"{name}: sfxuse.bin response skip {len(resp)} ({info['response_saved'] / 1024:.0f} KB), melee skip {len(melee)} ({info['melee_saved'] / 1024:.0f} KB)")


if __name__ == "__main__":
    main()
