#!/usr/bin/env python3
"""Bake the object-attached looping sounds of the gameplay vehicles of one map (vehicles spec F7, docs/AUDIO.md "Vehicle sound") and, since DCVF
version 3, of its placed machines and controls (docs/AUDIO.md "Machine and control loops").

  python tools/assets/vehicle_audio.py --map a30 [--plan]
      --plan   census only: no audio is converted, nothing is written

Only a map with gameplay vehicles (build_map.has_vehicles: campaign module VEHICLES = True, or an F15.v multiplayer vehicle map) gets their loops; a map without them (a10: its
ships are cutscene cards) gets only the loops of its machines and controls, and a map with neither is left alone: any earlier output of this tool
is removed.  A machine type is a machine or control tag with an `lsnd` attachment that the scenario places: the loops share the vehicles' voices.

What OpenCE does and what is baked (<OpenCE checkout>/source):
  objects/objects.c attachments_new :3272-3370   every `lsnd` attachment of an object tag becomes a game_looping_sound with the attachment's
        marker and its primary scale function (function reference - 1, NONE = always audible at scale 1)
  sound/game_sound.c game_looping_sound_new :357-395, update_potentially_audible_looping_sound :1183-1300   the sound is serviced while its
        function is active (object_get_function_value: the function's `active` flag); scale = the function's output
  objects/objects.c object_compute_function_values :5144-5290 + object_get_function_value :1548-1580   the function chain (periodic one/zero,
        scale by an incoming or outgoing value, invert, add, scale result, transition curve, bounds, scale by, turn off with)
  units/vehicles.c vehicle_export_function_values :608-790, units/units.c unit_export_function_values :1130-1215   the incoming values
  sound/sound_manager.c update_channel_for_looping_sound :2882-3080   gain = track gain x ((one - zero) x scale + zero) x gain modifier x
        permutation gain, pitch = ((one - zero) x scale + zero) x random pitch, played by the pitch range whose bend bounds hold it

Output (assets_build/<map>/):
  sfx/vehsfx.bin                'DCVF' tables the runtime reads (src/vehsound.c; staged: sfx/*.bin; never any json on the disc)
  sfx/play_blocks_vehsfx.json   the play blocks vehl<n> (loops, per set of BSPs that have the vehicle) and vehs0 (scripted one-shots that
                                the sound pak cannot play: stereo or over 65534 samples); read by sfx_areas.py (build step `vehicle-audio`, before `sfx`)
  vehicle_audio/loops.bin       baked clips (mono AICA ADPCM, at most 65534 samples)   PC only
  vehicle_audio/vehicle_audio_report.json                                               PC only

Departures (all Dreamcast: the AICA loop counter is 16 bit, only two free loop voices, 2 MB sound RAM): one track per lsnd (the first one that
has audio; the Warthog's second engine layer and the dropship's second loop are left out), one version of one pitch range per sound
(the range whose natural pitch is nearest the middle of the pitch the function sweeps; the runtime plays it at pitch / natural pitch),
mono (the Pelican wind is a stereo pair, mixed down), a loop longer than 65534 samples at its rate is cut (covydrop: 10.6 s become 8.9 s),
no start or end sound.  The runtime gives the ships two voices in all (nearest wins).

DCVF (little endian, rows 4 byte aligned):
  header 36   'DCVF', version u16 (1), type_count, att_count, fn_count, loop_count, block_count u16, offsets u32 x 5: types, atts, fns, loops,
              blocks
  type 20     modes u8[4][3] (the incoming values a..d: object function in, unit function in, vehicle function in, tag enum order), att_first u16,
              att_count u8, fn_count u8, fn_first u16, vehicle_type u8, pad u8     one row per vehicle palette entry (= the vehicles.bin type)
  fn 24       flags u16 (bit0 invert, bit1 additive, bit2 does not deactivate below the lower bound), wave u8 (0 one, 1 zero), transition u8
              (0 linear, early, very early, late, very late, cosine), bounds u8 (0 clip, 1 clip and normalize, 2 scale to fit), scale_by,
              add, scale_result s8 (FunctionScaleBy: 0 none, 1..4 a..d in, 5..8 a..d out), turn_off s8 (function index or -1), 3 pad,
              lower, upper, scale f32
  att 56      lsnd_tag u32 (review), loop s16 (index into loops, -1 no clip), marker s16 (DCMD marker index, -1 = node 0 origin), function s8
              (-1 none, else 0..3), track_flags u8 (bit0 fade in at start, bit1 fade out at stop), tier u8 (version 3: the sound class priority of
              the loop's snd!, sound_classes.c: vehicle_engine 3, device_door 2, device_machinery 1; a version 1 or 2 file has 0 = every attachment
              a vehicle engine), pad u8, then f32: gain (track gain x gain
              modifier x permutation gain), zero_gain, one_gain, natural_pitch, zero_pitch, one_pitch, min_dist, max_dist, fade_in, fade_out (s),
              max_bend
  loop 8      block u16 (index into blocks), entry u16 (clip inside that block), rate u16 (baked), pad u16
  block 16    char[16] play block name
  shot 24     (version 2) two rows per type, kind 0 the vehi `suspension sound`, kind 1 its `crash sound` (units/vehicles.c update_suspension :1729,
              create_crashing_effects :1795, object_impulse_sound_new at the impulse scale): snd tag u32 (0xFFFFFFFF none), then f32 base gain
              (random gain modifier), zero_gain, one_gain (the scale's gain lerp), min_dist, max_dist.  The runtime pins the tags at level load.
  version 2 header 40: version 1's plus a sixth offset (shots); version 1 files (no shots) still read.
  version 3 header 48: version 2's plus the machine table (offset, count).  Its type rows after the vehicle palette rows are the machine types
              (vehicle_type 0xFF, modes[i][2] = the DeviceIn enum index of incoming value i; the shot rows are NONE); mach 8: machine or control TAG
              index u32 (the key campaign/devfx.bin rows carry), type row u16, pad u16.
  actor types (the sentinel's hum, docs/AUDIO.md "Sentinel hum"): type rows of vehicle_type 0xFE after the machine types, modes[i] = [object, unit, biped] enum indices of incoming
              value i (alive, aiming change, flying velocity: objects.c :2362, units.c :1154, bipeds.c :982); the machine table's `tag` of such a row is the unit's MODEL tag (the
              spawn rows' model_tag). A bipd tag with an lsnd attachment that an encounter's squad or a free biped places, the BSPs of those placements (the encounter's bsp index).
"""
import argparse
import json
import math
import os
import re
import shutil
import struct
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import bake_limits  # total threads of all bakes <= cpu - reserve

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

MAGIC = b"DCVF"
VERSION = 2
HEADER = struct.Struct("<4s6H6I")
HEADER_V1 = struct.Struct("<4s6H5I")
HEADER_V3 = struct.Struct("<4s6H8I")
MACH = struct.Struct("<IHH")
SHOT = struct.Struct("<I5f")
NONE32 = 0xFFFFFFFF
TYPE = struct.Struct("<12BHBBHBB")
FN = struct.Struct("<H3B4b3x3f")
ATT = struct.Struct("<IhhbBBB11f")
LOOP = struct.Struct("<4H")
BLOCK_BYTES = 16
for _s, _n in ((HEADER, 40), (HEADER_V1, 36), (HEADER_V3, 48), (TYPE, 20), (FN, 24), (ATT, 56), (LOOP, 8), (SHOT, 24), (MACH, 8)):
    assert _s.size == _n, (_s.format, _s.size, _n)

