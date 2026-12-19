"""MULTIPLAYER weapons.bin: the Halo 2 weapon kinds (#530).

The multiplayer ELF (weapon.h WPN_H2_ON 1) reads a weapons.bin with the Halo 2 kinds after the campaign's eight: kinds 0..7 are the campaign guns, kind 8 is the first
Halo 2 gun (the Battle Rifle), each further gun of mp_h2_guns.GUNS follows it in table order, and the vehicle guns come last. This step takes the weapons.bin that
export_weapons.py wrote for a multiplayer map and returns the same file with the extra kinds added. The campaign weapons.bin is never touched, so it stays byte for byte
what it was.

What it adds, for each gun the map has:
  - a weapon record (wpn_def_t) and its one trigger, projectile, damage effect and melee record, each copied from the pistol's and then set to the Halo 2 values;
  - the sounds-block entries of the new trigger and projectile, and the new projectile's spatter links (the pistol's);
  - the Halo 2 row (wpn_h2_t) after the perception rows, header field h2_off: the fire mode, the burst's rounds and its recovery, the drop sounds;
  - a pickup item row for the gun;
  - the player body's shield and body pools of the Halo 2 Spartan (70 and 45);
  - every vehicle mount's weapon index moved up by the number of Halo 2 kinds.
For a map without a Halo 2 gun, each kind is the empty record ("a kind the map does not carry") and its Halo 2 row says burst with no gun.

Damage: the Halo 2 damage effect is copied from the pistol's and its per-material multipliers are replaced from the Halo 2 armor table of the map (h2_weapon.damage_table):
the multiplier of the damage group against the armor type of the Spartan's shield and body, which the weapons.bin materials cyborg energy shield and cyborg stand for.
The runtime keeps no armor table: the table is resolved here, once, for every material the player can be struck on (770 B of table that stays out of the heap).

Usage: python tools/assets/mp_h2_weapons.py <weapons.bin in> <weapons.bin out> [--json h2w_<map>.json]
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_weapons as ew  # noqa: E402
import h2_weapon  # noqa: E402
import mp_h2_guns as guns  # noqa: E402

NONE = ew.NONE
CE_KINDS = 8                    # weapon.h WPN_CE_TYPES
WPN_MATERIALS = 33              # weapon.h WPN_MATERIALS
HEADER = "<4s6H5I2H2I5I4HI2H3I2H3fI2H2I2H2I2H" + "2IHH" + "2I"   # v10 header, v11 spatter (u32, u32, u16, u16), v14 percep_off u32, h2_off u32 = 164 B
HEADER_SIZE = 164
H2_ROW = "<4B2I"   # weapon.h wpn_h2_t: mode, burst, recovery, ce_fallback, two drop sounds
CARD_SIZE = struct.calcsize(ew.CARD)   # v19: the card rows at the end of the sounds block


def h2_row(mode, burst, recovery, tags):
    """The wpn_h2_t of a gun: fire mode, burst rounds and recovery, the Halo CE kind + 1 that
    stands in for its sounds (0 none) and its two drop sounds."""
    return struct.pack(H2_ROW, mode, burst, recovery, tags.get("ce_fallback", 0),
                       tags.get("drop_sound", NONE), tags.get("drop_soft_sound", NONE))


NO_CARD = struct.pack(ew.CARD, ew.CARD_NONE, 0, 0, 0, 0, 0, 0)


def cards_at(h):
    """Where the card rows start in the sounds block: after the trigger and super sounds and
    the shock rows."""
    count = h["projectile_count"]
    return 4 * h["trigger_count"] + 4 * count + struct.calcsize(ew.SHOCK) * count
FIRE_MODES = {"auto": 0, "semi": 1, "burst": 2, "charge": 3, "melee": 4}   # weapon.h WPN_H2_*
LATCHED = 1 << 3                # weapon.h WPN_TRIGGER_LATCHED
MAT_CYBORG, MAT_CYBORG_SHIELD = 21, 22   # weapon.h WPN_MAT_CYBORG, WPN_MAT_CYBORG_ENERGY_SHIELD
SPARTAN_BODY_ARMOR_FALLBACK = "hard_metal_thin"
# The Halo 2 gun turret's hull material (h2_vehicle type row): metal hollow. No hull or body of the
# two multiplayer hosts uses it (hulls metal thick and rubber, players cyborg, bots human skin), so
# this column of a damage row reaches the turret alone: a Halo 2 row holds Halo 2's multiplier
# against the turret's armor, a Halo CE row 1.0.
MAT_TURRET_HULL = 5
TURRET_KEY = "h_turret_ap"      # mp_banshee.VEHICLES key of the turret
GRENADE_PROJECTILE = 18         # export_weapons GRENADE field: wpn_grenade_def_t projectile_def
# Per grenade type (weapon.c weapon_h2_arena_damage order): the Halo 2 blast its explosion record
# and its stuck blast record play on a Halo 2 arena (None: the Halo CE record stays)
GRENADE_BLASTS = (("frag", None), ("plasma", "plasma_attached"))
NO_RECORD = 0xFF                # a projectile damage slot with no record
BLOCKS = ["weapon", "trigger", "grenade", "variant", "item", "projectile", "response", "difficulty", "aifire", "damage", "projdmg", "body", "melee", "vfire", "mount",
          "sound", "defense", "appear", "tint", "pick", "palette", "spatter_link", "spatter", "percep"]
HEADER_NAMES = ["magic", "version", "weapon_count", "trigger_count", "grenade_count", "variant_count", "item_count",
                "weapon_off", "trigger_off", "grenade_off", "variant_off", "item_off", "projectile_count", "response_count", "projectile_off", "response_off",
                "difficulty_off", "aifire_off", "damage_off", "projdmg_off", "body_off", "damage_count", "body_count", "player_body", "pad",
                "melee_off", "vehicle_weapon_count", "mount_count", "vfire_off", "mount_off", "sound_off", "vehicle_collision", "pad2", "vcd0", "vcd1", "vcd2",
                "defense_off", "defense_count", "pad3", "appear_off", "tint_off", "tint_count", "pad4", "pick_off", "palette_off", "palette_count", "pad5",
                "spatter_link_off", "spatter_off", "spatter_count", "pad6", "percep_off", "h2_off"]
assert struct.calcsize(HEADER) == HEADER_SIZE, struct.calcsize(HEADER)
assert len(HEADER_NAMES) == len(struct.unpack(HEADER, bytes(HEADER_SIZE)))


def offsets(fmt):
    """Byte offset of every value of a struct format (little endian, no alignment: the exporter's formats carry their own pad bytes)."""
    out, at, i = [], 0, 0
    fmt = fmt.lstrip("<")
    while i < len(fmt):
        n = ""
        while fmt[i].isdigit():
            n += fmt[i]; i += 1
        code = fmt[i]; i += 1
        count = int(n) if n else 1
        size = struct.calcsize("<" + code)
        if code == "x":
            at += count; continue
        if code == "s":
            out.append(at); at += count; continue
        for _ in range(count):
            out.append(at); at += size
    return out


class Rec:
    """One fixed-size record as bytes, with get/set of its values by index in the exporter's struct format (decal bytes and padding stay as they are)."""
    def __init__(self, fmt, data):
        self.fmt, self.buf, self.off = fmt, bytearray(data), offsets(fmt)
        assert len(self.buf) >= struct.calcsize(fmt), (len(self.buf), struct.calcsize(fmt))

    def code(self, i):
        flat = []
        for n, c in __import__("re").findall(r"(\d*)([A-Za-z])", self.fmt.lstrip("<")):
            if c == "x":
                continue
            flat += [c] * (int(n) if n and c != "s" else 1)
        return flat[i]

    def get(self, i):
        c = self.code(i)
        return struct.unpack_from("<" + c, self.buf, self.off[i])[0]

    def set(self, i, v):
        struct.pack_into("<" + self.code(i), self.buf, self.off[i], v)


# ---- indices into the exporter's formats ----
W_TAG, W_LABEL, W_FLAGS, W_TYPE, W_SECONDARY, W_TRIGGERS, W_FIRST, W_RECHARGED, W_INITIAL, W_TOTAL_MAX, W_LOADED_MAX, W_RELOADED, W_MAG_FLAGS, W_MAG_COUNT, W_RECOIL = range(15)
W_FP_MODEL, W_FP_ANIMS, W_HUD, W_PICKUP_SOUND, W_READY, W_OVERHEATED, W_AMMO_EQ, W_AMMO_ROUNDS, W_PICKUP_MSG = range(25, 34)
W_TICKS, W_SOUNDS, W_MELEE_DAMAGE, W_MODEL, W_ZOOM_LEVELS, W_CHAMBER = 34, 46, 58, 59, 60, 61
W_ZOOM_MAG, W_ZOOM_IN_SOUND, W_ZOOM_OUT_SOUND = 62, 65, 66   # zoom_mag_lo (hi at +1), the zoom in / out sounds (64 is the charge sound)
T_FLAGS, T_ROF0, T_ROF1, T_ROF_ACCEL, T_ROF_DECEL, T_MAGAZINE, T_ROUNDS, T_MIN_ROUNDS, T_PROJECTILES = range(9)
T_PROJ_DEF, T_DAMAGE, T_V0, T_VF, T_GRAV, T_GUIDED, T_RANGE, T_PROJ_FLAGS, T_DMG_MIN, T_DMG_LO, T_DMG_HI, T_HITSCAN = 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37
T_EFFECTS = struct.calcsize(ew.TRIGGER)
P_TAG, P_FLAGS, P_V0, P_VF, P_VMIN, P_RANGE = range(6)
P_IMPACT_MIN, P_IMPACT_LO, P_IMPACT_HI = 17, 18, 19
P_AREA_MIN, P_SUPER_MIN = 24, 31   # area_min / lo / hi and super_min / lo / hi: three consecutive floats each (weapon.h wpn_projectile_def_t)
SLOT_AREA, SLOT_SUPER = 2, 3       # weapon.h WPN_DAMAGE_AREA, WPN_DAMAGE_SUPER: the projectile's damage record slots
P_AREA_MIN, P_SUPER_MIN = 24, 31   # area_min / lo / hi and super_min / lo / hi: three consecutive floats each (weapon.h wpn_projectile_def_t)
SLOT_AREA, SLOT_SUPER = 2, 3       # weapon.h WPN_DAMAGE_AREA, WPN_DAMAGE_SUPER: the projectile's damage record slots
P_DMG_DIST, P_ATTACHED_MIN = 15, 21   # dmg_dist_lo (hi at +1); attached_min / lo / hi
RADII = {SLOT_AREA: 3, SLOT_SUPER: 3}   # the falloff after a slot's three damages, then the cutoff, then (area only) the core
SLOT_IMPACT, SLOT_ATTACHED = 0, 1  # weapon.h WPN_DAMAGE_IMPACT, WPN_DAMAGE_ATTACHED
D_HEADSHOT, D_MP_HEADSHOT = 1 << 1, 1 << 11   # weapon.h WPN_DAMAGE_CAN_CAUSE_HEADSHOTS, WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS
D_MODIFIERS = 4            # byte offset of the damage record's flags; the 33 material modifiers follow at +4 (DAMAGE "<2B2xI33ff5f")
D_FLAGS_OFF, D_MOD_OFF = 4, 8
TICK = 1.0 / 30.0




def vitals_row(h2):
    """weapon.h wpn_h2_vitals_t, the trailer's row after the kinds: body, shield, shield recharge per tick, shield stun seconds, body recharge per tick, body stun seconds,
    all from the Spartan's damage info block (h2_weapon.spartan; damage.cpp function_d5de0); zeros for a map without a Halo 2 arena"""
    if h2 is None or not any(weapon_of(h2, g) is not None for g in guns.GUNS):
        return struct.pack("<6f", 0.0, 0.0, 0.0, 0.0, 0.0, 0.0)
    sp = h2["spartan"]
    assert sp["body_stun_threshold"] == 0.0 and sp["body_cap"] == 1.0, "gameplay.c starts the body stun on any body damage and regenerates to the full body"
    return struct.pack("<6f", float(sp["body"]), float(sp["shield"]), sp["shield_recharge"] * TICK, sp["shield_stun"], sp["body_recharge"] * TICK, sp["body_stun"])


def blasts_row(h2):
    """weapon.h wpn_h2_blasts_t, the trailer's last row: the Halo 2 frag grenade's explosion, the plasma grenade's explosion and its stuck blast, each min / lower / upper damage and the
    armor multipliers against the Spartan's shield and body (damage.cpp function_d5bc0); zeros for a map without a Halo 2 arena"""
    out = b""
    for key in ("frag", "plasma", "plasma_attached"):
        e = h2["grenades"][key] if h2 and h2.get("grenades") else None
        if e is None or not any(weapon_of(h2, g) is not None for g in guns.GUNS):
            out += struct.pack("<5f", 0.0, 0.0, 0.0, 0.0, 0.0)
            continue
        sp, table = h2["spartan"], h2["damage_table"]
        out += struct.pack("<5f", e["damage_min"], e["damage_lower"], e["damage_upper"], h2_weapon.multiplier(table, e["group_a_index"], e["group_b_index"], sp["shield_armor"]),
                           h2_weapon.multiplier(table, e["group_a_index"], e["group_b_index"], sp["body_armor"] or SPARTAN_BODY_ARMOR_FALLBACK))
    return out


MP_LIMITS = (12, 52)   # src/weapon.c MAX_BODIES / MAX_DAMAGES in the multiplayer ELF
CAMPAIGN_LIMITS = (16, 48)   # src/weapon.c MAX_BODIES / MAX_DAMAGES in the campaign ELF
MP_MAX_BODIES, MP_MAX_DAMAGES = MP_LIMITS   # src/weapon.c MAX_BODIES / MAX_DAMAGES under WPN_H2_KINDS (F-MMP-BANSHEE)


def read_header(data, limits=MP_LIMITS):
    """The header of weapons.bin `data`; `limits`: the reading ELF's (bodies, damage effects)."""
    max_bodies, max_damages = limits
    h = dict(zip(HEADER_NAMES, struct.unpack_from(HEADER, data, 0)))
    if h["magic"] != b"DCWP" or h["version"] != ew.VERSION:
        raise ValueError(f"not a weapons.bin of version {ew.VERSION}: {h['magic']!r} v{h['version']}")
    if h["h2_off"]:
        raise ValueError("this weapons.bin already has Halo 2 kinds")
    if h["body_count"] > max_bodies or h["damage_count"] > max_damages:   # the loader would refuse the file
        raise ValueError(f"{h['body_count']} bodies / {h['damage_count']} damage effects: the game holds {max_bodies} / {max_damages} (src/weapon.c MAX_BODIES / MAX_DAMAGES)")
    return h


def split(data, h):
    """The blocks of the file in order, as bytes; they must follow each other exactly (weapon.c checks the same)."""
    names = BLOCKS + ["end"]
    offs = [h[n + "_off"] for n in BLOCKS] + [len(data)]
    if offs[0] != HEADER_SIZE or any(a > b for a, b in zip(offs, offs[1:])):
        raise ValueError("weapons.bin blocks are not in order")
    return {n: bytes(data[a:b]) for n, a, b in zip(names, offs, offs[1:])}


def multiplier(table, weapon_barrel, armor):
    return h2_weapon.multiplier(table, weapon_barrel["damage_effect"]["group_a_index"], weapon_barrel["damage_effect"]["group_b_index"], armor)


def hull_multiplier(table, effect, armor):
    """Halo 2's multiplier of a damage effect's groups against the turret's armor type"""
    return h2_weapon.multiplier(table, effect["group_a_index"], effect["group_b_index"], armor)


def put_hull(record, table, effect, armor):
    """Write the turret's column of one Halo 2 damage record; nothing when no arena has a turret"""
    if armor is None:
        return
    value = hull_multiplier(table, effect, armor)
    struct.pack_into("<f", record, D_MOD_OFF + 4 * MAT_TURRET_HULL, value)


def ce_hull_column(damage, size, armor):
    """The Halo CE damage records with 1.0 in the turret's column, so a Halo CE gun hurts the
    turret as it did with no hull material; a record that hurts nothing stays 0"""
    if armor is None:
        return damage
    out = bytearray(damage)
    for at in range(0, len(out), size):
        mods = struct.unpack_from(f"<{WPN_MATERIALS}f", out, at + D_MOD_OFF)
        if any(mods):
            struct.pack_into("<f", out, at + D_MOD_OFF + 4 * MAT_TURRET_HULL, 1.0)
    return bytes(out)


def grenade_hull_column(damage, size, blocks, h2, armor):
    """The Halo CE grenade records a Halo 2 arena plays with Halo 2 numbers (src/weapon.c
    weapon_h2_arena_damage) get Halo 2's turret multiplier of that blast. -> (bytes, records)"""
    out = bytearray(damage)
    done = []
    if armor is None or not h2.get("grenades"):
        return bytes(out), done
    grenade_size = struct.calcsize(ew.GRENADE)
    for t, keys in enumerate(GRENADE_BLASTS):
        row = blocks["grenade"][grenade_size * t:grenade_size * (t + 1)]
        if len(row) < grenade_size:
            break
        p = struct.unpack(ew.GRENADE, row)[GRENADE_PROJECTILE]
        slots = blocks["projdmg"][4 * p:4 * p + 4]
        if len(slots) < 4:
            continue
        for slot, key in zip((SLOT_AREA, SLOT_ATTACHED), keys):
            effect = h2["grenades"].get(key) if key else None
            if effect is None or slots[slot] == NO_RECORD:
                continue
            value = hull_multiplier(h2["damage_table"], effect, armor)
            at = slots[slot] * size + D_MOD_OFF + 4 * MAT_TURRET_HULL
            struct.pack_into("<f", out, at, value)
            done.append((key, slots[slot], value))
    return bytes(out), done


def turret_armor(hosted):
    """The armor type of the turret's body, read from each hosted arena that places it (they must
    agree); None when none of them does"""
    import h2map
    import h2_vehicle
    import mp_maps
    placing = [a for a in hosted if TURRET_KEY in mp_maps.MP_VEHICLE_ARENAS.get(a, ())]
    seen = set()
    for arena in placing:
        path = h2map.require_maps(arena + ".map")[arena + ".map"]
        with h2map.H2Map(path) as m:
            seen.add(h2_vehicle.hull_armor(m, h2_vehicle.TURRET)[1])
    if len(seen) > 1 or None in seen:
        raise ValueError(f"the turret's armor reads {sorted(map(str, seen))} over {placing}")
    return next(iter(seen), None)


def weapon_of(h2, g):
    """the h2_weapon record of gun `g` in the map's JSON (the shape h2_weapon.py writes), None when the map has none"""
    if not h2:
        return None
    return next((w for w in h2["weapons"] if w["tag"].endswith(g["weapon"])), None)


def _tags_by_gun(tags):
    """the baked tags per gun key: a dict of dicts (mp_h2_assets.weapon_tags), or one flat dict, which is the first gun's"""
    tags = tags or {}
    if all(isinstance(v, dict) for v in tags.values()):
        return tags
    return {guns.GUNS[0]["key"]: tags}


class _Base:
    """what every gun's records are copied from, and where the next gun's records start: the pistol's records (the template of every field a Halo 2 gun does not set)
    and the running record counts"""
    def __init__(self, data, h, b):
        self.h, self.b = h, b
        self.ws = struct.calcsize(ew.WEAPON)
        self.ts = struct.calcsize(ew.TRIGGER) + 2 * struct.calcsize(ew.EFFECT)
        self.ps = struct.calcsize(ew.PROJECTILE)
        self.ds = (h["projdmg_off"] - h["damage_off"]) // h["damage_count"]
        self.ms = struct.calcsize(ew.MELEE)
        assert len(b["weapon"]) == self.ws * h["weapon_count"] and len(b["trigger"]) == self.ts * h["trigger_count"], "record sizes"
        assert len(b["projectile"]) == self.ps * h["projectile_count"] and len(b["melee"]) == self.ms * CE_KINDS + 4 * WPN_MATERIALS, "record sizes"
        self.pistol = Rec(ew.WEAPON, b["weapon"][0:self.ws])
        pt_index = self.pistol.get(W_FIRST)
        self.pistol_trigger = b["trigger"][pt_index * self.ts:(pt_index + 1) * self.ts]
        self.pistol_projectile_index = Rec(ew.TRIGGER, self.pistol_trigger).get(T_PROJ_DEF)
        i = self.pistol_projectile_index
        self.pistol_projectile = b["projectile"][i * self.ps:(i + 1) * self.ps]
        pistol_damage_index = b["projdmg"][4 * i]
        self.pistol_damage = b["damage"][pistol_damage_index * self.ds:(pistol_damage_index + 1) * self.ds]
        self.pistol_links = b["spatter_link"][i * 26:(i + 1) * 26]
        self.pistol_melee = b["melee"][0:self.ms]
        self.triggers, self.projectiles, self.damages = h["trigger_count"], h["projectile_count"], h["damage_count"]   # the next gun's first record


def _gun_parts(base, g, gun, h2, tags):
    """The records of one Halo 2 gun (gun: its h2_weapon record, None for a map without it: the empty kind): weapon, melee, trigger, projectile, damage, damage index, spatter
    links, the two sound-block entries, the Halo 2 row and the pickup item row. The running counts of `base` move on."""
    h, b = base.h, base.b
    item = b""
    if gun is None:
        parts = dict(weapon=ew.missing_weapon(), melee=ew.missing_melee(), trigger=b"",
                     projectile=b"", damage=b"", projdmg=b"", spatter_link=b"",
                     sound_trigger=b"", sound_projectile=b"", sound_shock=b"",
                     card_trigger=b"", card_projectile=b"",
                     row=struct.pack(H2_ROW, FIRE_MODES["auto"], 0, 0, 0, NONE, NONE), item=item)
        return parts
    if g.get("template") is not None:   # a gun with a Halo CE template (mp_h2_guns.GUNS) the host map's weapons.bin carries
        if Rec(ew.WEAPON, b["weapon"][g["template"] * base.ws:(g["template"] + 1) * base.ws]).get(W_TRIGGERS) >= 1:
            return _template_parts(base, g, gun, h2, tags)
        if not gun["magazines"]:
            raise ValueError(f"{g['key']}: a battery gun needs its Halo CE kind {g['template']} in the host's weapons.bin")
        print(f"mp_h2_weapons: {g['key']}: the host has no Halo CE kind {g['template']}; the pistol's hitscan record stands in (an arena that places the gun needs the template)")
    pistol = base.pistol
    bar = gun["barrels"][0]
    mag = gun["magazines"][0]
    eff = bar["damage_effect"]
    sp = h2["spartan"]
    mode = gun["mode"]
    burst = max(1, int(bar["shots_min"]))
    recovery = int(round(float(bar["recovery"]) / TICK))
    # damage effect: the pistol's, with the Halo 2 headshot flag and the armor table's multipliers
    dm = bytearray(base.pistol_damage)
    struct.pack_into("<I", dm, D_FLAGS_OFF, (1 << 1) if eff["headshot"] else 0)
    for m in range(WPN_MATERIALS):
        struct.pack_into("<f", dm, D_MOD_OFF + 4 * m, 1.0)
    table = h2["damage_table"]
    struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG_SHIELD, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["shield_armor"]))
    struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["body_armor"] or SPARTAN_BODY_ARMOR_FALLBACK))
    put_hull(dm, table, eff, h2.get("hull_armor"))
    # projectile: the pistol's hitscan bullet at the Halo 2 damage and range
    # The tag stays the pistol bullet's. A hit rumbles from the gun's Halo 2 damage effect
    # (the RMB1 section); a match guest, who gets only the tag, from the bullet's (DEPARTURE).
    pj = Rec(ew.PROJECTILE, base.pistol_projectile)
    for i in (P_IMPACT_MIN, P_IMPACT_LO, P_IMPACT_HI):
        pj.set(i, float(eff["damage_lower"]) if i != P_IMPACT_HI else float(eff["damage_upper"]))
    pj.set(P_IMPACT_HI + 1, struct.unpack_from("<I", dm, D_FLAGS_OFF)[0])   # impact_flags: the impact damage record's flags (weapon.h wpn_projectile_def_t, after impact_hi)
    pj.set(P_RANGE, float(bar["projectile_data"]["range"]) if bar["projectile_data"]["range"] > 0 else 0.0)
    # trigger: held rate of fire of the barrel, one press per burst
    tr = Rec(ew.TRIGGER, base.pistol_trigger[:struct.calcsize(ew.TRIGGER)])
    tr.set(T_FLAGS, LATCHED if mode in ("burst", "semi") else 0)
    tr.set(T_ROF0, float(bar["rps_min"])); tr.set(T_ROF1, float(bar["rps_max"]))
    tr.set(T_ROF_ACCEL, 0.0); tr.set(T_ROF_DECEL, 0.0)
    tr.set(T_MAGAZINE, 0); tr.set(T_ROUNDS, 1); tr.set(T_MIN_ROUNDS, 1); tr.set(T_PROJECTILES, 1)
    tr.set(T_PROJ_DEF, base.projectiles)
    tr.set(T_DAMAGE, tags.get("damage_tag", NONE))
    tr.set(T_RANGE, float(bar["projectile_data"]["range"]))
    tr.set(T_DMG_MIN, float(eff["damage_lower"])); tr.set(T_DMG_LO, float(eff["damage_lower"])); tr.set(T_DMG_HI, float(eff["damage_upper"]))
    effects = bytearray(base.pistol_trigger[struct.calcsize(ew.TRIGGER):])
    fire_sound, empty_sound = tags.get("fire_sound", NONE), tags.get("empty_sound", NONE)
    for e in range(2):   # the sounds of each firing effect: the Halo 2 gun's fire sound and its empty-trigger click in effect 0, none in effect 1 (effect fields: effects x3, sounds fire, misfire, empty, damage)
        o = e * struct.calcsize(ew.EFFECT)
        struct.pack_into("<7I", effects, o, NONE, NONE, NONE, fire_sound if e == 0 else NONE, NONE, empty_sound if e == 0 else NONE, NONE)
    trigger = bytes(tr.buf) + bytes(effects)
    # weapon record
    wp = Rec(ew.WEAPON, pistol.buf)
    wp.set(W_TAG, tags.get("tag", NONE))
    wp.set(W_LABEL, g["label"])
    wp.set(W_FLAGS, 0); wp.set(W_TYPE, 0); wp.set(W_SECONDARY, 0); wp.set(W_TRIGGERS, 1); wp.set(W_FIRST, base.triggers)
    wp.set(W_RECHARGED, 0)
    wp.set(W_INITIAL, int(mag["initial_total"])); wp.set(W_TOTAL_MAX, int(mag["total_max"])); wp.set(W_LOADED_MAX, int(mag["loaded_max"])); wp.set(W_RELOADED, int(mag["reloaded"]))
    wp.set(W_MAG_FLAGS, 0); wp.set(W_MAG_COUNT, 1); wp.set(W_RECOIL, 0)
    for i in range(15, 25):
        wp.set(i, 0.0)
    wp.set(W_FP_MODEL, tags.get("fp_model", NONE)); wp.set(W_FP_ANIMS, tags.get("fp_anims", NONE)); wp.set(W_HUD, tags["hud"] if "hud" in tags else pistol.get(W_HUD))   # the Halo 2 HUD is not made yet: the pistol's (crosshair, ammo count) until it is
    wp.set(W_PICKUP_SOUND, tags.get("pickup_sound", NONE)); wp.set(W_READY, NONE); wp.set(W_OVERHEATED, NONE); wp.set(W_AMMO_EQ, NONE)
    wp.set(W_AMMO_ROUNDS, 0); wp.set(W_PICKUP_MSG, tags.get("pickup_message", guns.PICKUP_NONE))   # #551: the gun's own line in the host's list (mp_h2_assets.pickup_messages), none when it has none
    for i, t in enumerate(tags.get("ticks", [0] * ew.FP_COUNT)):
        wp.set(W_TICKS + i, t)
    for i in range(ew.FP_COUNT):
        wp.set(W_SOUNDS + i, tags.get("fp_sounds", {}).get(i, NONE))
    wp.set(W_MELEE_DAMAGE, NONE); wp.set(W_MODEL, tags.get("model_tag", NONE)); wp.set(W_ZOOM_LEVELS, 0); wp.set(W_CHAMBER, 0)
    for i in range(62, 67):
        wp.set(i, 0.0 if i in (62, 63) else NONE)
    _zoom(wp, gun, pistol)
    mel = list(struct.unpack(ew.MELEE, base.pistol_melee))   # the pistol's blow and response; the swing is the Halo 2 gun's: its sound, its clip length, its key frame
    mel[1] = tags.get("melee_sound", NONE)
    _melee_blow(mel, gun)
    mel[-3:] = [int(tags.get("melee_ticks", mel[-3])), int(tags.get("melee_key_frame", mel[-2])), int(tags.get("melee_sound_frame", mel[-1]))]
    pd = bytearray(b["projdmg"][4 * base.pistol_projectile_index:4 * base.pistol_projectile_index + 4])
    pd[0] = base.damages
    # the pickup: a weapon item of its own (the pickup model's tag, the gun's tag), after the others (the rows are sorted by model tag, the synthetic one is the largest).
    # Its pick-up message is the pistol's until the Halo 2 text exists.
    pistol_item = next((it for it in (struct.unpack_from(ew.ITEM, b["item"], k * struct.calcsize(ew.ITEM)) for k in range(h["item_count"])) if it[2] == ew.ITEM_WEAPON and it[3] == 0), None)
    if "model_tag" in tags and "tag" in tags and pistol_item is not None:
        kind = CE_KINDS + guns.index(g)
        item = struct.pack(ew.ITEM, tags["model_tag"], tags["tag"], ew.ITEM_WEAPON, kind, 0xFF, 0xFF, max(0, int(mag["total_max"]) - int(mag["loaded_max"])), pistol_item[7])   # no item row without the gun's tags (a map without the gun, the unit tests of the record)
    base.triggers += 1; base.projectiles += 1; base.damages += 1
    return dict(weapon=bytes(wp.buf), melee=struct.pack(ew.MELEE, *mel), trigger=trigger, projectile=bytes(pj.buf), damage=bytes(dm), projdmg=bytes(pd), spatter_link=base.pistol_links,
                sound_trigger=struct.pack("<I", NONE), sound_projectile=struct.pack("<I", NONE),
                sound_shock=struct.pack(ew.SHOCK, NONE, 0.0, 0.0),
                card_trigger=NO_CARD, card_projectile=NO_CARD * 2,
                row=h2_row(FIRE_MODES[mode], burst if mode == "burst" else 0, recovery, tags),
                item=item,
                # base.projectiles has moved past this record
                cam=dict(fire=[_fire_cam(gun, 0)],
                         proj=[(base.projectiles - 1, _cam_slots(bar, False))],
                         **_holder_cams(gun)),
                rumble=dict(fire=[_fire_rumble(gun, 0)],
                            proj=[(base.projectiles - 1, _rumble_slots(bar, False))]))


