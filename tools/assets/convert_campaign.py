#!/usr/bin/env python3
"""Compile the a10 Dreamcast adaptation, with an auditable approximation manifest.

This is deliberately not an HSC interpreter. It preserves selected gameplay
threads' control flow, exact volume/AI scopes, devices, checkpoints and final
timeouts. Camera bodies are replaced by acknowledged in-engine scene events. Omitted
presentation/AI direction is listed per source node in campaign/runtime_audit.json.
Unrecognized predicate/flow operations fail conversion instead of deadlocking.
No retail cache or ISO is needed: uses inspector JSON and relocated tags.pak.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht
from inspect_campaign import PackedMap, plain, cstring, span

NONE = 0xFFFFFFFF
STAGE_GLOBAL = 127
OPS = {n: i for i, n in enumerate(("end", "wait", "delay", "set", "event", "branch", "jump"))}
PRED = {n: i for i, n in enumerate(("const", "global", "volume", "bsp", "living", "device", "difficulty",
                                 "not", "and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max", "strength", "sound_time",
                                 "random_range"))}
EVENT = {n: i for i, n in enumerate(("movie", "spawn", "erase", "checkpoint", "objective", "equipment",
                                   "teleport", "door", "dialogue", "win", "bsp", "tutorial", "kill", "music",
                                   "rumble_set", "rumble_start", "rumble_stop"))}
RUMBLE_TEMP_LOW, RUMBLE_TEMP_HIGH = 125, 126
THREADS = (
    ("mission_bsp", 1), ("mission_cryo_explosion", 1), ("mission_containment_1", 1),
    ("mission_crossfire", 1), ("tutorial_first_contact", 1),
    ("mission_shoot", 2), ("mission_cafeteria", 2), ("mission_airlock_1", 2),
    ("mission_flank", 2), ("mission_loop", 2), ("mission_airlock_2", 2),
    ("mission_knot", 2), ("mission_stairs", 2), ("mission_containment_2", 2),
    ("mission_lifepod_1", 2), ("mission_tunnel", 2), ("cryo_search", 2),
    ("mission_boom", 2), ("mission_final", 2),
    ("music_a10", 1), ("music_a10_01", 1), ("music_a10_03", 1), ("music_a10_04", 1),
    ("music_a10_05", 1), ("music_a10_06", 1), ("music_a10_07", 1),
)


DEVICE_AUX = {"device_set_position": 0, "device_set_power": 1, "device_operates_automatically_set": 2,
              "device_set_position_immediate": 3, "device_group_set": 4, "device_group_set_immediate": 5}
CHEAT_BSP = {"cheat_bridge_flag": 1, "cheat_airlock_1_flag": 2, "cheat_lifepod_1_flag": 4, "cheat_tunnel_flag_1": 5, "cheat_final_flag": 6}


def name32(value):
    raw = value.encode("ascii")
    if len(raw) > 31:
        raise ValueError(f"runtime name too long: {value}")
    return raw.ljust(32, b"\0")


def fnv1a(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & NONE
    return value


def chunk_bounds(path):
    """Read only the bounds needed for device ownership, with no NumPy dependency."""
    data=path.read_bytes()
    count=struct.unpack_from("<I",data,16)[0]
    offset=struct.unpack_from("<I",data,72)[0]
    span(data,offset,count*48,"BSP chunk bounds")
    return [struct.unpack_from("<6f",data,offset+i*48+20) for i in range(count)]


def volume_record(v):
    """Inverse basis is baked offline. No normalization/division on Dreamcast."""
    if v.get("type") not in ("rotational", "oriented"):
        raise ValueError(f"unsupported volume type: {v.get('type')}")
    f, u = v["rotation vector forward"], v["rotation vector up"]
    left = (u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0])
    # Halo frame columns: forward, left, up. Inverse = transpose for unit axes.
    # Bake full inverse for source roundoff without assuming a world-aligned box.
    a, b, c = f, left, u
    cross = lambda x, y: (x[1]*y[2]-x[2]*y[1], x[2]*y[0]-x[0]*y[2], x[0]*y[1]-x[1]*y[0])
    bc, ca, ab = cross(b, c), cross(c, a), cross(a, b)
    det = sum(a[n] * bc[n] for n in range(3))
    if not math.isfinite(det) or abs(det) < 0.00001:
        raise ValueError(f"degenerate trigger {v['name']}")
    basis = [q / det for row in (bc, ca, ab) for q in row]
    values = [*v["starting corner"], *basis, *v["ending corner offset"]]
    if not all(math.isfinite(x) for x in values) or min(values[-3:]) <= 0:
        raise ValueError(f"invalid trigger {v['name']}")
    return struct.pack("<32s15f", name32(v["name"]), *values)


class Pack:
    """Read one relocated tag at a time; dependencies retain shared tag names."""
    def __init__(self, directory):
        self.stream = (directory / "tags.pak").open("rb")
        head = self.stream.read(8)
        if head[:4] != b"DCTG":
            raise ValueError("bad tags.pak")
        count, = struct.unpack_from("<I", head, 4)
        self.entries = {}
        for _ in range(count):
            tag, cls, offset, size = struct.unpack("<I4sII", self.stream.read(16))
            self.entries[tag] = offset, size
        index = (directory / "tagindex.bin").read_bytes()
        if index[:4] != b"DCTI":
            raise ValueError("bad tagindex.bin")
        count, = struct.unpack_from("<I", index, 4)
        span(index, 8, count * 12, "tag index")
        self.tags = {}
        for i in range(count):
            cls, offset, _ = struct.unpack_from("<4sII", index, 8 + i*12)
            self.tags[i] = ht.Tag(None, i, cls[::-1].decode("ascii"), i, cstring(index, offset), 0)
        self.cache = {}

    def node(self, index):
        if index not in self.cache:
            offset, size = self.entries[index]
            self.stream.seek(offset)
            blob = self.stream.read(size)
            if len(blob) != size:
                raise ValueError("truncated tag")
            mapping = PackedMap(blob, self.tags)
            self.cache[index] = ht.Node(mapping, ht.CLASS_STRUCT[self.tags[index].cls], 0)
        return self.cache[index]

    def dep(self, node, key):
        value = node[key]
        return value.id if value else NONE


def scripted_sound_durations(manifest, map_name):
    """OpenCE scripted_sound_new countdown in 30 Hz ticks, from source tags."""
    if manifest.get("map") != map_name:
        raise ValueError("audio manifest belongs to a different map")
    playable = {entry["tag"] for entry in manifest["entries"]}
    source_ms = manifest.get("source_sound_duration_ms")
    if source_ms is None:
        # Older converted audio lacks the source timing field. Read the user's
        # map only for this offline fallback; snd! was omitted from tags.pak.
        source = ht.load_map(map_name)
        source_ms = {}
        for tag in playable:
            if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
                raise ValueError(f"sound {tag} does not bind to source snd! tag")
            source_ms[str(tag)] = source.tags[tag].node["longest permutation length"]
    durations = {}
    for tag in playable:
        ms = source_ms.get(str(tag))
        if type(ms) is not int or not 0 <= ms <= 3600000:
            raise ValueError(f"invalid source scripted sound duration for tag {tag}")
        durations[tag] = ms * 30 // 1000  # OpenCE game_sound.c integer truncation.
    return durations


class Compiler:
    def __init__(self, inventory, scripts, sound_durations=None, tag_classes=None):
        self.inv, self.scripts = inventory, scripts
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.roots = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        self.globals = {g["name"]: i for i, g in enumerate(inventory["globals"])}
        if len(self.globals) >= STAGE_GLOBAL:
            raise ValueError("too many scenario globals")
        if len(self.globals) > RUMBLE_TEMP_LOW:
            raise ValueError("scenario globals overlap rumble scratch slots")
        self.initial = [0.0] * 128
        self.code, self.pred, self.tracks, self.audit = [], [], [], []
        self.track_start = 0
        self.owner = "initializers"
        self.sound_durations = sound_durations or {}
        self.tag_classes = tag_classes
        self.volumes = {v["name"]: i for i, v in enumerate(inventory["trigger volumes"])}
        for e in scripts["expressions"]:
            if e["category"] == "global":
                self.initial[e["index"]] = self.constant(e["root"])

    def parse(self, datum):
        node = self.nodes[datum]
        if node["flags"] & 1:
            return None, [], node
        child = self.nodes[node["child"]]
        name = self.inv["scripts"][node["index_union"]]["name"] if node["flags"] & 2 else child["text"]
        args, nxt = [], child["next"]
        while nxt != NONE:
            args.append(nxt)
            nxt = self.nodes[nxt]["next"]
        return name, args, node

    def constant(self, datum):
        name, args, n = self.parse(datum)
        if n["flags"] & 4:
            return self.initial[n["data"] & 0xffff]
        if name:
            values = [self.constant(a) for a in args]
            if name == "*": return math.prod(values)
            if name == "+": return sum(values)
            if name == "-": return values[0] - values[1]
            if name == "max": return max(values)
            raise ValueError(f"{self.owner}: nonconstant {name}")
        kind, v = n["type_id"], n["data"]
        if kind == 6: return struct.unpack("<f", struct.pack("<I", v))[0]
        if kind == 7: return struct.unpack("<h", struct.pack("<H", v & 0xffff))[0]
        if kind == 8: return struct.unpack("<i", struct.pack("<I", v))[0]
        if kind == 5: return float(bool(v & 0xff))
        return float(v & 0xffff)

    def note(self, datum, reason):
        self.audit.append({"script": self.owner, "node": datum, "operation": self.parse(datum)[0], "adaptation": reason})

    def sound_tag(self, datum, looping=False):
        raw = self.nodes[datum]["data"]
        tag = raw & 0xffff
        if self.tag_classes is not None and self.tag_classes.get(tag) != ("lsnd" if looping else "snd!"):
            raise ValueError(f"{self.owner}: original sound datum 0x{raw:08x} does not bind to expected tag class")
        return tag

    def emit(self, op, a=0, b=0, c=0, value=0.0):
        self.code.append([OPS[op], a, b, c, float(value)])
        return len(self.code)-1

    def event(self, kind, arg=0, aux=0, value=0.0):
        return self.emit("event", EVENT[kind], arg, aux, value)

    def token(self, op, arg=0, value=0.0):
        self.pred.append([PRED[op], arg, float(value)])

    def expression(self, datum):
        name, args, n = self.parse(datum)
        if name is None:
            if n["flags"] & 4: self.token("global", n["data"] & 0xffff)
            else: self.token("const", value=self.constant(datum))
        elif name in ("and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max"):
            # AI command arrivals are presentation pathfinding in this adaptation.
            if any(self.parse(a)[0] == "ai_command_list_status" for a in args):
                self.note(datum, "Command-list arrival uses completed movement approximation")
                self.token("const", value=1)
                return
            self.expression(args[0])
            for arg in args[1:]:
                self.expression(arg)
                self.token(name)
        elif name == "not":
            self.expression(args[0]); self.token("not")
        elif name == "real_random_range":
            self.expression(args[0]); self.expression(args[1]); self.token("random_range")
        elif name in ("volume_test_objects", "volume_test_objects_all", "volume_test_object"):
            if self.parse(args[1])[0] not in ("players", "player0", "player1"):
                self.note(datum, "NPC arrival volume approximated complete; player volumes remain exact")
                self.token("const", value=1)
            else:
                self.token("volume", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "structure_bsp_index": self.token("bsp")
        elif name == "game_difficulty_get": self.token("difficulty")
        elif name == "ai_living_count": self.token("living", self.nodes[args[0]]["data"])
        elif name == "ai_strength": self.token("strength", self.nodes[args[0]]["data"])
        elif name == "device_get_position": self.token("device", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "device_set_position":
            device=self.nodes[args[0]]["data"] & 0xffff
            desired=self.constant(args[1])
            # This one a10 condition repeats a command already emitted in the
            # same thread, testing for FALSE (= no group change). Do not silently
            # reinterpret other side-effecting predicates as pure booleans.
            previous_close=any(i[0]==OPS["event"] and i[1]==EVENT["door"] and
                               i[2]==device and i[3]==0 and i[4]==desired
                               for i in self.code[self.track_start:])
            if (self.owner,datum,device,desired)!=("mission_containment_1",4243986819,31,0.0) or not previous_close:
                raise ValueError(f"{self.owner}: unsupported REQUIRED device position predicate at {datum}")
            self.note(datum, "Earlier explicit close makes repeated device_set_position return false; automatic reopen still approximated")
            self.token("const", value=0)
        elif name in ("objects_can_see_object", "objects_can_see_flag", "game_all_quiet", "cinematic_skip_start"):
            self.note(datum, "Presentation witness/safety test approximated true")
            self.token("const", value=1)
        elif name == "sound_impulse_time":
            tag=self.sound_tag(args[0])
            if tag not in self.sound_durations:
                raise ValueError(f"missing sound duration for required script query {tag}")
            self.token("sound_time", tag, self.sound_durations[tag])
        elif name in ("game_is_cooperative", "game_saving"):
            self.note(datum, "Single-player/synchronous-checkpoint query approximated zero")
            self.token("const", value=0)
        elif name == "ai_conversation_status":
            self.note(datum, "Compiled conversation sequence substitutes completed-successfully status; actor speech interrupts omitted")
            self.token("const", value=6)
        else:
            raise ValueError(f"{self.owner}: unsupported REQUIRED predicate {name} at {datum}")

    def expr_range(self, datum):
        start = len(self.pred)
        self.expression(datum)
        return start, len(self.pred)-start

    def statement(self, datum):
        name, args, n = self.parse(datum)
        if name is None: return
        if name == "begin":
            for a in args: self.statement(a)
        elif name == "if":
            # Movie replacement executes once regardless of watched/skipped path.
            if self.parse(args[0])[0] == "cinematic_skip_start":
                movie = self.parse(args[1])[0]
                if movie not in ("x10", "x20", "x30"):
                    raise ValueError("unexpected cinematic body")
                self.event("movie", ("x10", "x20", "x30").index(movie))
                self.note(datum, f"{movie} body delegated to acknowledged in-engine cinematic")
                return
            start, length = self.expr_range(args[0])
            branch = self.emit("branch", start, length)
            self.statement(args[1])
            jump = self.emit("jump")
            self.code[branch][3] = len(self.code)
            if len(args) > 2: self.statement(args[2])
            self.code[jump][1] = len(self.code)
        elif name == "sleep_until":
            start, length = self.expr_range(args[0])
            timeout = self.constant(args[2]) / 30 if len(args) >= 3 else -1.0
            self.emit("wait", start, length, value=timeout)
        elif name == "sleep":
            if len(args) > 1:
                self.note(datum, "Original thread cancellation unnecessary after bridge adaptation")
                return
            start, length = self.expr_range(args[0])
            self.emit("delay", start, length)
        elif name == "set":
            start, length = self.expr_range(args[1])
            self.emit("set", self.nodes[args[0]]["data"] & 0xffff, start, length)
        elif name in ("ai_place", "ai_erase", "ai_kill"):
            self.event({"ai_place":"spawn", "ai_erase":"erase", "ai_kill":"kill"}[name], self.nodes[args[0]]["data"])
        elif name in ("game_save", "game_save_no_timeout", "game_save_totally_unsafe"):
            self.event("checkpoint")
        elif name in DEVICE_AUX:
            # aux: 0 set_position (group change), 1 set_power, 2 operates_automatically_set, 3 set_position_immediate (group snap),
            # 4 device_group_set (arg = group index), 5 device_group_set_immediate. hs.c:7594-7648.
            self.event("door", self.nodes[args[0]]["data"] & 0xffff, DEVICE_AUX[name], self.constant(args[1]))
        elif name == "player_add_equipment":
            if self.parse(args[0])[0] == "player0":
                self.event("equipment", self.nodes[args[1]]["data"] & 0xffff)
        elif name == "ai_conversation":
            conversation=self.inv["ai conversations"][self.nodes[args[0]]["data"] & 0xffff]
            for line in conversation["lines"]:
                sound=line["variant 1"]["tag_index"]
                if sound!=NONE:
                    if sound not in self.sound_durations:
                        raise ValueError(f"{self.owner}: missing source duration for conversation sound {sound}")
                    self.event("dialogue",sound,0,1.0)
                    # OpenCE advances after the sound finishes, then counts the
                    # line delay. The port has no actor speech state, so use the
                    # snd! longest-permutation script timer already tracked by
                    # campaign_ack for this tag.
                    start=len(self.pred)
                    self.token("sound_time",sound,self.sound_durations[sound])
                    self.token("not")
                    self.emit("wait",start,2,value=-1)
                delay=line["line delay time"]
                if delay>0:
                    start=len(self.pred);self.token("const",value=delay*30)
                    self.emit("delay",start,1)
            self.note(datum,"Conversation variant 1 uses source sound timers and post-line delay; actor selection and other variants omitted")
        elif name == "sound_impulse_start": self.event("dialogue",self.sound_tag(args[0]),1,self.constant(args[2]))
        elif name == "sound_looping_start": self.event("music",self.sound_tag(args[0],True),0,self.constant(args[2]))
        elif name == "sound_looping_stop": self.event("music",self.sound_tag(args[0],True),1)
        elif name == "player_effect_set_max_rumble":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_set",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_start":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_start",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_stop":
            self.set_expression(RUMBLE_TEMP_LOW,args[0])
            self.event("rumble_stop",RUMBLE_TEMP_LOW)
        elif name == "game_won": self.event("win")
        else:
            # Explicitly enumerated substitutions. New gameplay operations fail closed.
            optional = {"wake", "ai_command_list", "ai_command_list_advance", "ai_command_list_by_unit",
                        "sound_impulse_start", "sound_looping_start", "sound_looping_stop", "effect_new",
                        "object_create", "object_create_anew", "object_destroy", "objects_predict",
                        "object_cannot_take_damage", "object_can_take_damage", "units_set_current_vitality",
                        "unit_doesnt_drop_items", "ai_berserk", "ai_playfight", "ai_magically_see_encounter",
                        "ai_migrate", "ai_defend", "ai_retreat", "ai_force_active", "ai_try_to_fight",
                        "ai_try_to_fight_player", "ai_magically_see_players", "ai_dialogue_triggers", "ai_free",
                        "ai_braindead", "ai_timer_expire", "ai_follow_target_players", "ai_follow_target_disable",
                        "ai_try_to_fight_nothing", "object_pvs_set_object",
                        "object_pvs_clear", "player_effect_set_max_translation", "player_effect_set_max_rotation",
                        "activate_team_nav_point_flag", "deactivate_team_nav_point_flag", "display_scenario_help",
                        "ai_conversation_stop", "cinematic_skip_stop", "fade_out", "print", "sound_looping_set_alternate", "vehicle_load_magic"}
            if name not in optional:
                raise ValueError(f"{self.owner}: unsupported REQUIRED action {name} at {datum}")
            self.note(datum, "Omitted staging/presentation; simplified combat AI and preplaced world used")

    def track(self, name, gate, body):
        self.owner = name
        start = len(self.code)
        self.track_start = start
        body()
        self.emit("end")
        self.tracks.append((start, len(self.code)-start, gate, name))

    def set_constant(self, global_id, value):
        start = len(self.pred); self.token("const", value=value)
        self.emit("set", global_id, start, 1)

    def set_expression(self, global_id, datum):
        start, length = self.expr_range(datum)
        self.emit("set", global_id, start, length)

    def wait_volume(self, name):
        start = len(self.pred); self.token("volume", self.volumes[name])
        self.emit("wait", start, 1, value=-1)

    def build(self, start_point):
        def opening():
            self.event("movie", 0)
            self.event("teleport", start_point)
            # Scenario encounters without 'not initially created' exist before waking missions.
            for index,encounter in enumerate(self.inv["encounters"]):
                if not encounter["flags"]&1: self.event("spawn",index)
            cryo=next(i for i,e in enumerate(self.inv["encounters"]) if e["name"]=="cryo_tech")
            tech=next(i for i,s in enumerate(self.inv["encounters"][cryo]["squads"]) if s["name"]=="tech")
            self.event("spawn",0x80000000 | tech<<16 | cryo)
            self.event("tutorial")  # Normal: controls exercise; other difficulties: quick briefing.
            start=len(self.pred);self.token("difficulty");self.token("const",value=1);self.token("=")
            branch=self.emit("branch",start,3)
            self.set_constant(self.globals["mark_tutorial_setup"],1)
            jump=self.emit("jump")
            self.code[branch][3]=len(self.code)
            self.set_constant(self.globals["mark_fast_setup"],1)
            self.code[jump][1]=len(self.code)
            self.set_constant(STAGE_GLOBAL, 1)
            self.event("objective", 26)
            self.event("checkpoint")
        self.track("dc_opening", 0, opening)
        # Preserve bridge entry, 2-second staging, and leave-or-approach predicate.
        def bridge():
            self.wait_volume("bridge_trigger_1")
            self.event("checkpoint")
            self.statement(self.roots["bridge_flavor"]["root"])
            self.wait_volume("bridge_all")
            start = len(self.pred); self.token("const", value=60)
            self.emit("delay", start, 1)
            start = len(self.pred)
            self.token("volume", self.volumes["bridge_trigger_3"])
            self.token("volume", self.volumes["bridge_all"]); self.token("not"); self.token("or")
            self.emit("wait", start, 4, value=-1)
            self.set_constant(self.globals["mark_bridge_cutscene_start"], 1)
            self.event("movie", 1)
            points = self.inv["cutscene flags"]
            self.event("teleport", next(i for i,p in enumerate(points) if p["name"]=="chief_basea10"))
            self.set_constant(self.globals["mark_bridge_cutscene"], 1)
            self.set_constant(self.globals["play_music_a10_03"], 1)
            self.set_constant(STAGE_GLOBAL, 2)
            for name in ("crossfire", "crossfire_anti", "fetch"):
                self.event("erase", next(i for i,e in enumerate(self.inv["encounters"]) if e["name"]==name))
            self.event("objective", 27)
            self.event("checkpoint")
        self.track("dc_bridge", 1, bridge)
        for name, gate in THREADS:
            self.track(name, gate, lambda name=name: self.statement(self.roots[name]["root"]))
        if len(self.tracks) > 32:
            raise ValueError("too many campaign tracks")


SPAWN_FLAG_DISABLED = 1   # src/campaign.h CAMPAIGN_SPAWN_DISABLED
SPAWN_ROW = "<9I4fI24fI"  # DCAM version 2: ... flags u32 last (version 1 rows had no flags)
HEADER = "<4s15I"
VERSION = 4   # 3: header word 13 = flags (FLAG_A10_STAGES), BSP indices up to 15; 4: machine rows (DOOR_ROW), group table (reserved[0] = count)
MAX_OBJECTS = 640    # src/campaign.h CAMPAIGN_MAX_OBJECTS
MAX_GROUPS = 32      # src/campaign.h CAMPAIGN_MAX_GROUPS
# src/campaign.h campaign_door_t, 128 bytes. Field order:
#   object_name, model_tag, bsp, flags, pos[3], yaw, radius, height, position, power        (4I8f, the v1-3 row, 48 B)
#   type, machine_flags, device_flags, tag_flags, power_group, position_group               (6I)
#   v_pow, a_pow, v_pos, a_pos, v_dep, a_dep, delay_ticks                                   (7f)
#   door_open_ticks                                                                         (I)
#   bound_offset[3], bound_radius, activation_radius                                        (5f)
#   graph_tag                                                                               (I)
DOOR_ROW = "<4I8f6I7fI5fI"
GROUP_ROW = "<32sfI"    # src/campaign.h campaign_group_t, 40 bytes: name, initial value, flags (bit0 can change only once)
MACHINE_TYPES = {"door": 0, "platform": 1, "gear": 2}
FLAG_A10_STAGES = 1   # src/campaign.h CAMPAIGN_FLAG_A10_STAGES
MAX_BSPS = 16
SECTION_ROWS = ("<32s15f", "<3I", "<32s5fI", SPAWN_ROW, DOOR_ROW, "<3I32s", "<4If", "<2If", "<f")
SECTION_NAMES = ("volumes", "switches", "points", "spawns", "doors", "tracks", "instructions", "predicates", "globals")


def read_package(path):
    """Parse a DCAM package back into dicts of tuples (the editor's gameplay view reads the Dreamcast file, not a second
    interpretation). Versions 1-4 load: a v1 spawn gets flags 0; a door row before v4 is the 12 leading fields only; `groups`
    (v4: reserved[0] rows after the globals) is empty before v4."""
    data = Path(path).read_bytes()
    magic, version, size, digest, *rest = struct.unpack_from(HEADER, data, 0)
    if magic != b"DCAM" or version not in (1, 2, 3, 4):
        raise ValueError(f"not a DCAM v1-v4 package: {path}")
    if size != len(data) or fnv1a(data[64:]) != digest:
        raise ValueError(f"DCAM package size/hash mismatch: {path}")
    counts = rest[:9]
    rows = list(SECTION_ROWS)
    if version == 1:
        rows[3] = "<9I4fI24f"
    if version < 4:
        rows[4] = "<4I8f"
    out, offset = {}, 64
    for name, fmt, count in zip(SECTION_NAMES, rows, counts):
        s = struct.Struct(fmt)
        out[name] = [s.unpack_from(data, offset + i * s.size) for i in range(count)]
        offset += count * s.size
    group_count = rest[10] if version >= 4 else 0
    s = struct.Struct(GROUP_ROW)
    out["groups"] = [s.unpack_from(data, offset + i * s.size) for i in range(group_count)]
    out["version"] = version
    out["flags"] = rest[9] if version >= 3 else FLAG_A10_STAGES
    return out


def disabled_spawn_ids(profile):
    """Spawn ids a dce-map-editor profile marks disabled (schema 3 `spawns` rows)."""
    if not profile:
        return set()
    return {int(r["id"]) for r in profile.get("spawns", []) if isinstance(r, dict) and r.get("disabled") and isinstance(r.get("id"), int)}


def spawn_model_overrides(profile):
    """{spawn id: model tag} the dce-map-editor profile draws with another model (schema 3 `spawns` rows)."""
    if not profile:
        return {}
    return {int(r["id"]): int(r["model_tag"]) for r in profile.get("spawns", [])
            if isinstance(r, dict) and isinstance(r.get("id"), int) and r.get("model_tag") is not None}


def group_rows(inv):
    """Scenario device groups, index = scenario index (runtime group i == scenario group i, devices.c create_initial_device_groups)."""
    groups = inv["device groups"]
    if len(groups) > MAX_GROUPS:
        raise ValueError(f"{len(groups)} device groups (max {MAX_GROUPS})")
    return [struct.pack(GROUP_ROW, name32(g["name"]), min(max(g["initial value"], 0.0), 1.0), g["flags"] & 1) for g in groups]


def machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats):
    """One DCAM v4 machine row. Initial state follows OpenCE device_add_scenario_information: a grouped device takes its
    group's initial value, the placement flags (bit0 initially open, bit1 initially off) only decide an ungrouped device."""
    groups = inv["device groups"]
    node = pack.node(obj)
    model = pack.dep(node, "model")
    kind = node["machine type"]
    if kind not in MACHINE_TYPES:
        raise ValueError(f"{pack.tags[obj].path}: unknown machine type {kind!r}")
    pg, ng = placement["power group"], placement["position group"]
    pg = pg if 0 <= pg < len(groups) else NONE
    ng = ng if 0 <= ng < len(groups) else NONE
    dflags, mflags = placement["device flags"] & 0xff, placement["machine flags"] & 0xff
    position = groups[ng]["initial value"] if ng != NONE else (1.0 if dflags & 1 else 0.0)
    power = groups[pg]["initial value"] if pg != NONE else (0.0 if dflags & 2 else 1.0)
    position, power = min(max(position, 0.0), 1.0), min(max(power, 0.0), 1.0)
    graph = pack.dep(node, "animation graph")
    radius = node["bounding radius"]
    if not radius > 0:
        raise ValueError(f"{pack.tags[obj].path}: bounding radius {radius}")
    off = node["bounding offset"]
    flags = int(is_door) | (0 if mflags & 1 else 2) | dflags << 8 | mflags << 16
    stats["types"][kind] = stats["types"].get(kind, 0) + 1
    if graph == NONE:
        stats["no_graph"] += 1
    if bsp == NONE:
        stats["no_bsp"] += 1
    return struct.pack(DOOR_ROW, name_index, model, bsp, flags, *placement["position"], placement["rotation"][0],
                       0.6, 1.8, position, power,
                       MACHINE_TYPES[kind], mflags, dflags, int(node["device flags"]) & 0xff, pg, ng,
                       node["inverse power transition time"], node["inverse power acceleration time"],
                       node["inverse position transition time"], node["inverse position acceleration time"],
                       node["inverse depowered position transition time"], node["inverse depowered position acceleration time"],
                       node["delay time ticks"], int(node["door open time ticks"]),
                       *off, radius, node["automatic activation radius"], graph)