NONE16 = -1
BLOCK_LOOP, BLOCK_ONESHOT = "vehl", "vehs"
OWN_BLOCK = re.compile(r"^veh[ls]\d+$")
# Halo: DCE DEPARTURE, no CE source (neither CE nor OpenCE has a horn). The Warthog horn is the Halo 2 lsnd
# sound\vehicles\warthog\warthog_horn\warthog_horn (shared.map, parsed 2026-10-29: refs horn_loop\in then horn_loop\loop, no out sound):
# snd! horn_loop\in (44100 Hz mono Xbox ADPCM, 6048 B, 0.24 s) and horn_loop\loop (same format, 50760 B, 2.05 s). Baked as the play block vehh0
# at AICA ADPCM 11025 Hz: the loop in the block vehh0, the one-shot "in" in vehh1 (sfx_areas refuses a block that mixes loops and one-shots); read by
# src/vehsound.c vehsound_horn. The blocks are the side file's, so vehsfx.bin is unchanged.
HORN_LOOP_BLOCK, HORN_IN_BLOCK = "vehh0", "vehh1"
HORN_SNDS = (r"sound\vehicles\warthog\warthog_horn\horn_loop\in", r"sound\vehicles\warthog\warthog_horn\horn_loop\loop")
HORN_TAG_BASE = 0x4F570000   # synthetic sfx tags (h2snd.TAG_BASE is 0x4F560000 for the voices)
HORN_RATE = 11025            # the AICA rate of the other one-shot vehicle clips (bake_oneshot max_rate)
SOUND_DIR = "vehicle_audio"
SIDE_FILE = "play_blocks_vehsfx.json"
BANK = "vehsfx.bin"
ONESHOT_PREFIX = "sound\\sfx\\vehicles\\"
UNPLAYABLE_SAMPLES = 65534
MAX_ATT = 4        # src/vehsound.h VEHSND_MAX_ATT: the Pelican has three
MAX_FN = 4         # NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS
MAX_TYPES = 32     # src/vehsound.h VEHSND_MAX_TYPES: the vehicle palette (12) then the machine types
MACHINE = 0xFF     # src/vehsound.h VEHSND_VT_MACHINE
ACTOR = 0xFE       # src/vehsound.h VEHSND_VT_ACTOR: the sentinel's biped (docs/AUDIO.md "Sentinel hum")
OBJ_ALIVE, UNIT_AIMING_CHANGE, BIPED_FLYING_VELOCITY = 18, 3, 1   # src/vehsound.h VEHSND_OBJ_ALIVE, VEHSND_UNIT_AIMING_CHANGE, VEHSND_BIPED_FLYING_VELOCITY (tests/test_sentinel_hum.py reads them from the schema)
TIER_DEFAULT = 3   # an attachment whose sound class is unknown: a vehicle engine

# Modes of the incoming values the runtime evaluates (src/vehsound.c vehsound_mode_value); the enum order of the tags
# (halotags ObjectFunctionIn / UnitFunctionIn / VehicleFunctionIn).  A function chain an attachment uses that reads any other mode
# fails the build instead of playing at a guessed volume.
SUPPORTED_VEHICLE_MODES = {"none", "speed absolute", "speed forward", "speed backward", "crouch", "jump", "hover", "thrust", "engine hack",
                           "wingtip contrail new"}
SUPPORTED_UNIT_MODES = {"none", "driver seat power", "gunner seat power"}
SUPPORTED_OBJECT_MODES = {"none"}
WAVES = ("one", "zero")
SCALE_BY = ("none", "a in", "b in", "c in", "d in", "a out", "b out", "c out", "d out")
# The tag enum DeviceIn (devices/devices.c device_export_function_values :273-345) and what src/vehsound.c vehsound_device_mode_value computes.
# `locked` is not computed: a chain that reads it fails the build.
DEVICE_MODES = ("none", "power", "change in power", "position", "change in position", "locked", "delay")
SUPPORTED_DEVICE_MODES = {"none", "power", "change in power", "position", "change in position", "delay"}
MACHINE_KINDS = (("machines", "machine palette"), ("controls", "control palette"))   # light fixtures are not in the campaign's machine table: no device, no loop
# An actor type (the sentinel's biped): incoming value i = the object, unit and biped function modes of slot i, the later one writing it (objects.c :2362 object_export_function_values,
# units.c :1154 unit_export_function_values, bipeds.c :982 biped_export_function_values). The runtime computes alive, aiming change and flying velocity only.
SUPPORTED_ACTOR_MODES = (("none", "alive"), ("none", "aiming change"), ("none", "flying velocity"))   # object, unit, biped
ACTOR_UNITS = "\\sentinel\\"   # the unit tags with a hum: characters\sentinel\sentinel (the monitor's loops read periodic functions the runtime does not evaluate)
# sound/sound_classes.c sound_classes[] priority (sound_manager.c sound_preempts_sound :2138-2166 ranks by it first), by the snd! `sound class` name.
# OpenCE sound/sound_classes.c sound_class_names[] (the class index, stored + 1 in a version 3 attachment row's pad byte: src/sndclass.h, hs sound_class_set_gain)
SOUND_CLASS_NAMES = ("projectile_impact", "projectile_detonation", "", "", "weapon_fire", "weapon_ready", "weapon_reload", "weapon_empty", "weapon_charge", "weapon_overheat",
                     "weapon_idle", "", "", "object_impacts", "particle_impacts", "slow_particle_impacts", "", "", "unit_footsteps", "unit_dialog", "", "", "vehicle_collision",
                     "vehicle_engine", "", "", "device_door", "device_force_field", "device_machinery", "device_nature", "device_computers", "", "music", "ambient_nature",
                     "ambient_machinery", "ambient_computers", "", "", "", "first_person_damage", "", "", "", "", "scripted_dialog_player", "scripted_effect",
                     "scripted_dialog_other", "scripted_dialog_force_unspatialized", "", "", "game_event")
SOUND_CLASS_PRIORITY = {"projectile impact": 4, "projectile detonation": 5, "weapon fire": 4, "weapon ready": 4, "weapon reload": 4, "weapon empty": 4,
                        "weapon charge": 4, "weapon overheat": 4, "weapon idle": 4, "object impacts": 3, "particle impacts": 3, "slow particle impacts": 3,
                        "unit footsteps": 3, "unit dialog": 3, "vehicle collision": 3, "vehicle engine": 3, "device door": 2, "device force field": 2,
                        "device machinery": 1, "device nature": 1, "device computers": 1, "music": 2, "ambient nature": 1, "ambient machinery": 1,
                        "ambient computers": 1}


# ---------------------------------------------------------------------------------------------------------------------------------------
# the file: pack / unpack on plain dicts (testable without any tag)

def pack(model):
    """model dict -> vehsfx.bin bytes.  model: blocks [name], loops [dict(block, entry, rate)], types [dict(modes [[o,u,v] x 4], att_first,
    att_count, fn_first, fn_count, vehicle_type)], fns [dict(...)], atts [dict(...)]."""
    types, fns, atts, loops, blocks = model["types"], model["fns"], model["atts"], model["loops"], model["blocks"]
    for name in blocks:
        if not re.match(r"^[a-z0-9_]{1,15}$", name):
            raise ValueError(f"bad block name {name!r}")
    for t in types:
        if len(t["modes"]) != 4 or any(len(m) != 3 or not all(0 <= x < 256 for x in m) for m in t["modes"]):
            raise ValueError("a type holds the three modes of the incoming values a..d")
        if t["att_count"] > MAX_ATT or t["fn_count"] > MAX_FN:
            raise ValueError(f"at most {MAX_ATT} sound attachments and {MAX_FN} functions per vehicle")
        if t["att_first"] + t["att_count"] > len(atts) or t["fn_first"] + t["fn_count"] > len(fns):
            raise ValueError("type rows outside the tables")
    version = 3 if "machines" in model else VERSION
    if len(types) > MAX_TYPES:
        raise ValueError(f"at most {MAX_TYPES} type rows")
    out = bytearray(HEADER_V3.size if version == 3 else HEADER.size)
    offsets = []

    def table(rows, struct_, make):
        while len(out) % 4:
            out.append(0)
        offsets.append(len(out))
        for r in rows:
            out.extend(make(struct_, r))

    table(types, TYPE, lambda s, t: s.pack(*[x for m in t["modes"] for x in m], t["att_first"], t["att_count"], t["fn_count"], t["fn_first"],
                                            t["vehicle_type"], 0))
    table(atts, ATT, lambda s, a: s.pack(a["lsnd"], a["loop"], a["marker"], a["function"], a["track_flags"], a.get("tier", TIER_DEFAULT) if version == 3 else 0, a.get("sclass", 0) if version == 3 else 0,
                                         a["gain"], a["zero_gain"], a["one_gain"],
                                         a["natural_pitch"], a["zero_pitch"], a["one_pitch"], a["min_dist"], a["max_dist"], a["fade_in"],
                                         a["fade_out"], a["max_bend"]))
    table(fns, FN, lambda s, f: s.pack(f["flags"], f["wave"], f["transition"], f["bounds"], f["scale_by"], f["add"], f["scale_result"], f["turn_off"],
                                       f["lower"], f["upper"], f["scale"]))
    table(loops, LOOP, lambda s, l: s.pack(l["block"], l["entry"], l["rate"], 0))
    table(blocks, struct.Struct("16s"), lambda s, b: s.pack(b.encode()))
    shots = model.get("shots") or [dict(tag=NONE32, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0)] * (2 * len(types))
    if len(shots) != 2 * len(types):
        raise ValueError("two shot rows (suspension, crash) per type")
    table(shots, SHOT, lambda s, r: s.pack(r["tag"], r["gain"], r["zero_gain"], r["one_gain"], r["min_dist"], r["max_dist"]))
    if version == 3:
        machines = model["machines"]
        for r in machines:
            if not 0 <= r["type"] < len(types) or types[r["type"]]["vehicle_type"] not in (MACHINE, ACTOR):
                raise ValueError("a machine row names a type row that is not a machine or an actor type")
        table(machines, MACH, lambda s, r: s.pack(r["tag"], r["type"], 0))
    while len(out) % 4:
        out.append(0)
    if version == 3:
        HEADER_V3.pack_into(out, 0, MAGIC, 3, len(types), len(atts), len(fns), len(loops), len(blocks), *offsets, len(machines))
    else:
        HEADER.pack_into(out, 0, MAGIC, VERSION, len(types), len(atts), len(fns), len(loops), len(blocks), *offsets)
    return bytes(out)