def _explosions(bar, pr, slots, b, base, dmg, h2):
    """a gun with explosion="halo2" (the needler, the rocket launcher): the Halo 2 damage effects' three damages replace the Halo CE ones of the projectile record: the explosion (area),
    the super detonation, and (#588) the impact (the rocket's 150; the needle's 1) and a stuck needle's detonation (attached, 2). Each slot's damage record carries the Halo 2 armor
    multipliers against the Spartan's shield and body (damage.cpp function_d5bc0); the slots of one gun whose Halo 2 damage groups are the same share one record (bloodgulch's damage
    block is at its 48 records). #588: the area and super radii are the Halo 2 effect's too: falloff its lower radius, cutoff its upper, the area core its AOE core radius (damage.cpp
    :1007-1018 ramps as gameplay.c area_damage). The needles' attached super detonation (400) has no slot on our side (OPEN)."""
    if not bar:
        return
    sp, table = h2["spartan"], h2["damage_table"]
    ce = bytes(slots)   # the Halo CE records, copied from before any slot points at a new one
    made = {}           # (group a, group b) -> the record made for this gun
    picks = ((SLOT_AREA, P_AREA_MIN, lambda n: n.endswith("_explosion")), (SLOT_SUPER, P_SUPER_MIN, lambda n: "super_detonation" in n and "attached" not in n),
             (SLOT_IMPACT, P_IMPACT_MIN, lambda n: n.endswith("_impact")), (SLOT_ATTACHED, P_ATTACHED_MIN, lambda n: n.endswith("_detonation") and "super" not in n))
    for slot, first, pick in picks:
        eff = next((x for x in bar["effects"] if pick(x["name"].rsplit(chr(92), 1)[-1])), None)
        if eff is None or (ce[slot] == 0xFF and slot != SLOT_IMPACT) or eff["damage_upper"] <= 0.0:
            continue
        for k, v in enumerate((eff["damage_min"], eff["damage_lower"], eff["damage_upper"])):
            pr.set(first + k, float(v))
        if slot in RADII:
            pr.set(first + RADII[slot], float(eff["radius_lower"])); pr.set(first + RADII[slot] + 1, float(eff["radius"]))
            if slot == SLOT_AREA:
                pr.set(first + RADII[slot] + 2, float(eff["core_radius"]))
        key = (eff["group_a_index"], eff["group_b_index"])
        if key not in made:
            src = ce[slot] if ce[slot] != 0xFF else next(s for s in ce if s != 0xFF)   # a slot the CE projectile lacks (the rocket's impact) copies another of its records
            dm = bytearray(b["damage"][src * base.ds:(src + 1) * base.ds])
            struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG_SHIELD, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["shield_armor"]))
            struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["body_armor"] or SPARTAN_BODY_ARMOR_FALLBACK))
            put_hull(dm, table, eff, h2.get("hull_armor"))
            made[key] = base.damages + len(dmg)
            assert made[key] < 0xFF, "the damage block outgrew a byte index"
            dmg.append(bytes(dm))
        slots[slot] = made[key]
        if slot == SLOT_IMPACT:   # impact_flags: the impact record's flags (weapon.h, after impact_hi)
            rec = dmg[made[key] - base.damages]
            pr.set(P_IMPACT_HI + 1, struct.unpack_from("<I", rec, D_FLAGS_OFF)[0])


