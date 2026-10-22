#!/usr/bin/env python3
"""Compile a reduced in-engine x10/x20/x30 timeline from inspected owned assets.

Camera keys, BSP changes, object creates/flags and dialogue use original source.
Selected actor animations use original compressed clips, decoded offline.
Recorded paths and screen effects are not reproduced. Every approximation is
counted in cinematics_report.json; no video captures or fabricated dialogue.

DCCI v1: <4s5I header, 3 x <4I scenes(first,count,duration_ticks,initial_bsp),
then <4I8f events(tick,opcode,arg,aux,values[8]). All source ticks are 30 Hz.
VARIANT follows a CREATE whose placement has a nonzero desired permutation: arg object, aux variant (u16 of the s16).
Editor REPRESENTATION (op 18) follows CREATE and is emitted ONLY when the editor's choice differs from the model's
default: aux 2 requests a Dreamcast card. Every model, vehicles included, is a mesh by default (OpenCE's only
behaviour; Halo-64 draws vehicles as models too), so Model emits nothing. `--emit-redundant-representation` restores
the older "emit for every non-source choice" stream (used to reproduce a pack built before this rule). The DCCI
format is unchanged.
Editor LOD (op 21) follows CREATE when the actor's profile row has a `lod`: arg object, aux 1 high (never lowered) or
2 low (always the low version) for the src/level.c character LOD rule; Auto emits nothing (CREATE resets it).
Editor HIDE (op 25) follows CREATE when the actor's profile row has `cutscene_hidden: true`: arg object, aux 1. The actor still
lives, moves, speaks and carries what is attached to it, but is never drawn, and a model whose every actor is hidden loads no
texture or card (src/level.c cinema_invisible). OpenCE draws every object (render_objects.c render_object_list): a Dreamcast
VRAM / fill departure the user picks per actor. A hidden actor emits no REPRESENTATION (nothing is drawn to choose for).
Editor OFFSET (op 26) follows CREATE when the actor's profile row has `offset` and/or `yaw_offset`: arg object, aux 1, value[0..2] wu,
value[3] yaw in radians. src/level.c cinematic_models adds it to the drawn pose after the floor snap (children mounted on the
actor follow); the actor's own position, its PATH origin and the static-prop match are untouched. OpenCE places the object where the
scenario and the recording say: a Dreamcast departure the user picks per actor. The DCCI format is unchanged (the op range grows).
RECORDING marks the source control recording on an actor. PATH (op 19) follows it for a biped: the unit's root motion under the recording, simulated
by recorded_paths.py and baked into campaign/cinematic_paths.bin (DCRP). VPATH (op 22) follows it for a vehicle: arg object, aux the path number in
campaign/cinematic_vpaths.bin (DCCV, a list of DCVP v1 paths whose positions are model origins), baked by cinematic_vehicles.py from the recorded controls
and the vehicle's own physics (planes: recorded_paths.py plane solver; Warthog and Scorpion: the runtime mass point solver); the actor follows the six degree
of freedom pose (src/cinematic.c). A vehicle teleported while its recording is still running (object_teleport on a live recording keeps the thread) gets a
second VPATH baked from the controls that remain. Without the baker (no host compiler) vehicles hold their pose as before.
Conditional DESTROY has a recording token in aux, so a stale completion cannot
delete an actor that was re-created or started a different recording.
NEAR (op 23): cinematic_set_near_clip_distance, value[0] the distance (0 = the rasterizer default); cinematic_stop compiles to NEAR 0
(OpenCE cinematics.c:257). FADE (op 24): fade_in (arg 0) / fade_out (arg 1), aux the ticks, value[0..2] the colour. Both have arg/aux
checks in src/cinematic.c validate_event. Screen effects (convolution blur, filters) stay omitted (counted).
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht
import recorded_paths as rp
from convert_campaign import scripted_sound_durations
from cutscene_profiles import normalize_representation, lod_code, row_offset

NONE = 0xFFFFFFFF
BSP, CAMERA, CREATE, DESTROY, MOVE, SCALE, SOUND, MUSIC, MUSIC_STOP, CLEAR = range(1, 11)
SOUND_STOP = 20
SFX = 11
ANIMATION = 12
ATTACH, DETACH = 13, 14
VARIANT = 15
RECORDING = 16
BEAUTIFY = 17  # OpenCE object_beautify: per-object movie-star LOD flag
REPRESENTATION = 18  # editor override: Dreamcast card for a model that would otherwise be a mesh
LOD = 21  # editor override: the actor's character LOD, aux 1 high / 2 low (src/level.c placement_t.lod)
PATH = 19  # a biped under a recorded unit control: the root motion of its clips along the recording (recorded_paths.py)
VPATH = 22  # a vehicle under a recorded unit control: the 6-DoF pose along the baked DCVP path (cinematic_vehicles.py), campaign/cinematic_vpaths.bin
NEAR = 23   # hs cinematic_set_near_clip_distance: value[0] the distance (0 = the default); cinematic_stop resets it (OpenCE cinematics.c:257)
FADE = 24   # hs fade_in (arg 0) / fade_out (arg 1): aux ticks, value[0..2] the colour (OpenCE player_effects.c:432-460)
HIDE = 25   # editor override 'Hide in cutscene': aux 1, the actor is never drawn (src/cinematic.c actor->hidden)
OFFSET = 26   # editor override 'Offset': aux 1, value[0..2] wu and value[3] yaw radians added to the drawn pose (src/cinematic.c actor->offset)
# hs camera_set_relative: emitted just before its CAMERA, same tick. arg = the object, value[0..2] = the object tag's "bounding offset". OpenCE
# camera_scripting.c:380-433 scripted_camera_update: every tick the camera point is placed relative to the object's bounding sphere centre
# (objects.c:2941: node 0's matrix applied to the bounding offset), world axes, the point's own orientation (the director undoes its offset rotation).
FOCUS = 27
# hs effect_new <effect> <cutscene flag> (effects.c effect_new_from_point_vector at the flag): arg the effe tag index, value[0..2] the flag position,
# value[3..4] its facing (yaw, pitch). src/cinematic.c hands it to level.c, which starts the effect's scripted instance of the BSP's .att (fx.c:
# events, particle blocks, and its parts: particle systems and sounds). The effect's sounds are also emitted as SFX rows of volume 0 at the same
# tick: never played by them (the effect plays them), they put the samples in the scene's preload list (src/cinematic.c cinematic_scene_sfx_tags).
EFFECT = 28
# An object an effect part makes (effects.c effect_generate_parts :1662-1704 object_new; x30's "space beam large" fires the covenant blast bolt projectile):
# CREATE of a synthetic object (PART_OBJECT_BASE + n) with its model at the event's location, then VELOCITY (arg the object, value[0..2] wu per SECOND)
# that src/cinematic.c integrates every tick: the part's velocity along the location's forward (effect_random_translational_velocity :2512-2560, the
# lower bound: no random here) plus a projectile's initial velocity (projectiles.c :584-592; initial = final: no deceleration :824). DESTROY when it has
# flown the projectile's maximum range. value[3..5] of the VELOCITY row: the detonation effe tags of the struck metals (DETONATION_MATERIALS, 0 none).
VELOCITY = 29
PART_OBJECT_BASE = 0x7000
_effect_sound_cache = {}
_effect_object_cache = {}


# The projectile stops where it hits the structure (projectiles.c projectile_collision :1501-1640): the material response of the struck material type
# (projectile.material_responses[material_type]) is `detonate` for every material of the covenant blast bolt, with a detonation effect for the three
# metals (material types 5 metal hollow, 6 metal thin, 7 metal thick: the Autumn's hull). The runtime (level.c cinematic_projectiles) traces the
# bolt against the scene BSP's collision, hides it at the hit and starts the detonation effect there.
DETONATION_MATERIALS = (5, 6, 7)


def effect_object_parts(tag_index):
    """[(start seconds, model tag, speed wu/tick, range wu, detonation effe tags of DETONATION_MATERIALS (0 none))] of the object (proj) parts of an effe tag's events, events timed by their lower bounds."""
    if tag_index not in _effect_object_cache:
        if not getattr(effect_sound_tags, "tags", None):
            effect_sound_tags.tags = ht.load_map("a10").tags
        tags = effect_sound_tags.tags
        out, at = [], 0.0
        if 0 <= tag_index < len(tags) and tags[tag_index].cls == "effe":
            for ev in tags[tag_index].node["events"]:
                at += float(ev["delay bounds"][0])
                for part in ev["parts"]:
                    dep = part["type"]
                    if not dep or dep.cls != "proj":
                        continue
                    proj = dep.tag.node
                    model = proj["model"]
                    if not model:
                        continue
                    speed = float(part["velocity bounds"][0]) + float(proj["initial velocity"])
                    responses = list(proj["projectile material response"])
                    detonation = tuple(
                        responses[m]["detonation effect"].tag.index if m < len(responses) and responses[m]["detonation effect"] else 0
                        for m in DETONATION_MATERIALS)
                    out.append((at, model.tag.index, speed, float(proj["maximum range"]), detonation))
                at += float(ev["duration bounds"][0])
        _effect_object_cache[tag_index] = out
    return _effect_object_cache[tag_index]