def unpack(data):
    """bytes -> the dict pack() takes.  Refuses another magic or version and any table outside the file (the Python mirror of vehsound_load)."""
    if len(data) < HEADER_V1.size:
        raise ValueError("vehsfx.bin: truncated header")
    version = struct.unpack_from("<H", data, 4)[0]
    if data[:4] != MAGIC or version not in (1, 2, 3) or (version == 2 and len(data) < HEADER.size) or (version == 3 and len(data) < HEADER_V3.size):
        raise ValueError(f"vehsfx.bin: bad magic or version {data[:4]!r} {version}")
    hdr = HEADER_V3 if version == 3 else HEADER if version == 2 else HEADER_V1
    magic, version, nt, na, nf, nl, nb, *offs = hdr.unpack_from(data, 0)
    nm, off_mach = 0, 0
    if version == 3:
        off_mach, nm = offs[6], offs[7]
        offs = offs[:6]
    sizes = (TYPE.size * nt, ATT.size * na, FN.size * nf, LOOP.size * nl, BLOCK_BYTES * nb) + ((SHOT.size * 2 * nt,) if version >= 2 else ())
    if version == 3 and (off_mach < hdr.size or off_mach % 4 or off_mach + MACH.size * nm > len(data)):
        raise ValueError("vehsfx.bin: the machine table lies outside the file")
    for o, n in zip(offs, sizes):
        if o < hdr.size or o % 4 or o + n > len(data):
            raise ValueError("vehsfx.bin: a table lies outside the file")
    types, atts, fns, loops = [], [], [], []
    for i in range(nt):
        r = TYPE.unpack_from(data, offs[0] + TYPE.size * i)
        types.append(dict(modes=[list(r[3 * k:3 * k + 3]) for k in range(4)], att_first=r[12], att_count=r[13], fn_count=r[14], fn_first=r[15],
                          vehicle_type=r[16]))
    keys = ("lsnd", "loop", "marker", "function", "track_flags", "tier", "pad", "gain", "zero_gain", "one_gain", "natural_pitch", "zero_pitch", "one_pitch",
            "min_dist", "max_dist", "fade_in", "fade_out", "max_bend")
    for i in range(na):
        row = dict(zip(keys, ATT.unpack_from(data, offs[1] + ATT.size * i)))
        sclass = row.pop("pad")
        if version == 3 and sclass:
            row["sclass"] = sclass          # the OpenCE sound class index + 1 (hs sound_class_set_gain); absent: a vehicle engine
        if version < 3:
            del row["tier"]                 # none in the file: the runtime reads every attachment as a vehicle engine
        atts.append(row)
    fkeys = ("flags", "wave", "transition", "bounds", "scale_by", "add", "scale_result", "turn_off", "lower", "upper", "scale")
    for i in range(nf):
        fns.append(dict(zip(fkeys, FN.unpack_from(data, offs[2] + FN.size * i))))
    for i in range(nl):
        b, e, rate, _ = LOOP.unpack_from(data, offs[3] + LOOP.size * i)
        loops.append(dict(block=b, entry=e, rate=rate))
    blocks = [data[offs[4] + BLOCK_BYTES * i:offs[4] + BLOCK_BYTES * (i + 1)].rstrip(b"\0").decode() for i in range(nb)]
    out = dict(blocks=blocks, loops=loops, types=types, fns=fns, atts=atts)
    if version == 3:
        out["machines"] = [dict(zip(("tag", "type"), MACH.unpack_from(data, off_mach + MACH.size * i)[:2])) for i in range(nm)]
    if version >= 2:
        skeys = ("tag", "gain", "zero_gain", "one_gain", "min_dist", "max_dist")
        out["shots"] = [dict(zip(skeys, SHOT.unpack_from(data, offs[5] + SHOT.size * i))) for i in range(2 * nt)]
    return out


# ---------------------------------------------------------------------------------------------------------------------------------------
# the census (halotags): which attachments exist, which function they read, what the sound tags say

def enum_index(options, name, what):
    if name not in options:
        raise ValueError(f"{what}: {name!r} is not one of {list(options)}")
    return list(options).index(name)


def function_rows(v, defs, path):
    """The object's function block (at most four) as DCVF fn dicts, plus a note list.  Anything the runtime does not evaluate (a periodic
    function other than one / zero, a period input, wobble, square wave, steps, sawtooth) is an error: the sound functions of the vehicles
    use none of it, and a silent approximation would be a guess."""
    return [function_row(f, defs, f"{path} function {i}") for i, f in enumerate(v["functions"])]


def function_row(f, defs, what):
    """One object function as a DCVF fn dict (function_rows)."""
    transitions = defs["FunctionType"]["options"]
    bounds = defs["FunctionBoundsMode"]["options"]
    if f["function"] not in WAVES:
        raise ValueError(f"{what}: periodic function {f['function']!r} is not evaluated by the runtime (one and zero only)")
    if f["scale period by"] != "none" or f["wobble magnitude"] or f["square wave threshold"] or f["step count"] > 1 or f["sawtooth count"]:
        raise ValueError(f"{what}: period input, wobble, square wave, steps or sawtooth are not evaluated by the runtime")
    return dict(flags=int(f["flags"]) & 7, wave=WAVES.index(f["function"]), transition=enum_index(transitions, f["map to"], what),
                bounds=enum_index(bounds, f["bounds mode"], what), scale_by=enum_index(SCALE_BY, f["scale function by"], what),
                add=enum_index(SCALE_BY, f["add"], what), scale_result=enum_index(SCALE_BY, f["scale result by"], what),
                turn_off=int(f["turn off with"]), lower=float(f["bounds"][0]), upper=float(f["bounds"][1]),
                scale=float(f["scale by"]))


def incoming_modes(v, defs):
    """modes[i] = [object, unit, vehicle] enum indices of the incoming value i (a..d), and their names."""
    obj, unit, veh = (defs[k]["options"] for k in ("ObjectFunctionIn", "UnitFunctionIn", "VehicleFunctionIn"))
    names, modes = [], []
    for letter in "abcd":
        o, u, w = v[f"{letter} in"], v[f"unit {letter} in"], v[f"vehicle {letter} in"]
        names.append((o, u, w))
        modes.append([enum_index(obj, o, f"{letter} in"), enum_index(unit, u, f"unit {letter} in"), enum_index(veh, w, f"vehicle {letter} in")])
    return modes, names


def dependencies(fns, start):
    """The functions and the incoming values (0..3 = a..d) the chain of function `start` reads (objects.c object_compute_function_values)."""
    seen, incoming, todo = set(), set(), [start]
    while todo:
        k = todo.pop()
        if k in seen or not 0 <= k < len(fns):
            continue
        seen.add(k)
        f = fns[k]
        for ref in (f["scale_by"], f["add"], f["scale_result"]):
            if 1 <= ref <= 4:
                incoming.add(ref - 1)
            elif ref >= 5:
                todo.append(ref - 5)
        if f["turn_off"] >= 0:
            todo.append(f["turn_off"])
    return seen, incoming


def check_modes(path, fns, start, names):
    """Raise when the chain of function `start` reads an incoming value whose mode the runtime does not compute."""
    _, incoming = dependencies(fns, start)
    bad = []
    for i in sorted(incoming):
        o, u, w = names[i]
        for mode, ok in ((o, SUPPORTED_OBJECT_MODES), (u, SUPPORTED_UNIT_MODES), (w, SUPPORTED_VEHICLE_MODES)):
            if mode not in ok:
                bad.append(f"{'abcd'[i]} in = {mode!r}")
    if bad:
        raise ValueError(f"{path}: the sound function reads incoming values the runtime does not compute: {', '.join(bad)}")