def _zoom(wp, gun, pistol):
    """#572: the Halo 2 tag's zoom levels and magnification range (h2_weapon.read_weapon). The zoom sounds stay the record's (the Halo CE template's), or the pistol's when the
    template has none; the Halo 2 zoom sounds are not converted."""
    z = gun.get("zoom") or dict(levels=0, lo=0.0, hi=0.0)
    levels = int(z["levels"]) if z["levels"] > 0 else 0
    wp.set(W_ZOOM_LEVELS, levels)
    wp.set(W_ZOOM_MAG, float(z["lo"]) if levels else 0.0); wp.set(W_ZOOM_MAG + 1, float(z["hi"]) if levels else 0.0)
    for i in (W_ZOOM_IN_SOUND, W_ZOOM_OUT_SOUND):
        wp.set(i, (wp.get(i) if wp.get(i) != NONE else pistol.get(i)) if levels else NONE)



def _melee_blow(mel, gun):
    """the Halo 2 gun's first melee swing: its damage effect's three damages (the Halo CE record's 40 / 50 / 60 replaced); the response and the hit sounds stay"""
    eff = gun.get("melee_effect") if gun else None
    if eff:
        mel[2], mel[3], mel[4] = float(eff["damage_min"]), float(eff["damage_lower"]), float(eff["damage_upper"])


