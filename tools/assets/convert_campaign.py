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
import convert_ai
from inspect_campaign import PackedMap, plain, cstring, span

NONE = 0xFFFFFFFF
STAGE_GLOBAL = 127
OPS = {n: i for i, n in enumerate(("end", "wait", "delay", "set", "event", "branch", "jump"))}
PRED = {n: i for i, n in enumerate(("const", "global", "volume", "bsp", "living", "device", "difficulty",
                                 "not", "and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max", "strength", "sound_time",
                                 "random_range", "actors_volume", "can_see", "quiet", "action", "grenades", "saving", "cl_status", "shield", "random_int", "conv_status", "look_inverted", "joystick_normal"))}
EVENT = {n: i for i, n in enumerate(("movie", "spawn", "erase", "checkpoint", "objective", "equipment",
                                   "teleport", "door", "dialogue", "win", "bsp", "tutorial", "kill", "music",
                                   "rumble_set", "rumble_start", "rumble_stop", "nav_on", "nav_off", "effect", "actor", "help", "object", "ai", "conversation", "screen", "shake", "player", "camera"))}
PLAYER_AUX = {"input": 0, "hud_show": 1, "hud_blink": 2, "max": 3, "current": 4, "invert_pitch": 5, "rumble": 6}   # src/campaign.h CAMP_PLAYER_*
HUD_PIECES = {"crosshair": 0, "health": 1, "shield": 2, "motion_sensor": 3}                                         # CAMP_HUD_*
CAMERA_AUX = {"cinematic": 0, "control": 1, "set": 2}                                                              # CAMP_CAMERA_*
SCREEN_FLASH = 5                                                                                                   # CAMP_SCREEN_FLASH
INLINE_STATIC = ("test_looking_tech",)   # static scripts whose body runs in the caller's thread
STAGING_NOTES = {
    "unit_enter_vehicle": "The player is not seated in the cryo tube: the controls are locked by player_enable_input and the view is the player's",
    "unit_exit_vehicle": "No exit animation: the cryo exit is the scripted camera, the fades and the teleport to the exit flag",
    "unit_open": "The cryo tube is not drawn in campaign mode (vehicles have no .pl row): its hatch has no animation",
    "unit_close": "The cryo tube is not drawn in campaign mode (vehicles have no .pl row): its hatch has no animation",
    "object_beautify": "The player's body is not drawn: no cyborg exit animation in the package",
    "player_camera_control": "Only gates the zoom rotation (player_control.c:743), which input control already disables",
    "ai_grenades": "Actors do not throw grenades, so there is nothing to switch",
    "game_skip_ticks": "main.c:1639 skips up to 15 ticks at once to hide the stutter of a cinematic start: nothing to hide here",
    "cinematic_screen_effect_start": "The screen filters (desaturation tint, convolution) need a post effect pass the console cannot afford",
    "cinematic_screen_effect_stop": "The screen filters (desaturation tint, convolution) need a post effect pass the console cannot afford",
    "cinematic_screen_effect_set_filter": "The screen filters (desaturation tint, convolution) need a post effect pass the console cannot afford",
    "cinematic_screen_effect_set_filter_desaturation_tint": "The screen filters (desaturation tint, convolution) need a post effect pass the console cannot afford",
    "cinematic_screen_effect_set_convolution": "The screen filters (desaturation tint, convolution) need a post effect pass the console cannot afford",
}
SHAKE_TEMP = 116   # six scratch globals: max translation (3) then max rotation (3) of a player effect
RUMBLE_TEMP_LOW, RUMBLE_TEMP_HIGH = 125, 126
THREADS = (
    ("mission_bsp", 1), ("mission_cryo_explosion", 1), ("mission_containment_1", 1),
    ("mission_crossfire", 1), ("tutorial_first_contact", 1),
    ("mission_shoot", 2), ("mission_cafeteria", 2), ("mission_airlock_1", 2),
    ("mission_flank", 2), ("mission_loop", 2), ("mission_airlock_2", 2),
    ("mission_knot", 2), ("mission_stairs", 2), ("mission_containment_2", 2),
    ("mission_lifepod_1", 2), ("mission_tunnel", 2), ("cryo_search", 2),
    ("mission_boom", 2), ("mission_final", 2),
    ("test_looking_cycle_center", 0), ("test_looking_cycle_left", 0), ("test_looking_cycle_right", 0), ("test_looking_cycle_up", 0),
    ("test_looking_cycle_down", 0), ("test_looking_cycle", 0), ("test_looking_choose_cycle", 0),   # the tutorial's look test (continuous, run from the start)
    ("tutorial_moving_jump", 1), ("tutorial_moving_crouch", 1), ("tutorial_ladder", 1),   # hint scripts of the tutorial (auto-start)
    ("test_melee", 2), ("tutorial_light", 2), ("tutorial_weapon", 2),
    ("flavor_intercom", 1), ("flavor_rumble", 1), ("bridge_flavor_cycle", 1), ("lifepod_1_blasts", 2),   # continuous ship life
    ("music_a10", 1), ("music_a10_01", 1), ("music_a10_03", 1), ("music_a10_04", 1),
    ("music_a10_05", 1), ("music_a10_06", 1), ("music_a10_07", 1),
)