def effect_sound_tags(tag_index):
    """snd! tag indices of every event part of an effe tag (the map's tags)."""
    if tag_index not in _effect_sound_cache:
        if not getattr(effect_sound_tags, "tags", None):
            effect_sound_tags.tags = ht.load_map("a10").tags
        tags = effect_sound_tags.tags
        out = []
        if 0 <= tag_index < len(tags) and tags[tag_index].cls == "effe":
            for ev in tags[tag_index].node["events"]:
                for part in ev["parts"]:
                    dep = part["type"]
                    if dep and dep.cls == "snd!" and dep.tag.index not in out:
                        out.append(dep.tag.index)
        _effect_sound_cache[tag_index] = out
    return _effect_sound_cache[tag_index]
PATH_SAMPLE = struct.Struct("<3h2B")   # x and y from the start in 1/1024 wu, yaw in pi / 32768, clip number, frame
PATH_NAME = 48
MAX_PATHS = 64
MAX_PATH_TICKS = 1024   # src/cinematic.c CINE_PATH_TICKS: the hangar marines' walks are 613 and 637 ticks
MAX_VPATHS = 48         # src/cinematic.c CINE_VPATH_COUNT
MAX_VPATH_TICKS = 2048  # src/cinematic.c CINE_VPATH_TICKS
# Scripts `wake`d in parallel with the cutscene thread that the compiler plays inline from their wake tick (the woken thread never advances the camera thread):
# the bridge crew, the hangar's Warthog / Scorpion / Pelican runs and the marines running past (hangar_1, hangar_2: OpenCE hs_wake starts a thread beside the caller)
# x30 (2026-10-21): the Autumn's pyro and the Covenant fire (autumn_ext wakes heavy_fire_1 / _2 and pass_pyro, minimum_safe_distance safe_pyro, buck_up
# approach_setup): their effect_new calls are the explosions and the space beams the scene shows
WAKE_INLINE = ("x10_crew_", "x10_hog_", "x10_tankpel", "tank_run_", "heavy_fire_", "pass_pyro", "safe_pyro", "approach_setup")
EVENT = struct.Struct("<4I8f")
KINDS = {"scenery": ("scenery", "scenery palette", 0), "biped": ("bipeds", "biped palette", 1),
         "vehicle": ("vehicles", "vehicle palette", 2), "equipment": ("equipment", "equipment palette", 3),
         "weapon": ("weapons", "weapon palette", 4),
         # the inventory's "object type" of a device is "device machine" / "device control" (OpenCE object type names); the keys "machine" and
         # "control" never matched, so no machine was ever created (x10 space_display at 690, x10_light_1-4, x10_hangar_light_1/2). The inventory
         # has no light fixture table, so "device light fixture" (.pl kind 7) is not listed.
         "device machine": ("machines", "machine palette", 5), "device control": ("controls", "control palette", 6)}


_motion_cache = {}
HELD_BASE = 0x8000   # src/cinematic.h CINEMATIC_HELD_BASE: object index of the weapon a biped holds = this + the biped's (cinematic.c destroys it with the holder)
_held_cache = {}


def a10_tags():
    if not hasattr(biped_motion, "tags"):
        biped_motion.tags = {t.index: t for t in ht.load_map("a10").tags}
    return biped_motion.tags


def held_weapon(tag):
    """-> (weapon model tag object, weapon class name, hand marker) of the first initial weapon of a bipd tag that its stand seat can
    hold, else None (unarmed). OpenCE units.c:2633 unit_new -> unit_add_initial_weapons (:2457) puts the bipd's `initial weapons` in the
    inventory; unit_add_weapon_to_inventory (:8414) refuses one the stand seat has no weapon class for (unit_set_or_test_seat_and_weapon_label
    :8151, the last matching class wins); units.c:7639 attaches the ready weapon to the class's hand marker. The class name is also the
    clip family ("stand rifle idle"): the weapon label of unit_get_current_weapon_label (:10163), "unarmed" without one."""
    if tag in _held_cache:
        return _held_cache[tag]
    result = None
    try:
        node = a10_tags()[tag].node
        graph = node["animation graph"]
        for entry in node["weapons"]:
            weapon = entry["weapon"]
            if not weapon:
                continue
            label = (weapon.tag.node["label"] or "").lower()
            found = None
            for seat in graph.tag.node["units"]:
                if seat["label"].lower() != "stand":
                    continue
                for cls in seat["weapons"]:
                    if any((wt["label"] or "unarmed").lower() == label for wt in cls["weapon types"]):
                        found = cls
            model = weapon.tag.node["model"]
            if found is not None and (found["hand marker"] or "") and model:
                result = (model.tag, found["name"].lower(), found["hand marker"])
                break
    except (KeyError, ValueError, AttributeError):
        result = None
    _held_cache[tag] = result
    return result


def camera_transition_ticks(value):
    """The ticks a camera_set transition really takes: (short)ticks / 30 whole seconds, times 30 (camera_scripting.c:283, :297, :370)."""
    ticks = int(round(value))
    ticks = ((ticks + 0x8000) & 0xFFFF) - 0x8000   # the (short) cast of the hs word
    return max(0, int(ticks / 30)) * 30           # C division truncates toward zero; a negative timer is no transition


