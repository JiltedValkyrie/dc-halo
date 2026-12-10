r"""The Halo 2 guns of the multiplayer ELF (#530): one table, read by every step that bakes a gun.

A gun is one row of GUNS. The row order is the weapon kind order (src/weapon.h: kind WPN_CE_TYPES + index) and the order of every record the bake writes, so a gun is added by
appending a row here, adding its kind to weapon.h (WPN_H2_KINDS and the kind's name) and running the multiplayer bake. Nothing else in tools/assets names a gun.

Each row says where the gun lives in the Halo 2 maps (its weapon tag, the first person graph), what its sounds are (SOUNDS, see mp_h2_sounds.py) and the few numbers the data
does not give. Everything else (magazine, rate of fire, damage, range, model, textures, animation clips, sound files) is read from the Halo 2 map by the step that needs it.

  python tools/assets/mp_h2_guns.py --map hangemhigh       which gun each Halo 2 map of this host places, and the guns each map's sounds carry
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

WEAPON_H = HERE.parents[1] / "src" / "weapon.h"
BS = "\\"

# SOUNDS: "slots" are the weapons.bin places a sound plays from ("fire" / "empty" = the trigger's firing / empty effect sound, "fp:<n>" = fp_sound[n] (src/weapon.h WFP_*),
# "pickup" = the weapon's pickup sound, "melee" = the melee record's animation sound, "drop" / "drop_soft" = the Halo 2 row's drop sounds); "keep": None whole, "fire" the
# fire tail, or a clip's frame count (the sound is cut to that clip's length plus a short tail).
GUNS = (
    dict(key="battle_rifle", label=b"BR  ", block="h2_br",
         weapon=BS.join(("objects", "weapons", "rifle", "battle_rifle", "battle_rifle")),
         graph_kind="rifle", graph_name="battle_rifle",   # the first person graph: objects\characters\masterchief\fp\weapons\<kind>\fp_<name>\fp_<name>
         melee_key_frame=5, melee_sound_frame=1,          # the graph's melee_strike_1: the blow is the frame event type 0 at frame 5, the swing's sound plays at frame 1 (dce_notes h2_battle_rifle.md)
         sound_dir="sound" + BS + "weapons" + BS + "battle_rifle" + BS,
         sounds=(
             dict(name="fire_burst", slots=("fire",), keep="fire"),
             dict(name="battle_rifle_reload_half", slots=("fp:0", "fp:1"), keep=None),
             dict(name="battle_rifle_ready", slots=("fp:3",), keep=19),
             dict(name="battle_rifle_drop", slots=("drop",), keep=None),
             dict(name="battle_rifle_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="battle_rifle_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", slots=("empty",), keep=None),
             dict(name="br_melee_strike_1", slots=("melee",), keep=None),
         ),
         unplayed=("battle_rifle_reload", "flashlight")),   # in the graph's list or the globals, and no event of ours plays them
)
BLOCK_NAME = re.compile(r"^[a-z0-9_]{1,15}$")
SOUND_TAG_STRIDE = 0x100   # gun i's sound tags are mp_h2_sounds.TAG_BASE + 0x100 * i + n (gun 0: the base, as before)


def kind_count() -> int:
    """the Halo 2 kinds weapon.h compiles in (WPN_H2_KINDS when WPN_H2_ON is 1)"""
    m = re.search(r"^#define\s+WPN_H2_KINDS\s+(\d+)", WEAPON_H.read_text(encoding="utf-8"), re.M)
    return int(m.group(1)) if m else 0


def check():
    """the table and weapon.h agree: one row per kind, distinct keys, paths and blocks"""
    if len(GUNS) != kind_count():
        raise ValueError(f"mp_h2_guns.GUNS has {len(GUNS)} guns and src/weapon.h WPN_H2_KINDS is {kind_count()}: add the kind to weapon.h with the gun")
    for field in ("key", "weapon", "block"):
        values = [g[field] for g in GUNS]
        if len(set(values)) != len(values):
            raise ValueError(f"mp_h2_guns.GUNS: two guns share a {field}")
    for g in GUNS:
        if not BLOCK_NAME.match(g["block"]):
            raise ValueError(f"{g['key']}: block name {g['block']!r} is not 1 to 15 of a-z 0-9 _")
        names = [s["name"] for s in g["sounds"]]
        if len(set(names)) != len(names) or len(names) >= SOUND_TAG_STRIDE:
            raise ValueError(f"{g['key']}: sound names repeat or are too many")


def gun(key: str) -> dict:
    return next(g for g in GUNS if g["key"] == key)


def index(g: dict) -> int:
    return GUNS.index(g)


def graph_path(g: dict) -> str:
    return BS.join(("objects", "characters", "masterchief", "fp", "weapons", g["graph_kind"], "fp_" + g["graph_name"], "fp_" + g["graph_name"]))


def arenas_of(host: str) -> list:
    """the Halo 2 maps `host` carries whose map file is extracted, in table order"""
    import h2map
    import mp_maps
    return [a for a, h in mp_maps.MP_H2_HOSTED.items() if h == host and h2map.find_map(a + ".map") is not None]


_placed = {}


def placed_paths(arena: str) -> tuple:
    """the item paths the arena's netgame rows name (export_netgame_h2.from_h2: the Halo 2 gun itself, or the Halo CE swap of one the engine does not have)"""
    if arena not in _placed:
        import h2map
        import export_netgame_h2 as eh
        with h2map.H2Map(h2map.find_map(arena + ".map")) as m:
            _placed[arena] = tuple(eh.from_h2(m)[4])
    return _placed[arena]


def arenas_placing(g: dict, host: str) -> list:
    """the arenas of `host` that place the gun: the only ones that load its sounds (the engine skips the gun's kind everywhere else, level.c mp_h2_kinds_skipped)"""
    return [a for a in arenas_of(host) if g["weapon"] in placed_paths(a)]


def main(argv):
    check()
    host = argv[argv.index("--map") + 1]
    for a in arenas_of(host):
        print(f"{a}: " + (", ".join(g["key"] for g in GUNS if g["weapon"] in placed_paths(a)) or "no Halo 2 gun"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