def snd_numbers(node, cls_options):
    """The numbers of a snd! tag the loop needs (sound_manager.c update_channel_for_looping_sound)."""
    import ambient_bank as ab
    cls = node["sound class"]
    cls = cls_options[cls] if isinstance(cls, int) and cls < len(cls_options) else cls
    mn, mx = ab.snd_distances(node["minimum distance"], node["maximum distance"], cls)
    gm = node["random gain modifier"]
    gm = gm[0] if isinstance(gm, tuple) else gm
    priority = SOUND_CLASS_PRIORITY.get(str(cls).replace("_", " "), TIER_DEFAULT)
    name = str(cls).replace(" ", "_")
    sclass = SOUND_CLASS_NAMES.index(name) + 1 if name and name in SOUND_CLASS_NAMES else 0   # 0: unknown, read as a vehicle engine
    return dict(priority=priority, sclass=sclass, min_dist=float(mn), max_dist=float(mx), base_gain=float(gm), zero_gain=float(node["zero gain modifier"]),
                one_gain=float(node["one gain modifier"]), zero_pitch=float(node["zero pitch modifier"]),
                one_pitch=float(node["one pitch modifier"]), max_bend=float(node["maximum bend per second"]),
                ranges=[float(r["natural pitch"]) for r in node["pitch ranges"]])


def pick_range(naturals, zero_pitch, one_pitch):
    """Index of the pitch range whose natural pitch is nearest (in ratio) the middle of the pitch the function sweeps.  The runtime plays the
    clip at pitch / natural pitch (sound_manager.c: properties.pitch = pitch x pitch_range->playback_rate, playback rate = 1 / natural)."""
    lo, hi = sorted((max(zero_pitch, 1e-3), max(one_pitch, 1e-3)))
    mid = math.sqrt(lo * hi)
    return min(range(len(naturals)), key=lambda i: abs(math.log(max(naturals[i], 1e-3) / mid)))


def census(m, name, index, boxes, report):
    """Everything the map says about vehicle sound, without any audio.  Returns dict(types, fns, atts, placements_bsps, loops_wanted, oneshots)."""
    import export_vehicles as ev
    import halotags as ht
    scn = m.find("scnr")[0].node
    defs = ht.schema().defs
    cls_options = defs["SoundClass"]["options"]
    models_pak = (ROOT / "assets_build" / name / "models.pak").read_bytes()
    areas = [e["structure bsp"].path.split("\\")[-1] for e in scn["structure bsps"]]
    used_bsps = {}                                # palette type -> set of area names with a placement
    extra_mask = ev.ship_extra_masks(scn, name)    # J2b: BSPs a script flies a ship into besides the one it is placed in (export_vehicles.py)
    for pl in scn["vehicles"]:
        mask = 0
        pos = tuple(pl["position"])
        for b, box in enumerate(boxes):
            if box is not None and bool(((box[0] - 0.5 <= pos) & (pos <= box[1] + 0.5)).all(1).any()):
                mask |= 1 << b
        extra = extra_mask.get(int(pl["name"]), 0)
        names = {areas[b] for b in range(len(areas)) if (mask == 0 or (mask | extra) >> b & 1) and areas[b] in index}   # no BSP holds it: any may
        used_bsps.setdefault(int(pl["type"]), set()).update(names)
    types, fns_all, atts_all, snds, shots = [], [], [], {}, []
    for k, entry in enumerate(scn["vehicle palette"]):
        tag = entry["name"].tag
        v = tag.node
        modes, mode_names = incoming_modes(v, defs)
        vtype = v["vehicle type"]
        vtype = ev.VEHICLE_TYPES.index(vtype) if vtype in ev.VEHICLE_TYPES else int(vtype)
        row = dict(modes=modes, att_first=len(atts_all), att_count=0, fn_first=len(fns_all), fn_count=0, vehicle_type=vtype, path=tag.path)
        sounds = []
        if k in used_bsps:
            dcmd_names, _, _, _ = ev.dcmd_tables(models_pak, v["model"].tag.index)
            sounds = ev.sound_attachments(v, dcmd_names)
        if sounds:
            # 9c P5a: only the functions the sound chains read must be evaluable, as for the machines (machine_function_rows): the b40 / c40 Wraith's function 3 is a periodic
            # 'jitter' no sound attachment reads; the rest of the block is inert rows (the runtime evaluates only the chains of the attachments)
            refs = raw_function_refs(v, tag.path)
            needed = set()
            for s in sounds:
                if 0 <= s["function"] < len(refs): needed |= dependencies(refs, s["function"])[0]
            fns = machine_function_rows(v, defs, tag.path, needed)
            if len(sounds) > MAX_ATT:
                raise ValueError(f"{tag.path}: {len(sounds)} lsnd attachments, the runtime keeps {MAX_ATT}")
            row["fn_count"] = len(fns)
            fns_all.extend(fns)
            for s in sounds:
                if s["function"] >= len(fns):
                    raise ValueError(f"{tag.path}: attachment function {s['function']} but the tag has {len(fns)} functions")
                if s["function"] >= 0:
                    check_modes(tag.path, fns, s["function"], mode_names)
                lsnd = m.tags[s["lsnd"]].node
                track = None
                for t in lsnd["tracks"]:
                    if t["loop"]:
                        track = t
                        break
                att = dict(lsnd=s["lsnd"], path=s["path"], function=s["function"], marker=s["marker_index"], marker_name=s["marker"], type=k,
                           track=None, bsps=sorted(used_bsps[k]), skipped_tracks=0)
                if track is not None:
                    att["track"] = dict(snd=track["loop"].tag.index, snd_path=track["loop"].tag.path, flags=int(track["flags"]) & 3,
                                        gain=float(track["gain"]), fade_in=float(track["fade in duration"]), fade_out=float(track["fade out duration"]))
                    att["skipped_tracks"] = sum(1 for t in lsnd["tracks"] if t["loop"]) - 1
                    snds[att["track"]["snd"]] = snd_numbers(track["loop"].tag.node, cls_options)
                    att["priority"] = snds[att["track"]["snd"]]["priority"]; att["sclass"] = snds[att["track"]["snd"]]["sclass"]
                atts_all.append(att)
            row["att_count"] = len(sounds)
        types.append(row)
        for field in ("suspension sound", "crash sound"):   # update_suspension :1729, create_crashing_effects :1795
            dep = v[field] if field in v else None
            if dep and k in used_bsps:
                n = snd_numbers(dep.tag.node, cls_options)
                shots.append(dict(tag=dep.tag.index, path=dep.tag.path, gain=n["base_gain"], zero_gain=n["zero_gain"], one_gain=n["one_gain"],
                                  min_dist=n["min_dist"], max_dist=n["max_dist"]))
            else:
                shots.append(dict(tag=NONE32, path=None, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0))
    return dict(types=types, fns=fns_all, atts=atts_all, snds=snds, areas=areas, shots=shots)


def device_modes(v):
    """modes[i] = [0, 0, DeviceIn index] of incoming value i (a..d) and the (object mode, device mode) names: devices.c device_export_function_values
    fills the slot from the device mode when it is not none, the object mode (object_export_function_values) otherwise."""
    modes, names = [], []
    for letter in "abcd":
        o, d = v[f"{letter} in"], v[f"device {letter} in"]
        names.append((o, d))
        modes.append([0, 0, enum_index(DEVICE_MODES, d, f"device {letter} in")])
    return modes, names


def raw_function_refs(v, path):
    """The scale / add / result references and the turn-off link of every function of the tag, without checking the periodic function: only the functions a
    sound chain reads must be evaluable (a holo display's noise and jitter functions are for its shader)."""
    return [dict(scale_by=enum_index(SCALE_BY, f["scale function by"], f"{path} function {i}"), add=enum_index(SCALE_BY, f["add"], f"{path} function {i}"),
                 scale_result=enum_index(SCALE_BY, f["scale result by"], f"{path} function {i}"), turn_off=int(f["turn off with"]))
            for i, f in enumerate(v["functions"])]


def machine_function_rows(v, defs, path, needed):
    """Every function of the tag as a fn row; the ones outside `needed` (the chains of the sound attachments) are inert."""
    inert = dict(flags=0, wave=0, transition=0, bounds=0, scale_by=0, add=0, scale_result=0, turn_off=-1, lower=0.0, upper=1.0, scale=0.0)
    return [function_row(f, defs, f"{path} function {i}") if i in needed else dict(inert) for i, f in enumerate(v["functions"])]


def check_machine_modes(path, refs, start, names):
    """Raise when the chain of function `start` reads an incoming value whose mode the runtime does not compute (object modes: none only; device modes:
    DeviceIn except `locked`)."""
    _, incoming = dependencies(refs, start)
    bad = []
    for i in sorted(incoming):
        o, d = names[i]
        if o not in SUPPORTED_OBJECT_MODES and d == "none":
            bad.append(f"{'abcd'[i]} in = {o!r}")
        if d not in SUPPORTED_DEVICE_MODES:
            bad.append(f"device {'abcd'[i]} in = {d!r}")
    if bad:
        raise ValueError(f"{path}: the sound function reads incoming values the runtime does not compute: {', '.join(bad)}")


SEAM_REACH = 3.0      # wu (scholar's review, lead's ruling 2026-10-31): a boxless machine keeps EVERY BSP whose cluster box is within this of its nearest one (a door
                      # or lift on a seam sounds on both sides); further BSPs are dropped