ACTOR_AUX = {"object_cannot_take_damage": 0, "object_can_take_damage": 1, "unit_doesnt_drop_items": 2, "units_set_current_vitality": 3}
MAX_TRACKS = 96   # src/campaign.h CAMPAIGN_MAX_TRACKS
SAVE_AUX = {"game_save": 0, "game_save_no_timeout": 1, "game_save_totally_unsafe": 2, "game_save_cancel": 3}
HELP_AUX = {"show_hud_help_text": 0, "enable_hud_help_flash": 1, "hud_set_help_text": 2, "display_scenario_help": 3, "player_action_test_reset": 4}
# player_control.c:1665-1740: the action bits src/campaign.h CAMP_ACT_*
ACTION_TESTS = {"player_action_test_primary_trigger": 1, "player_action_test_grenade_trigger": 2, "player_action_test_jump": 4,
                "player_action_test_action": 8, "player_action_test_zoom": 16, "player_action_test_look_relative_left": 32,
                "player_action_test_look_relative_right": 64, "player_action_test_look_relative_up": 128,
                "player_action_test_look_relative_down": 256, "player_action_test_look_relative_all_directions": 480,
                "player_action_test_accept": 512, "player_action_test_back": 1024}
# src/ai.h AI_OP_*: the CAMP_AI event value
AI_OPS = {"ai_magically_see_encounter": 0, "ai_magically_see_players": 1, "ai_try_to_fight": 2, "ai_try_to_fight_player": 3,
          "ai_try_to_fight_nothing": 4, "ai_braindead": 5, "ai_playfight": 6, "ai_force_active": 7, "ai_free": 8, "ai_migrate": 9,
          "ai_defend": 10, "ai_attack": 11, "ai_retreat": 12, "ai_follow_target_players": 13, "ai_follow_target_disable": 13,
          "ai_timer_expire": 14, "ai_command_list": 15, "ai_command_list_advance": 16, "ai_command_list_by_unit": 17}
AI_REF_ARG2 = {"ai_magically_see_encounter", "ai_try_to_fight", "ai_migrate"}
AI_FLAG_ARG2 = {"ai_braindead", "ai_playfight", "ai_force_active"}
THREAD_NAMES = {name for name, _ in THREADS}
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


def effect_info(pack, tag):
    """(first snd! part, largest damage cutoff radius of its damaging jpt! parts) of an effe tag (hs effect_new)."""
    sound, radius = NONE, 0.0
    for event in pack.node(tag)["events"]:
        for part in event["parts"]:
            ref = part["type"]
            if not ref: continue
            cls = pack.tags[ref.id].cls
            if cls == "snd!" and sound == NONE: sound = ref.id
            elif cls == "jpt!":
                jpt = pack.node(ref.id)
                upper = jpt["damage upper bound"]
                if max(upper if isinstance(upper, (tuple, list)) else (upper,)) > 0:
                    cut = jpt["radius"]
                    radius = max(radius, float(max(cut) if isinstance(cut, (tuple, list)) else cut))
    return sound, radius


def damage_info(pack, tag):
    """What the player sees and feels of a jpt! damage effect (hs damage_new): its snd!, damage, screen flash and the two vibration motors."""
    jpt = pack.node(tag)
    upper = jpt["damage upper bound"]
    scalar = lambda v: float(max(v) if isinstance(v, (tuple, list)) else v)
    return dict(sound=pack.dep(jpt, "sound"), damage=scalar(upper), flash_type=jpt["type"], fade=jpt["fade function"],
                intensity=float(jpt["maximum intensity"]), color=[float(x) for x in jpt["color"]], duration=float(jpt["duration"]),
                low=(float(jpt["low frequency vibrate frequency"]), float(jpt["low frequency vibrate duration"]), jpt["low frequency vibrate fade function"]),
                high=(float(jpt["high frequency vibrate frequency"]), float(jpt["high frequency vibrate duration"]), jpt["high frequency vibrate fade function"]))


