#!/usr/bin/env python3
r"""The campaign weapons step: export_weapons.py, then the campaign's ninth weapon kind, the
Halo 2 energy sword an Elite drops (src/weapon.h: WPN_H2_KINDS 1, kind 8).

  python tools/assets/campaign_sword_weapons.py --map a50

Every campaign map gets the kind, because the vehicle weapons and the melee rows follow the
player kinds in weapons.bin. A map in PICKUP_MAPS gets the real sword (its record, Halo 2 row,
lunge row and pickup item); any other map gets the empty kind, the file layout only. The Halo
CE records are not changed: no arena armour is passed, so the multiplayer hull and grenade
changes do not run. The sword's first-person model, arms and animations are baked by
campaign_h2_sword.py --first-person."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import export_weapons  # noqa: E402

ROOT = HERE.parents[1]
SWORD_KEY = "energy_sword"
PICKUP_MAPS = ("a50", "b30", "c40")   # b40 waits for a release memory check


def sword_gun():
    """The sword's row of the multiplayer gun table."""
    import mp_h2_guns as guns
    return next(g for g in guns.GUNS if g["key"] == SWORD_KEY)


TEMPLATES = (5, 3, 2)   # the shotgun (multiplayer's template), else a plasma gun the map has


def map_template(data):
    """The first Halo CE kind of TEMPLATES with a trigger in weapons.bin `data`, else None."""
    import mp_h2_weapons as mw
    h = mw.read_header(data, mw.CAMPAIGN_LIMITS)
    b = mw.split(data, h)
    size = mw.struct.calcsize(mw.ew.WEAPON)
    for kind in TEMPLATES:
        rec = mw.Rec(mw.ew.WEAPON, b["weapon"][kind * size:(kind + 1) * size])
        if rec.get(mw.W_TRIGGERS) >= 1:
            return kind
    return None


def sword_only(template):
    """Cut the gun table to the sword for this process: the campaign's one Halo 2 kind, its
    records copied from `template`."""
    import mp_h2_guns as guns
    guns.GUNS = [dict(sword_gun(), template=template)]


def sword_tags(name, source, template):
    """What the sword's weapons.bin record names on campaign map `name`: its tag, the pickup
    model (the Halo CE sword's model tag, which campaign_h2_sword.py fills with the Halo 2
    one), the first-person model and graph, and the clip lengths."""
    import campaign_h2_sword as chs
    import h2_fp_anims
    import h2_weapon_model
    import halotags as ht
    import h2map
    import mp_h2_assets
    g = sword_gun()
    tags = h2_weapon_model.tags_of(SWORD_KEY)
    model_tag = chs.ce_sword_model(ht.load_map(name))
    if model_tag is None:
        return None
    _rows, ticks, melee_ticks = h2_fp_anims.pak_rows(
        h2map.H2Map(source), g["graph_kind"], g["graph_name"], tags["fp_model"],
        tags["anims"], g.get("clips"))
    out = dict(tag=mp_h2_assets.ensure_weapon_tag(name, g), fp_model=tags["fp_model"],
                model_tag=model_tag, fp_anims=tags["anims"], ticks=ticks,
                melee_ticks=melee_ticks, melee_key_frame=g["melee_key_frame"],
                melee_sound_frame=g["melee_sound_frame"])
    import campaign_sword_sounds
    campaign_sword_sounds.export(name)
    out.update(campaign_sword_sounds.sound_tags())
    out["ce_fallback"] = template + 1   # its swing and ready sounds stand in until the clips load
    return out


def add_kind(name):
    """weapons.bin of campaign map `name` with the sword kind added; -> its new size."""
    import campaign_h2_sword as chs
    import mp_h2_weapons
    path = ROOT / "assets_build" / name / "weapons.bin"
    template = map_template(path.read_bytes())
    sword_only(template)
    h2 = tags = None
    if name in PICKUP_MAPS and template is not None:
        source = chs.h2_source()
        h2 = mp_h2_weapons.h2_data(Path(source.path).stem)
        tags = sword_tags(name, source.path, template)
        if tags is None:
            h2 = None
    sword = {SWORD_KEY: tags} if tags else None
    out = mp_h2_weapons.build(path.read_bytes(), h2, sword, limits=mp_h2_weapons.CAMPAIGN_LIMITS)
    path.write_bytes(out)
    state = "the sword" if tags else "the empty kind"
    print(f"campaign_sword_weapons {name}: weapons.bin with {state}, {len(out)} B")
    return len(out)


def main(argv):
    name = argv[argv.index("--map") + 1]
    export_weapons.main(argv)
    add_kind(name)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
