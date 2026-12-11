#!/usr/bin/env python3
r"""The Halo 2 guns' pieces in the paks of a multiplayer map that hosts a Halo 2 arena (#530): the model rows and textures, the animation graph and its node maps.

Not a step of its own: the three steps that write the paks call it when they are done (mp_bitmaps.py adds the textures to bitmaps.pak, mp_models.py the two model
rows of each gun to models.pak, mp_anims.py the graph and maps to anims.pak), so a later run of only one of those steps keeps the guns. Each does nothing while src/weapon.h
has WPN_H2_ON 0, and nothing for a map without a Halo 2 arena, or when the arena's Halo 2 map is not extracted (the weapons.bin of that map then carries the
empty Halo 2 records, mp_h2_weapons.py, and no model).

  python tools/assets/mp_h2_assets.py --map hangemhigh [--plan]     writes nothing with --plan, prints what each pak would gain

The guns are the rows of mp_h2_guns.GUNS. Sounds: mp_h2_sounds.py (its own step)."""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mp_h2_guns as guns  # noqa: E402

ROOT = HERE.parents[1]


def arena_of(host: str):
    """(arena, Halo 2 map path) of the first arena the multiplayer map `host` carries whose Halo 2 map is extracted, else None"""
    import h2map
    arenas = guns.arenas_of(host)
    return (arenas[0], h2map.find_map(arenas[0] + ".map")) if arenas else None


def active(host: str):
    import mp_h2_weapons
    return arena_of(host) if mp_h2_weapons.enabled() else None


def _build(host: str, g: dict, encode: bool):
    import h2map
    import h2_weapon_model
    import mp_h2_weapons
    arena, path = arena_of(host)
    assert h2_weapon_model.WEAPONS[g["key"]]["number"] == guns.index(g), f"{g['key']}: h2_weapon_model.WEAPONS number is not the gun's place in mp_h2_guns.GUNS"
    h2 = mp_h2_weapons.h2_data(arena)
    mags = mp_h2_weapons.weapon_of(h2, g)["magazines"]
    limit = int(mags[0]["loaded_max"]) if mags else 0   # the counter's limit is the magazine size (a battery gun has none)
    return h2_weapon_model.build(h2map.H2Map(path), g["key"], limit=limit, encode=encode)


def add_bitmaps(host: str, plan: bool = False):
    """the digit bitmaps and base maps of every gun -> assets_build/<host>/bitmaps.pak"""
    if not active(host):
        return None
    import convert_bitmaps as cbm
    guns.check()
    pak = ROOT / "assets_build" / host / "bitmaps.pak"
    data = pak.read_bytes()
    out = data
    reports = {}
    for g in guns.GUNS:
        result = _build(host, g, True)
        for tag, rows in result["textures"].items():
            out = bytes(cbm.replace_tag_entries(out, tag, rows))
        reports[g["key"]] = result["report"]
        print(f"mp_h2_assets {host}: {g['key']}: {len(result['textures'])} textures, {result['report']['texture_bytes']} B of VRAM")
    if not plan:
        pak.write_bytes(out)
    print(f"mp_h2_assets {host}: bitmaps.pak +{len(out) - len(data)} B")
    import h2_arms   # #h2-arms: the Halo 2 arms' colour maps, after the guns
    reports["h2_arms"] = h2_arms.add_bitmaps(host, plan)
    import h2_gun_icons   # the Halo 2 guns' HUD icons (one 128 x 128 texture, tools/assets/h2_gun_icons.py)
    reports["h2_gun_icons"] = h2_gun_icons.add_bitmaps(host, plan)
    import mp_h2_body   # #558: the male players' Halo 2 body, its base map
    reports["h2_body"] = mp_h2_body.add_bitmaps(host, plan)
    import h2_hud   # F-H2-HUD-LATER: the Halo 2 shield meter and motion tracker (the tracker into bitmaps.pak, the rest to h2hud.pak); last, so its 8 bit bank check sees every row
    reports["h2_hud"] = h2_hud.add_bitmaps(host, plan)
    import h2_hud_guns   # each Halo 2 gun's own HUD: one h2guns_<arena>.pak per arena
    reports["h2_hud_guns"] = h2_hud_guns.add_arenas(host, plan)
    return reports


def add_models(host: str, plan: bool = False):
    """the first person model row and the pickup model row of every gun -> assets_build/<host>/models.pak"""
    if not active(host):
        return None
    import h2_weapon_model as wm
    guns.check()
    pak = ROOT / "assets_build" / host / "models.pak"
    data = pak.read_bytes()
    out = data
    reports = {}
    for g in guns.GUNS:
        result = _build(host, g, False)
        for blob in (result["fp"], result["world"]):
            wm.check(blob)
        out = wm.add_model_blob(wm.add_model_blob(out, result["tags"]["fp_model"], result["fp"]), result["tags"]["world_model"], result["world"])
        r = reports[g["key"]] = result["report"]
        print(f"mp_h2_assets {host}: {g['key']}: first person {r['fp_model']['vertices']} v {r['fp_model']['bytes']} B, pickup {r['world_model']['vertices']} v {r['world_model']['bytes']} B")
    if not plan:
        pak.write_bytes(out)
    print(f"mp_h2_assets {host}: models.pak +{len(out) - len(data)} B")
    import h2_arms   # #h2-arms: the Halo 2 arms model, after the guns
    reports["h2_arms"] = h2_arms.add_models(host, plan)
    import mp_h2_body   # #558: the male players' Halo 2 body (spartan_h2.bin, beside models.pak)
    reports["h2_body"] = mp_h2_body.add_models(host, plan)
    return reports