def sfx_loops(manifest):
    """The lsnd tags of the audio manifest whose loop track plays a sound of the sfx pak (the dialogue index streams music, dialog and cutscene only)."""
    pak = {}
    for entry in manifest.get("entries", []): pak[entry["tag"]] = entry["pak"]
    return {sound["tag"] for sound in manifest.get("loops", []) if sound["tracks"] and
            pak.get(sound["tracks"][0].get("loop")) == "sfx"}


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
    def __init__(self, inventory, scripts, sound_durations=None, tag_classes=None, effect_info=None, damage_info=None, sfx_loops=()):
        self.inv, self.scripts = inventory, scripts
        self.sfx_loops = set(sfx_loops)   # lsnd tags whose sounds are sfx clips (tools/audio/convert_audio.py pak 'sfx'): no streamed track to play
        self.damage_info = damage_info or (lambda tag: None)   # jpt! tag -> damage_info() dict
        self.effect_info = effect_info or (lambda tag: (NONE, 0.0))   # effe tag -> (first snd! tag, damage cutoff radius)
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
        self.npc_real = 0   # inside an `or` / `not`: a volume test over units is evaluated for real, else it is an arrival wait
        self.stage_slot, self.stage = None, 0   # the wake counter of the woken script being compiled and the `sleep -1` stages seen
        self.wake_slots, self.wake_queue = {}, []   # dormant scripts a compiled script wakes: script name -> its wake global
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

    def timeout_ticks(self, datum):
        """A sleep_until timeout: a constant, or (sound_impulse_time <snd!>) which is that sound's source length in ticks."""
        name, args, _ = self.parse(datum)
        if name != "sound_impulse_time":
            return self.constant(datum)
        tag = self.sound_tag(args[0])
        if tag not in self.sound_durations:
            raise ValueError(f"missing sound duration for timeout {tag}")
        return float(self.sound_durations[tag])

    def wake_script(self, script):
        """`(wake script)` from the hand-built tracks: the same counter increment the compiled wake statement makes."""
        slot = self.wake_slot(script)
        pred = len(self.pred)
        self.token("global", slot); self.token("const", value=1); self.token("+")
        self.emit("set", slot, pred, 3)

    def stage_wait(self):
        """`(sleep -1)` in a woken script: it sleeps until the next `wake` of it (a staged script such as dialog_flavor_captain); in any other
        script it ends the thread, as hs does when nothing wakes it."""
        self.stage += 1
        pred = len(self.pred)
        self.token("global", self.stage_slot); self.token("const", value=self.stage + 1); self.token(">=")
        self.emit("wait", pred, 3, value=-1)

    def wake_slot(self, script):
        """The global a `wake script` sets and the dormant script's track waits on (hs_runtime.c:1280 hs_wake_by_name)."""
        if script not in self.wake_slots:
            slot = len(self.globals) + len(self.wake_slots)
            if slot >= SHAKE_TEMP:
                raise ValueError("too many woken scripts for the global table")
            self.wake_slots[script] = slot
            self.wake_queue.append(script)
        return self.wake_slots[script]

    def scale_constant(self, datum):
        """A sound scale: a constant, or the middle of a (real_random_range a b) (the port plays one volume per call site)."""
        name, args, _ = self.parse(datum)
        if name == "real_random_range": return (self.constant(args[0]) + self.constant(args[1])) * 0.5
        return self.constant(datum)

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
            self.npc_real += name == "or"
            self.expression(args[0])
            for arg in args[1:]:
                self.expression(arg)
                self.token(name)
            self.npc_real -= name == "or"
        elif name == "not":
            self.npc_real += 1
            self.expression(args[0]); self.token("not")
            self.npc_real -= 1
        elif name == "real_random_range":
            self.expression(args[0]); self.expression(args[1]); self.token("random_range")
        elif name == "random_range":
            self.expression(args[0]); self.expression(args[1]); self.token("random_int")
        elif name in ("volume_test_objects", "volume_test_objects_all", "volume_test_object"):
            if self.parse(args[1])[0] not in ("players", "player0", "player1") and not self.npc_real:
                # A unit arriving in a volume is the end of a command list or a migration, neither of which moves a unit yet (the
                # waits would never end): approximated complete. Under `or` / `not` the test is real (below).
                self.note(datum, "NPC arrival volume approximated complete; player volumes remain exact")
                self.token("const", value=1)
            elif self.parse(args[1])[0] not in ("players", "player0", "player1"):
                # hs_library_external.c:205 over the living units of an ai reference; `list_get n` picks the nth of them
                target, target_args, _ = self.parse(args[1])
                index = -1
                if target == "list_get":
                    index = int(self.constant(target_args[1]))
                    target, target_args, _ = self.parse(target_args[0])
                if target != "ai_actors" or not 0 <= index + 1 < 256:
                    raise ValueError(f"{self.owner}: unsupported object list in volume test at {datum}")
                volume = self.nodes[args[0]]["data"] & 0xffff
                if volume >= 256: raise ValueError(f"{self.owner}: volume index {volume} does not fit a volume test")
                self.token("actors_volume", self.nodes[target_args[0]]["data"], ((index + 1) * 256 + volume) * 2 + (name == "volume_test_objects_all"))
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
        elif name in ("objects_can_see_object", "objects_can_see_flag"):
            # hs_library_external.c:307-360: the player's head and looking vector against the point (units.c:2927 unit_can_see_point)
            if self.parse(args[0])[0] not in ("players", "player0"):
                raise ValueError(f"{self.owner}: {name} from something other than the player at {datum}")
            degrees = int(round(self.constant(args[2])))
            if not 0 < degrees < 1024: raise ValueError(f"{self.owner}: view cone of {degrees} degrees at {datum}")
            if name == "objects_can_see_flag":
                self.token("can_see", 0xC1000000 | (self.nodes[args[1]]["data"] & 0xffff), degrees)
            else:
                target, target_args, node = self.parse(args[1])
                if target is None:   # a placed machine by object name
                    self.token("can_see", 0xC0000000 | (node["data"] & 0xffff), degrees)
                else:
                    index = 0
                    if target == "list_get":
                        index = int(self.constant(target_args[1]))
                        target, target_args, _ = self.parse(target_args[0])
                    if target != "ai_actors": raise ValueError(f"{self.owner}: unsupported object in {name} at {datum}")
                    self.token("can_see", self.nodes[target_args[0]]["data"], (index + 1) * 1024 + degrees)
        elif name == "ai_command_list_status":
            # ai_script.c:4354: the highest status of the units of the list (1 finished, 2 waiting for the advance, 3 running)
            target, target_args, _ = self.parse(args[0])
            if target != "ai_actors": raise ValueError(f"{self.owner}: command list status of a non-ai object list at {datum}")
            self.token("cl_status", self.nodes[target_args[0]]["data"])
        elif name == "unit_get_shield":
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: shield of a non-player at {datum}")
            self.token("shield")
        elif name == "unit_get_total_grenade_count":
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: grenade count of a non-player at {datum}")
            self.token("grenades")
        elif name in ACTION_TESTS:
            self.token("action", ACTION_TESTS[name])
        elif name == "game_all_quiet":
            self.token("quiet")   # game.c:518, published by the level
        elif name == "cinematic_skip_start":
            self.note(datum, "Presentation witness/safety test approximated true")
            self.token("const", value=1)
        elif name == "sound_impulse_time":
            tag=self.sound_tag(args[0])
            if tag not in self.sound_durations:
                raise ValueError(f"missing sound duration for required script query {tag}")
            self.token("sound_time", tag, self.sound_durations[tag])
        elif name == "player0_look_pitch_is_inverted":
            self.token("look_inverted")
        elif name == "player0_joystick_set_is_normal":
            self.token("joystick_normal")   # the level answers from the control scheme: a look stick or a mouse is the normal set
        elif name == "game_saving":
            self.token("saving")   # main_saving_map
        elif name == "game_is_cooperative":
            self.note(datum, "Single-player query: no second player")
            self.token("const", value=0)
        elif name == "ai_conversation_status":
            self.token("conv_status", self.nodes[args[0]]["data"] & 0xffff)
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
                if movie != "x10": self.event("checkpoint", 0, SAVE_AUX["game_save_totally_unsafe"])   # cinematic_skip_start (a10 script): save before the scene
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
            timeout = self.timeout_ticks(args[2]) / 30 if len(args) >= 3 else -1.0
            self.emit("wait", start, length, value=timeout)
        elif name == "sleep":
            if len(args) > 1:
                self.note(datum, "Original thread cancellation unnecessary after bridge adaptation")
                return
            try: forever = self.stage_slot is not None and self.constant(args[0]) == -1
            except ValueError: forever = False
            if forever:
                self.stage_wait()
                return
            start, length = self.expr_range(args[0])
            self.emit("delay", start, length)
        elif name == "set":
            start, length = self.expr_range(args[1])
            self.emit("set", self.nodes[args[0]]["data"] & 0xffff, start, length)
        elif name in ("ai_place", "ai_erase", "ai_kill"):
            self.event({"ai_place":"spawn", "ai_erase":"erase", "ai_kill":"kill"}[name], self.nodes[args[0]]["data"])
        elif name in SAVE_AUX:
            # main.c:1609 / :1624 / :987 / :915. The save itself happens when the world is safe (game_safe_to_save), not here.
            self.event("checkpoint", 0, SAVE_AUX[name])
        elif name in DEVICE_AUX:
            # aux: 0 set_position (group change), 1 set_power, 2 operates_automatically_set, 3 set_position_immediate (group snap),
            # 4 device_group_set (arg = group index), 5 device_group_set_immediate. hs.c:7594-7648.
            self.event("door", self.nodes[args[0]]["data"] & 0xffff, DEVICE_AUX[name], self.constant(args[1]))
        elif name == "player_add_equipment":
            if self.parse(args[0])[0] == "player0":
                self.event("equipment", self.nodes[args[1]]["data"] & 0xffff)
        elif name == "ai_conversation":
            conversation_index=self.nodes[args[0]]["data"] & 0xffff
            conversation=self.inv["ai conversations"][conversation_index]
            if conversation_index >= 32: raise ValueError(f"{self.owner}: conversation {conversation_index} beyond the status table")
            self.event("conversation",conversation_index,0)   # begin: the level says whether its participants exist (status 1 or 5)
            start=len(self.pred);self.token("conv_status",conversation_index);self.token("const",value=5);self.token("!=")
            unable=self.emit("branch",start,3)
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
            self.code[unable][3]=len(self.code)
            self.event("conversation",conversation_index,1)
            self.note(datum,"Conversation variant 1 uses source sound timers and post-line delay; it is unable to begin without its required participants; actor speech interrupts and the run to the player are omitted")
        elif name == "sound_impulse_start": self.event("dialogue",self.sound_tag(args[0]),1,self.scale_constant(args[2]))
        elif name in ("sound_looping_start", "sound_looping_stop") and self.sound_tag(args[0], True) in self.sfx_loops:
            # an sfx looping sound (the shield charger's plasma charging hum): the console's looping voices belong to the ambience bank
            self.note(datum, "A looping sound made of sfx clips has no scripted loop channel; omitted")
        elif name == "sound_looping_start": self.event("music",self.sound_tag(args[0],True),0,self.constant(args[2]))
        elif name == "sound_looping_stop": self.event("music",self.sound_tag(args[0],True),1)
        elif name == "sound_looping_set_alternate": self.event("music",self.sound_tag(args[0],True),2,float(self.constant(args[1]) != 0))
        elif name in ("player_effect_set_max_translation", "player_effect_set_max_rotation"):
            # player_effects.c:672 / :397: horizontal, vertical, depth (units) / yaw, pitch, roll (degrees); the shake is scaled by the effect ramp
            base = SHAKE_TEMP + (3 if name.endswith("rotation") else 0)
            for k in range(3): self.set_expression(base + k, args[k])
            self.event("shake", base, int(name.endswith("rotation")))
        elif name in ("player_effect_rumble", "player_effect_impact"):
            # static scripts of the scenario (set the shake and rumble maxima and start the effect): compiled in place
            self.statement(self.roots[name]["root"])
        elif name == "hud_set_objective_text":
            self.event("objective", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "player_enable_input":
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["input"])
        elif name.startswith("hud_show_") and name[9:] in HUD_PIECES:
            self.event("player", HUD_PIECES[name[9:]], PLAYER_AUX["hud_show"], float(self.constant(args[0]) != 0))
        elif name.startswith("hud_blink_") and name[10:] in HUD_PIECES:
            self.event("player", HUD_PIECES[name[10:]], PLAYER_AUX["hud_blink"], float(self.constant(args[0]) != 0))
        elif name in ("unit_set_maximum_vitality", "unit_set_current_vitality"):
            # unit_scripting_commands.c:21 / :46 on the player: body and shield absolute (maximum: object_initialize_vitality, damage.c:414)
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: {name} on a non-player at {datum}")
            body, shield = self.constant(args[1]), self.constant(args[2])
            if not (0 <= body <= 65535 and shield == int(shield) and 0 <= shield <= 65535): raise ValueError(f"{self.owner}: vitality {body} {shield} at {datum}")
            self.event("player", int(shield), PLAYER_AUX["max" if name.endswith("maximum_vitality") else "current"], body)
        elif name == "player0_look_invert_pitch":
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["invert_pitch"])
        elif name == "damage_new":
            # hs damage_new at a cutscene flag: a damage effect with no damage (a10's shield charger zapper) leaves the player its screen flash,
            # vibration and sound; the flag lies inside the trigger volume the player stands in when the script fires it (yellow_square)
            info = self.damage_info(self.nodes[args[0]]["data"] & 0xffff)
            if info is None or info["damage"] > 0: raise ValueError(f"{self.owner}: damage_new of a damaging effect at {datum}")
            if info["flash_type"] != "lighten" or info["fade"] != "linear" or any(m[2] != "linear" for m in (info["low"], info["high"])):
                raise ValueError(f"{self.owner}: damage effect with another flash or fade at {datum}")
            ticks, intensity = int(round(info["duration"] * 30)), int(round(max(0.0, min(1.0, info["intensity"])) * 255))
            rgb = [int(round(max(0.0, min(1.0, c)) * 255)) for c in info["color"][1:4]]   # real_argb_color: alpha first
            self.event("screen", ticks | intensity << 16, SCREEN_FLASH, rgb[0] << 16 | rgb[1] << 8 | rgb[2])
            for motor, (frequency, duration, _) in enumerate((info["low"], info["high"])):
                if frequency > 0 and duration > 0: self.event("player", int(round(duration * 30)) | motor << 16, PLAYER_AUX["rumble"], frequency)
            if info["sound"] != NONE: self.event("dialogue", info["sound"], 1, 1.0)
            self.note(datum, "Damage effect applied to the player unconditionally: the zapper's flag lies in the volume the player is held in")
        elif name == "sound_impulse_stop":
            self.event("dialogue", self.sound_tag(args[0]), 3)   # game_sound.c: the impulse stops, a line queued behind it is dropped
        elif name == "cinematic_start":
            self.event("camera", 1, CAMERA_AUX["cinematic"])
        elif name == "cinematic_stop":
            self.event("camera", 0, CAMERA_AUX["cinematic"])
        elif name == "camera_control":
            self.event("camera", int(self.constant(args[0]) != 0), CAMERA_AUX["control"])
        elif name == "camera_set":
            point = self.nodes[args[0]]["data"] & 0xffff
            if point >= len(self.inv["cutscene camera points"]): raise ValueError(f"{self.owner}: camera point {point} does not exist at {datum}")
            self.event("camera", point, CAMERA_AUX["set"], self.constant(args[1]))
        elif name == "object_teleport":
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: teleport of a non-player at {datum}")
            self.event("teleport", self.nodes[args[1]]["data"] & 0xffff)
        elif name in ("unit_enter_vehicle", "unit_exit_vehicle", "unit_open", "unit_close", "object_beautify", "player_camera_control",
                      "ai_grenades", "game_skip_ticks", "cinematic_screen_effect_start", "cinematic_screen_effect_stop", "cinematic_screen_effect_set_filter",
                      "cinematic_screen_effect_set_filter_desaturation_tint", "cinematic_screen_effect_set_convolution"):
            self.note(datum, STAGING_NOTES[name])
        elif name == "player_effect_set_max_rumble":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_set",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_start":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_start",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_stop":
            self.set_expression(RUMBLE_TEMP_LOW,args[0])
            self.event("rumble_stop",RUMBLE_TEMP_LOW)
        elif name in ("activate_team_nav_point_flag", "deactivate_team_nav_point_flag"):
            # hs.c:14672-14690. activate [navpoint (hudg arrow index), team, cutscene flag, real z offset]; deactivate [team, flag]. The
            # player is the only team the port draws for, and flags are exported in scenario order (campaign points 0..n-1).
            if name.startswith("activate"):
                arrow=self.nodes[args[0]]["data"] & 0xffff; flag=self.nodes[args[2]]["data"] & 0xffff
                self.event("nav_on",flag,arrow,self.constant(args[3]))
            else:
                self.event("nav_off",self.nodes[args[1]]["data"] & 0xffff)
        elif name == "cinematic_show_letterbox":
            self.event("screen", int(self.constant(args[0]) != 0), 0)
        elif name == "show_hud":
            self.event("screen", int(self.constant(args[0]) != 0), 1)
        elif name == "cinematic_set_title":
            # scenario cutscene_chapter_titles: the string of the title in the help text; all three a10 titles share one layout
            index = self.nodes[args[0]]["data"] & 0xffff
            title = self.inv["cutscene titles"][index]
            if (title["text bounds"], title["justification"], title["fade in time"], title["up time"], title["fade out time"]) != ([425, 0, 446, 597], "right", 30.0, 120.0, 30.0):
                raise ValueError(f"{self.owner}: chapter title {index} does not have the layout the HUD draws")
            self.event("screen", title["string index"], 2)
        elif name in ("fade_in", "fade_out"):
            rgb = [int(round(max(0.0, min(1.0, self.constant(a))) * 255)) for a in args[:3]]
            self.event("screen", int(self.constant(args[3])), 3 if name == "fade_in" else 4, rgb[0] << 16 | rgb[1] << 8 | rgb[2])
        elif name == "ai_conversation_stop":
            self.event("dialogue", NONE, 2)   # ai_communication.c:3000: the voices stop and their queue is dropped
        elif name in AI_OPS:
            # hs ai_script.c: the references are type 17 nodes (campaign.h ai reference encoding)
            if name == "ai_command_list_by_unit":   # (unit (list_get (ai_actors ref) n)) list
                unit, unit_args, _ = self.parse(args[0])
                target, target_args, _ = self.parse(unit_args[0]) if unit == "unit" else (None, [], None)
                if target != "list_get": raise ValueError(f"{self.owner}: unsupported unit expression in {name} at {datum}")
                index = int(self.constant(target_args[1]))
                owner, owner_args, _ = self.parse(target_args[0])
                if owner != "ai_actors" or not 0 <= index < 255: raise ValueError(f"{self.owner}: unsupported unit list in {name} at {datum}")
                ref = self.nodes[owner_args[0]]["data"]
                self.event("ai", ref, (self.nodes[args[1]]["data"] & 0xffff) | (index + 1) << 16, AI_OPS[name])
            else:
                ref = self.nodes[args[0]]["data"]
                if name in AI_REF_ARG2: extra = self.nodes[args[1]]["data"]
                elif name in AI_FLAG_ARG2: extra = int(self.constant(args[1]) != 0)
                elif name == "ai_command_list": extra = self.nodes[args[1]]["data"] & 0xffff
                elif name == "ai_follow_target_players": extra = 1
                else: extra = 0
                self.event("ai", ref, extra, AI_OPS[name])
        elif name in ("object_create", "object_create_anew", "object_destroy"):
            # hs_library_external.c:446 / :916 / :474 on a named scenario object; campaign/objects.bin says what the name is
            index = self.nodes[args[0]]["data"] & 0xffff
            if index >= MAX_OBJECTS: raise ValueError(f"{self.owner}: object name {index} beyond the object table at {datum}")
            self.event("object", index, int(name == "object_destroy"))
        elif name in ("show_hud_help_text", "enable_hud_help_flash"):
            self.event("help", int(self.constant(args[0]) != 0), HELP_AUX[name])
        elif name in ("hud_set_help_text", "display_scenario_help"):
            index = self.nodes[args[0]]["data"] & 0xffff if name == "hud_set_help_text" else int(self.constant(args[0]))
            self.event("help", index, HELP_AUX[name])
        elif name == "player_action_test_reset":
            self.event("help", 0, HELP_AUX[name])
        elif name in ACTOR_AUX:
            # damage.c:758, units.c:2268, unit_scripting_commands.c:103 on (ai_actors <ai reference>). Only ai references are used by a10;
            # any other object list would be a silent miss, so it is rejected. Health is absolute, shield must be zero.
            target,target_args,_=self.parse(args[0])
            if target!="ai_actors": raise ValueError(f"{self.owner}: {name} on a non-ai object list at {datum}")
            value=0.0
            if name=="units_set_current_vitality":
                if self.constant(args[2])!=0.0: raise ValueError(f"{self.owner}: nonzero shield vitality at {datum}")
                value=self.constant(args[1])
            self.event("actor",self.nodes[target_args[0]]["data"],ACTOR_AUX[name],value)
        elif name == "wake":
            # A script already running as a track (a THREADS entry waits on its own conditions) needs nothing; a dormant one becomes
            # a track that waits for this global.
            script = self.inv["scripts"][self.nodes[args[0]]["data"] & 0xffff]["name"]
            if script in THREAD_NAMES:
                self.note(datum, "Woken script is already a running track")
            else:
                slot = self.wake_slot(script)   # a counter: each wake lets a `sleep -1` stage of the script go on
                pred = len(self.pred)
                self.token("global", slot); self.token("const", value=1); self.token("+")
                self.emit("set", slot, pred, 3)
                self.note(datum, f"Dormant script {script} compiled as a track that waits for its wake counter")
        elif name == "effect_new":
            # hs_library_external.c:717 effect_new_unattached_from_markers at a cutscene flag. The effect's own sound and its damaging
            # jpt! cutoff radius (the fireball size) are resolved here; the port draws one explosion and plays the sound.
            tag=self.nodes[args[0]]["data"] & 0xffff; flag=self.nodes[args[1]]["data"] & 0xffff
            sound,radius=self.effect_info(tag)
            self.event("effect",flag,sound,radius)
        elif name in INLINE_STATIC:
            self.statement(self.roots[name]["root"])   # a static script is a procedure: its body runs in the caller's thread (test_looking_tech)
        elif name == "game_won": self.event("win")
        else:
            # Explicitly enumerated substitutions. New gameplay operations fail closed.
            optional = {
                        "sound_impulse_start", "sound_looping_start", "sound_looping_stop",
                        "objects_predict",
                        "ai_berserk", "ai_dialogue_triggers",
                        "object_pvs_set_object",
                        "object_pvs_clear",
                        "ai_conversation_advance", "cinematic_skip_stop", "print", "vehicle_load_magic"}
            if name not in optional:
                raise ValueError(f"{self.owner}: unsupported REQUIRED action {name} at {datum}")
            self.note(datum, "Omitted staging/presentation; simplified combat AI and preplaced world used")

    def track(self, name, gate, body, loop=None):
        self.owner = name
        start = len(self.code)
        self.track_start = start
        body()
        if loop is None:   # a continuous script runs again as soon as it ends (hs_runtime.c), one tick later at the earliest
            loop = any(s["name"] == name and s["script type"] == "continuous" for s in self.inv["scripts"])
        if loop:
            pred = len(self.pred); self.token("const", value=1)
            self.emit("delay", pred, 1)
            self.emit("jump", start)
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
            self.event("screen", 0, 4, 0xffffff)    # mission_a10: fade_out 1 1 1 0, the screen is white until the setup fades in
            # mission_a10: Normal wakes tutorial_setup, any other difficulty fast_setup; both are dormant scripts that become tracks
            start=len(self.pred);self.token("difficulty");self.token("const",value=1);self.token("=")
            branch=self.emit("branch",start,3)
            self.wake_script("tutorial_setup")
            jump=self.emit("jump")
            self.code[branch][3]=len(self.code)
            self.wake_script("fast_setup")
            self.code[jump][1]=len(self.code)
            start=len(self.pred);self.token("global",self.globals["mark_fast_setup"]);self.token("global",self.globals["mark_tutorial_setup"]);self.token("or")
            self.emit("wait", start, 3, value=-1)   # (sleep_until (or $mark_fast_setup $mark_tutorial_setup) 1)
            self.set_constant(STAGE_GLOBAL, 1)
            self.set_constant(self.globals["global_intercom"], 1)   # main_setup (waked by mission_a10): the announcements and the hull rumble start
            self.set_constant(self.globals["global_rumble"], 1)
            self.event("objective", 26)
            self.event("checkpoint")
        self.track("dc_opening", 0, opening)
        # Preserve bridge entry, 2-second staging, and leave-or-approach predicate.
        def bridge():
            self.wait_volume("bridge_trigger_1")
            self.set_constant(self.globals["test_bridge_active"], 1)   # mission_bridge: the crew go about their business while the player is here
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
            self.set_constant(self.globals["test_bridge_active"], 0)
            self.event("checkpoint", 0, SAVE_AUX["game_save_totally_unsafe"])   # cinematic_skip_start: the save before the bridge scene
            self.event("movie", 1)
            points = self.inv["cutscene flags"]
            self.event("teleport", next(i for i,p in enumerate(points) if p["name"]=="chief_basea10"))
            self.set_constant(self.globals["mark_bridge_cutscene"], 1)
            self.set_constant(self.globals["play_music_a10_03"], 1)
            self.set_constant(STAGE_GLOBAL, 2)
            for dormant in ("flavor_boarding", "flavor_watchit", "title_escape"):   # mission_a10's wakes after the bridge scene; x20 wakes the escape title
                self.wake_script(dormant)
            for name in ("crossfire", "crossfire_anti", "fetch"):
                self.event("erase", next(i for i,e in enumerate(self.inv["encounters"]) if e["name"]==name))
            self.event("objective", 27)
            self.event("checkpoint")
        self.track("dc_bridge", 1, bridge)
        for name, gate in THREADS:
            self.track(name, gate, lambda name=name: self.statement(self.roots[name]["root"]))
        while self.wake_queue:   # woken scripts may wake more
            name = self.wake_queue.pop(0)
            slot = self.wake_slots[name]
            def dormant(name=name, slot=slot):
                start = len(self.pred); self.token("global", slot); self.token("const", value=1); self.token(">=")
                self.emit("wait", start, 3, value=-1)
                self.stage_slot, self.stage = slot, 0
                self.statement(self.roots[name]["root"])
                self.stage_slot = None
            self.track(name, 0, dormant, loop=False)
        if len(self.tracks) > MAX_TRACKS:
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