def area_names(boxes, areas, index, pos, nearest=False):
    """The BSP areas that hold a placement at `pos` (the vehicle census' rule: no chunk box holds it: any area may). nearest (R7, machines and controls:
    they never move): a placement no box holds goes to the BSP(s) whose cluster box is within SEAM_REACH of the nearest instead of every area (b15 a50: 24 prison doors and 4 holo
    controls outside every box pinned holo_panels + prison_loop, 209 KB, in all four BSPs, the exterior included)."""
    mask = 0
    for b, box in enumerate(boxes):
        if box is not None and bool(((box[0] - 0.5 <= pos) & (pos <= box[1] + 0.5)).all(1).any()):
            mask |= 1 << b
    if nearest:   # a box holds it or not: every BSP within SEAM_REACH of the nearest box joins (a seam door sounds on both sides)
        import numpy as np
        p = np.asarray(pos, dtype=np.float32)
        dist = {b: float(np.sqrt((np.maximum(np.maximum(box[0] - p, p - box[1]), 0.0) ** 2).sum(1)).min())
                for b, box in enumerate(boxes) if box is not None and len(box[0]) and areas[b] in index}
        if dist:
            best = min(dist.values())
            mask |= sum(1 << b for b, d in dist.items() if d <= best + SEAM_REACH)
    return {areas[b] for b in range(len(areas)) if (mask == 0 or mask >> b & 1) and areas[b] in index}


# F-D40-TERRAIN-REACH (Lead ruling 2026-11-05): d40_terrain is ONE cluster whose union box is 1400 x 1508 x 447 wu (339 render chunks, median 39 x 38 x 23 wu), so area_names puts every
# machine and every free sentinel of the map "in terrain" although the nearest terrain geometry is 12 to 24 wu from them. A loop only matters in the areas its reach touches: on these maps
# a placement that area_names gives to more than one BSP keeps the BSPs whose nearest render chunk AABB is within the loop's max_dist (+ SEAM_REACH) of it. A placement held by one BSP,
# an area with no chunks (d40_space) and an encounter (no position) are untouched; no BSP within reach keeps the whole set. Every other map is byte identical (aabbs None).
REACH_TRIM_MAPS = ("d40",)


def chunk_aabbs(path):
    """(lo (N,3), hi (N,3)) float64, one AABB per render chunk of a converted BSP (DCBS; sfx_areas.chunk_boxes parses the same records but unions them per cluster)."""
    import numpy as np
    d = path.read_bytes()
    n, off = struct.unpack_from("<I", d, 16)[0], struct.unpack_from("<I", d, 72)[0]
    b = np.frombuffer(d, dtype=np.dtype([("h", "<u2", 2), ("i", "<u4", 4), ("lo", "<f4", 3), ("hi", "<f4", 3), ("p", "<u4")]), count=n, offset=off)
    return b["lo"].astype(np.float64), b["hi"].astype(np.float64)


def chunk_distance(aabb, pos):
    """The distance in wu from `pos` to the nearest chunk AABB of one area (0.0 inside one, and for an area with no chunks)."""
    import numpy as np
    lo, hi = aabb
    if not len(lo):
        return 0.0
    p = np.asarray(pos, dtype=np.float64)
    return float(np.sqrt((np.maximum(np.maximum(lo - p, p - hi), 0.0) ** 2).sum(1)).min())


def trim_areas(held, aabbs, reach):
    """The areas a loop of reach `reach` (wu) is needed in. held = [(pos or None, set of areas)], one per placement of the tag; aabbs = area -> chunk_aabbs (an area without an entry has no
    chunk data and is always kept)."""
    out = set()
    for pos, areas in held:
        keep = areas
        if pos is not None and len(areas) > 1:
            keep = {a for a in areas if a not in aabbs or chunk_distance(aabbs[a], pos) <= reach} or areas
        out |= keep
    return out


def machine_census(m, name, index, boxes, aabbs=None):
    """The machines and controls the scenario places whose tag has an lsnd attachment (docs/AUDIO.md "Machine and control loops"): dict(types, fns, atts,
    snds, machines), indices local (type 0 is the first machine type; the caller offsets them)."""
    import export_vehicles as ev
    import halotags as ht
    scn = m.find("scnr")[0].node
    defs = ht.schema().defs
    cls_options = defs["SoundClass"]["options"]
    models_pak = (ROOT / "assets_build" / name / "models.pak").read_bytes()
    areas = [e["structure bsp"].path.split("\\")[-1] for e in scn["structure bsps"]]
    used = {}                                     # tag index -> (tag, set of areas with a placement)
    held = {}                                     # tag index -> [(position, areas)] per placement (REACH_TRIM_MAPS)
    for plural, palette in MACHINE_KINDS:
        pal = scn[palette]
        for pl in scn[plural]:
            entry = pal[int(pl["type"])]
            if not entry["name"]:
                continue
            tag = entry["name"].tag
            pos = tuple(pl["position"])
            there = area_names(boxes, areas, index, pos, nearest=True)
            used.setdefault(tag.index, (tag, set()))[1].update(there)
            held.setdefault(tag.index, []).append((pos, there))
    types, fns_all, atts_all, snds, machines = [], [], [], {}, []
    for tag_index in sorted(used):
        tag, bsps = used[tag_index]
        v = tag.node
        try:
            dcmd_names = ev.dcmd_tables(models_pak, v["model"].tag.index)[0]
        except KeyError:
            dcmd_names = []                       # no model of its own: the marker is not used for a machine anyway
        sounds = ev.sound_attachments(v, dcmd_names)
        if not sounds:
            continue
        if len(sounds) > MAX_ATT:
            raise ValueError(f"{tag.path}: {len(sounds)} lsnd attachments, the runtime keeps {MAX_ATT}")
        refs = raw_function_refs(v, tag.path)
        if len(refs) > MAX_FN:
            raise ValueError(f"{tag.path}: {len(refs)} functions, the runtime keeps {MAX_FN}")
        modes, mode_names = device_modes(v)
        needed = set()
        for s in sounds:
            if s["function"] >= len(refs):
                raise ValueError(f"{tag.path}: attachment function {s['function']} but the tag has {len(refs)} functions")
            if s["function"] >= 0:
                seen, _ = dependencies(refs, s["function"])
                needed |= seen
                check_machine_modes(tag.path, refs, s["function"], mode_names)
        fns = machine_function_rows(v, defs, tag.path, needed)
        row = dict(modes=modes, att_first=len(atts_all), att_count=len(sounds), fn_first=len(fns_all), fn_count=len(fns), vehicle_type=MACHINE, path=tag.path)
        k = len(types)
        types.append(row)
        fns_all.extend(fns)
        for s in sounds:
            lsnd = m.tags[s["lsnd"]].node
            track = next((t for t in lsnd["tracks"] if t["loop"]), None)
            att = dict(lsnd=s["lsnd"], path=s["path"], function=s["function"], marker=-1, marker_name=s["marker"], type=k, track=None,
                       bsps=sorted(bsps), skipped_tracks=0, priority=TIER_DEFAULT)
            if track is not None:
                att["track"] = dict(snd=track["loop"].tag.index, snd_path=track["loop"].tag.path, flags=int(track["flags"]) & 3,
                                    gain=float(track["gain"]), fade_in=float(track["fade in duration"]), fade_out=float(track["fade out duration"]))
                att["skipped_tracks"] = sum(1 for t in lsnd["tracks"] if t["loop"]) - 1
                snds[att["track"]["snd"]] = snd_numbers(track["loop"].tag.node, cls_options)
                att["priority"] = snds[att["track"]["snd"]]["priority"]; att["sclass"] = snds[att["track"]["snd"]]["sclass"]
                if aabbs is not None:
                    att["bsps"] = sorted(trim_areas(held[tag_index], aabbs, snds[att["track"]["snd"]]["max_dist"] + SEAM_REACH))
            atts_all.append(att)
        machines.append(dict(tag=tag_index, type=k))
    return dict(types=types, fns=fns_all, atts=atts_all, snds=snds, machines=machines)


def actor_incoming_modes(v, defs):
    """modes[i] = [object, unit, biped] enum indices of the incoming value i (a..d) of a biped tag, and their names."""
    obj, unit, bip = (defs[k]["options"] for k in ("ObjectFunctionIn", "UnitFunctionIn", "BipedFunctionIn"))
    names, modes = [], []
    for letter in "abcd":
        o, u, b = v[f"{letter} in"], v[f"unit {letter} in"], v[f"biped {letter} in"]
        names.append((o, u, b))
        modes.append([enum_index(obj, o, f"{letter} in"), enum_index(unit, u, f"unit {letter} in"), enum_index(bip, b, f"biped {letter} in")])
    return modes, names