def biped_motion(tag, catalog):
    """(clips, weapon label, moving turning speed, cosine stationary turning threshold) of a bipd tag, or None."""
    if tag in _motion_cache: return _motion_cache[tag]
    result = None
    try:
        if not hasattr(biped_motion, "tags"):
            biped_motion.tags = {t.index: t for t in ht.load_map("a10").tags}
        node = biped_motion.tags[tag].node
        graph = node["animation graph"]
        _, animations = catalog.graph(graph.id & 0xFFFF)
        clips = rp.clips_of(animations)
        # permutation aware (src/anim.c find_name_or_permutation): the captain's graph has 'stand unarmed idle%1' only
        held = held_weapon(tag)
        real = held[1] if held else "unarmed"   # the unit's real weapon label (unit_get_current_weapon_label); the others stay as fallbacks
        label = next((l for l in (real, "pistol", "rifle", "unarmed")
                      if rp.find_clip(clips, f"stand {l} idle") or rp.find_clip(clips, f"alert {l} idle")), None)
        if label and rp.find_clip(clips, f"stand {label} idle"):
            result = clips, label, float(node["moving turning speed"]), float(node["cosine stationary turning threshold"])
    except (KeyError, ValueError, AttributeError):
        result = None
    _motion_cache[tag] = result
    return result


def object_bounding_offsets(root):
    """{object tag index: (x, y, z)} the obje "bounding offset" of every object tag in tags.pak (OpenCE objects.c:2941 bounding_sphere_center)."""
    blob = (root / "tags.pak").read_bytes()
    if blob[:4] != b"DCTG":
        raise ValueError("missing DCTG object pack")
    offset = ht.schema().fields("Object")["bounding offset"][0] + 12
    result = {}
    for i in range(struct.unpack_from("<I", blob, 4)[0]):
        tag, cls, start, size = struct.unpack_from("<I4sII", blob, 8 + i * 16)
        if cls[::-1] not in (b"scen", b"bipd", b"vehi", b"eqip", b"weap", b"mach", b"ctrl"):
            continue
        if size >= offset + 12 and start + size <= len(blob):
            result[tag & 0xFFFF] = struct.unpack_from("<3f", blob, start + offset)
    return result


def object_models(root):
    """Generic object model dependency, using its schema offset in packed tags."""
    blob = (root / "tags.pak").read_bytes()
    if blob[:4] != b"DCTG":
        raise ValueError("missing DCTG object pack")
    models = {x["tag"] for x in json.loads((root / "models.json").read_text())}
    offset = ht.schema().fields("Object")["model"][0] + 12
    result = {}
    for i in range(struct.unpack_from("<I", blob, 4)[0]):
        tag, cls, start, size = struct.unpack_from("<I4sII", blob, 8 + i * 16)
        if cls[::-1] not in (b"scen", b"bipd", b"vehi", b"eqip", b"weap", b"mach", b"ctrl"):
            continue
        if size < offset + 4 or start + size > len(blob):
            raise ValueError("truncated object tag")
        model = struct.unpack_from("<I", blob, start + offset)[0] & 0xFFFF
        if model in models:
            result[tag] = model
    return result


