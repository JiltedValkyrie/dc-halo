#!/usr/bin/env python3
"""Compile a reduced in-engine x10/x20/x30 timeline from inspected owned assets.

Camera keys, BSP changes, object creates/flags and dialogue use original source.
Selected actor animations use original compressed clips, decoded offline.
Recorded paths, attachment markers and screen effects are not reproduced. Every approximation is
counted in cinematics_report.json; no video captures or fabricated dialogue.

DCCI v1: <4s5I header, 3 x <4I scenes(first,count,duration_ticks,initial_bsp),
then <4I8f events(tick,opcode,arg,aux,values[8]). All source ticks are 30 Hz.
"""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht

NONE = 0xFFFFFFFF
BSP, CAMERA, CREATE, DESTROY, MOVE, SCALE, SOUND, MUSIC, MUSIC_STOP, CLEAR = range(1, 11)
SFX = 11
ANIMATION = 12
EVENT = struct.Struct("<4I8f")
KINDS = {"scenery": ("scenery", "scenery palette", 0), "biped": ("bipeds", "biped palette", 1),
         "vehicle": ("vehicles", "vehicle palette", 2), "equipment": ("equipment", "equipment palette", 3),
         "weapon": ("weapons", "weapon palette", 4), "machine": ("machines", "machine palette", 5),
         "control": ("controls", "control palette", 6)}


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
    def __init__(self, inventory, scripts, audio, models, animations=None):
        self.inventory = inventory
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.scripts = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        self.durations = {}
        self.streamed = set()
        for e in audio["entries"]:
            self.durations.setdefault(e["tag"], math.ceil(e["samples"] * 30 / e["rate"]))
            if e["pak"] in ("dialog", "music", "cutscene"):
                self.streamed.add(e["tag"])
        self.templates = {}
        self.animations = animations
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
            if tag in models:
                self.templates[index] = (models[tag], [*placement["position"], *placement["rotation"], 1.0, float(kind_id)])

    def emit(self, op, arg=0, aux=0, values=()):
        if len(self.events) >= 8192:
            raise ValueError("cinematic event bound exceeded")
        self.events.append((round(self.tick), op, arg & NONE, aux & NONE, *values, *([0.0] * (8 - len(values)))))

    def create(self, index):
        template = self.templates.get(index)
        if template:
            model, values = template
            self.emit(CREATE, index, model, values)
            self.active[index] = list(values)
            self.peak = max(self.peak, len(self.active))
            if self.peak > 128:
                raise ValueError("cinematic exceeds 128 active actor bound")
        elif index != -1:
            self.approximations["object_without_renderable_model"] += 1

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
            return 0
        if name == "camera_time":
            return max(0, self.camera_end - self.tick)
        if name == "sound_impulse_time":
            return max(0, self.sound_end.get(val(0), self.tick) - self.tick)
        if name == "unit_get_custom_animation_time" and self.animations:
            return max(0, self.animation_end.get(val(0), self.tick) - self.tick)
        if name in ("recording_time", "unit_get_custom_animation_time"):
            self.approximations[name + "_30_tick_fallback"] += 1
            return 30
        if name == "switch_bsp":
            self.bsp = val(0)
            self.emit(BSP, self.bsp)
        elif name in ("camera_set", "camera_set_relative"):
            index, ticks = val(0), max(0, round(val(1)))
            camera = self.inventory["cutscene camera points"][index]
            position, orientation = list(camera["position"]), list(camera["orientation"])
            if name == "camera_set_relative":
                target = val(2)
                actor = self.active.get(target)
                if actor is None and target in self.templates:
                    actor = self.templates[target][1]
                if actor:
                    c, s = math.cos(actor[3]), math.sin(actor[3])
                    x, y, z = position
                    position = [actor[0] + c * x - s * y, actor[1] + s * x + c * y, actor[2] + z]
                    orientation[0] += actor[3]
                self.approximations["relative_camera_static_actor_transform"] += 1
            self.emit(CAMERA, index, self.bsp, (*position, *orientation, camera["field of view"], float(ticks)))
            self.camera_end = self.tick + ticks
        elif name in ("object_create", "object_create_anew"):
            self.create(val(0))
        elif name in ("object_create_containing", "object_create_anew_containing", "object_destroy_containing"):
            substring = val(0)
            for i, row in enumerate(self.inventory["object names"]):
                if substring in row["name"]:
                    if name == "object_destroy_containing":
                        self.emit(DESTROY, i); self.active.pop(i, None)
                    else:
                        self.create(i)
        elif name == "object_destroy":
            index = val(0)
            if index != -1:
                self.emit(DESTROY, index); self.active.pop(index, None)
        elif name == "object_destroy_all":
            self.emit(CLEAR); self.active.clear()
        elif name == "object_teleport":
            index = val(0)
            if index != -1:
                flag = self.inventory["cutscene flags"][val(1)]
                values = [*flag["position"], *flag["facing"], 0.0]
                self.emit(MOVE, index, values=values)
                if index in self.active:
                    self.active[index][:6] = values
        elif name == "object_set_scale":
            index, scale = val(0), val(1)
            if index != -1:
                self.emit(SCALE, index, values=[scale])
                if index in self.active:
                    self.active[index][6] = scale
        elif name == "custom_animation" and self.animations:
            index, graph, animation = val(0), val(1), val(2)
            if index in self.templates:
                model = self.templates[index][0]
                clip, frames = self.animations.request(self.scene_index, model, graph, animation)
                self.emit(ANIMATION, index, clip, (float(frames),))
                self.animation_end[index] = self.tick + frames - 1
        elif name == "unit_stop_custom_animation" and self.animations:
            index = val(0)
            if index != -1:
                self.emit(ANIMATION, index, NONE)
                self.animation_end.pop(index, None)
        elif name == "wake" and self.animations:
            script = self.inventory["scripts"][val(0)]["name"]
            # Original bridge crew salutes and panic gestures run concurrently.
            # Keep their source start times without advancing the camera thread.
            if script.startswith("x10_crew_"):
                saved = (self.tick, self.camera_end, self.bsp, self.active,
                         self.sound_end, self.animation_end, self.globals)
                self.active = {key: list(value) for key, value in self.active.items()}
                self.sound_end, self.animation_end, self.globals = self.sound_end.copy(), self.animation_end.copy(), self.globals.copy()
                self.call_script(script, depth + 1)
                (self.tick, self.camera_end, self.bsp, self.active,
                 self.sound_end, self.animation_end, self.globals) = saved
            else:
                self.approximations[name] += 1
        elif name in ("sound_impulse_start", "sound_looping_start"):
            tag = val(0)
            opcode = (SOUND if tag in self.streamed else SFX) if name == "sound_impulse_start" else MUSIC
            self.emit(opcode, tag,
                      max(0, min(255, round(val(2) * 255))))
            if name == "sound_impulse_start":
                if tag not in self.durations:
                    raise ValueError(f"required cinematic audio missing: tag {tag}")
                self.sound_end[tag] = self.tick + self.durations[tag]
        elif name == "sound_looping_stop":
            self.emit(MUSIC_STOP, val(0))
        else:
            self.approximations[name] += 1
        return 0

    def compile_scene(self, name):
        self.scene_index = ("x10", "x20", "x30").index(name)
        self.events, self.tick, self.camera_end, self.bsp = [], 0, 0, 7 if name == "x10" else 1 if name == "x20" else 6
        self.sound_end, self.active, self.globals = {}, {}, {}
        self.animation_end = {}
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
        report = dict(name=name, duration_seconds=self.tick / 30, events=len(events), cameras=len(cameras),
                      peak_static_actors=self.peak, scripts=sorted(self.visited),
                      approximations=dict(sorted(self.approximations.items())))
        active, by_bsp, bsp = {}, {}, first_camera[3]
        for event in events:
            _, op, arg, aux, *_ = event
            if op == BSP: bsp = arg
            elif op == CREATE: active[arg] = aux
            elif op == DESTROY: active.pop(arg, None)
            elif op == CLEAR: active.clear()
            by_bsp.setdefault(str(bsp), set()).update(active.values())
        report["models_by_bsp"] = {key: sorted(value) for key, value in by_bsp.items()}
        return events, round(self.tick), first_camera[3], report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, default=ROOT / "assets_build/a10")
    parser.add_argument("--audio", type=Path, default=ROOT / "assets_build/audio/audio_manifest.json")
    args = parser.parse_args(argv)
    campaign = args.assets / "campaign"
    from cinematic_anims import Catalog
    animation_catalog = Catalog(args.assets)
    compiler = Compiler(json.loads((campaign / "inventory.json").read_text()),
                        json.loads((campaign / "scripts.json").read_text()),
                        json.loads(args.audio.read_text()), object_models(args.assets), animation_catalog)
    events, scenes, reports = [], [], []
    for name in ("x10", "x20", "x30"):
        rows, duration, bsp, report = compiler.compile_scene(name)
        scenes.append((len(events), len(rows), duration, bsp))
        events.extend(rows); reports.append(report)
    blob = struct.pack("<4s5I", b"DCCI", 1, 3, len(events), EVENT.size, 0)
    blob += b"".join(struct.pack("<4I", *scene) for scene in scenes)
    blob += b"".join(EVENT.pack(*event) for event in events)
    (campaign / "cinematics.bin").write_bytes(blob)
    animation_catalog.write(campaign / "cinematic_anims.pak")
    (campaign / "cinematics_report.json").write_text(json.dumps(dict(mode="reduced_in_engine",
        limitation="Source custom animations decoded; recorded paths, marker attachments, remaining async cosmetic threads and post effects omitted.",
        source="inspected original Xbox scenario; normal difficulty speech branch", scenes=reports), indent=2), encoding="utf-8")
    for report in reports:
        print(f"{report['name']}: {report['events']} events, {report['cameras']} camera keys, "
              f"{report['duration_seconds']:.1f}s, peak {report['peak_static_actors']} static actors")
    print(f"{len(blob)} bytes -> {campaign / 'cinematics.bin'}")


if __name__ == "__main__":
    main()