def check_actor_modes(path, refs, start, names):
    """Raise when the chain of function `start` reads an incoming value whose mode the runtime does not compute (alive, aiming change, flying velocity)."""
    _, incoming = dependencies(refs, start)
    bad = []
    for i in sorted(incoming):
        for what, mode, ok in zip(("", "unit ", "biped "), names[i], SUPPORTED_ACTOR_MODES):
            if mode not in ok:
                bad.append(f"{what}{'abcd'[i]} in = {mode!r}")
    if bad:
        raise ValueError(f"{path}: the sound function reads incoming values the runtime does not compute: {', '.join(bad)}")


def actor_census(m, name, index, boxes, aabbs=None):
    """The sentinels the scenario places (an encounter's squad, or a free biped) whose biped tag has an lsnd attachment (docs/AUDIO.md "Sentinel hum"): dict(types, fns, atts, snds,
    machines) like machine_census; the machine row's tag is the biped's MODEL tag (the spawn rows' model_tag), the areas are the BSPs of the placements."""
    import export_vehicles as ev
    import halotags as ht
    scn = m.find("scnr")[0].node
    defs = ht.schema().defs
    cls_options = defs["SoundClass"]["options"]
    models_pak = (ROOT / "assets_build" / name / "models.pak").read_bytes()
    areas = [e["structure bsp"].path.split("\\")[-1] for e in scn["structure bsps"]]
    every = {a for a in areas if a in index}
    used = {}                                     # biped tag index -> (tag, set of areas)
    held = {}                                     # biped tag index -> [(position or None, areas)]: an encounter has no position, a free biped does (REACH_TRIM_MAPS)

    def add(unit, bsps, pos=None):
        if unit is not None and ACTOR_UNITS in unit.tag.path:
            used.setdefault(unit.tag.index, (unit.tag, set()))[1].update(bsps)
            held.setdefault(unit.tag.index, []).append((pos, set(bsps)))

    palette = scn["actor palette"]
    for enc in scn["encounters"]:
        b = enc["manual bsp index"] if enc["manual bsp index"] >= 0 else enc["precomputed bsp index"]
        bsps = {areas[b]} & every if 0 <= b < len(areas) else every
        for sq in enc["squads"]:
            t = int(sq["actor type"])
            if 0 <= t < len(palette) and palette[t]["reference"]:
                add(palette[t]["reference"].tag.node["unit"], bsps or every)
    bipeds = scn["biped palette"]
    for pl in scn["bipeds"]:
        t = int(pl["type"])
        if 0 <= t < len(bipeds) and bipeds[t]["name"]:
            add(bipeds[t]["name"], area_names(boxes, areas, index, tuple(pl["position"])) or every, tuple(pl["position"]))
    types, fns_all, atts_all, snds, machines = [], [], [], {}, []
    for tag_index in sorted(used):
        tag, bsps = used[tag_index]
        v = tag.node
        model_tag = v["model"].tag.index
        try:
            dcmd_names = ev.dcmd_tables(models_pak, model_tag)[0]
        except KeyError:
            dcmd_names = []                       # no model of its own in the pak: the sentinel's loops sit at the node 0 origin anyway
        sounds = ev.sound_attachments(v, dcmd_names)
        if not sounds:
            continue
        if len(sounds) > MAX_ATT:
            raise ValueError(f"{tag.path}: {len(sounds)} lsnd attachments, the runtime keeps {MAX_ATT}")
        refs = raw_function_refs(v, tag.path)
        if len(refs) > MAX_FN:
            raise ValueError(f"{tag.path}: {len(refs)} functions, the runtime keeps {MAX_FN}")
        modes, mode_names = actor_incoming_modes(v, defs)
        needed = set()
        for s in sounds:
            if s["function"] >= len(refs):
                raise ValueError(f"{tag.path}: attachment function {s['function']} but the tag has {len(refs)} functions")
            if s["function"] >= 0:
                seen, _ = dependencies(refs, s["function"])
                needed |= seen
                check_actor_modes(tag.path, refs, s["function"], mode_names)
        fns = machine_function_rows(v, defs, tag.path, needed)
        row = dict(modes=modes, att_first=len(atts_all), att_count=len(sounds), fn_first=len(fns_all), fn_count=len(fns), vehicle_type=ACTOR, path=tag.path)
        k = len(types)
        types.append(row)
        fns_all.extend(fns)
        for s in sounds:
            lsnd = m.tags[s["lsnd"]].node
            track = next((t for t in lsnd["tracks"] if t["loop"]), None)
            att = dict(lsnd=s["lsnd"], path=s["path"], function=s["function"], marker=-1, marker_name=s["marker"], type=k, track=None,
                       bsps=sorted(bsps), skipped_tracks=0, priority=TIER_DEFAULT)
            if track is not None:
                att["track"] = dict(snd=track["loop"].tag.index, snd_path=track["loop"].tag.path, flags=int(track["flags"]) & 3,
                                    gain=float(track["gain"]), fade_in=float(track["fade in duration"]), fade_out=float(track["fade out duration"]))
                att["skipped_tracks"] = sum(1 for t in lsnd["tracks"] if t["loop"]) - 1
                snds[att["track"]["snd"]] = snd_numbers(track["loop"].tag.node, cls_options)
                att["priority"] = snds[att["track"]["snd"]]["priority"]; att["sclass"] = snds[att["track"]["snd"]]["sclass"]
                if aabbs is not None:
                    att["bsps"] = sorted(trim_areas(held[tag_index], aabbs, snds[att["track"]["snd"]]["max_dist"] + SEAM_REACH))
            atts_all.append(att)
        machines.append(dict(tag=model_tag, type=k))
    return dict(types=types, fns=fns_all, atts=atts_all, snds=snds, machines=machines)


# F-CINE-BANSHEE-AUDIO (2026-11-05: the cutscene and gameplay Banshee must have their engine and contrail): d40's scenario `references` list
# reaches vehicles\banshee\banshee_cinematic (the cutscene Banshee), whose lsnd tags point at the same two snd! as the gameplay Banshee, so the walk below judged them "also played as a
# one-shot" and the loops went silent. A vehi tag's attachments (its lsnd tags) are the vehicle's own sounds (OpenCE objects.c attachments_new), not a one-shot of the scenario:
# on these maps the walk drops the vehi -> lsnd edge of a Banshee tag and nothing else (its model, weapons, effects keep their reach), every other vehicle keeps the whole walk.
BANSHEE_REFERENCE_MAPS = ("d40",)
# Loop rate ceilings (AICA budget) of the VEHICLE census' loops (the machine and sentinel loops are not capped), map -> {lsnd loop sound path, lower case: max Hz}. Empty = every loop at its own rate: the d40 Banshee loops are baked at full quality
# (engine 18,320 samples = 9,160 B, contrail 53,328 samples = 26,664 B at 11025 Hz) because the terrain reach rule (REACH_TRIM_MAPS) frees d40_terrain's door loops. One edit per loop,
# e.g. "d40": {"sound\\sfx\\vehicles\\banshee_contrail": 7350} = 35,552 samples = 17,776 B (-8,888 B); the planner (sfx_areas.py) re-plans from the new loop size.
LOOP_RATE_CAPS = {"d40": {}}


def loop_cap(name, snd_path):
    """The ceiling in Hz for one loop sound of map `name`, or None (the loop keeps its own rate)."""
    return LOOP_RATE_CAPS.get(name, {}).get(snd_path.lower())


def other_users(m, name, scn):
    """ambient_bank.other_users with F15.v's reach: a multiplayer vehicle map's globals list its vehicle types (matg multiplayer information, the
    game engine's vehicle sets), so the globals reach every vehicle's own sounds; those are the vehicle object's (OpenCE attachments_new), not a
    one-shot of the globals, and the walk stops at a vehi tag there. Every other map walks the whole graph as before."""
    import ambient_bank as ab
    import build_map
    import sfx_areas as sa

    class ObjectReach(sa.Reach):
        def deps_of(self, tag):
            return [] if tag.cls == "vehi" else super().deps_of(tag)

    class BansheeReach(sa.Reach):
        def deps_of(self, tag):
            deps = super().deps_of(tag)
            return [d for d in deps if not (d and d.cls == "lsnd")] if tag.cls == "vehi" and "banshee" in tag.path.lower() else deps
    reach = ObjectReach(m) if name in build_map.MP_VEHICLE_MAPS else BansheeReach(m) if name in BANSHEE_REFERENCE_MAPS else sa.Reach(m)
    return ab.other_users(m, reach, scn)