# .pl kind ids (convert_placements.py): 0 scenery, 3 equipment, 4 weapon, 5 machine, 6 control. Bipeds and vehicles have no .pl row in
# campaign mode (level.c skips them), so a script creating one changes nothing the port draws.
OBJECT_TABLES = (("scenery", "scenery palette", 0), ("equipment", "equipment palette", 3), ("weapons", "weapon palette", 4),
                 ("machines", "machine palette", 5), ("controls", "control palette", 6))
OBJECT_ROW = "<IIIfffI"   # object name, .pl kind, model tag, position, flags (bit 0: not automatic - a script's object_create makes it)


def object_table(pack, inv, scn):
    """campaign/objects.bin 'DCOB' count rows: every named scenario placement the .pl can draw, for object_create / object_destroy."""
    rows = []
    for table, palette_key, kind in OBJECT_TABLES:
        palette = []
        for entry in scn[palette_key]:
            dep = entry["name"]
            model = pack.dep(pack.node(dep.id), "model") if dep else NONE
            palette.append(model)
        for placement in inv[table] or []:
            name, index = placement["name"], placement["type"]
            if name < 0 or not 0 <= index < len(palette) or palette[index] == NONE: continue
            if name >= MAX_OBJECTS: raise ValueError(f"object name {name} beyond the object table")
            rows.append(struct.pack(OBJECT_ROW, name, kind, palette[index], *placement["position"], placement["not placed"] & 1))
    return b"DCOB" + struct.pack("<I", len(rows)) + b"".join(rows)