def new_stats():
    return {"types": {}, "no_graph": 0, "no_bsp": 0}


def stats_line(stats, rows):
    kinds = ", ".join(f"{n} {k}" for k, n in sorted(stats["types"].items()))
    return f"machine rows {rows}: {kinds}; {stats['no_graph']} without an animation graph; {stats['no_bsp']} with no single BSP (no .pl row)"


def package(directory, profile=None):
    source = directory / "campaign"
    inv = json.loads((source / "inventory.json").read_text())
    disabled = disabled_spawn_ids(profile)
    swapped = spawn_model_overrides(profile)
    known_models = None
    if swapped:
        models_path = directory / "models.json"
        if not models_path.is_file():
            raise ValueError("a profile swaps spawn models but models.json is absent; rebuild models")
        known_models = {int(m["tag"]) for m in json.loads(models_path.read_text())}
        missing = sorted(t for t in swapped.values() if t not in known_models)
        if missing:
            raise ValueError(f"profile swaps spawns to models not in models.pak: {missing[:8]}")
    scripts = json.loads((source / "scripts.json").read_text())
    pack = Pack(directory)
    audio_path=ht.ROOT / "assets_build/audio/audio_manifest.json"
    durations={}
    if audio_path.exists():
        durations=scripted_sound_durations(json.loads(audio_path.read_text()), directory.name)
    compiler = Compiler(inv, scripts, durations, {i:t.cls for i,t in pack.tags.items()})
    scenario_tag = next(i for i,t in pack.tags.items() if t.cls == "scnr")
    scn = pack.node(scenario_tag)
    palette = [pack.dep(a, "reference") for a in scn["actor palette"]]
    spawns, spawn_manifest = [], []
    for ei, encounter in enumerate(inv["encounters"]):
        bsp = encounter["precomputed bsp index"]
        if bsp > 6: continue
        for si, squad in enumerate(encounter["squads"]):
            locations = squad["starting locations"]
            # Original squad count limits preserved, deterministic first locations.
            count = max(squad["normal diff count"], squad["insane diff count"])
            if count <= 0: count = len(locations)
            for location in locations[:count]:
                actor_type = location["actor type"]
                if actor_type < 0: actor_type = squad["actor type"]
                if not 0 <= actor_type < len(palette):
                    raise ValueError(f"unresolved actor: {encounter['name']}/{squad['name']}")
                variant = palette[actor_type]
                variant_node = pack.node(variant)
                unit = pack.dep(variant_node, "unit")
                model = pack.dep(pack.node(unit), "model")
                path = pack.tags[unit].path.lower()
                kind = next((n for token,n in (("hunter",5),("elite",4),("jackal",3),("grunt",2),("marine",1)) if token in path), 0)
                faction = 2 if kind >= 2 else 1
                sid = len(spawns)
                waypoints=[]
                command_index=location["command list"]
                if command_index>=0:
                    commands=inv["command lists"][command_index]
                    for command in commands["commands"]:
                        point=command["point 1"]
                        if command["atom type"] in ("go to", "go to and face", "move immediate") and 0<=point<len(commands["points"]):
                            waypoints.append(commands["points"][point]["position"])
                    waypoints=waypoints[:8]
                flags = SPAWN_FLAG_DISABLED if sid in disabled else 0
                original_model = model
                model = swapped.get(sid, model)
                spawns.append(struct.pack(SPAWN_ROW, sid, ei, si, squad["platoon"] & NONE, model, variant,
                                          bsp, kind, faction, *location["position"], location["facing"],len(waypoints),
                                          *[x for point in waypoints+[[0,0,0]]*(8-len(waypoints)) for x in point], flags))
                spawn_manifest.append({"id":sid, "encounter":encounter["name"], "squad":squad["name"],
                                       "unit":pack.tags[unit].path, "model":model, "bsp":bsp, "disabled":bool(flags),
                                       "model_original":original_model})
    if len(spawns) > 512: raise ValueError("too many spawn records")
    # Preserve script object-name IDs; unnamed machines take spare ids above the object names. Every machine placement
    # gets a row (OpenCE ticks every machine, not only doors): a gear or light is not a collider but still has a position.
    doors = []
    stats = new_stats()
    named_machines={n["object index"]:i for i,n in enumerate(inv["object names"]) if n["object type"]=="device machine"}
    next_object_id=len(inv["object names"])
    boxes=[chunk_bounds(directory / "bsp" / f"a10{chr(97+bsp)}.dcb") for bsp in range(7)]
    for placement_index, placement in enumerate(inv["machines"]):
        obj = pack.dep(scn["machine palette"][placement["type"]], "name")
        is_door="\\doors\\" in pack.tags[obj].path.lower()
        name_index=named_machines.get(placement_index)
        if name_index is None:
            name_index=next_object_id; next_object_id+=1
        if name_index>=MAX_OBJECTS: raise ValueError("device namespace exhausted")
        containing=[bsp for bsp,bounds in enumerate(boxes) if any(all(box[j]-.5<=placement["position"][j]<=box[j+3]+.5 for j in range(3)) for box in bounds)]
        bsp=containing[0] if len(containing)==1 else NONE
        doors.append(machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats))
    groups = group_rows(inv)
    print(stats_line(stats, len(doors)))
    points = []
    for p in inv["cutscene flags"]:
        # The scenario's own developer teleports ("cheat_*" cutscene flags) are the mid-mission entry points of the level select.
        # Several overlap two BSPs by bounds; the BSP of the mission's encounters (airlock_1 2, lifepod_1 4, tunnel 5) decides.
        bsp = 1 if p["name"] in ("chief_basea10", "player1_playona10") else CHEAT_BSP.get(p["name"], NONE)
        points.append(struct.pack("<32s5fI", name32(p["name"]), *p["position"], *p["facing"], bsp))
    start_point = len(points)
    for bsp in range(7):
        starts = [p for p in inv["player starting locations"] if p["bsp index"] == bsp]
        if starts:
            p = starts[0]; pos, yaw = p["position"], p["facing"]
        else:
            switch = next(s for s in inv["bsp switch trigger volumes"] if s["destination"]==bsp)
            v = inv["trigger volumes"][switch["trigger volume"]]
            f,u = v["rotation vector forward"],v["rotation vector up"]
            left=(u[1]*f[2]-u[2]*f[1],u[2]*f[0]-u[0]*f[2],u[0]*f[1]-u[1]*f[0])
            pos=[v["starting corner"][j]+sum(axis[j]*size*0.5 for axis,size in zip((f,left,u),v["ending corner offset"])) for j in range(3)]
            yaw=math.atan2(f[1],f[0])
        points.append(struct.pack("<32s5fI", name32(f"__start_{bsp}"), *pos, yaw, 0.0, bsp))
    compiler.build(start_point)
    parts = [
        [volume_record(v) for v in inv["trigger volumes"]],
        [struct.pack("<3I", s["trigger volume"], s["source"], s["destination"]) for s in inv["bsp switch trigger volumes"]],
        points, spawns, doors,
        [struct.pack("<3I32s", s,n,g,name32(name)) for s,n,g,name in compiler.tracks],
        [struct.pack("<4If", *i) for i in compiler.code],
        [struct.pack("<2If", *p) for p in compiler.pred],
        [struct.pack("<f", v) for v in compiler.initial],
    ]
    body = b"".join(row for section in parts for row in section) + b"".join(groups)
    unknown = (disabled | set(swapped)) - {i for i in range(len(spawns))}
    if unknown:
        raise ValueError(f"profile names spawn ids the package does not have: {sorted(unknown)[:8]}")
    header = struct.pack(HEADER, b"DCAM", VERSION, 64+len(body), fnv1a(body), *[len(s) for s in parts], FLAG_A10_STAGES, len(groups), 0)
    target = source / "a10.dccp"
    target.write_bytes(header+body)
    audit = {
        "format": 1, "scope": "Dreamcast gameplay adaptation of full a10, not complete HSC emulation",
        "source_sha256": hashlib.sha256((source/"scripts.json").read_bytes()).hexdigest(),
        "threads": [dict(name=n,gate=g,instructions=c) for s,c,g,n in compiler.tracks],
        "spawns": spawn_manifest,
        "sound_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["dialogue"]}),
        "music_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["music"]}),
        "approximations": compiler.audit,
        "disabled_spawns": sorted(disabled),
        "swapped_spawns": {str(k): v for k, v in sorted(swapped.items())},
        "profile": {"id": profile.get("id"), "name": profile.get("name")} if profile else None,
        "limitations": ["Tutorial uses controls exercise, not original cryo animation and assistant sequence",
                        "Witness checks and NPC command-list arrivals are approximated complete",
                        "AI tactical orders, migrations, invulnerability staging and special effects omitted",
                        "Squads use deterministic starting locations and maximum listed difficulty count",
                        "Generic door extent; collision/render integration must use actual model where available",
                        "Conversation variant 1 chosen deterministically; music alternate layers omitted",
                        "Only initial command-list movement points baked; later tactical re-routing omitted",
                        "Bridge cinematic uses original entry gates and post-scene teleport; captain staging delegated",
                        "Final battle retains original volume groups, enemy waits/timeouts and end trigger timeout"],
    }
    (source / "runtime_audit.json").write_text(json.dumps(audit, indent=2)+"\n")
    pack.stream.close()
    return target, [len(s) for s in parts], len(compiler.audit)