def _template_parts(base, g, gun, h2, tags):
    """The records of a Halo 2 gun that has a Halo CE template (g["template"], a CE weapon kind): the CE gun's weapon, triggers, projectiles and the impact damage records are copied and the
    Halo 2 gun's numbers and assets go on top, so the CE gun's own behaviour (battery and heat, charge, pellets, homing, explosion) stays. What changes: the tag, label, models, animation
    ticks, sounds, pick-up and melee swing; the magazine when the Halo 2 gun has one; and, with damage "halo2", the trigger's and projectile's damage and the impact damage record's
    multipliers against the Spartan's shield and body (resolved from the armor table, as the Battle Rifle's). The rate of fire, flight, range and the explosion stay the CE gun's."""
    h, b = base.h, base.b
    t = g["template"]
    w = Rec(ew.WEAPON, b["weapon"][t * base.ws:(t + 1) * base.ws])
    first, count = w.get(W_FIRST), w.get(W_TRIGGERS)
    melee_only = g.get("melee_only")   # a weapon with no trigger (the energy sword): the strike is the fire button (weapon.c, WPN_H2_MELEE)
    mags = gun["magazines"]
    sp = h2["spartan"]
    halo2_damage = g.get("damage") == "halo2"
    new_proj, new_dmg, links, snd_trig, snd_proj, pd_rows = {}, {}, [], [], [], []
    snd_shock = []
    shock_size = struct.calcsize(ew.SHOCK)
    card_trig, card_proj = [], []   # v19: the template's muzzle flash, glow and smoke cards
    card_trig_at = cards_at(h)
    card_proj_at = card_trig_at + CARD_SIZE * h["trigger_count"]
    cam_fire, cam_proj = [], []   # #582 each trigger's firing camera, each new projectile record's hit cameras
    rumble_fire, rumble_proj = [], []   # the same for the rumble
    trig, proj, dmg, projdmg = [], [], [], []
    tcount = h["trigger_count"]
    for i in range(0 if melee_only else count):
        tb = bytearray(b["trigger"][(first + i) * base.ts:(first + i + 1) * base.ts])
        tr = Rec(ew.TRIGGER, tb[:struct.calcsize(ew.TRIGGER)])
        p = tr.get(T_PROJ_DEF)
        bar = gun["barrels"][min(i, len(gun["barrels"]) - 1)] if gun["barrels"] else None
        eff = bar["damage_effect"] if bar else None
        cam_fire.append(_fire_cam(gun, i))
        rumble_fire.append(_fire_rumble(gun, i))
        if p != 0xFFFF and p not in new_proj:   # a new projectile record, its impact damage record and its spatter links, once for a projectile two triggers share
            new_proj[p] = base.projectiles + len(proj)
            cam_proj.append((new_proj[p], _cam_slots(bar, g.get("explosion") == "halo2")))
            rumble_proj.append((new_proj[p], _rumble_slots(bar, g.get("explosion") == "halo2")))
            pr = Rec(ew.PROJECTILE, b["projectile"][p * base.ps:(p + 1) * base.ps])
            slots = bytearray(b["projdmg"][4 * p:4 * p + 4])
            if halo2_damage and eff and slots[0] != 0xFF:
                dm = bytearray(b["damage"][slots[0] * base.ds:(slots[0] + 1) * base.ds])
                # #588: the headshot bit is the Halo 2 tag's, and Halo 2 never doubles a multiplayer head hit (damage.cpp has no such rule; the CE plasma rifle's bit 11 did)
                flags = struct.unpack_from("<I", dm, D_FLAGS_OFF)[0] & ~(D_HEADSHOT | D_MP_HEADSHOT) | (D_HEADSHOT if eff["headshot"] else 0)
                struct.pack_into("<I", dm, D_FLAGS_OFF, flags)
                pr.set(P_IMPACT_HI + 1, flags)
                table = h2["damage_table"]
                struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG_SHIELD, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["shield_armor"]))
                struct.pack_into("<f", dm, D_MOD_OFF + 4 * MAT_CYBORG, h2_weapon.multiplier(table, eff["group_a_index"], eff["group_b_index"], sp["body_armor"] or SPARTAN_BODY_ARMOR_FALLBACK))
                put_hull(dm, table, eff, h2.get("hull_armor"))
                slots[0] = base.damages + len(dmg)
                assert slots[0] < 0xFF, "the damage block outgrew a byte index"
                dmg.append(bytes(dm))
                for k in (P_IMPACT_MIN, P_IMPACT_LO):
                    pr.set(k, float(eff["damage_lower"]))
                pr.set(P_IMPACT_HI, float(eff["damage_upper"]))
                reach = bar.get("projectile_data") or {}
                near, far = reach.get("damage_range", (0.0, 0.0))
                if tr.get(T_HITSCAN) and far > near:   # #588 a hitscan gun's Halo 2 reach: its pellets per shot, its range, and its fall to the damage's lower bound across the air damage range
                    pr.set(P_IMPACT_MIN, float(eff["damage_min"])); pr.set(P_RANGE, float(reach["range"]))   # (the shotgun: 10 pellets, 8 wu, 16.5 to 5.0 over 5 .. 8 wu)
                    pr.set(P_DMG_DIST, float(near)); pr.set(P_DMG_DIST + 1, float(far))
                    tr.set(T_RANGE, float(reach["range"])); tr.set(T_PROJECTILES, max(1, int(bar.get("projectiles_per_shot", 1))))
            if g.get("explosion") == "halo2":
                _explosions(bar, pr, slots, b, base, dmg, h2)
            proj.append(bytes(pr.buf))
            projdmg.append(bytes(slots))
            links.append(b["spatter_link"][p * 26:(p + 1) * 26])
            snd_proj.append(b["sound"][4 * tcount + 4 * p:4 * tcount + 4 * p + 4])
            at = card_proj_at + 2 * CARD_SIZE * p
            card_proj.append(b["sound"][at:at + 2 * CARD_SIZE])
            if g.get("explosion") == "halo2":   # the Halo 2 blast has its own camera
                snd_shock.append(struct.pack(ew.SHOCK, NONE, 0.0, 0.0))
            else:
                # v18: the shock rows follow the super sounds
                supers_end = 4 * h["trigger_count"] + 4 * h["projectile_count"]
                shock_at = supers_end + shock_size * p
                snd_shock.append(b["sound"][shock_at:shock_at + shock_size])
        if p != 0xFFFF:
            tr.set(T_PROJ_DEF, new_proj[p])
        if halo2_damage and eff:
            tr.set(T_DMG_MIN, float(eff["damage_lower"])); tr.set(T_DMG_LO, float(eff["damage_lower"])); tr.set(T_DMG_HI, float(eff["damage_upper"]))
        tb[:struct.calcsize(ew.TRIGGER)] = tr.buf
        sounds = {3: tags.get("fire_sound") if i == 0 else tags.get("fire_charged_sound"), 5: tags.get("empty_sound") if i == 0 else None}
        for slot, sound in sounds.items():
            if sound is not None:
                struct.pack_into("<I", tb, struct.calcsize(ew.TRIGGER) + 4 * slot, sound)
        trig.append(bytes(tb))
        snd_trig.append(b["sound"][4 * (first + i):4 * (first + i) + 4])
        at = card_trig_at + CARD_SIZE * (first + i)
        card_trig.append(b["sound"][at:at + CARD_SIZE])
    wp = Rec(ew.WEAPON, w.buf)
    wp.set(W_TAG, tags.get("tag", NONE))
    wp.set(W_LABEL, g["label"])
    wp.set(W_FIRST, base.triggers)
    if melee_only:
        wp.set(W_TRIGGERS, 0)
        for k in (W_INITIAL, W_TOTAL_MAX, W_LOADED_MAX, W_RELOADED):
            wp.set(k, 0)
    if mags and mags[0]["loaded_max"] > 0 and w.get(W_LOADED_MAX) > 0:   # a magazine gun: the Halo 2 rounds; a battery gun keeps the CE battery
        mag = mags[0]
        wp.set(W_INITIAL, int(mag["initial_total"])); wp.set(W_TOTAL_MAX, int(mag["total_max"])); wp.set(W_LOADED_MAX, int(mag["loaded_max"])); wp.set(W_RELOADED, int(mag["reloaded"]))
    wp.set(W_FP_MODEL, tags.get("fp_model", NONE)); wp.set(W_FP_ANIMS, tags.get("fp_anims", NONE))
    wp.set(W_PICKUP_SOUND, tags.get("pickup_sound", NONE))
    wp.set(W_PICKUP_MSG, tags.get("pickup_message", guns.PICKUP_NONE))   # #551: the gun's own line, not the template's (the sword read "shotgun", the beam rifle "sniper rifle")
    for i, tick in enumerate(tags.get("ticks", [0] * ew.FP_COUNT)):
        wp.set(W_TICKS + i, tick)
    for i in range(ew.FP_COUNT):
        wp.set(W_SOUNDS + i, tags.get("fp_sounds", {}).get(i, NONE))
    _zoom(wp, gun, base.pistol)
    wp.set(W_MODEL, tags.get("model_tag", NONE))
    mel = list(struct.unpack(ew.MELEE, b["melee"][t * base.ms:(t + 1) * base.ms]))
    mel[1] = tags.get("melee_sound", NONE)
    if melee_only:   # the Halo 2 blow of the weapon's melee damage effect (slice_melee 70); the CE template's damage record and hit sounds stay
        mel[2] = mel[3] = mel[4] = float(melee_only)
    else:
        _melee_blow(mel, gun)
    mel[-3:] = [int(tags.get("melee_ticks", mel[-3])), int(tags.get("melee_key_frame", mel[-2])), int(tags.get("melee_sound_frame", mel[-1]))]
    ce_item = next((it for it in (struct.unpack_from(ew.ITEM, b["item"], k * struct.calcsize(ew.ITEM)) for k in range(h["item_count"])) if it[2] == ew.ITEM_WEAPON and it[3] == t), None)
    item = b""
    if "model_tag" in tags and "tag" in tags and ce_item is not None:
        rounds = max(0, int(mags[0]["total_max"]) - int(mags[0]["loaded_max"])) if mags and mags[0]["loaded_max"] > 0 and w.get(W_LOADED_MAX) > 0 else ce_item[6]
        item = struct.pack(ew.ITEM, tags["model_tag"], tags["tag"], ew.ITEM_WEAPON, CE_KINDS + guns.index(g), 0xFF, 0xFF, rounds, ce_item[7])
    base.triggers += len(trig); base.projectiles += len(proj); base.damages += len(dmg)
    return dict(weapon=bytes(wp.buf), melee=struct.pack(ew.MELEE, *mel), trigger=b"".join(trig), projectile=b"".join(proj), damage=b"".join(dmg), projdmg=b"".join(projdmg),
                spatter_link=b"".join(links), sound_trigger=b"".join(snd_trig),
                sound_projectile=b"".join(snd_proj), sound_shock=b"".join(snd_shock),
                card_trigger=b"".join(card_trig), card_projectile=b"".join(card_proj),
                row=h2_row(FIRE_MODES["melee" if melee_only else "auto"], 0, 0, tags), item=item,
                cam=dict(fire=cam_fire, proj=cam_proj, **_holder_cams(gun)),
                rumble=dict(fire=rumble_fire, proj=rumble_proj))