class Compiler:
    def __init__(self, inventory, scripts, audio, models, animations=None, recordings=None, profile=None,
                 model_names=None, emit_redundant_representation=False, baker=None, bounding_offsets=None):
        self.inventory = inventory
        self.bounding_offsets = bounding_offsets or {}   # object_bounding_offsets: camera_set_relative's focus
        self.part_objects = 0                             # effect part objects made so far (PART_OBJECT_BASE + n)
        self.baker = baker   # cinematic_vehicles.Baker, or None: vehicle recordings are not replayed
        self.vpaths, self.vpath_keys, self.vpath_report, self.bake_errors, self.unreplayed = [], {}, [], [], []
        self.teleported, self.live_vehicle = {}, {}
        self.vehicle_kinds = {m["vehi_tag"] & 0xFFFF: m["path"] for m in baker.model["types"]} if baker else {}
        self.model_tags = set(models)
        self.model_names = model_names or {}
        self.emit_redundant_representation = emit_redundant_representation
        self.representation_events = self.representation_suppressed = 0
        self.lod_events = 0
        self.hide_events = 0
        self.offset_events = 0
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.scripts = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        # OpenCE game_sound.c scripted_sound_new uses snd!'s longest permutation
        # milliseconds, truncated to 30 Hz ticks. Playback samples can be
        # shorter (or one of several permutations), so do not time HSC waits
        # from converted AICA sample counts.
        self.durations = scripted_sound_durations(audio, "a10")
        self.streamed = set()
        self.dialogue_tags = set()
        for e in audio["entries"]:
            if e["pak"] in ("dialog", "music", "cutscene"):
                self.streamed.add(e["tag"])
            if e["sound"].startswith("sound\\dialog\\"):
                self.dialogue_tags.add(e["tag"])
        self.templates = {}
        self.animation_end, self.animation_name = {}, {}   # per scene (compile_scene resets them); here for callers that create without a scene
        self.profile = profile or {"schema": 2, "id": "", "name": "Source", "actors": [], "placements": []}
        self.animations = animations
        self.recordings = recordings or []
        self.paths, self.path_keys, self.object_tags = [], {}, {}
        self.active_models = {}
        self.markers = None
        for index, row in enumerate(inventory["object names"]):
            kind = KINDS.get(row["object type"])
            if not kind or row["object index"] < 0:
                continue
            placements, palettes, kind_id = kind
            placement = inventory[placements][row["object index"]]
            palette = placement["type"]
            if palette < 0:
                continue
            tag = inventory[palettes][palette]["name"]["tag_index"] & 0xFFFF
            self.object_tags[index] = tag
            if tag in models:
                self.templates[index] = (models[tag], [*placement["position"], *placement["rotation"], 1.0, float(kind_id)],
                                         placement.get("desired permutation", 0))

    def emit_at(self, tick, op, arg=0, aux=0, values=()):
        if len(self.events) >= 8192:
            raise ValueError("cinematic event bound exceeded")
        self.events.append((round(tick), op, arg & NONE, aux & NONE, *values, *([0.0] * (8 - len(values)))))

    def emit(self, op, arg=0, aux=0, values=()):
        self.emit_at(self.tick, op, arg, aux, values)

    def create(self, index, anew=False):
        if index == -1:
            return
        if index in self.exists:
            if not anew:
                return  # OpenCE hs_object_create warns and keeps the old object.
            if index in self.active:
                self.emit(DESTROY, index)
                self.active.pop(index)
            self.recording_end.pop(index, None)
        self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
        self.exists.add(index)
        for table in (getattr(self, "animation_end", {}), getattr(self, "animation_name", {})):
            table.pop(index, None)   # a new object plays no user animation
        template = self.templates.get(index)
        if template:
            model, values, variant = template
            scene = ("x10", "x20", "x30")[self.scene_index]
            override = next((row for row in self.profile.get("actors", [])
                             if row.get("scene") == scene and row.get("object_index") == index), {})
            model = int(override.get("model_tag", model))
            variant = int(override.get("variant", variant))
            representation = normalize_representation(override.get("representation"))
            hidden = override.get("cutscene_hidden") is True
            if model not in self.model_tags:
                raise ValueError(f"cutscene profile model tag {model} missing for object {index}")
            self.emit(CREATE, index, model, values)
            if hidden:   # first, so src/cinematic.c cinematic_model_uses never counts the actor's model as drawn
                self.emit(HIDE, index, 1)
                self.hide_events += 1
                representation = None
            # OpenCE objects.c: placement variant_number = scenario desired permutation, used by
            # object_choose_random_region_permutations (johnson: variant 100, the sgt_johnson permutations).
            if variant:
                self.emit(VARIANT, index, variant & 0xFFFF)
            # Emitted only when the choice differs from the model's default (the mesh, for every model): Card.
            if representation and (self.emit_redundant_representation or representation == "card"):
                self.emit(REPRESENTATION, index, 2 if representation == "card" else 1)
                self.representation_events += 1
            elif representation:
                self.representation_suppressed += 1   # equals the runtime default for this model
            lod = lod_code(override)
            if lod:
                self.emit(LOD, index, lod)
                self.lod_events += 1
            move, turn = row_offset(override)
            if any(move) or turn:   # a drawn-pose nudge only: the actor's own position (and its PATH origin) is untouched
                self.emit(OFFSET, index, 1, (*move, math.radians(turn)))
                self.offset_events += 1
            self.active[index] = list(values)
            self.active_models[index] = model
            self.peak = max(self.peak, len(self.active))
            if self.peak > 128:
                raise ValueError("cinematic exceeds 128 active actor bound")
        elif index != -1:
            self.approximations["object_without_renderable_model"] += 1

    def simulate_recording(self, index, recording, skip=0):
        """-> (path number, (x, y, z, yaw)) when the unit is a biped whose own clips can be walked along the recording, else None.
        The simulation is recorded_paths.simulate_biped from the unit's pose at this tick, assuming it stands in its seat's idle.
        skip: ticks the recording had already run when the unit was teleported (object_teleport keeps the recording thread, OpenCE
        recorded_animations_update does not know about the teleport): the controls that remain walk on from the flag."""
        template = self.templates.get(index)
        row = self.recordings[recording] if recording < len(self.recordings) else ()
        if not template or template[1][7] != 1.0 or len(row) < 5 or self.animations is None:
            return None
        motion = biped_motion(self.object_tags.get(index), self.animations)
        pose = self.active.get(index) or template[1]
        start = (pose[0], pose[1], pose[2], pose[3])
        if not motion: return None
        clips, label, turn_speed, cosine = motion
        try:
            controls, _ = rp.decode(row[4], row[3], row[0])
        except ValueError:
            return None
        controls = controls[skip:]
        if len(controls) < 2:
            return None
        # a custom animation still playing (x10_crew_salute_1/_2: stand_salute, then recording_play at once) holds the unit until its last
        # frame (units.c:8013, :10445): the controls of those ticks change nothing but the clock (recorded_paths.simulate_biped `held`)
        held = max(0, min(len(controls), self.animation_end.get(index, self.tick) - self.tick))
        user = user_frame = None
        if held:
            clip_name, clip_start = self.animation_name.get(index, ("", self.tick))
            user = rp.find_clip(clips, clip_name) if clip_name else None
            user_frame = self.tick - clip_start
            self.approximations["recorded_biped_held_by_custom_animation"] += 1
            if user is None:
                self.approximations["recorded_biped_custom_animation_without_root_motion"] += 1
        key = (recording, self.object_tags[index], round(pose[3], 3), skip, held, user.name if user else None, user_frame)
        if key not in self.path_keys:
            if len(self.paths) >= MAX_PATHS: return None
            samples = rp.simulate_biped(controls, 0.0, 0.0, pose[3], clips, label, turn_speed, cosine,
                                        held=held, user=user, user_frame=user_frame or 0)
            if not samples or len(samples) > MAX_PATH_TICKS: return None
            names = []
            for _, _, _, clip, _ in samples:
                if clip not in names: names.append(clip)
            if len(names) > 12 or any(len(n.encode()) >= PATH_NAME for n in names): return None
            rows = []
            for x, y, yaw, clip, frame in samples:
                q = lambda v, s: max(-32767, min(32767, int(round(v * s))))   # noqa: E731
                if abs(x) * 1024 > 32767 or abs(y) * 1024 > 32767: return None
                rows.append((q(x, 1024), q(y, 1024), q(rp._wrap_angle(yaw) / math.pi, 32768), names.index(clip), min(frame, 255)))
            self.path_keys[key] = len(self.paths)
            self.paths.append((names, rows))
        # the unit ends where the recording ends: the next recording on it (a walk in two parts) starts from there
        names, rows = self.paths[self.path_keys[key]]
        end = self.active.setdefault(index, list(template[1]))
        end[0] += rows[-1][0] / 1024.0
        end[1] += rows[-1][1] / 1024.0
        end[3] = rows[-1][2] * math.pi / 32768.0
        return self.path_keys[key], start

    def seat_pose(self, child, seat_label):
        """vehicle_load_magic -> unit_enter_seat (units.c :3050): a seated biped plays the seat's idle clip of its own graph ("W-driver unarmed idle", "W-passenger
        rifle idle", "W-gunner fixed idle"), not the stand idle. The port draws it as a constant 2 sample DCRP path (the clip at frame 0): src/cinematic.c hands the
        clip name to level.c, and cinematic_mount puts the unit on the seat marker whatever the path says about the position."""
        template = self.templates.get(child)
        if not template or template[1][7] != 1.0 or self.animations is None:
            return
        motion = biped_motion(self.object_tags.get(child), self.animations)
        clip = next((f"{seat_label} {suffix}" for suffix in ("unarmed idle", "rifle idle", "pistol idle", "fixed idle")
                     if motion and f"{seat_label} {suffix}" in motion[0]), None)
        if clip is None or len(clip.encode()) >= PATH_NAME:
            self.approximations["seated_unit_without_seat_clip"] += 1
            return
        key = ("seat", clip)
        if key not in self.path_keys:
            if len(self.paths) >= MAX_PATHS:
                return
            self.path_keys[key] = len(self.paths)
            self.paths.append(([clip], [(0, 0, 0, 0, 0)] * 2))
        pose = self.active.get(child) or template[1]
        self.emit(PATH, child, self.path_keys[key], (pose[0], pose[1], pose[2], pose[3]))
        self.approximations["seated_unit_seat_clip"] += 1

    def bsp_name(self):
        """The collision BSP of the shot: structure bsps[self.bsp], e.g. levels\\a10\\x10hangar -> x10hangar."""
        return self.inventory["structure bsps"][self.bsp]["structure bsp"]["path"].replace("\\", "/").split("/")[-1]

    def simulate_vehicle(self, index, recording, mode, skip=0):
        """-> VPATH number when the object is a vehicle the baker can run under this recording from the flag it was teleported to, else None.

        skip: ticks the recording had already run when the vehicle was teleported (the thread goes on, OpenCE recorded_animations_update does not know about
        the teleport): the controls that remain play from the flag, vehicle_reset having zeroed speed, hover and thrust (object_reset, objects.c :1192)."""
        template = self.templates.get(index)
        kind = self.vehicle_kinds.get(self.object_tags.get(index))
        flag = self.teleported.get(index)
        if self.baker is None or not template or template[1][7] != 2.0 or kind is None:
            return None
        if flag is None:
            self.approximations["recorded_vehicle_without_teleport_flag"] += 1   # a vehicle on its scenario placement settles on its own; not baked
            return None
        row = self.recordings[recording] if recording < len(self.recordings) else ()
        if len(row) < 5:
            return None
        try:
            controls, _ = rp.decode(row[4], row[3], row[0])
        except ValueError:
            return None
        if skip >= len(controls) or len(controls) - skip < 2:
            return None
        if all(c.throttle == (0.0, 0.0) for c in controls[skip:]) and \
                self.baker.vehicle_type(kind) in (0, 1):
            self.approximations["recorded_ground_vehicle_idle_not_baked"] += 1   # scorpion_idle: zero controls, the vehicle stands where it settled
            return None
        bsp = self.bsp_name()
        key = (kind, tuple(round(v, 4) for v in flag[0]), tuple(round(v, 4) for v in flag[1]), recording, skip, bsp)
        if key not in self.vpath_keys:
            if len(self.vpaths) >= MAX_VPATHS or len(controls) - skip > MAX_VPATH_TICKS:
                return None
            try:
                blob, poses, end = self.baker.bake(kind, controls, flag[0], flag[1], bsp, mode, skip)
            except (RuntimeError, ValueError, OSError) as error:   # no collision BSP, no host compiler, a path that breaks the codec bound: the vehicle holds its pose
                self.approximations["recorded_vehicle_bake_failed"] += 1
                self.bake_errors.append(f"{self.inventory['object names'][index]['name']} recording {recording}: {error}")
                return None
            self.vpath_keys[key] = len(self.vpaths)
            self.vpaths.append(blob)
            self.vpath_report.append(dict(object=self.inventory["object names"][index]["name"], kind=kind.split("\\")[-1], recording=recording, skip=skip,
                                          ticks=len(poses), stride=end["stride"], bytes=len(blob), bsp=bsp, flag_position=[round(float(v), 3) for v in flag[0]],
                                          end_origin=[round(float(v), 3) for v in poses[-1][0]]))
        return self.vpath_keys[key]

    def call_script(self, name, depth):
        if depth > 48:
            raise ValueError(f"recursive cinematic script: {name}")
        script = self.scripts.get(name)
        if script is None:
            raise ValueError(f"missing cinematic script {name}")
        self.visited.add(name)
        return self.eval(script["root"], depth + 1)

    def eval(self, datum, depth=0):
        if depth > 96:
            raise ValueError("cinematic expression depth exceeded")
        r = self.nodes[datum]
        if r["flags"] & 1:
            value, kind = r["data"], r["type_id"]
            if r["flags"] & 4:
                return self.globals.get(value & 0xFFFF, 0)
            if kind == 5:
                return bool(value & 0xFF)
            if kind == 6:
                return struct.unpack("<f", struct.pack("<I", value))[0]
            if kind == 7:
                return struct.unpack("<h", struct.pack("<H", value & 0xFFFF))[0]
            if kind == 8:
                return struct.unpack("<i", struct.pack("<I", value))[0]
            if kind == 9:
                return r.get("text", "")
            return -1 if value == NONE else value & 0xFFFF
        child = self.nodes[r["child"]]
        name = self.inventory["scripts"][r["index_union"]]["name"] if r["flags"] & 2 else child.get("text", "")
        if r["flags"] & 2:
            if name in ("player0", "player1"):
                return -1
            return self.call_script(name, depth)
        args, next_ = [], child["next"]
        while next_ != NONE:
            args.append(next_)
            next_ = self.nodes[next_]["next"]
        val = lambda i: self.eval(args[i], depth + 1)
        if name in ("begin", "begin_random"):
            for arg in args:
                self.eval(arg, depth + 1)
            return 0
        if name == "if":
            index = 1 if val(0) else 2
            return val(index) if index < len(args) else 0
        if name == "set":
            value = val(1)
            self.globals[self.nodes[args[0]]["data"] & 0xFFFF] = value
            return value
        if name == "game_difficulty_get_real":
            return 1  # normal speech branch; gameplay difficulty remains separate
        if name in ("=", "!=", ">", "<", ">=", "<="):
            a, b = val(0), val(1)
            return {"=": a == b, "!=": a != b, ">": a > b, "<": a < b, ">=": a >= b, "<=": a <= b}[name]
        if name in ("+", "-", "*", "/"):
            values = [val(i) for i in range(len(args))]
            result = values[0]
            for other in values[1:]:
                result = {"+": lambda: result + other, "-": lambda: result - other,
                          "*": lambda: result * other, "/": lambda: result / other}[name]()
            return result
        if name == "sleep":
            self.tick += max(0, round(val(0)))
            for index, (end, _, delete) in list(self.recording_end.items()):
                if delete and self.tick >= end + 1:
                    self.recording_end.pop(index)
                    self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
                    self.exists.discard(index)
                    self.active.pop(index, None)
                    self.active_models.pop(index, None)
            return 0
        if name == "camera_time":
            return max(0, self.camera_end - self.tick)
        if name == "sound_impulse_time":
            return max(0, self.sound_end.get(val(0), self.tick) - self.tick)
        if name == "unit_get_custom_animation_time" and self.animations:
            return max(0, self.animation_end.get(val(0), self.tick) - self.tick)
        if name == "recording_time":
            return max(0, self.recording_end.get(val(0), (self.tick, 0, False))[0] - self.tick)
        if name == "unit_get_custom_animation_time":
            self.approximations[name + "_30_tick_fallback"] += 1
            return 30
        if name == "switch_bsp":
            self.bsp = val(0)
            self.emit(BSP, self.bsp)
        elif name in ("camera_set", "camera_set_relative"):
            # OpenCE camera_scripting.c:283 scripted_camera_set: camera_time = (short)transition_time / TICKS_PER_SECOND (an integer enum,
            # cseries.h:34), the timer in whole seconds (:297); scripted_camera_time returns timer * 30 (:370). A transition of 200 ticks takes 180.
            index, ticks = val(0), camera_transition_ticks(val(1))
            camera = self.inventory["cutscene camera points"][index]
            position, orientation = list(camera["position"]), list(camera["orientation"])
            if name == "camera_set_relative":
                # The runtime follows the object every tick (src/cinematic.c OP_FOCUS, level.c cinematic_focus): the position stays the
                # point's own offset, the orientation the point's (no yaw rotation: the old static bake rotated both by the actor yaw at
                # the call and never moved, so x30's shots of the flying lifepod and the Autumn showed the planet)
                target = val(2)
                bounding = self.bounding_offsets.get(self.object_tags.get(target, -1), (0.0, 0.0, 0.0))
                self.emit(FOCUS, target, 0, tuple(float(v) for v in bounding))
            self.emit(CAMERA, index, self.bsp, (*position, *orientation, camera["field of view"], float(ticks)))
            self.camera_end = self.tick + ticks
        elif name in ("object_create", "object_create_anew"):
            self.create(val(0), anew=name == "object_create_anew")
        elif name in ("object_create_containing", "object_create_anew_containing", "object_destroy_containing"):
            substring = val(0)
            for i, row in enumerate(self.inventory["object names"]):
                if substring in row["name"]:
                    if name == "object_destroy_containing":
                        self.emit(DESTROY, i); self.active.pop(i, None)
                        self.teleported.pop(i, None); self.live_vehicle.pop(i, None)
                        self.active_models.pop(i, None)
                        self.recording_end.pop(i, None); self.exists.discard(i)
                    else:
                        self.create(i, anew=name == "object_create_anew_containing")
        elif name == "object_destroy":
            index = val(0)
            if index != -1:
                self.emit(DESTROY, index); self.active.pop(index, None)
                self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
                self.active_models.pop(index, None)
                self.recording_end.pop(index, None); self.exists.discard(index)
        elif name == "object_destroy_all":
            self.emit(CLEAR); self.active.clear(); self.active_models.clear(); self.recording_end.clear(); self.exists.clear()
            self.teleported.clear(); self.live_vehicle.clear()
        elif name == "effect_new":
            effect, flag_index = val(0) & 0xFFFF, val(1)
            if 0 <= flag_index < len(self.inventory["cutscene flags"]):
                flag = self.inventory["cutscene flags"][flag_index]
                self.emit(EFFECT, effect, 0, (*map(float, flag["position"]), *map(float, flag["facing"])))
                for sound in effect_sound_tags(effect):
                    self.emit(SFX, sound, 0)
                yaw, pitch = map(float, flag["facing"])
                forward = (math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))
                for start, model, speed, max_range, detonation in effect_object_parts(effect):
                    if model not in self.model_tags:
                        self.approximations["effect_object_model_missing"] += 1
                        continue
                    index = PART_OBJECT_BASE + self.part_objects
                    self.part_objects = (self.part_objects + 1) % 0x1000
                    tick = self.tick + round(start * 30)
                    self.emit_at(tick, CREATE, index, model, (*map(float, flag["position"]), yaw, pitch, 0.0, 1.0, 0.0))
                    self.emit_at(tick, VELOCITY, index, 0, (*(v * speed * 30.0 for v in forward), *map(float, detonation)))
                    for effect_tag in dict.fromkeys(detonation):   # the detonation effect's sounds go into the scene preload too (volume 0 rows, as effect_new's)
                        for sound in effect_sound_tags(effect_tag) if effect_tag else ():
                            self.emit_at(tick, SFX, sound, 0)
                    if speed > 0 and max_range > 0:
                        self.emit_at(tick + max(1, round(max_range / speed)), DESTROY, index)
        elif name == "object_teleport":
            index = val(0)
            if index != -1:
                flag = self.inventory["cutscene flags"][val(1)]
                values = [*flag["position"], *flag["facing"], 0.0]
                self.emit(MOVE, index, values=values)
                if index in self.active:
                    self.active[index][:6] = values
                self.teleported[index] = (tuple(flag["position"]), tuple(flag["facing"]))
                live = self.live_vehicle.get(index)
                if live and self.recording_end.get(index, (0, 0, False))[0] > self.tick and live[2] == "biped":
                    # the same for a biped (x10 keyes_walk_2, teleported 35 ticks before its end): src/cinematic.c OP_MOVE ends the path,
                    # the walk on from the flag follows. Its clip state restarts at the idle (an approximation, counted)
                    path = self.simulate_recording(index, live[0], skip=self.tick - live[1])
                    if path is not None:
                        self.emit(PATH, index, path[0], path[1])
                        self.approximations["recorded_biped_teleported_mid_recording"] += 1
                elif live and self.recording_end.get(index, (0, 0, False))[0] > self.tick:
                    # the recording thread outlives the teleport: its remaining controls drive the vehicle from the flag (OpenCE keeps the thread)
                    number = self.simulate_vehicle(index, live[0], live[2], skip=self.tick - live[1])
                    if number is not None:
                        self.emit(VPATH, index, number)
                        self.approximations["recorded_vehicle_teleported_mid_recording"] += 1
        elif name in ("objects_attach", "vehicle_load_magic"):
            parent = val(0)
            child = val(2)
            if parent in self.templates and child in self.templates:
                if self.markers is None:
                    from cinematic_markers import Markers
                    self.markers = Markers(self.inventory)
                parent_marker = val(1)
                child_marker = val(3) if name == "objects_attach" else ""
                seat_label = None
                if name == "vehicle_load_magic":
                    seat = self.markers.seat_row(parent, parent_marker)
                    seat_label, parent_marker = seat['label'] or '', seat['marker name']
                self.emit(ATTACH, child, parent, self.markers.attachment(parent, parent_marker, child, child_marker))
                if seat_label is not None:
                    self.seat_pose(child, seat_label)
        elif name == "objects_detach":
            self.emit(DETACH, val(1), val(0))
        elif name == "object_set_scale":
            index, scale = val(0), val(1)
            if index != -1:
                self.emit(SCALE, index, values=[scale])
                if index in self.active:
                    self.active[index][6] = scale
        elif name == "object_beautify":
            index, beautiful = val(0), bool(val(1))
            if index != -1:
                self.emit(BEAUTIFY, index, int(beautiful))
        elif name == "custom_animation" and self.animations:
            index, graph, animation = val(0), val(1), val(2)
            if index in self.templates:
                model = self.active_models.get(index, self.templates[index][0])
                clip, frames = self.animations.request(self.scene_index, model, graph, animation)
                self.emit(ANIMATION, index, clip, (float(frames),))
                self.animation_end[index] = self.tick + frames - 1
                self.animation_name[index] = (animation, self.tick)   # a recording started under it waits for its end (simulate_recording)
        elif name == "unit_stop_custom_animation" and self.animations:
            index = val(0)
            if index != -1:
                self.emit(ANIMATION, index, NONE)
                self.animation_end.pop(index, None)
                self.animation_name.pop(index, None)
        elif name in ("recording_play", "recording_play_and_delete", "recording_play_and_hover"):
            index, recording = val(0), val(1)
            if index == -1:
                return False
            if not 0 <= recording < len(self.recordings):
                raise ValueError(f"missing source cinematic recording {recording}")
            length, version, size = self.recordings[recording][:3]
            if not 1 <= version <= 4 or not 0 < length <= 108000 or size <= 0:
                raise ValueError(f"unplayable source cinematic recording {recording}")
            # OpenCE recorded_animation_play_internal refuses a second live
            # recording on the same unit; get_time_left reads its tick counter.
            if self.recording_end.get(index, (0, 0, False))[0] > self.tick:
                return False
            self.next_recording_token += 1
            token = self.next_recording_token
            self.recording_end[index] = (self.tick + length, token,
                                         name == "recording_play_and_delete")
            self.emit(RECORDING, index, token, (float(recording),))
            self.live_vehicle.pop(index, None)
            path = self.simulate_recording(index, recording)
            if path is not None:
                self.emit(PATH, index, path[0], path[1])
                self.live_vehicle[index] = (recording, self.tick, "biped")   # a live recording a teleport walks on from (object_teleport)
                self.approximations["recorded_biped_root_motion_replayed"] += 1
            else:
                number = self.simulate_vehicle(index, recording, "hover" if name == "recording_play_and_hover" else "play")
                if number is not None:
                    self.emit(VPATH, index, number)
                    self.live_vehicle[index] = (recording, self.tick, "hover" if name == "recording_play_and_hover" else "play")
                    self.approximations["recorded_vehicle_path_replayed"] += 1
                    path = number
            if name == "recording_play_and_delete":
                # recorded_animations_update destroys the unit on the update
                # after playback finishes. The token guards later re-creates.
                self.emit_at(self.tick + length + 1, DESTROY, index, token)
            if name == "recording_play_and_hover" and path is None:
                self.approximations["recording_vehicle_hover_completion_omitted"] += 1
            if path is None:
                self.approximations["recorded_unit_controls_not_replayed"] += 1
                row = self.recordings[recording]
                self.unreplayed.append(f"{self.inventory['object names'][index]['name']}: {row[5] if len(row) > 5 else recording} (tick {self.tick})")
            return True
        elif name == "recording_kill":
            index = val(0)
            self.recording_end.pop(index, None)
            self.live_vehicle.pop(index, None)
            if index != -1:
                self.emit(RECORDING, index)
        elif name == "wake" and self.animations:
            script = self.inventory["scripts"][val(0)]["name"]
            # Original bridge crew salutes and panic gestures run concurrently.
            # Keep their source start times without advancing the camera thread.
            if script.startswith(WAKE_INLINE):
                saved = (self.tick, self.camera_end, self.bsp, self.active, self.active_models, self.exists,
                         self.sound_end, self.animation_end, self.recording_end, self.globals, self.teleported, self.live_vehicle,
                         self.animation_name)
                self.active = {key: list(value) for key, value in self.active.items()}
                self.active_models = self.active_models.copy()
                self.exists = self.exists.copy()
                self.sound_end, self.animation_end = self.sound_end.copy(), self.animation_end.copy()
                self.animation_name = self.animation_name.copy()
                self.recording_end, self.globals = self.recording_end.copy(), self.globals.copy()
                self.teleported, self.live_vehicle = self.teleported.copy(), self.live_vehicle.copy()
                self.call_script(script, depth + 1)
                (self.tick, self.camera_end, self.bsp, self.active, self.active_models, self.exists,
                 self.sound_end, self.animation_end, self.recording_end, self.globals, self.teleported, self.live_vehicle,
                 self.animation_name) = saved
            else:
                self.approximations[name] += 1
        elif name in ("sound_impulse_start", "sound_looping_start"):
            tag = val(0)
            opcode = (SOUND if tag in self.streamed else SFX) if name == "sound_impulse_start" else MUSIC
            source = -1
            if name == "sound_impulse_start" and tag in self.dialogue_tags:
                source = val(1)
                if source >= 0:
                    self.speakers.add(source)
            # OpenCE sound_manager.c routes speech mouth data to the impulse
            # sound's emitting object. Keep it on x10/x20/x30's cue.
            self.emit(opcode, tag, max(0, min(255, round(val(2) * 255))),
                      (float(source),) if opcode == SOUND else ())
            if name == "sound_impulse_start":
                if tag not in self.durations:
                    raise ValueError(f"required cinematic audio missing: tag {tag}")
                end_tick = self.tick + self.durations[tag]
                self.sound_end[tag] = end_tick
                self.emit_at(end_tick, SOUND_STOP, tag)
        elif name == "sound_looping_stop":
            self.emit(MUSIC_STOP, val(0))
        elif name == "cinematic_set_near_clip_distance":
            # rasterizer_cinematics.c:474 rasterizer_set_near_clip_distance; :485-497 a distance <= 0 reads as the default 0.0625
            distance = float(val(0))
            self.emit(NEAR, values=(min(1.0, distance) if distance > 0 else 0.0,))
        elif name in ("fade_in", "fade_out"):
            # player_effect_screen_fade_in / _out (player_effects.c:432-460): colour, short ticks, from now
            rgb = [min(1.0, max(0.0, float(val(i)))) for i in range(3)]
            self.emit(FADE, int(name == "fade_out"), max(0, min(32767, round(val(3)))), rgb)
        elif name == "cinematic_stop":
            # cinematics.c:257: cinematic_stop resets the near clip distance; its letterbox / input / screen effect resets are not compiled
            self.emit(NEAR, values=(0.0,))
            self.approximations[name] += 1
        else:
            self.approximations[name] += 1
        return 0

    def attach_held_weapons(self, events):
        """OpenCE unit_new gives every biped its tag's initial weapons (units.c:2633 unit_add_initial_weapons) and units.c:7639 holds the
        ready one at the stand weapon class's hand marker, so a cutscene marine carries his rifle. The weapon is an actor of its own, made
        right after its holder (object index HELD_BASE + holder), mounted on the holder's hand node like objects_attach and destroyed by
        src/cinematic.c with him. Only a biped made from its own placement and model; a profile model override is the author's choice."""
        out, holders = [], set()
        for event in events:
            out.append(event)
            tick, op, arg, aux = event[:4]
            if op == HIDE and arg in holders:
                out.append((tick, HIDE, HELD_BASE + arg, 1, *([0.0] * 8)))
                continue
            template = self.templates.get(arg) if op == CREATE else None
            if template is None or aux != template[0] or int(event[11]) & 15 != 1:
                continue
            held = held_weapon(self.object_tags.get(arg))
            if held is None or int(held[0].index) not in self.model_tags:
                continue
            if self.markers is None:
                from cinematic_markers import Markers
                self.markers = Markers(self.inventory)
            try:
                attachment = self.markers.attachment_models(a10_tags()[self.object_tags[arg]].node["model"].tag, held[2], held[0], "")
            except (KeyError, ValueError, AttributeError):
                self.approximations["held_weapon_marker_missing"] += 1
                continue
            holders.add(arg)
            out.append((tick, CREATE, HELD_BASE + arg, int(held[0].index), *event[4:10], 1.0, float(4 | 16)))
            out.append((tick, ATTACH, HELD_BASE + arg, arg, *(float(v) for v in attachment)))
            self.approximations["held_weapon"] += 1
        return out

    def compile_scene(self, name):
        self.scene_index = ("x10", "x20", "x30").index(name)
        self.events, self.tick, self.camera_end, self.bsp = [], 0, 0, 7 if name == "x10" else 1 if name == "x20" else 6
        self.sound_end, self.active, self.active_models, self.globals = {}, {}, {}, {}
        self.speakers = set()
        self.exists = set()
        self.animation_end, self.animation_name = {}, {}
        self.recording_end, self.next_recording_token = {}, 0
        self.teleported, self.live_vehicle = {}, {}
        self.approximations, self.visited, self.peak = Counter(), set(), 0
        self.call_script(name, 0)
        cameras = [e for e in self.events if e[1] == CAMERA]
        if not cameras:
            raise ValueError(f"scene {name} has no source camera")
        # Seed a valid view before original pre-roll sleeps. Subsequent keys keep
        # original times and their BSP. This avoids rendering an uninitialized eye.
        first_camera = cameras[0]
        events = [(0, BSP, first_camera[3], 0, *([0.0] * 8)),
                  (0, CAMERA, first_camera[2], first_camera[3], *first_camera[4:11], 0.0), *self.events]
        events = sorted((event for event in events if event[0] <= self.tick), key=lambda event: event[0])
        # x10's glory_halo keeps its source lifetime (CE fidelity plan Phase E, 2026-10-21): autumn_glory_1 creates it at tick 60 and
        # destroys it at 440 (hs_runtime.c hs_evaluate_sleep: sleeps 180 + 100 + 100 after the create), as the camera starts its 375 tick
        # move to autumn_glory_1f. The 2026-10-14 Dreamcast shift that kept it to 680 (the pre-roll counted from the first moving camera)
        # is removed; tests/test_cinematic_x10_shots.py pins the source timeline.
        events = self.attach_held_weapons(events)
        if len(events) > 8192:
            raise ValueError("cinematic event bound exceeded by the held weapons")
        # Source sound_impulse_start names its emitting object. Encode one bit
        # on CREATE's kind for actors never attached to any dialogue in this
        # scene. Runtime still preserves fixed heroes and source movie stars
        # that actually speak; other characters use cards even when close.
        events = [(*event[:11], float(int(event[11]) | 16))
                  if event[1] == CREATE and event[2] not in self.speakers else event
                  for event in events]
        report = dict(name=name, duration_seconds=self.tick / 30, events=len(events), cameras=len(cameras),
                      peak_static_actors=self.peak, scripts=sorted(self.visited),
                      approximations=dict(sorted(self.approximations.items())),
                      attached_dialogue_actors=len(self.speakers))
        active, recording_tokens, by_bsp, bsp = {}, {}, {}, first_camera[3]
        for event in events:
            _, op, arg, aux, *_ = event
            if op == BSP: bsp = arg
            elif op == CAMERA: bsp = aux
            elif op == CREATE:
                active[arg] = aux
                recording_tokens[arg] = 0
            elif op == RECORDING:
                recording_tokens[arg] = aux
            elif op == DESTROY:
                if not aux or recording_tokens.get(arg) == aux:
                    active.pop(arg, None)
                    recording_tokens.pop(arg, None)
            elif op == CLEAR:
                active.clear(); recording_tokens.clear()
            by_bsp.setdefault(str(bsp), set()).update(active.values())
        report["models_by_bsp"] = {key: sorted(value) for key, value in by_bsp.items()}
        return events, round(self.tick), first_camera[3], report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, default=ROOT / "assets_build/a10")
    parser.add_argument("--audio", type=Path, default=ROOT / "assets_build/audio/audio_manifest.json")
    parser.add_argument("--profile", type=Path, help="frozen cutscene editor profile snapshot")
    parser.add_argument("--emit-redundant-representation", action="store_true",
                        help="emit REPRESENTATION for every non-default choice, even ones equal to the runtime default")
    parser.add_argument("--no-vehicle-paths", action="store_true",
                        help="do not bake the recorded vehicle paths (cinematic_vpaths.bin); the vehicles hold their pose")
    args = parser.parse_args(argv)
    campaign = args.assets / "campaign"
    profile = None
    if args.profile:
        profile = json.loads(args.profile.read_text(encoding="utf-8"))
    elif args.assets.resolve() == (ROOT / "assets_build/a10").resolve():
        from cutscene_profiles import load_selected_build_profile
        profile = load_selected_build_profile(args.assets)
    inventory = json.loads((campaign / "inventory.json").read_text(encoding="utf-8"))
    model_rows = json.loads((args.assets / "models.json").read_text(encoding="utf-8"))
    import cutscene_profiles as cp
    if profile:
        profile = cp.upgrade_profile(profile)
        ctx = cp.ProfileContext.from_assets(args.assets, object_models=object_models(args.assets))
        try:
            issues = cp.validate_profile(profile, ctx=ctx)   # raises only for ERROR issues
        except cp.ProfileError as error:
            raise SystemExit(f"build_cinematics: {error}")
        # Card availability/budget depend on the scripted bake that runs AFTER this step; the previous build's packs
        # are not evidence. build_a10 / `cutscene_baking.py check` report them once everything is baked.
        later = ("card_needs_static_bake", "card_needs_scripted_bake", "card_hero_unbaked", "card_stale",
                 "card_budget_cap", "card_budget_tight", "mixed_representation")
        issues = [i for i in issues if i.code not in later]
        for issue in issues:
            if issue.severity != cp.INFO:
                print(f"  {issue}", flush=True)
    else:
        issues = []
    from cinematic_anims import Catalog
    from inspect_campaign import load_scenario
    animation_catalog = Catalog(args.assets)
    scenario, _, _ = load_scenario(args.assets)
    recordings = [(row["length of animation"], row["version"], row["recorded animation event stream"].size,
                   row["unit control data version"], row["recorded animation event stream"].bytes(), row["name"])
                  for row in scenario["recorded animations"]]
    baker = None
    if not args.no_vehicle_paths:
        try:
            import cinematic_vehicles as cv
            baker = cv.Baker(args.assets)
        except (ImportError, OSError, RuntimeError, KeyError, ValueError) as error:
            print(f"  WARNING: vehicle recordings are not baked ({error}); the cutscene vehicles hold their pose", flush=True)
    compiler = Compiler(inventory,
                        json.loads((campaign / "scripts.json").read_text()),
                        json.loads(args.audio.read_text()), object_models(args.assets), animation_catalog, recordings,
                        profile, model_names={int(row["tag"]): row["name"] for row in model_rows},
                        emit_redundant_representation=args.emit_redundant_representation, baker=baker,
                        bounding_offsets=object_bounding_offsets(args.assets))
    compiler.model_tags = {int(row["tag"]) for row in model_rows}
    events, scenes, reports = [], [], []
    for name in ("x10", "x20", "x30"):
        rows, duration, bsp, report = compiler.compile_scene(name)
        scenes.append((len(events), len(rows), duration, bsp))
        events.extend(rows); reports.append(report)
    blob = struct.pack("<4s5I", b"DCCI", 1, 3, len(events), EVENT.size, 0)
    blob += b"".join(struct.pack("<4I", *scene) for scene in scenes)
    blob += b"".join(EVENT.pack(*event) for event in events)
    # campaign/cinematic_paths.bin 'DCRP': version, path count; per path the samples, the clip count, the clip names, one record per tick
    paths = struct.pack("<4sII", b"DCRP", 1, len(compiler.paths))
    for names, rows in compiler.paths:
        paths += struct.pack("<2I", len(rows), len(names))
        paths += b"".join(n.encode().ljust(PATH_NAME, bytes(1)) for n in names)
        paths += b"".join(PATH_SAMPLE.pack(*r) for r in rows)
    (campaign / "cinematic_paths.bin").write_bytes(paths)
    vpath_file = campaign / "cinematic_vpaths.bin"
    if compiler.vpaths:
        import cinematic_vehicles as cv
        vpath_bytes = cv.pack_vpaths(compiler.vpaths)
        vpath_file.write_bytes(vpath_bytes)
    else:
        vpath_bytes = b""
        vpath_file.unlink(missing_ok=True)   # no stale sidecar of an older build
    (campaign / "cinematics.bin").write_bytes(blob)
    animation_catalog.write(campaign / "cinematic_anims.pak")
    profile_hash = (hashlib.sha256(json.dumps(profile, sort_keys=True, separators=(",", ":"))
                                   .encode("utf-8")).hexdigest() if profile else None)
    profile_report = ({"id": profile.get("id"), "name": profile.get("name"),
                       "source_fingerprint": profile.get("source_fingerprint"),
                       "profile_fingerprint": profile_hash,
                       "actor_overrides": profile.get("actors", []),
                       "placement_overrides": len(profile.get("placements", [])),
                       "representation_events": compiler.representation_events,
                       "representation_events_suppressed_as_default": compiler.representation_suppressed,
                       "lod_events": compiler.lod_events,
                       "hide_events": compiler.hide_events,
                       "offset_events": compiler.offset_events,
                       "warnings": [i.as_dict() for i in issues if i.severity == cp.WARNING]}
                      if profile else {"id": None, "name": "Source"})
    (campaign / "cinematics_report.json").write_text(json.dumps(dict(mode="reduced_in_engine",
        limitation="Source custom animations decoded; recorded biped root motion simulated; recorded vehicle controls run through the vehicle physics offline "
                   "(baked paths, vehicles without a baked path hold a pose); remaining async cosmetic threads and post effects omitted.",
        source="inspected original Xbox scenario; normal difficulty speech branch",
        vehicle_paths=dict(count=len(compiler.vpaths), bytes=len(vpath_bytes), errors=compiler.bake_errors, paths=compiler.vpath_report),
        recordings_not_replayed=compiler.unreplayed,
        cutscene_profile=profile_report, scenes=reports), indent=2), encoding="utf-8")
    for error in compiler.bake_errors:
        print(f"  WARNING: vehicle path not baked, the vehicle holds its pose: {error}", flush=True)
    for report in reports:
        print(f"{report['name']}: {report['events']} events, {report['cameras']} camera keys, "
              f"{report['duration_seconds']:.1f}s, peak {report['peak_static_actors']} static actors")
    print(f"{len(blob)} bytes -> {campaign / 'cinematics.bin'}; {len(paths)} bytes of biped paths; "
          f"{len(compiler.vpaths)} vehicle paths, {len(vpath_bytes)} bytes")


if __name__ == "__main__":
    main()