def bsp_names(pack, scn):
    """The scenario's structure bsps in order: the BSP index every table uses."""
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def alpha_package(directory, name):
    """A scriptless map's package (docs/MAPS.md, Alpha maps): its trigger and BSP switch volumes (players.c:5072 switches BSP on
    its own), its doors from the scenario device groups, one start point per BSP and a single track that ends at once. No
    spawns, no scripts. Flags 0: BSP switches are not held by a10's stages."""
    source = directory / "campaign"
    inv = json.loads((source / "inventory.json").read_text())
    pack = Pack(directory)
    scenario_tag = next(i for i, t in pack.tags.items() if t.cls == "scnr")
    scn = pack.node(scenario_tag)
    names = bsp_names(pack, scn)
    if len(names) > MAX_BSPS:
        raise ValueError(f"{name}: {len(names)} BSPs (max {MAX_BSPS})")
    boxes = [chunk_bounds(directory / "bsp" / f"{b}.dcb") if (directory / "bsp" / f"{b}.dcb").exists() else [] for b in names]   # an empty BSP (d40_space) is not converted

    def bsp_of(pos):
        hit = [b for b, bounds in enumerate(boxes) if any(all(box[j] - .5 <= pos[j] <= box[j + 3] + .5 for j in range(3)) for box in bounds)]
        return hit
    doors = []
    stats = new_stats()
    named_machines = {n["object index"]: i for i, n in enumerate(inv["object names"]) if n["object type"] == "device machine"}
    next_object_id = len(inv["object names"])
    for placement_index, placement in enumerate(inv["machines"]):
        obj = pack.dep(scn["machine palette"][placement["type"]], "name")
        is_door = "\\doors\\" in pack.tags[obj].path.lower() or "door" in pack.tags[obj].path.lower().split("\\")[-1]
        name_index = named_machines.get(placement_index)
        if name_index is None:
            name_index = next_object_id
            next_object_id += 1
        if name_index >= MAX_OBJECTS:
            break   # CAMPAIGN_MAX_OBJECTS: the rest keep their placement only
        containing = bsp_of(placement["position"])
        bsp = containing[0] if len(containing) == 1 else NONE
        doors.append(machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats))
    groups = group_rows(inv)
    print(f"{name}: {stats_line(stats, len(doors))}")
    points = []
    switches = inv["bsp switch trigger volumes"]
    for bsp in range(len(names)):
        starts = [p for p in inv["player starting locations"] if p["bsp index"] == bsp]
        if starts:
            pos, yaw = starts[0]["position"], starts[0]["facing"]
        else:   # the middle of a switch volume into this BSP (spawn_points.py snaps it to the floor at build time)
            switch = next((s for s in switches if s["destination"] == bsp), None)
            if switch is None:
                continue
            v = inv["trigger volumes"][switch["trigger volume"]]
            f, u = v["rotation vector forward"], v["rotation vector up"]
            left = (u[1]*f[2]-u[2]*f[1], u[2]*f[0]-u[0]*f[2], u[0]*f[1]-u[1]*f[0])
            pos = [v["starting corner"][j] + sum(axis[j]*size*0.5 for axis, size in zip((f, left, u), v["ending corner offset"])) for j in range(3)]
            yaw = math.atan2(f[1], f[0])
        points.append(struct.pack("<32s5fI", name32(f"__start_{bsp}"), *pos, yaw, 0.0, bsp))
    parts = [
        [volume_record(v) for v in inv["trigger volumes"]],
        [struct.pack("<3I", s["trigger volume"], s["source"], s["destination"]) for s in switches
         if s["source"] < len(names) and s["destination"] < len(names)],
        points, [], doors,
        [struct.pack("<3I32s", 0, 1, 0, name32("dc_alpha"))],
        [struct.pack("<4If", OPS["end"], 0, 0, 0, 0.0)],
        [],
        [struct.pack("<f", 0.0) for _ in range(128)],
    ]
    body = b"".join(row for section in parts for row in section) + b"".join(groups)
    header = struct.pack(HEADER, b"DCAM", VERSION, 64 + len(body), fnv1a(body), *[len(s) for s in parts], 0, len(groups), 0)
    target = source / f"{name}.dccp"
    target.write_bytes(header + body)
    pack.stream.close()
    return target, [len(s) for s in parts]


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--alpha", action="store_true", help="a scriptless map: volumes, switches, doors, start points only")
    parser.add_argument("--profile", type=Path, help="frozen dce-map-editor profile snapshot (default: the pinned build version); its `spawns` rows disable spawns")
    args=parser.parse_args(argv)
    import cutscene_profiles as cp
    root = ht.ROOT / "assets_build" / args.map
    if args.alpha or args.map != "a10":
        target, counts = alpha_package(root, args.map)
        print(f"{target}: {target.stat().st_size:,} bytes (alpha), {counts[0]} volumes, {counts[1]} switches, "
              f"{counts[2]} start points, {counts[4]} devices")
        return
    if args.profile:
        profile = cp.upgrade_profile(json.loads(args.profile.read_text(encoding="utf-8")))
    else:
        profile = cp.load_selected_build_profile(root)   # read-only: never writes the editor project
    target, counts, approximations = package(root, profile)
    print(f"{target}: {target.stat().st_size:,} bytes, {counts[5]} tracks, {counts[3]} spawns, {counts[4]} devices, "
          f"{len(disabled_spawn_ids(profile))} spawns disabled, {len(spawn_model_overrides(profile))} re-modelled by the editor profile")
    print(f"{approximations} explicit approximations in campaign/runtime_audit.json")


if __name__ == "__main__": main()
