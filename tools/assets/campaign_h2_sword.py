#!/usr/bin/env python3
r"""The Halo 2 sword in the campaign Elites' hands: the Halo 2 world sword row (blade texture and
glow records, h2_weapon_model.py) takes the place of the Halo CE sword model in models.pak, under
the CE sword's own model tag, and its textures go into bitmaps.pak. The held draw finds it by the
same tag, so no runtime lookup changes. A look departure only: damage, lunge and behaviour stay.

On PICKUP_MAPS the player can take a dropped sword: the step also adds its first-person model
(models.pak) and its first-person graph with the gun and hands node maps (anims.pak). The hands
map drives the campaign's own hands, which share the Halo 2 arms' rig. weapons.bin's sword kind
comes from campaign_sword_weapons.py.

  python tools/assets/campaign_h2_sword.py --map a50 [--plan]   --plan writes nothing

Runs after the models and bitmaps steps of a map; a map without the sword is left alone."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import halotags as ht  # noqa: E402

ROOT = HERE.parents[1]
SWORD_MAPS = ("a50", "b30", "b40", "c40")
PICKUP_MAPS = ("a50", "b30", "c40")   # the player can take a dropped sword (b40 waits on memory)
CE_SWORD = "weapons\\energy sword\\energy sword"
H2_KEY = "energy_sword"


def ce_sword_model(m):
    """The model tag index of the CE sword weapon on this map, else None."""
    for t in m.tags:
        if t is None or t.path != CE_SWORD:
            continue
        model = t.node["model"] if "model" in t.node else None
        if model and model.tag:
            return model.tag.index
    return None


def h2_source():
    """An extracted Halo 2 map that carries the sword: the first hosted arena's, as multiplayer."""
    import h2map
    import mp_h2_assets
    import mp_maps
    for host in sorted(set(mp_maps.MP_H2_HOSTED.values())):
        found = mp_h2_assets.arena_of(host)
        if found:
            return h2map.H2Map(found[1])
    raise SystemExit("campaign_h2_sword: no extracted Halo 2 map")


def add_first_person_anims(path, source, plan):
    """The sword's first-person graph and its two node maps (gun, hands) -> anims.pak at
    `path`. The hands map drives the campaign's own hands: both arm sets share one rig."""
    import h2_fp_anims
    import h2_weapon_model as wm
    import mp_h2_guns as guns
    g = next(row for row in guns.GUNS if row["key"] == H2_KEY)
    tags = wm.tags_of(H2_KEY)
    rows, _ticks, _melee = h2_fp_anims.pak_rows(source, g["graph_kind"], g["graph_name"],
                                                tags["fp_model"], tags["anims"], g.get("clips"))
    data = path.read_bytes()
    out = h2_fp_anims.add_rows(data, rows)
    if not plan:
        path.write_bytes(out)
    return len(out) - len(data)


def bake(name, plan=False):
    import convert_bitmaps as cbm
    import h2_weapon_model as wm
    m = ht.load_map(name)
    tag = ce_sword_model(m)
    if tag is None:
        print(f"campaign_h2_sword {name}: no sword on this map")
        return None
    source = h2_source()
    result = wm.build(source, H2_KEY, limit=0, encode=True)
    world = result["world"]
    wm.check(world)
    base = ROOT / "assets_build" / name
    mp_path = base / "models.pak"
    bp_path = base / "bitmaps.pak"
    models = mp_path.read_bytes()
    bitmaps = bp_path.read_bytes()
    new_models = wm.add_model_blob(models, tag, world)
    pickup = name in PICKUP_MAPS
    if pickup:   # the player's sword: its first-person model under its own tag
        wm.check(result["fp"])
        new_models = wm.add_model_blob(new_models, wm.tags_of(H2_KEY)["fp_model"], result["fp"])
    new_bitmaps = bitmaps
    for tex, rows in result["textures"].items():
        new_bitmaps = bytes(cbm.replace_tag_entries(new_bitmaps, tex, rows))
    report = dict(map=name, ce_model_tag=tag, world_bytes=len(world),
                  models_delta=len(new_models) - len(models),
                  bitmaps_delta=len(new_bitmaps) - len(bitmaps))
    if pickup:
        report["anims_delta"] = add_first_person_anims(base / "anims.pak", source, plan)
    if not plan:
        mp_path.write_bytes(new_models)
        bp_path.write_bytes(new_bitmaps)
    print(f"campaign_h2_sword {name}: {report}")
    return report


def main(argv):
    names = [argv[argv.index("--map") + 1]] if "--map" in argv else list(SWORD_MAPS)
    for name in names:
        bake(name, plan="--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