def oneshots(m, name, by_tag, snds_needed_elsewhere):
    """snd! tags of the vehicle sound folder that a script or the globals play as one-shots and that the sound pak cannot play (stereo or too
    long): the lifeboat crash is stereo, so sfx_play never started it.  Returns tag list (sorted)."""
    scn = m.find("scnr")[0].node
    shared = other_users(m, name, scn)
    out = []
    for tag in sorted(shared):
        t = m.tags[tag]
        rows = by_tag.get(tag, [])
        if not rows or not t.path.lower().startswith(ONESHOT_PREFIX) or tag in snds_needed_elsewhere:
            continue
        if all(r["pak"] == "sfx" and (r["channels"] > 1 or r["samples"] > UNPLAYABLE_SAMPLES) for r in rows):
            out.append(tag)
    return out


# ---------------------------------------------------------------------------------------------------------------------------------------
# audio

def bake_oneshot(sound, ffmpeg, wav2adpcm, tmp, hm_data, max_rate=11025):
    """One snd! (halomap record) -> dict(data, rate, samples): the first version of the first range with data, mixed down to mono at
    min(source rate, max_rate), at most 65534 samples (the sound pak's playable limit)."""
    import ambient_bank as ab
    import halomap
    use_map = hasattr(hm_data, "sound_raw")
    for r in sound["ranges"]:
        for v in range(r["actual"]):
            chunks = halomap.version_chain(r, v)
            if not chunks or any(not p["size"] or p["compression"] not in (0, 1, 3) for p in chunks):
                continue
            raw = [hm_data.sound_raw(p) if use_map else hm_data[p["file_offset"]:p["file_offset"] + p["size"]] for p in chunks]
            comp = chunks[0]["compression"]
            rate = min(sound["rate"], max_rate)
            pcm = ab.decode_chain(raw, comp, sound["rate"], sound["channels"], ffmpeg, rate, tmp, f"o{sound['index']}")
            pcm = pcm[:UNPLAYABLE_SAMPLES & ~7]
            n = len(pcm) & ~7
            if n < 64:
                raise ValueError(f"{sound['name']}: too short")
            return dict(data=ab.adpcm(pcm[:n], rate, wav2adpcm, tmp, f"o{sound['index']}"), rate=rate, samples=n, seconds=n / rate)
    return None


def horn_shared_map():
    """The Halo 2 shared.map of the maintainer's disc (export/h2/maps via h2map.find_map), or None with one log line: the Warthog has no horn then."""
    import h2map
    path = h2map.find_map("shared.map")
    if path is None:
        print("vehicle_audio: no Halo 2 shared.map (HALO2_XISO not extracted): the Warthog horn is not baked, the game runs with no horn. " + h2map.extract_command("shared.map"))
    return path


def horn_clips(shared, tmp):
    """The horn's two clips from the Halo 2 shared.map (Path): [in, loop] dicts of AICA ADPCM data, samples, rate; None when a clip is missing or not the
    expected format (one log line; the game runs with no horn). Reuses tools/assets/h2map.py and h2snd.py (read_leaf, convert_clip)."""
    import h2map
    import h2snd
    mp = None
    try:
        mp = h2map.H2Map(Path(shared))
        out = []
        for i, name in enumerate(HORN_SNDS):
            rate, enc, comp, perms = h2snd.read_leaf(mp, name)
            if enc != 0 or comp != h2snd.XBOX_ADPCM or rate is None or not perms:
                raise ValueError(f"{name}: expected mono Xbox ADPCM, got encoding {enc} compression {comp} rate {rate}")
            data, samples = h2snd.convert_clip(f"horn{i}", perms[0][1], rate, HORN_RATE, tmp)
            out.append(dict(data=data, samples=samples, rate=HORN_RATE))
        return out
    except (h2map.H2Error, ValueError, KeyError, OSError, SystemExit) as e:
        print(f"vehicle_audio: the Warthog horn is not baked ({e}); the game runs with no horn")
        return None
    finally:
        if mp is not None:
            mp.close()