CAM_HEAD, CAM_ROW, CAM_NONE, CAM_CURVES = "<4sI4H", "<9f2B2x", 0xFF, 6   # #582 weapon.h wpn_h2_cam_t; rumble_fire.h RF_CURVE_* 0..5
CAM_MAX = 960   # weapon.h WPN_H2_CAM_BYTES: the game's room
CAM_EXTRA = 1   # weapon.h WPN_H2_CAM_EXTRA: the header flag for the holder and grenade table
CAM_HOLDER = ("melee", "overheat")   # per kind, in this order (weapon.h)
CAM_GRENADES = ("frag", None, "plasma", "plasma_attached")   # area and stuck, per grenade type
SCOPE_MAX = 5056   # weapon.h WPN_H2_SCOPE_BYTES: the game's room for the zoom pictures


def _slot_effects(bar, explosion):
    """{WPN_DAMAGE_* slot: damage effect} of a barrel's projectile: the impact (the gun's damage
    effect, a Halo 2 blast gun's `_impact` one), and for a Halo 2 blast gun its area, super and
    stuck needle detonations, picked by name as _explosions picks their damages"""
    effects = bar.get("effects") or [] if bar else []
    if not effects:
        return {}

    def byname(pick):
        return next((e for e in effects if pick(e["name"].rsplit("\\", 1)[-1])), None)

    impact = byname(lambda n: n.endswith("_impact")) if explosion else None
    out = {SLOT_IMPACT: impact or bar["damage_effect"]}
    if explosion:
        out[SLOT_AREA] = byname(lambda n: n.endswith("_explosion"))
        out[SLOT_SUPER] = byname(lambda n: "super_detonation" in n and "attached" not in n)
        out[SLOT_ATTACHED] = byname(lambda n: n.endswith("_detonation") and "super" not in n)
    return {s: e for s, e in out.items() if e is not None}