def anim_rows(host: str, g: dict):
    import h2map
    import h2_fp_anims
    import h2_weapon_model
    arena, path = arena_of(host)
    tags = h2_weapon_model.tags_of(g["key"])
    return h2_fp_anims.pak_rows(h2map.H2Map(path), g["graph_kind"], g["graph_name"], tags["fp_model"], tags["anims"], g.get("clips"))


def add_anims(host: str, plan: bool = False):
    """the graph, the gun's node map and the hands' node map of every gun -> assets_build/<host>/anims.pak"""
    if not active(host):
        return None
    import h2_fp_anims
    guns.check()
    pak = ROOT / "assets_build" / host / "anims.pak"
    data = pak.read_bytes()
    out = data
    for g in guns.GUNS:
        rows, _ticks, _melee = anim_rows(host, g)
        out = h2_fp_anims.add_rows(out, rows)
        print(f"mp_h2_assets {host}: {g['key']}: graph {max(len(b) for b in rows.values())} B, two node maps")
    if not plan:
        pak.write_bytes(out)
    print(f"mp_h2_assets {host}: anims.pak +{len(out) - len(data)} B")
    return dict(bytes=len(out) - len(data))


def weapon_path(g: dict) -> str:
    """the gun's tag name: its Halo 2 weapon path, which is also what the match's netgame rows call it"""
    import h2_weapon_model
    return h2_weapon_model.WEAPONS[g["key"]]["model"]


def ensure_weapon_tag(host: str, g: dict) -> int:
    """the gun's index in <host>/tagindex.bin: a `weap` row of its own name, appended when the map lacks it (tagindex.bin is the names the level finds a tag by: the netgame
    rows name the gun by path, and the weapons.bin item and weapon records carry this index). Idempotent; the tags step rewrites the file, so this runs after it."""
    import custom_models as cm
    path = ROOT / "assets_build" / host / "tagindex.bin"
    rows = cm.read_tagindex(path.read_bytes())
    name = weapon_path(g)
    for i, (cls, n, _flags) in enumerate(rows):
        if cls == b"paew" and n == name:
            return i
    rows.append((b"paew", name, 0))
    path.write_bytes(cm.write_tagindex(rows))
    return len(rows) - 1


def pickup_messages(host: str) -> dict:
    """#551: {gun key: its pickup line's index in the host's hud item messages (assets_build/<host>/tags.pak, written by the tags step before weapons), mp_h2_guns.PICKUP_NONE
    when the list has no "Picked up <name>" for the gun}. One row per gun with no line."""
    sys.path.insert(0, str(ROOT / "tools"))
    import lang_tags
    folder = ROOT / "assets_build" / host
    pak, index = lang_tags.read_pak((folder / "tags.pak").read_bytes()), lang_tags.read_index((folder / "tagindex.bin").read_bytes())
    i = next(k for k, (_cls, name) in enumerate(index) if name == "ui\\hud\\hud_item_messages")
    lines = [lang_tags.to_ascii(u) for u in lang_tags.ustr_strings(pak[i])]
    own = own_pickup_lines()
    out = {}
    for g in guns.GUNS:
        want = "Picked up " + guns.PICKUP[g["key"]]
        out[g["key"]] = lines.index(want) if want in lines else own.get(want, guns.PICKUP_NONE)
        if out[g["key"]] == guns.PICKUP_NONE:
            print(f"mp_h2_assets {host}: {g['key']}: no {want!r} in the hud item messages nor src/hud_item_own.h: no pickup line")
    return out


def own_pickup_lines() -> dict:
    """#551: {pickup line: items string} of src/hud_item_own.h, the lines the host maps' list lacks: row k is HUD_ITEM_OWN + 2 k (its ammo line + 1)."""
    text = (ROOT / "src" / "hud_item_own.h").read_text(encoding="utf-8")
    base = int(re.search(r"#define HUD_ITEM_OWN (0x[0-9a-fA-F]+|\d+)", text).group(1), 0)
    rows = re.findall(r'\{"(Picked up [^"]+)", "[^"]*", "[^"]*"\}', text)
    return {line: base + 2 * k for k, line in enumerate(rows)}


def weapon_tags(host: str) -> dict:
    """what weapons.bin needs of each gun's pieces (mp_h2_weapons.tags_for): {gun key: its own tag, the first person and pickup models, the graph, the slot frame counts,
    the sounds}"""
    import mp_h2_sounds
    import h2_weapon_model
    out = {}
    pickup = pickup_messages(host)
    for g in guns.GUNS:
        tags = h2_weapon_model.tags_of(g["key"])
        _rows, ticks, melee_ticks = anim_rows(host, g)
        out[g["key"]] = dict(tag=ensure_weapon_tag(host, g), fp_model=tags["fp_model"], model_tag=tags["world_model"], fp_anims=tags["anims"], ticks=ticks, melee_ticks=melee_ticks,
                             melee_key_frame=g["melee_key_frame"], melee_sound_frame=g["melee_sound_frame"], pickup_message=pickup[g["key"]], **mp_h2_sounds.sound_tags(g))
    return out


def main(argv):
    host = argv[argv.index("--map") + 1]
    plan = "--plan" in argv
    if not active(host):
        print(f"mp_h2_assets {host}: nothing (switch off, or no extracted Halo 2 map)")
        return 0
    add_bitmaps(host, plan)
    add_models(host, plan)
    add_anims(host, plan)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