def build(name, plan_only=False, jobs=None):
    import ambient_bank as ab
    import halotags as ht
    import sfx_areas as sa
    cfg = ht.config()
    base = ROOT / "assets_build" / name
    sfx_dir = base / "sfx"
    out_dir = base / SOUND_DIR
    import build_map
    import campaign_maps
    has_vehicles = build_map.has_vehicles(name)   # the build steps' rule: a campaign module's VEHICLES, or a multiplayer map that places them (F15.v)
    if campaign_maps.load(name) is None and not has_vehicles:
        clean(base)
        print(f"{name}: no campaign module, no vehicle or machine sound")
        return None
    audio = ht.audio_dir(name)
    manifest = json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))
    index = json.loads((base / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
    by_tag = {}
    for e in manifest["entries"]:
        by_tag.setdefault(e["tag"], []).append(e)
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    boxes = []
    aabbs = {} if name in REACH_TRIM_MAPS else None
    for e in scn["structure bsps"]:
        short = e["structure bsp"].path.split("\\")[-1]
        path = base / "bsp" / f"{short}.dcb"
        boxes.append(sa.chunk_boxes(path) if path.exists() else None)
        if aabbs is not None and path.exists():
            aabbs[short] = chunk_aabbs(path)
    report = dict(map=name, notes=[])
    if has_vehicles:
        c = census(m, name, index, boxes, report)
    else:
        c = dict(types=[], fns=[], atts=[], snds={}, areas=[], shots=[])
    mc = machine_census(m, name, index, boxes, aabbs)
    ac = actor_census(m, name, index, boxes, aabbs)
    if not c["atts"] and not mc["atts"] and not ac["atts"]:
        clean(base)
        print(f"{name}: no gameplay vehicle, no machine and no sentinel with a looping sound, no vehicle sound")
        return None
    machines = []
    for extra in (mc, ac):                        # the machine types, then the actor types (the sentinel's), follow the vehicle palette rows
        if not extra["types"]:
            continue
        first = len(c["types"])
        for t in extra["types"]:
            t["att_first"] += len(c["atts"])
            t["fn_first"] += len(c["fns"])
        for a in extra["atts"]:
            a["type"] += first
        machines += [dict(tag=r["tag"], type=r["type"] + first) for r in extra["machines"]]
        c["types"] += extra["types"]
        c["atts"] += extra["atts"]
        c["fns"] += extra["fns"]
        c["snds"].update(extra["snds"])
        c["shots"] += [dict(tag=NONE32, path=None, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0)] * (2 * len(extra["types"]))
    shared = other_users(m, name, scn)
    wanted = {}                                   # snd tag -> {area}
    for a in c["atts"]:
        t = a["track"]
        if t is None:
            report["notes"].append(f"{a['path']}: no track with a loop sound")
            continue
        if t["snd"] in shared:
            report["notes"].append(f"{t['snd_path']}: also played as a one-shot by the globals or a script, so it cannot live in the loop block: silent")
            a["track"] = None
            continue
        rows = by_tag.get(t["snd"], [])
        if not rows or rows[0]["pak"] != "sfx":
            report["notes"].append(f"{t['snd_path']}: no sound-effect audio in the manifest")
            a["track"] = None
            continue
        wanted.setdefault(t["snd"], set()).update(a["bsps"])
    shots = oneshots(m, name, by_tag, set(wanted)) if has_vehicles else []   # the lifeboat crash is a vehicle one-shot: a map without gameplay vehicles has none to make playable
    report["wanted_loops"] = {str(k): sorted(v) for k, v in wanted.items()}
    report["oneshots"] = shots
    if plan_only:
        print(json.dumps(report, indent=1))
        print(f"{name}: {len(c['atts'])} sound attachments on {sum(1 for t in c['types'] if t['att_count'])} vehicle types, {len(wanted)} loop sounds, "
              f"{len(shots)} one-shots to make playable")
        return report

    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    wav2adpcm = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not wav2adpcm.exists():
        wav2adpcm = wav2adpcm.with_suffix("")
    from halomap import HaloMap
    from xiso import XIso
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    if is_pc:
        hm = HaloMap.from_pc(pc_map.resolve_pc_maps_dir() / f"{name}.map")
    else:
        hm = HaloMap(XIso(cfg["HALO_XISO"]).read_file(f"maps/{name}.map"))
    sounds = {s["index"]: s for s in hm.sounds() if s["index"] in wanted or s["index"] in shots}
    baked, shot_audio, chosen = {}, {}, {}
    horn_audio = None
    cap_of = {a["track"]["snd"]: loop_cap(name, a["track"]["snd_path"]) for a in c["atts"] if a["track"] is not None}   # LOOP_RATE_CAPS
    with tempfile.TemporaryDirectory(prefix="halovehsnd_") as t, ThreadPoolExecutor(jobs or bake_limits.worker_threads()) as ex:
        tmp = Path(t)
        tags = sorted(wanted)
        jobs_list = []
        for tag in tags:
            n = c["snds"][tag]
            k = pick_range(n["ranges"], n["zero_pitch"], n["one_pitch"]) if n["ranges"] else 0
            chosen[tag] = k
            rec = sounds.get(tag)
            if rec is None or k >= len(rec["ranges"]):
                jobs_list.append((None, None))
            else:
                jobs_list.append((dict(rec, ranges=[rec["ranges"][k]]), cap_of.get(tag)))
        for tag, r in zip(tags, ex.map(lambda job: ab.bake_loop(job[0], ffmpeg, str(wav2adpcm), tmp, hm, max_rate=job[1], align_zero=is_pc) if job[0] else None, jobs_list)):
            if r:
                baked[tag] = r
        for tag, r in zip(shots, ex.map(lambda tag: bake_oneshot(sounds[tag], ffmpeg, str(wav2adpcm), tmp, hm) if tag in sounds else None, shots)):
            if r:
                shot_audio[tag] = r
        shared = horn_shared_map() if has_vehicles else None
        horn_audio = horn_clips(shared, tmp) if shared is not None else None
    out_dir.mkdir(parents=True, exist_ok=True)

    # play blocks: the loops per set of areas (one read per block), the one-shots for every area
    loops_bin = bytearray()
    blocks_json, block_names, loop_rows, loop_of = [], [], [], {}
    uses = {tag: wanted[tag] for tag in baked}
    for k, (areas, tags) in enumerate(ab.group_by_bsps(uses)):
        bname = f"{BLOCK_LOOP}{k}"
        entries = []
        for i, tag in enumerate(tags):
            b = baked[tag]
            while len(loops_bin) % 32:
                loops_bin.append(0)
            entries.append(dict(tag=tag, file=f"{SOUND_DIR}/loops.bin", offset=len(loops_bin), size=len(b["data"]), rate=b["rate"], channels=1,
                                samples=b["samples"], loop=True))
            loops_bin += b["data"]
            loop_of[tag] = len(loop_rows)
            loop_rows.append(dict(block=len(block_names), entry=i, rate=b["rate"]))
        blocks_json.append(dict(name=bname, bsps=list(areas), entries=entries))
        block_names.append(bname)
    if shot_audio:
        entries = []
        for tag in sorted(shot_audio):
            b = shot_audio[tag]
            while len(loops_bin) % 32:
                loops_bin.append(0)
            entries.append(dict(tag=tag, file=f"{SOUND_DIR}/loops.bin", offset=len(loops_bin), size=len(b["data"]), rate=b["rate"], channels=1,
                                samples=b["samples"]))
            loops_bin += b["data"]
        blocks_json.append(dict(name=f"{BLOCK_ONESHOT}0", bsps=None, entries=entries))
    if horn_audio:   # the play blocks vehh1 (the one-shot "in") and vehh0 (the loop), no area (bsps []): the runtime preloads them by name
        for i, (bname, b) in enumerate(((HORN_IN_BLOCK, horn_audio[0]), (HORN_LOOP_BLOCK, horn_audio[1]))):
            while len(loops_bin) % 32:
                loops_bin.append(0)
            entry = dict(tag=HORN_TAG_BASE + i, file=f"{SOUND_DIR}/loops.bin", offset=len(loops_bin), size=len(b["data"]), rate=b["rate"], channels=1,
                         samples=b["samples"], loop=bname == HORN_LOOP_BLOCK)
            loops_bin += b["data"]
            blocks_json.append(dict(name=bname, bsps=[], entries=[entry]))
        report["horn"] = dict(blocks=[HORN_IN_BLOCK, HORN_LOOP_BLOCK], sounds=list(HORN_SNDS), in_bytes=len(horn_audio[0]["data"]), loop_bytes=len(horn_audio[1]["data"]),
                              in_samples=horn_audio[0]["samples"], loop_samples=horn_audio[1]["samples"], rate=HORN_RATE)
        print(f"{name}: Warthog horn {len(horn_audio[0]['data'])} + {len(horn_audio[1]['data'])} B (AICA ADPCM {HORN_RATE} Hz)")
    (out_dir / "loops.bin").write_bytes(loops_bin)
    sfx_dir.mkdir(parents=True, exist_ok=True)
    (sfx_dir / SIDE_FILE).write_text(json.dumps({"blocks": blocks_json}, indent=1), encoding="utf-8")

    # tables
    atts = []
    for a in c["atts"]:
        t = a["track"]
        row = dict(lsnd=a["lsnd"], loop=-1, marker=a["marker"], function=a["function"], track_flags=0, tier=a.get("priority", TIER_DEFAULT), sclass=a.get("sclass", 0), gain=0.0, zero_gain=1.0, one_gain=1.0,
                   natural_pitch=1.0, zero_pitch=1.0, one_pitch=1.0, min_dist=1.0, max_dist=1.0, fade_in=0.0, fade_out=0.0, max_bend=0.0)
        if t is not None and t["snd"] in loop_of:
            n = c["snds"][t["snd"]]
            b = baked[t["snd"]]
            k = chosen[t["snd"]]
            row.update(loop=loop_of[t["snd"]], track_flags=t["flags"], gain=t["gain"] * n["base_gain"] * float(b["perm_gain"]), zero_gain=n["zero_gain"],
                       one_gain=n["one_gain"], natural_pitch=n["ranges"][k] if n["ranges"] else 1.0, zero_pitch=n["zero_pitch"], one_pitch=n["one_pitch"],
                       min_dist=n["min_dist"], max_dist=n["max_dist"], fade_in=t["fade_in"], fade_out=t["fade_out"], max_bend=n["max_bend"])
        elif t is not None:
            report["notes"].append(f"{t['snd_path']}: no audio could be baked: silent")
        atts.append(row)
    types = [{k: v for k, v in t.items() if k != "path"} for t in c["types"]]
    model = dict(blocks=block_names, loops=loop_rows, types=types, fns=c["fns"], atts=atts,
                 shots=[{k: v for k, v in r.items() if k != "path"} for r in c["shots"]])
    if machines:
        model["machines"] = machines
    data = pack(model)
    if pack(unpack(data)) != data:
        raise ValueError("vehsfx.bin does not read back to the same bytes")
    (sfx_dir / BANK).write_bytes(data)
    per_area = {}
    for b in blocks_json:
        for area in (b["bsps"] if b["bsps"] is not None else list(index)):
            per_area[area] = per_area.get(area, 0) + sum(e["size"] for e in b["entries"])
    report.update(bank_bytes=len(data), clip_bytes=len(loops_bin), resident_bytes_per_area=per_area,
                  loops={str(t): dict(range=chosen[t], natural_pitch=c["snds"][t]["ranges"][chosen[t]] if c["snds"][t]["ranges"] else None,
                                      rate=b["rate"], samples=b["samples"], source_seconds=round(b["seconds"], 2), version=b["version"])
                         for t, b in baked.items()},
                  oneshot_clips={str(t): dict(rate=b["rate"], samples=b["samples"]) for t, b in shot_audio.items()},
                  blocks=[dict(name=b["name"], bsps=b["bsps"], bytes=sum(e["size"] for e in b["entries"])) for b in blocks_json],
                  shots=[dict(type=c["types"][i // 2]["path"], kind=("suspension", "crash")[i % 2], sound=r["path"]) for i, r in enumerate(c["shots"])
                         if r["path"]],
                  attachments=[dict(type=c["types"][a["type"]]["path"], lsnd=a["path"], function=a["function"], marker=a["marker_name"],
                                    loop=a["track"]["snd_path"] if a["track"] else None, skipped_tracks=a["skipped_tracks"]) for a in c["atts"]])
    (out_dir / "vehicle_audio_report.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    worst = max(per_area.items(), key=lambda kv: kv[1], default=("-", 0))
    print(f"{name}: {len(atts)} sound attachments, {len(baked)} loops + {len(shot_audio)} one-shots ({len(loops_bin) / 1024:.0f} KB), vehsfx.bin {len(data)} B, "
          f"worst area {worst[0]} {worst[1] / 1024:.0f} KB")
    for n in report["notes"][:8]:
        print("  note:", n)
    return report


def clean(base):
    """A map without gameplay vehicles: drop what an earlier run wrote (a stale bank would be staged, a stale block would reach the index)."""
    (base / "sfx" / BANK).unlink(missing_ok=True)
    (base / "sfx" / SIDE_FILE).unlink(missing_ok=True)
    shutil.rmtree(base / SOUND_DIR, ignore_errors=True)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a30")
    ap.add_argument("--plan", action="store_true", help="census only")
    ap.add_argument("--jobs", type=int, default=0)
    a = ap.parse_args(argv)
    build(a.map, a.plan, a.jobs or None)


if __name__ == "__main__":
    bake_limits.apply()   # BelowNormal and the thread share when run alone
    main()