def _cam_slots(bar, explosion):
    """{WPN_DAMAGE_* slot: camera} of a barrel's projectile (_slot_effects)"""
    return {s: e["camera"] for s, e in _slot_effects(bar, explosion).items()}


def _rumble_slots(bar, explosion):
    """{WPN_DAMAGE_* slot: rumble} of a barrel's projectile (_slot_effects); an effect read
    before the rumble was read has none"""
    return {s: e.get("rumble") for s, e in _slot_effects(bar, explosion).items()}


def _fire_barrel(gun, t):
    """The barrel whose firing effects trigger t plays: its own, else the first barrel that
    names a firing damage effect (the carbine's barrel 0 names none, its barrel 1
    carbine_trigger); None for a gun without barrels"""
    bars = gun["barrels"] if gun else []
    if not bars:
        return None
    own = bars[min(t, len(bars) - 1)]

    def has(b):
        return any(b.get("firing_camera") or [])

    return own if has(own) else next((b for b in bars if has(b)), own)


def _fire_cam(gun, t):
    """The firing cameras of trigger t (its barrel's firing effects, up to 2)"""
    bar = _fire_barrel(gun, t)
    return ((bar or {}).get("firing_camera") or [])[:2]


def _fire_rumble(gun, t):
    """The firing rumbles of trigger t (its barrel's firing effects, up to 2), as _fire_cam"""
    bar = _fire_barrel(gun, t)
    return ((bar or {}).get("firing_rumble") or [])[:2]


def _holder_cams(gun):
    """The cameras a gun plays on its holder: its first melee swing's on the one it hits, its
    overheated effect's on the one holding it (None: the tag has none)"""
    melee = (gun or {}).get("melee_effect")
    return dict(melee=melee["camera"] if melee else None,
                overheat=(gun or {}).get("overheat_camera"))


def _grenade_cams(h2):
    """The grenade blasts' cameras in CAM_GRENADES order; all None for a map without a Halo 2
    gun, as blasts_row"""
    grenades = (h2 or {}).get("grenades")
    if not grenades or not any(weapon_of(h2, g) is not None for g in guns.GUNS):
        return [None] * len(CAM_GRENADES)
    return [grenades[k]["camera"] if k else None for k in CAM_GRENADES]


