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
SND = "sound" + BS + "weapons" + BS

# SOUNDS: "slots" are the weapons.bin places a sound plays from ("fire" / "empty" = the trigger's firing / empty effect sound, "fp:<n>" = fp_sound[n] (src/weapon.h WFP_*), "fire_charged" = the second trigger's fire sound,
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
    dict(key="magnum", label=b"MAG ", block="h2_mag",
         weapon=BS.join(("objects", "weapons", "pistol", "magnum", "magnum")),
         graph_kind="pistol", graph_name="magnum",
         melee_key_frame=5, melee_sound_frame=1,          # the graph's melee_strike_1: frame event type 0 (the blow) at frame 5, the swing's sound event at frame 1 (same reading as the Battle Rifle)
         sound_dir="sound" + BS + "weapons" + BS + "magnum" + BS,
         sounds=(
             dict(name="magnum_fire", slots=("fire",), keep="fire"),
             dict(name="magnum_reload", slots=("fp:0", "fp:1"), keep=None),   # the graph plays it at frame 1 of reload_empty and of reload_full
             dict(name="magnum_ready", slots=("fp:3",), keep=21),
             dict(name="magnum_drop", slots=("drop",), keep=None),
             dict(name="magnum_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="magnum_ammo", slots=("pickup",), keep=None),
             dict(name="magnum_dryfire", slots=("empty",), keep=None),
             dict(name="magnum_melee", slots=("melee",), keep=None),
         ),
         unplayed=("magnum_eject", "mag_dual_ready_l", "mag_dual_ready_r", "mag_dual_reload_l", "mag_dual_reload_r")),   # the shell eject has no marker yet; the dual sounds wait for dual wield
    dict(key="smg", label=b"SMG ", block="h2_smg",
         weapon=BS.join(("objects", "weapons", "rifle", "smg", "smg")),
         graph_kind="rifle", graph_name="smg",
         melee_key_frame=6, melee_sound_frame=1,          # the graph's melee_strike_1: frame event type 0 (the blow) at frame 6, the swing's sound event at frame 1
         sound_dir="sound" + BS + "weapons" + BS + "smg" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="smg_reload", slots=("fp:0", "fp:1"), keep=None),   # the graph plays it at frame 1 of reload_empty and of reload_full
             dict(name="smg_ready", slots=("fp:3",), keep=19),
             dict(name="smg_drop", slots=("drop",), keep=None),
             dict(name="smg_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="smg_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", slots=("empty",), keep=None),
             dict(name="smg_melee1", slots=("melee",), keep=None),
         ),
         unplayed=("smg_reload_full", "smg_posing_var0", "smg_posing_var1", "smg_dual_ready", "smg_dual_reload_left", "smg_dual_reload_right",
                   "smg_dual_posing_0_l", "smg_dual_posing_0_r", "smg_dual_posing_1_l", "smg_dual_posing_1_r", "smg_dual_posing_2_l", "smg_dual_posing_2_r",
                   "smg_dual_posing_3_l", "smg_dual_posing_3_r")),   # reload_full: in the list, no event plays it; posing: no slot; the dual sounds wait for dual wield

    # The seven guns of batch 1 (#530) have a Halo CE template: the weapon, trigger, projectile and damage records of the CE gun `template` (a weapon.h WPN_* kind; None = the pistol's
    # hitscan bullet, as the Battle Rifle) are copied and the gun's own Halo 2 numbers and assets go on top (mp_h2_weapons._template_parts), so the plasma and needle guns keep their
    # battery, heat, charge, homing and explosion code. `clips`: the graph's own clip names for the animation slots that differ from the Battle Rifle's (h2_fp_anims.slots_of).
    # `damage`: "halo2" the barrel's damage and the armor table, "keep" the CE gun's (an explosion's damage is in the damage effect, not the projectile); `explosion`: "halo2" the explosion's / super detonation's damages and armor multipliers. A sound may name a `path`
    # (a clip of another gun's folder: the dry fire is shared).
    dict(key="shotgun", label=b"SG  ", block="h2_sg", template=5, damage="halo2",
         weapon=BS.join(("objects", "weapons", "rifle", "shotgun", "shotgun")),
         graph_kind="rifle", graph_name="shotgun",
         clips={2: "fire_1", 11: None, 7: "reload_continue_empty", 8: "reload_continue_empty", 23: "reload_enter", 24: "reload_exit", 25: "reload_exit"},
         melee_key_frame=3, melee_sound_frame=1,          # the graph's melee_strike_1: frame event type 0 (the blow) at frame 3, sound event 1 (shotgun_melee1) at frame 1
         sound_dir=SND + "shotgun" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="shotgun_reload_loop", slots=("fp:8",), keep=None),            # one shell in: the loop state (WFP_SHOTGUN_ENTER)
             dict(name="shotgun_reload_exit", slots=("fp:9", "fp:10"), keep=None),
             dict(name="shotgun_ready", slots=("fp:3",), keep=21),
             dict(name="shotgun_drop", slots=("drop",), keep=None),
             dict(name="shotgun_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="shotgun_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", path=SND + "battle_rifle" + BS + "dryfire", slots=("empty",), keep=None),
             dict(name="shotgun_melee1", slots=("melee",), keep=None),
         ),
         unplayed=("shotgun_fire_anim", "shotgun_melee2", "shotgun_posing_one", "shotgun_posing_zero")),   # the first person fire sound and the second swing have no slot; posing none
    dict(key="sniper_rifle", label=b"SNPR", block="h2_sr", template=4, damage="halo2",
         weapon=BS.join(("objects", "weapons", "rifle", "sniper_rifle", "sniper_rifle")),
         graph_kind="rifle", graph_name="sniper_rifle",
         clips={},
         melee_key_frame=4, melee_sound_frame=1,          # melee_strike_1: the blow at frame 4, sound event 0 (sniper_melee_first) at frame 1
         sound_dir=SND + "sniper_rifle" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="sniper_reload", slots=("fp:0", "fp:1"), keep=None),
             dict(name="sniper_ready", slots=("fp:3",), keep=20),
             dict(name="sniper_drop", slots=("drop",), keep=None),
             dict(name="sniper_rifle_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="sniper_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", path=SND + "battle_rifle" + BS + "dryfire", slots=("empty",), keep=None),
             dict(name="sniper_melee_first", slots=("melee",), keep=None),
         ),
         unplayed=("sniper_posing", "zoom_in", "zoom_out")),   # the scope keeps the Halo CE sniper's zoom sounds
    dict(key="plasma_rifle", label=b"PR  ", block="h2_pr", template=3, damage="halo2",
         weapon=BS.join(("objects", "weapons", "rifle", "plasma_rifle", "plasma_rifle")),
         graph_kind="rifle", graph_name="plasma_rifle",
         clips={7: None, 8: None, 9: "overheated", 21: "overheating", 26: "o_h_exit"},
         melee_key_frame=6, melee_sound_frame=1,          # melee_strike_1: the blow at frame 6, sound event 2 (plasrifle_melee1) at frame 1
         sound_dir=SND + "plasma_rifle" + BS,
         sounds=(
             dict(name="plas_rifle_fire", slots=("fire",), keep="fire"),
             dict(name="plasrifle_overheat", slots=("fp:6",), keep=None),             # the overheating clip's sound event at frame 1 (WFP_OVERHEATING)
             dict(name="plasrifle_oh_exit", slots=("fp:11",), keep=None),
             dict(name="plasrifle_ready", slots=("fp:3",), keep=21),
             dict(name="plasma_rifle_drop", slots=("drop",), keep=None),
             dict(name="plasma_rifle_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="plasrifle_melee1", slots=("melee",), keep=None),
         ),
         unplayed=("plasrifle_posing_one", "plasrifle_posing_zero", "plasrifle_dual_ready", "plasrifle_dual_overheat_l", "plasrifle_dual_overheat_r",
                   "plasrifle_dual_ohexit_l", "plasrifle_dual_ohexit_r", "plasrifle_dual_pose0_l", "plasrifle_dual_pose0_r", "plasrifle_dual_pose1_l",
                   "plasrifle_dual_pose1_r", "plasrifle_dual_pose2_l", "plasrifle_dual_pose2_r", "plasrifle_dual_pose3_l", "plasrifle_dual_pose3_r")),   # posing: no slot; dual wield waits
    dict(key="needler", label=b"NDL ", block="h2_ndl", template=7, damage="keep", explosion="halo2",
         weapon=BS.join(("objects", "weapons", "pistol", "needler", "needler")),
         graph_kind="pistol", graph_name="needler",
         clips={},
         melee_key_frame=5, melee_sound_frame=1,          # melee_strike_1: the blow at frame 5, sound event 0 (needler_melee_1) at frame 1
         sound_dir=SND + "needler" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="needler_reload", slots=("fp:0", "fp:1"), keep=None),
             dict(name="needler_ready", slots=("fp:3",), keep=19),
             dict(name="needler_drop", slots=("drop",), keep=None),
             dict(name="needler_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="needle_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", slots=("empty",), keep=None),
             dict(name="needler_melee_1", slots=("melee",), keep=None),
         ),
         unplayed=("needler_posing_one", "needler_posing_zero", "needler_dual_reload_l", "needler_dual_reload_r", "needler_dual_pose_0_l", "needler_dual_pose_0_r",
                   "needler_dual_pose_1_l", "needler_dual_pose_1_r", "needler_dual_ready")),
    dict(key="plasma_pistol", label=b"PP  ", block="h2_pp", template=2, damage="halo2",
         weapon=BS.join(("objects", "weapons", "pistol", "plasma_pistol", "plasma_pistol")),
         graph_kind="pistol", graph_name="plasma_pistol",
         clips={7: None, 8: None, 9: "overheated", 12: "overcharged", 14: "fire_2", 21: "overheating", 26: "o_h_exit"},
         melee_key_frame=5, melee_sound_frame=0,          # melee_strike_1: the blow at frame 5, sound event 0 (plaspistol_melee_one) at frame 0
         sound_dir=SND + "plasma_pistol" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="chargefire", slots=("fire_charged",), keep="fire"),           # the second trigger's (overcharged shot) fire sound
             dict(name="plaspistol_overheat", slots=("fp:6",), keep=None),
             dict(name="plaspistol_overheat_exit", slots=("fp:11",), keep=None),
             dict(name="plaspistol_ready", slots=("fp:3",), keep=19),
             dict(name="plasma_pistol_drop", slots=("drop",), keep=None),
             dict(name="plasma_pistol_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="plaspistol_melee_one", slots=("melee",), keep=None),
         ),
         unplayed=("plaspistol_melee_toidle", "plaspistol_melee_two", "plaspistol_posing_one", "plaspistol_posing_zero", "plaspistol_dual_overheat_exit_l",
                   "plaspistol_dual_overheat_exit_r", "plaspistol_dual_overheat_l", "plaspistol_dual_overheat_r", "plaspistol_dual_posing_l", "plaspistol_dual_posing_r",
                   "plaspistol_dual_ready")),
    dict(key="covenant_carbine", label=b"CAR ", block="h2_car", template=None, damage="halo2",
         weapon=BS.join(("objects", "weapons", "rifle", "covenant_carbine", "covenant_carbine")),
         graph_kind="rifle", graph_name="covenant_carbine",
         clips={},
         melee_key_frame=5, melee_sound_frame=1,          # melee_strike_1: the blow at frame 5, sound event 1 (melee_2nd_hit) at frame 1
         sound_dir=SND + "covenant_carbine" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="reload_empty", slots=("fp:0", "fp:1"), keep=None),            # one clip for both reloads
             dict(name="ready", slots=("fp:3",), keep=20),
             dict(name="carbine_drop", slots=("drop",), keep=None),
             dict(name="carbine_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="carbine_ammo_pickup", slots=("pickup",), keep=None),
             dict(name="melee_2nd_hit", slots=("melee",), keep=None),
         ),
         unplayed=("beam_rifle_zoom_in", "beam_rifle_zoom_out", "carbine_posing1", "carbine_posing2", "carbine_posing3")),   # the carbine has no dry fire sound of its own
    dict(key="rocket_launcher", label=b"RL  ", block="h2_rl", template=6, damage="keep", explosion="halo2",
         weapon=BS.join(("objects", "weapons", "support_high", "rocket_launcher", "rocket_launcher")),
         graph_kind="support_high", graph_name="rocket_launcher",
         clips={7: "reload_full"},                        # the graph has one reload clip
         melee_key_frame=5, melee_sound_frame=1,          # melee_strike_1: the blow at frame 5, sound event 1 (rocket_melee_strike) at frame 1
         sound_dir=SND + "rocket_launcher" + BS,
         sounds=(
             dict(name="fire", slots=("fire",), keep="fire"),
             dict(name="rocket_reload", slots=("fp:0", "fp:1"), keep=None),
             dict(name="rocket_ready", slots=("fp:3",), keep=24),
             dict(name="rocket_launcher_drop", slots=("drop",), keep=None),
             dict(name="rocket_launcher_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="rocket_ammo", slots=("pickup",), keep=None),
             dict(name="dryfire", path=SND + "battle_rifle" + BS + "dryfire", slots=("empty",), keep=None),
             dict(name="rocket_melee_strike", slots=("melee",), keep=None),
         ),
         unplayed=("rocket_fire_anim", "rocket_posing", "zoom_in", "zoom_out")),
    dict(key="beam_rifle", label=b"BEAM", block="h2_beam", template=4, damage="halo2",   # the sniper rifle's projectile (its zoom is its own Halo 2 tag's, #572); the Halo 2 beam rifle has a heat battery and no magazine, so the CE magazine stands (DEPARTURE)
         weapon=BS.join(("objects", "weapons", "rifle", "beam_rifle", "beam_rifle")),
         graph_kind="rifle", graph_name="beam_rifle",
         clips={2: "first_person:fire_1:var1", 7: None, 8: None, 9: "overheated", 21: "overheating", 26: "o_h_exit"},
         melee_key_frame=3, melee_sound_frame=0,          # melee_strike_1: the blow at frame 3, sound event 2 (beam_rifle_melee_var1) at frame 0
         sound_dir=SND + "beam_rifle" + BS,
         sounds=(
             dict(name="beam_rifle_fire", slots=("fire",), keep="fire"),
             dict(name="beam_rifle_ready", slots=("fp:3",), keep=24),
             dict(name="beam_rifle_drop", slots=("drop",), keep=None),
             dict(name="beam_rifle_drop_soft", slots=("drop_soft",), keep=None),
             dict(name="sniper_ammo", path=SND + "sniper_rifle" + BS + "sniper_ammo", slots=("pickup",), keep=None),
             dict(name="beam_rifle_melee_var1", slots=("melee",), keep=None),
         ),
         unplayed=("beam_rifle_first_person_fire", "beam_rifle_misfire", "beam_rifle_zoom_in", "beam_rifle_zoom_out", "beam_rifle_melee_var2", "beam_rifle_posing_var1", "beam_rifle_posing_var2")),   # the scope keeps the CE sniper's zoom sounds; the overheat loop and flyby have no slot yet
    dict(key="energy_sword", label=b"SWRD", block="h2_sw", template=5, damage="keep", melee_only=70,   # no trigger: the strike is the fire button; the blow is the sword's slice (70); the lunge and its dash strike (150) come from the LNG1 section (#583)
         weapon=BS.join(("objects", "weapons", "melee", "energy_blade", "energy_blade")),
         graph_kind="melee", graph_name="energy_blade",
         clips={2: None, 7: None, 8: None},
         melee_key_frame=8, melee_sound_frame=1,          # melee_strike_1: the blow at frame 8, sound event 1 (energy_melee_1) at frame 1
         sound_dir=SND + "energy_sword" + BS,
         sounds=(
             dict(name="sword_ready", slots=("fp:3",), keep=54),
             dict(name="energy_sword_drop", slots=("drop", "drop_soft"), keep=None),
             dict(name="energy_melee_1", slots=("melee",), keep=None),
         ),
         unplayed=("energy_melee_2", "energy_sword_pose", "energy_sword_depletion")),   # the second strike alternates later; the pose and the battery's end have no slot
)
# #551: the pickup line of each gun, the words after "Picked up " in the host's hud item messages (ui\hud\hud_item_messages). The bake takes the string that reads exactly so
# (mp_h2_assets.pickup_message); a gun whose name the host's list does not have takes the same line from src/hud_item_own.h, else no line (PICKUP_NONE), never another gun's.
PICKUP = {"battle_rifle": "a battle rifle", "magnum": "a magnum", "smg": "a submachine gun", "shotgun": "a shotgun", "sniper_rifle": "a sniper rifle",
          "plasma_rifle": "a plasma rifle", "needler": "a needler", "plasma_pistol": "a plasma pistol", "covenant_carbine": "a carbine",
          "rocket_launcher": "a rocket launcher", "beam_rifle": "a beam rifle", "energy_sword": "an energy sword"}
PICKUP_NONE = 0xFFFF   # weapon.h pickup_message with no string: hud_game_item finds none and shows no line (the ammo line, + 1, none either)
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
    if set(PICKUP) != {g["key"] for g in GUNS}:
        raise ValueError("mp_h2_guns.PICKUP names other guns than GUNS")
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