CAMERA_ROW = "<32s7f"   # name, position, yaw, pitch, roll (radians), horizontal field of view (radians)


def camera_table(inv):
    """campaign/cameras.bin 'DCCM' count rows: the scenario's cutscene camera points, for camera_set (camera_scripting.c:277)."""
    rows = []
    for point in inv["cutscene camera points"]:
        yaw, pitch, roll = point["orientation"]
        fov = point["field of view"] or 1.22173047   # camera_scripting.c:309: 70 degrees when the point has none
        values = [*point["position"], yaw, pitch, roll, fov]
        if not all(math.isfinite(v) for v in values) or not 0.05 < fov < 3.0: raise ValueError(f"invalid camera point {point['name']}")
        rows.append(struct.pack(CAMERA_ROW, name32(point["name"]), *values))
    return b"DCCM" + struct.pack("<I", len(rows)) + b"".join(rows)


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
    audio_manifest={}
    if audio_path.exists():
        audio_manifest=json.loads(audio_path.read_text())
        durations=scripted_sound_durations(audio_manifest, directory.name)
    compiler = Compiler(inv, scripts, durations, {i:t.cls for i,t in pack.tags.items()}, lambda tag: effect_info(pack, tag), lambda tag: damage_info(pack, tag), sfx_loops(audio_manifest))
    scenario_tag = next(i for i,t in pack.tags.items() if t.cls == "scnr")
    scn = pack.node(scenario_tag)
    palette = [pack.dep(a, "reference") for a in scn["actor palette"]]
    spawns, spawn_manifest, spawn_lists = [], [], []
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
                spawn_lists.append(command_index)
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
        "sound_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["dialogue"] and i[3]!=2}),   # aux 2: ai_conversation_stop
        "music_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["music"]}),
        "approximations": compiler.audit,
        "disabled_spawns": sorted(disabled),
        "swapped_spawns": {str(k): v for k, v in sorted(swapped.items())},
        "profile": {"id": profile.get("id"), "name": profile.get("name")} if profile else None,
        "limitations": ["The tutorial and fast_setup run as scripted, but the cryo tube is not drawn and the player has no exit animation: the camera points, the fades and the teleport to the exit flag stand in",
                        "NPC arrival volume tests are approximated complete (real only under or / not)",
                        "AI: simplified navigation (cluster and portal A*), no vehicles, Flood or Sentinels, no cover or flee behaviour (docs/CAMPAIGN_RUNTIME.md)",
                        "Squads use deterministic starting locations and maximum listed difficulty count",
                        "Generic door extent; collision/render integration must use actual model where available",
                        "Conversation variant 1 chosen deterministically; actors do not run to the player and their speech does not interrupt",
                        "Recorded unit-control animations of the cutscenes: bipeds walk the simulated root motion, vehicles hold a pose (docs/CAMPAIGN_PRESENTATION.md)",
                        "Bridge cinematic uses original entry gates and post-scene teleport; captain staging delegated",
                        "Final battle retains original volume groups, enemy waits/timeouts and end trigger timeout"],
    }
    (source / "runtime_audit.json").write_text(json.dumps(audit, indent=2)+"\n")
    (source / "objects.bin").write_bytes(object_table(pack, inv, scn))
    (source / "ai.bin").write_bytes(convert_ai.ai_table(inv, spawn_lists))
    (source / "cameras.bin").write_bytes(camera_table(inv))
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