def pack_cam(rows, fire, extra, hit, first):
    """The CAM1 section from its parts: rows (packed), the fire table, the holder and grenade
    table (empty: none) and the hit table (u8 each), the first projectile the hit table covers"""
    if len(rows) >= CAM_NONE:
        raise ValueError("the camera section outgrew a byte index")
    if len(hit) % 4:
        raise ValueError("the camera hit table is not 4 slots a projectile")
    body = b"".join(rows) + bytes(fire) + bytes(extra) + bytes(hit)
    body += bytes(-len(body) % 4)
    size = struct.calcsize(CAM_HEAD) + len(body)
    if size > CAM_MAX:
        raise ValueError(f"the camera section is {size} B, over the game's {CAM_MAX} B "
                         "(weapon.h WPN_H2_CAM_BYTES)")
    flags = CAM_EXTRA if extra else 0
    return struct.pack(CAM_HEAD, b"CAM1", size, len(rows), first, len(hit) // 4, flags) + body


def unpack_cam(section):
    """CAM1 bytes -> (rows, fire table, holder and grenade table, hit table, first); the inverse
    of pack_cam"""
    magic, size, nrows, first, count, flags = struct.unpack_from(CAM_HEAD, section, 0)
    if magic != b"CAM1" or size != len(section) or flags & ~CAM_EXTRA:
        raise ValueError("not a CAM1 section of its own size")
    at = struct.calcsize(CAM_HEAD)
    width = struct.calcsize(CAM_ROW)
    rows = [bytes(section[at + width * i:at + width * (i + 1)]) for i in range(nrows)]
    at += width * nrows
    fire = bytearray(section[at:at + 4 * len(guns.GUNS)])
    at += len(fire)
    extra_bytes = len(CAM_HOLDER) * len(guns.GUNS) + len(CAM_GRENADES) if flags else 0
    extra = bytearray(section[at:at + extra_bytes])
    at += extra_bytes
    hit = bytearray(section[at:at + 4 * count])
    return rows, fire, extra, hit, first


def cam_section(parts, first, count, h2=None):
    """The camera section (weapon.h wpn_h2_cam_t): one row per distinct camera that moves the
    view; the firing rows of each kind's two triggers (two firing effects each); the holder
    rows of each kind (melee, overheat) and the grenade blasts' rows (h2: the map's h2_weapon
    dict); the hit row of each Halo 2 projectile record (from `first`, `count` of them) per
    damage slot"""
    rows, index = [], {}

    def row(c):
        if c is None or (c["impulse_seconds"] <= 0.0 and c["shake_seconds"] <= 0.0):
            return CAM_NONE
        if c["fade"] >= CAM_CURVES or c["falloff"] >= CAM_CURVES:
            raise ValueError(f"camera curve {c['fade']} / {c['falloff']} has no rf_curve (0 to {CAM_CURVES - 1})")
        if c["wobble_weight"] != 0.0:
            print(f"mp_h2_weapons: a camera shake with wobble weight {c['wobble_weight']}: the port draws it without the wobble")
        r = struct.pack(CAM_ROW, c["impulse_seconds"], c["impulse_rotation"], c["pushback"], c["jitter_lo"], c["jitter_hi"], c["shake_seconds"], c["shake_translation"],
                        c["shake_rotation"], c["radius"], c["fade"], c["falloff"])
        if r not in index:
            index[r] = len(rows)
            rows.append(r)
        return index[r]

    fire, hit = bytearray([CAM_NONE] * (4 * len(parts))), bytearray([CAM_NONE] * (4 * count))
    for k, p in enumerate(parts):
        cam = p.get("cam") or {}
        for t, effects in enumerate(cam.get("fire", [])[:2]):
            for e, c in enumerate(effects[:2]):
                fire[4 * k + 2 * t + e] = row(c)
        for proj, slots in cam.get("proj", []):
            for s, c in slots.items():
                hit[4 * (proj - first) + s] = row(c)
    extra = bytearray()
    for p in parts:
        cam = p.get("cam") or {}
        extra += bytes(row(cam.get(k)) for k in CAM_HOLDER)
    extra += bytes(row(c) for c in _grenade_cams(h2))
    return pack_cam(rows, fire, extra, hit, first)


RMB_HEAD, RMB_ROW = "<4sI4H", "<4B2H4Bf"   # weapon.h wpn_h2_rumble_t
RMB_NONE = 0xFF
RMB_MAX = 544        # weapon.h WPN_H2_RUMBLE_BYTES: the game's room for the section
RMB_CURVES = 6       # rumble_fire.h RF_CURVE_* 0..5
RMB_MS_MAX = 0xFFFF
RMB_LEVEL = 255      # a motor's start and end, and the OpenCE scale floor, in 1/255
RMB_MODEL_H2, RMB_MODEL_CE = 0, 1   # Halo 2 start-to-end ramp; OpenCE damage effect vibrate
RMB_REACH_SLOTS = (SLOT_AREA, SLOT_SUPER)   # the slots whose row carries a blast's reach


def _level(v):
    """A motor level 0..1 as a byte (v clamped)"""
    return math.floor(min(1.0, max(0.0, float(v))) * RMB_LEVEL + 0.5)


def _ms(seconds):
    ms = math.floor(float(seconds) * 1000.0 + 0.5)
    if not 0 <= ms <= RMB_MS_MAX:
        raise ValueError(f"a rumble motor of {seconds} s does not fit the section's u16 ms")
    return ms


def _motor_bytes(motor):
    """(start, end, seconds, curve) -> (start byte, end byte, ms, curve); a silent motor
    (duration 0, or start and end 0) is all zero"""
    start, end, seconds, curve = motor
    if not 0 <= int(curve) < RMB_CURVES:
        raise ValueError(f"rumble curve {curve} has no rf_curve (0 to {RMB_CURVES - 1})")
    packed = (_level(start), _level(end), _ms(seconds), int(curve))
    if packed[2] == 0 or packed[0] == packed[1] == 0:
        return (0, 0, 0, 0)
    return packed


def rumble_row(motors, model=RMB_MODEL_H2, floor=0.0, reach=0.0):
    """One packed RMB_ROW, None when both motors are silent. motors: two (start, end, seconds,
    curve); model 1 rows hold the OpenCE motor scale in start and 0 in end."""
    m0, m1 = (_motor_bytes(m) for m in motors)
    if m0[2] == 0 and m1[2] == 0:
        return None
    if not math.isfinite(float(reach)) or float(reach) < 0.0:
        raise ValueError(f"a rumble reach of {reach} wu")
    return struct.pack(RMB_ROW, m0[0], m0[1], m1[0], m1[1], m0[2], m1[2], m0[3], m1[3], model,
                       _level(floor) if model == RMB_MODEL_CE else 0, float(reach))


def _h2_rumble_row(rumble, slot=None):
    """The row of a Halo 2 rumble (h2_weapon.read_rumble); reach only for a blast's slot"""
    if not rumble:
        return None
    reach = rumble["reach"] if slot in RMB_REACH_SLOTS else 0.0
    return rumble_row(rumble["motors"], RMB_MODEL_H2, 0.0, reach)


class RowTable:
    """Rows de-duplicated on their packed bytes; index() gives a row's u8 index, RMB_NONE for
    None"""
    def __init__(self, rows=()):
        self.rows, self.at = [], {}
        for r in rows:
            self.index(r)

    def index(self, packed):
        if packed is None:
            return RMB_NONE
        if packed not in self.at:
            self.at[packed] = len(self.rows)
            self.rows.append(packed)
        if self.at[packed] >= RMB_NONE:
            raise ValueError("the rumble section outgrew a byte index")
        return self.at[packed]


def pack_rumble(rows, fire, hit, first):
    """The RMB1 section from its parts: rows (packed), the fire table and the hit table (u8
    each), the first projectile record the hit table covers"""
    if len(rows) >= RMB_NONE:
        raise ValueError("the rumble section outgrew a byte index")
    if len(hit) % 4:
        raise ValueError("the rumble hit table is not 4 slots a projectile")
    body = b"".join(rows) + bytes(fire) + bytes(hit)
    body += b"\0" * (-len(body) % 4)
    size = struct.calcsize(RMB_HEAD) + len(body)
    if size > RMB_MAX:
        raise ValueError(f"the rumble section is {size} B, over the game's {RMB_MAX} B "
                         "(weapon.h WPN_H2_RUMBLE_BYTES)")
    head = struct.pack(RMB_HEAD, b"RMB1", size, len(rows), first, len(hit) // 4, 0)
    return head + body


def unpack_rumble(section):
    """RMB1 bytes -> (rows, fire table, hit table, first); the inverse of pack_rumble"""
    magic, size, nrows, first, count, _pad = struct.unpack_from(RMB_HEAD, section, 0)
    if magic != b"RMB1" or size != len(section):
        raise ValueError("not an RMB1 section of its own size")
    at = struct.calcsize(RMB_HEAD)
    width = struct.calcsize(RMB_ROW)
    rows = [bytes(section[at + width * i:at + width * (i + 1)]) for i in range(nrows)]
    at += width * nrows
    fire_bytes = 4 * len(guns.GUNS)
    fire = bytearray(section[at:at + fire_bytes])
    hit = bytearray(section[at + fire_bytes:at + fire_bytes + 4 * count])
    return rows, fire, hit, first


def rumble_section(parts, first, count):
    """The rumble section (weapon.h wpn_h2_rumble_t): one row per distinct rumble, the firing
    rows of each kind's two triggers (two firing effects each) and the hit row of each Halo 2
    projectile record (from `first`, `count` of them) per damage slot, as cam_section"""
    table = RowTable()
    fire = bytearray([RMB_NONE] * (4 * len(parts)))
    hit = bytearray([RMB_NONE] * (4 * count))
    for k, p in enumerate(parts):
        rumble = p.get("rumble") or {}
        for t, effects in enumerate(rumble.get("fire", [])[:2]):
            for e, r in enumerate(effects[:2]):
                fire[4 * k + 2 * t + e] = table.index(_h2_rumble_row(r))
        for proj, slots in rumble.get("proj", []):
            for s, r in slots.items():
                hit[4 * (proj - first) + s] = table.index(_h2_rumble_row(r, s))
    return pack_rumble(table.rows, fire, hit, first)


LUNGE_HEAD, LUNGE_ROW = "<4sI", "<8f"   # #583 weapon.h wpn_h2_lunge_t


def lunge_section(h2):
    """#583 the lunge section (weapon.h wpn_h2_lunge_t): per kind, in mp_h2_guns.GUNS order, the autoaim angle and range, the magnetism angle and range, the melee ray length
    and the lunge strike's damage (min, lower, upper); all zero for a kind the map lacks or a tag without a lunge strike"""
    rows = []
    for g in guns.GUNS:
        gun = weapon_of(h2, g)
        lg = (gun or {}).get("lunge") or {}
        aim, eff = list(lg.get("aim") or [0.0] * 4), lg.get("effect")
        dmg = [eff["damage_min"], eff["damage_lower"], eff["damage_upper"]] if eff else [0.0] * 3
        rows.append(struct.pack(LUNGE_ROW, *aim, float(lg.get("length", 0.0)), *dmg))
    body = b"".join(rows)
    return struct.pack(LUNGE_HEAD, b"LNG1", struct.calcsize(LUNGE_HEAD) + len(body)) + body


def build(data, h2=None, tags=None, scopes=None, limits=MP_LIMITS):
    """The weapons.bin `data` with the Halo 2 kinds added, one per gun of mp_h2_guns.GUNS in table order. h2: the map's h2_weapon JSON (dict) or None; tags: the baked tag ids and
    clip lengths of each gun ({gun key: dict}, or one flat dict for the first gun); scopes: the zoom pictures' section (h2_scopes.build), None: the empty section."""
    h = read_header(data, limits)
    b = split(data, h)
    base = _Base(data, h, b)
    by_gun = _tags_by_gun(tags)
    n = len(guns.GUNS)
    parts = []
    for g in guns.GUNS:
        gun = weapon_of(h2, g)
        parts.append(_gun_parts(base, g, gun, h2, by_gun.get(g["key"], {})))
    cat = lambda field: b"".join(p[field] for p in parts)
    ws, ms = base.ws, base.ms
    # the new blocks
    nb = dict(b)
    nb["weapon"] = b["weapon"][:ws * CE_KINDS] + cat("weapon") + b["weapon"][ws * CE_KINDS:]
    nb["trigger"] = b["trigger"] + cat("trigger")
    nb["projectile"] = b["projectile"] + cat("projectile")
    armor = h2.get("hull_armor") if h2 else None
    ce_damage = ce_hull_column(b["damage"], base.ds, armor)
    ce_damage, _blasts = grenade_hull_column(ce_damage, base.ds, b, h2, armor)
    nb["damage"] = ce_damage + cat("damage")
    nb["projdmg"] = b["projdmg"] + cat("projdmg")
    nb["spatter_link"] = b["spatter_link"] + cat("spatter_link")
    nb["melee"] = b["melee"][:ms * CE_KINDS] + cat("melee") + b["melee"][ms * CE_KINDS:]
    item = cat("item")
    ammo_items = bytearray(b["item"])
    isz = struct.calcsize(ew.ITEM)
    for g in guns.GUNS:   # a Halo 2 gun on a Halo CE template: the CE gun's ammo item refills the Halo 2 gun (the CE kind is not placed in a match)
        if g.get("template") is None or weapon_of(h2, g) is None:
            continue
        for k in range(h["item_count"]):
            f = list(struct.unpack_from(ew.ITEM, ammo_items, k * isz))
            if f[2] == ew.ITEM_AMMO and f[3] == g["template"]:
                f[3] = CE_KINDS + guns.index(g)
                struct.pack_into(ew.ITEM, ammo_items, k * isz, *f)
    nb["item"] = bytes(ammo_items) + item
    tcount = h["trigger_count"]
    supers_end = 4 * tcount + 4 * h["projectile_count"]   # v18: the shock rows follow
    card_trig_at = cards_at(h)
    card_proj_at = card_trig_at + CARD_SIZE * tcount
    # v20: the detonation effect tags follow the projectile cards; a new projectile has none
    effects_at = card_proj_at + 2 * CARD_SIZE * h["projectile_count"]
    no_effect = struct.pack("<I", NONE) * (len(cat("sound_projectile")) // 4)
    nb["sound"] = (b["sound"][:4 * tcount] + cat("sound_trigger")
                   + b["sound"][4 * tcount:supers_end] + cat("sound_projectile")
                   + b["sound"][supers_end:card_trig_at] + cat("sound_shock")
                   + b["sound"][card_trig_at:card_proj_at] + cat("card_trigger")
                   + b["sound"][card_proj_at:effects_at] + cat("card_projectile")
                   + b["sound"][effects_at:] + no_effect)
    mounts = bytearray(b["mount"])
    mound = struct.calcsize(ew.MOUNT)
    for i in range(h["mount_count"]):   # the vehicle guns come after the Halo 2 kinds now
        w, = struct.unpack_from("<H", mounts, i * mound + 4)
        struct.pack_into("<H", mounts, i * mound + 4, w + n)
    nb["mount"] = bytes(mounts)
    # the header: counts, then offsets from the block sizes
    h2h = dict(h)
    h2h["weapon_count"] += n
    h2h["item_count"] += len(item) // struct.calcsize(ew.ITEM)
    h2h["trigger_count"] = base.triggers; h2h["projectile_count"] = base.projectiles; h2h["damage_count"] = base.damages
    at = HEADER_SIZE
    for name in BLOCKS:
        h2h[name + "_off"] = at
        at += len(nb[name])
    h2h["h2_off"] = at
    import h2_scopes   # #581: the zoom pictures end the file
    if scopes is not None and len(scopes) > SCOPE_MAX:
        raise ValueError(f"the zoom pictures' section is {len(scopes)} B, over the game's {SCOPE_MAX} B (weapon.h WPN_H2_SCOPE_BYTES)")
    first, count = h["projectile_count"], base.projectiles - h["projectile_count"]
    return (struct.pack(HEADER, *[h2h[name] for name in HEADER_NAMES]) + b"".join(nb[name] for name in BLOCKS) + cat("row") + vitals_row(h2) + blasts_row(h2)
            + (scopes if scopes is not None else h2_scopes.empty_section(n))
            + cam_section(parts, first, count, h2)
            + lunge_section(h2) + rumble_section(parts, first, count))


WEAPON_H = Path(__file__).resolve().parents[2] / "src" / "weapon.h"


def enabled():
    """True when src/weapon.h switches the Halo 2 kinds on (WPN_H2_ON 1): the ELF and every multiplayer weapons.bin change together."""
    import re
    m = re.search(r"^#define\s+WPN_H2_ON\s+(\d+)", WEAPON_H.read_text(encoding="utf-8"), re.M)
    return bool(m and int(m.group(1)))


# #577: the seat rule level.c follows for a flag or ball carrier on a Halo 2 arena (MP_H2_CARRIER_SEATS) comes from these tags' weapon flags (weap +0x12C, Halo 2 decomp
# weapons.cpp:100-136): bit 3 must be readied, bit 20 refused from a driver seat, bit 21 refused from a gunner seat (function_c92c0, function_101380 / function_1013e0).
# Every arena carries 0x00340058 (flag) and 0x003400D8 (ball); a map whose tags drop one of the three bits stops the bake, so the game never follows a rule its map does not have.
CARRIER_TAGS = ("objects\\weapons\\multiplayer\\flag\\flag", "objects\\weapons\\multiplayer\\ball\\ball")
CARRIER_FLAGS_AT = 0x12C
CARRIER_BITS = (1 << 3) | (1 << 20) | (1 << 21)
CARRIER_NO_MELEE = 1 << 9      # prevents melee: clear on every arena (Halo 2 unit_action_melee_attack), so both carriers melee


def carrier_check(m, h2_name):
    for name in CARRIER_TAGS:
        hit = [t for t in m.tags if t[0] == "weap" and t[4] == name]
        if not hit:
            raise ValueError(f"{h2_name}: no {name} weapon tag, the carrier's seat rule has no source")
        word = struct.unpack_from("<I", m.m, m.off(hit[0][2]) + CARRIER_FLAGS_AT)[0]
        if word & CARRIER_BITS != CARRIER_BITS:
            raise ValueError(f"{h2_name}: {name} weapon flags 0x{word:08X} lack bits 3 / 20 / 21; level.c MP_H2_CARRIER_SEATS no longer matches the map")
        if word & CARRIER_NO_MELEE:
            raise ValueError(f"{h2_name}: {name} weapon flags 0x{word:08X} set prevents melee (bit 9); level.c flag_melee / ball_melee no longer match the map")


def h2_data(h2_name):
    """The map's h2_weapon dict for the Halo 2 guns of mp_h2_guns.GUNS (the shape h2_weapon.py writes as JSON)."""
    import h2map
    with h2map.H2Map(h2map.find_map(h2_name + ".map")) as m:
        carrier_check(m, h2_name)
        table = h2_weapon.damage_table(m)
        sp = h2_weapon.spartan(m)
        return dict(map=h2_name, spartan=sp, weapons=[h2_weapon.read_weapon(m, g["weapon"], table, sp) for g in guns.GUNS], damage_table=table,
                    grenades=h2_weapon.grenades(m, table))


def apply(host, weapons_bin, hosted):
    """Adds the Halo 2 kinds to the weapons.bin of the multiplayer map folder `host`. hosted: the Halo 2 maps played in this folder (mp_maps.MP_H2_HOSTED);
    each gun is the same on all of them (checked here), none: the empty records. Returns the new size."""
    guns.check()
    path = Path(weapons_bin)
    data = path.read_bytes()
    import h2map
    found = [h2_data(n) for n in hosted if h2map.find_map(n + ".map") is not None]   # a map that is not extracted: no Halo 2 gun, the empty records
    for other in found[1:]:
        if (other["weapons"], other["spartan"], other["grenades"]) != (found[0]["weapons"], found[0]["spartan"], found[0]["grenades"]):
            raise ValueError(f"{host}: the hosted Halo 2 maps {hosted} do not agree on the guns")
    scopes = None
    if found:   # #581: the zoom pictures of the first hosted map (the hosted maps agree on the guns)
        import h2_scopes
        with h2map.H2Map(h2map.find_map(found[0]["map"] + ".map")) as m:
            scopes = h2_scopes.build(m, [g["key"] for g in guns.GUNS])[0]
    h2 = dict(found[0], hull_armor=turret_armor([f["map"] for f in found])) if found else None
    out = build(data, h2, tags_for(host), scopes)
    path.write_bytes(out)
    return len(out)


def tags_for(host):
    """The baked tag ids of each gun in the map folder, {gun key: tags}: its own tag, the first person and pickup models, the animation graph, the slot frame counts and the
    sounds (mp_h2_assets.weapon_tags). A map folder without a Halo 2 arena whose map is extracted gets none: the empty records, no model."""
    import mp_h2_assets
    return mp_h2_assets.weapon_tags(host) if mp_h2_assets.arena_of(host) else {}


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src"); ap.add_argument("dst")
    ap.add_argument("--json", help="the map's h2_weapon JSON; without it the map has no Halo 2 gun")
    args = ap.parse_args(argv)
    data = Path(args.src).read_bytes()
    h2 = json.loads(Path(args.json).read_text()) if args.json else None
    out = build(data, h2)
    Path(args.dst).write_bytes(out)
    print(f"{args.dst}: {len(data)} -> {len(out)} B ({len(out) - len(data):+d})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
