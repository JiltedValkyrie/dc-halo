#!/usr/bin/env python3
"""Audit the sound events of the baked cutscenes against the OpenCE scripts (docs/archive/audio/AUDIO.md "Cutscene audio", docs/CUTSCENE_AUDIO.md).

  python tools/assets/cutscene_audio_audit.py --map a10 [--write docs/CUTSCENE_AUDIO.md] [--json out.json]

It runs the same compiler as build_cinematics.py (tools/assets/build_cinematics.py main: the same inventory, scripts, audio manifest and profile, nothing
is written to assets_build) with hooks on its evaluator, so every audio row of the scene comes with the script that made it, the OpenCE call (node) and
the tick the compiler reached by the script's own sleeps. Per scene it lists:

  * every sound_impulse_start / sound_looping_start / sound_looping_stop / effect_new the compiler turned into a row, with tag, source object, scale,
    the length OpenCE waits for (scripted_sound_time: the snd! longest permutation, ms * 30 / 1000 truncated), the sound class and its gain modifiers;
  * the calls of the visited scripts that were NOT turned into a row (an untaken difficulty branch) and the sound calls of scripts the scene wakes but
    the compiler does not play (build_cinematics.WAKE_INLINE);
  * what the port does with each row (src/level.c play_campaign_scene) and where that differs from OpenCE: overlap cuts, unspatialized speech, scale 0
    rows, music cut by the end of the scene.
The OpenCE side of each rule is cited in docs/archive/audio/AUDIO.md "Cutscene audio" (game_sound.c, sound_manager.c); this tool only produces the evidence.
"""
import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

import build_cinematics as bc  # noqa: E402
import build_dialogue as bd  # noqa: E402
import halotags as ht  # noqa: E402

SOUND_CALLS = ("sound_impulse_start", "sound_looping_start", "sound_looping_stop", "sound_impulse_stop", "sound_looping_set_alternate", "effect_new")
DIALOGUE_CLASSES = ("scripted dialog player", "scripted dialog other", "scripted dialog force unspatialized")   # sound_manager.c refresh_sounds :3355-3366: they duck every other class to 0.7
TICK_MS = 1000.0 / 30.0


def build_compiler(map_name):
    """The compiler exactly as build_cinematics.main builds it (the pieces of main up to `Compiler(...)`; nothing is written)."""
    import campaign_maps
    import cutscene_profiles as cp
    from cinematic_anims import Catalog
    from inspect_campaign import load_scenario
    module = campaign_maps.load(map_name)
    scene_rows = campaign_maps.cinematic_scenes(module)
    bc.MAP = map_name
    assets = ROOT / "assets_build" / map_name
    audio = ROOT / "assets_build/audio/audio_manifest.json" if map_name == "a10" else assets / "audio" / "audio_manifest.json"
    campaign = assets / "campaign"
    profile = None
    if assets.resolve() == (ROOT / "assets_build/a10").resolve():
        profile = cp.load_selected_build_profile(assets)
    inventory = json.loads((campaign / "inventory.json").read_text(encoding="utf-8"))
    model_rows = json.loads((assets / "models.json").read_text(encoding="utf-8"))
    if profile:
        profile = cp.upgrade_profile(profile)
    catalog = Catalog(assets, map_name)
    scenario, _, _ = load_scenario(assets)
    recordings = [(row["length of animation"], row["version"], row["recorded animation event stream"].size, row["unit control data version"],
                   row["recorded animation event stream"].bytes(), row["name"]) for row in scenario["recorded animations"]]
    baker = None
    try:
        import cinematic_vehicles as cv
        baker = cv.Baker(assets, map_name)
    except (ImportError, OSError, RuntimeError, KeyError, ValueError):
        pass
    compiler = bc.Compiler(inventory, json.loads((campaign / "scripts.json").read_text()), json.loads(audio.read_text()), bc.object_models(assets), catalog,
                           recordings, profile, model_names={int(row["tag"]): row["name"] for row in model_rows}, baker=baker,
                           bounding_offsets=bc.object_bounding_offsets(assets), scenes=scene_rows, map_name=map_name)
    compiler.model_tags = {int(row["tag"]) for row in model_rows}
    return compiler, scene_rows


_TRACE = []


def install_hooks():
    """Wrap Compiler.eval / call_script / emit_at once: every audio row records the script chain and the call node that made it. Returns the (shared) trace list."""
    trace = _TRACE
    if getattr(bc.Compiler, "_audio_audit_hooked", False):
        return trace
    stack, nodes = [], []
    eval_, call_script, emit_at = bc.Compiler.eval, bc.Compiler.call_script, bc.Compiler.emit_at

    def hooked_eval(self, datum, depth=0):
        nodes.append(datum)
        try:
            return eval_(self, datum, depth)
        finally:
            nodes.pop()

    def hooked_call(self, name, depth):
        stack.append(name)
        try:
            return call_script(self, name, depth)
        finally:
            stack.pop()

    def hooked_emit(self, tick, op, arg=0, aux=0, values=()):
        if op in (bc.SOUND, bc.SFX, bc.MUSIC, bc.MUSIC_STOP, bc.SOUND_STOP, bc.EFFECT, bc.PATH):
            trace.append(dict(scene=self.scene_names[self.scene_index], tick=round(tick), op=op, arg=arg & bc.NONE, aux=aux & bc.NONE,
                              values=list(values), script=stack[-1] if stack else None, node=nodes[-1] if nodes else None, chain=list(stack),
                              origin=self.stop_origin.get(len(self.events))))
        return emit_at(self, tick, op, arg, aux, values)

    bc.Compiler.eval, bc.Compiler.call_script, bc.Compiler.emit_at = hooked_eval, hooked_call, hooked_emit
    bc.Compiler._audio_audit_hooked = True
    return trace


def tag_path(tags, index):
    return tags[index].path if 0 <= index < len(tags) else "?"


def snd_facts(tags, index):
    """Class name, gain modifiers, effective distances and permutation count of a snd! tag; an lsnd gives its first loop track's snd!."""
    import ambient_bank as ab
    t = tags[index]
    node = t.node
    if t.cls == "lsnd":
        loop = next((tr["loop"] for tr in node["tracks"] if tr["loop"]), None)
        if loop is None:
            return {}
        node = loop.tag.node
    if "sound class" not in node:
        return {}
    cls = str(node["sound class"]).replace("_", " ")
    gm = node["random gain modifier"]
    lo, hi = ab.snd_distances(node["minimum distance"], node["maximum distance"], node["sound class"])
    return dict(cls=cls, zero_gain=float(node["zero gain modifier"]), one_gain=float(node["one gain modifier"]), gain=float(gm[0] if isinstance(gm, tuple) else gm),
                dist=f"{lo:g}-{hi:g} wu")


def call_text(compiler, tags, node):
    """The OpenCE call of a node as the review text (function, arguments with names)."""
    r = compiler.nodes[node]
    child = compiler.nodes[r["child"]]
    name = child.get("text", "?")
    args, nxt = [], child["next"]
    while nxt != bc.NONE:
        args.append(compiler.nodes[nxt])
        nxt = compiler.nodes[nxt]["next"]
    inv = compiler.inventory

    def fmt(i, a):
        if not a["flags"] & 1 and not a["flags"] & 4:
            return "(" + (a.get("text") or "expr") + ")"
        v = a["data"]
        kind = a["type_id"]
        if name in ("sound_impulse_start", "sound_looping_start", "sound_looping_stop", "sound_impulse_stop") and i == 0:
            return tag_path(tags, v & 0xFFFF).replace("\\", "/")
        if name == "effect_new" and i == 0:
            return tag_path(tags, v & 0xFFFF).replace("\\", "/")
        if name == "effect_new" and i == 1:
            flags = inv["cutscene flags"]
            return flags[v & 0xFFFF]["name"] if (v & 0xFFFF) < len(flags) else "?"
        if v == bc.NONE:
            return "none"
        if kind == 6:
            import struct
            return f"{struct.unpack('<f', struct.pack('<I', v))[0]:g}"
        if kind == 38 or name in ("sound_impulse_start",) and i == 1:
            names = inv["object names"]
            return names[v & 0xFFFF]["name"] if (v & 0xFFFF) < len(names) else f"obj{v & 0xFFFF}"
        return str(v & 0xFFFF)
    return f"({name} " + " ".join(fmt(i, a) for i, a in enumerate(args)) + ")"


def static_sound_calls(compiler):
    """script name -> [(node, name)] of every sound call and effect_new of its expression."""
    out = defaultdict(list)
    for name, script in compiler.scripts.items():
        for call in script.get("calls", []):
            if call["name"] in SOUND_CALLS:
                out[name].append((call["node"], call["name"]))
    return out


def woken_scripts(compiler):
    """script -> scripts it wakes (hs `wake`), from the call lists (a wake's argument is a script reference)."""
    out = defaultdict(set)
    for name, script in compiler.scripts.items():
        for call in script.get("calls", []):
            if call["name"] == "wake":
                for arg in call["arguments"]:
                    node = compiler.nodes.get(arg)
                    if node and node["flags"] & 1:
                        idx = node["data"] & 0xFFFF
                        scripts = compiler.inventory["scripts"]
                        if idx < len(scripts):
                            out[name].add(scripts[idx]["name"])
    return out


def port_foot_models(map_name):
    """{model tag index} the shipped sfx/footsteps.bin gives a foot (src/footstep.c footstep_foot_for_model); None without the file."""
    path = ROOT / "assets_build" / map_name / "sfx" / "footsteps.bin"
    if not path.exists():
        return None
    import struct
    data = path.read_bytes()
    feet, bipds, _ = struct.unpack_from("<3H", data, 6)
    at = 112 + feet * 384                                  # DCFS v1: header 112, feet 384 each (tools/assets/export_footsteps.py)
    return {struct.unpack_from("<I", data, at + 8 * i)[0] for i in range(bipds)}


def foot_events(compiler, tags, rows, port_models=None):
    """The footstep events OpenCE makes for the recorded-biped paths of the scene (bipeds.c biped_make_footstep: a moving biped whose animation has a left /
    right foot frame index plays the material footstep at that frame): per path (object, start tick, clip, foot frames, events). opence_foot: the biped tag has a
    footsteps tag (biped_make_footstep plays nothing without one); port_foot: the shipped footsteps.bin has a foot for its model (level.c cinematic_footsteps plays it)."""
    out = []
    for r in rows:
        if r["op"] != bc.PATH:
            continue
        number = r["aux"]
        names, samples = compiler.paths[number]
        tag = compiler.object_tags.get(r["arg"])
        if tag is None:
            continue
        graph = tags[tag].node["animation graph"].id & 0xFFFF
        anims = {a["name"].lower(): a for a in tags[graph].node["animations"]}
        events, turns = [], 0
        for i, sample in enumerate(samples):
            anim = anims.get(names[sample[3]].lower())
            if anim is None:
                continue
            lf, rf = anim["left foot frame index"], anim["right foot frame index"]
            if (lf or rf) and sample[4] in (lf, rf):
                events.append(r["tick"] + i)
            if "turn-" in names[sample[3]].lower() and sample[4] == 0:   # a turn state is air contact: the shuffle on both feet at frame 0 (bipeds.c :2054)
                turns += 1
        node = tags[tag].node
        model = node["model"].tag.index if node["model"] else None
        out.append(dict(object=compiler.inventory["object names"][r["arg"]]["name"] if r["arg"] < len(compiler.inventory["object names"]) else r["arg"], start=r["tick"],
                        ticks=len(samples), clips=names, events=events, turn_shuffles=turns, opence_foot=bool(node["footsteps"]), port_foot=model is not None and model in (port_models or ())))
    return out


def animation_sound_census(compiler, tags, scene):
    """The custom animations the scene plays (build_cinematics Catalog.request): which carry a sound reference (model_animations.c animation_update_internal :481-520,
    units.c unit_animation_update :10137-10158: object_impulse_sound_new at the sound frame) or foot frames."""
    used, with_sound, with_feet = 0, [], []
    for (s, model), clips in sorted(compiler.animations.requested.items()):
        if s != compiler.scene_names.index(scene):
            continue
        for graph, aname in clips:
            node = tags[graph].node
            anim = next((a for a in node["animations"] if a["name"].lower() == aname.lower()), None)
            used += 1
            if anim is None:
                continue
            if anim["sound"] >= 0:
                with_sound.append((aname, node["sound references"][anim["sound"]]["sound"].path, anim["sound frame index"]))
            if anim["left foot frame index"] > 0 or anim["right foot frame index"] > 0:
                with_feet.append(aname)
    return dict(used=used, with_sound=with_sound, with_feet=with_feet)


def audit(map_name):
    trace = install_hooks()
    compiler, scene_rows = build_compiler(map_name)
    tags = ht.load_map(map_name).tags
    streamed, durations = compiler.streamed, compiler.durations
    static = static_sound_calls(compiler)
    wakes = woken_scripts(compiler)
    scenes = []
    for name, script, options in scene_rows:
        trace.clear()
        compiler.compile_scene(name)
        rows = [dict(r) for r in trace]
        for r in rows:   # the rows cinematics.bin holds are mapped by game_skip_ticks (build_cinematics apply_game_skips); the trace is taken at emit time
            r["tick"] = compiler.skipped_tick(r["tick"], r.pop("origin", None))
        emitted = {r["node"] for r in rows if r["op"] in (bc.SOUND, bc.SFX, bc.MUSIC, bc.MUSIC_STOP, bc.EFFECT)}
        footsteps = foot_events(compiler, tags, rows, port_foot_models(map_name))
        animation_sounds = animation_sound_census(compiler, tags, name)
        rows = [r for r in rows if r["op"] != bc.PATH]
        visited = set(compiler.visited)
        for r in rows:
            r["text"] = call_text(compiler, tags, r["node"]) if r["node"] is not None else "?"
            if r["op"] in (bc.SOUND, bc.SFX, bc.MUSIC, bc.MUSIC_STOP) and r["arg"] != bc.NONE:
                r["path"] = tag_path(tags, r["arg"])
                r["facts"] = snd_facts(tags, r["arg"])
                r["len_ticks"] = durations.get(r["arg"])
            elif r["op"] == bc.EFFECT:
                r["path"] = tag_path(tags, r["arg"])
                r["sounds"] = [tag_path(tags, s) for s in bc.effect_sound_tags(r["arg"])]
        not_played = []
        for s in sorted(visited):
            for node, call in static.get(s, ()):
                if node not in emitted:
                    not_played.append(dict(script=s, call=call, text=call_text(compiler, tags, node), reason="visited script, call not reached (an untaken branch)"))
        woken = set()
        for s in visited:
            woken |= wakes.get(s, set())
        for s in sorted(woken - visited):
            for node, call in static.get(s, ()):
                not_played.append(dict(script=s, call=call, text=call_text(compiler, tags, node), reason="woken by a visited script, not played by the compiler (not in WAKE_INLINE)"))
        scenes.append(dict(name=name, duration=compiler.tick, rows=rows, not_played=not_played, visited=sorted(visited), footsteps=footsteps, animation_sounds=animation_sounds,
                           options={k: v for k, v in options.items() if k in ("skippable", "tail", "bsp")}))
    return dict(map=map_name, scenes=scenes, streamed=len(streamed))


def row_end(row):
    return row["tick"] + (row.get("len_ticks") or 0)


STREAMS = 4   # src/dialogue.c: the pooled KOS streams (voice and looping sounds alike)


def sound_priority(row):
    """The sound class priority of a row's snd! (sound/sound_classes.c, build_dialogue.CLASS_PRIORITY); 1 when the class is not known."""
    return bd.CLASS_PRIORITY.get(row.get("facts", {}).get("cls", ""), 1)


def simulate_pool(scene, music, findings):
    """The four pooled streams of dialogue.c against the scene's streamed rows (dialogue_play_over, dialogue_music_start): the same sound again replaces itself
    (game_sound.c scripted_sound_new :537-540, scripted_looping_sound_start :758-794); a newcomer takes a free stream, else the lowest priority sound it
    strictly outranks (the oldest of those: sound_manager.c sound_preempts_sound :2139-2165), else it is not played. OpenCE's mixer has more channels, so each
    eviction and each refusal is a DEPARTURE with the ticks lost."""
    items = []
    for r in scene["rows"]:
        if r["op"] == bc.SOUND and r["aux"] > 0 and r.get("len_ticks") is not None:
            items.append((r["tick"], r, "voice", row_end(r)))
        elif r["op"] == bc.MUSIC and r.get("stream") and r.get("end") is not None:
            items.append((r["tick"], r, "loop", r["end"]))
    live, peak = [], 0
    for tick, r, kind, end in sorted(items, key=lambda i: i[0]):
        name = r["path"].split(chr(92))[-1]
        live = [x for x in live if x["end"] > tick and not (x["arg"] == r["arg"] and x["kind"] == kind)]
        entry = dict(row=r, arg=r["arg"], kind=kind, prio=sound_priority(r), end=end, born=tick)
        if len(live) >= STREAMS:
            victims = [x for x in live if x["prio"] < entry["prio"]]
            if not victims:
                r["status"] = "DEPARTURE"
                r["notes"].append(f"not played: all {STREAMS} streams busy and none of lower priority (OpenCE has more channels)")
                findings["dropped"] += 1
                continue
            v = min(victims, key=lambda x: (x["prio"], x["born"]))
            live.remove(v)
            lost = v["end"] - tick
            v["row"]["status"] = "DEPARTURE"
            v["row"]["notes"].append(f"evicted {lost} ticks before its end by {name} at {tick}: {STREAMS} pooled streams, the lowest priority sound goes (OpenCE mixes more)")
            findings["cut" if v["kind"] == "voice" else "slots"] += 1
            findings["cut_ticks" if v["kind"] == "voice" else "slot_ticks_lost"] += lost
        live.append(entry)
        peak = max(peak, len(live))
    return peak


def classify(scene, tags, streams):
    """Add the port behaviour (src/level.c play_campaign_scene) and the findings of every row of one scene; returns the scene's counters.

    The port has four pooled streams (dialogue.c, piece E): every `sound_impulse_start` row of a streamed sound is dialogue_play_over, every looping sound starts
    on a free stream or replaces the lowest priority sound it outranks; OpenCE keeps every impulse of a different definition playing (game_sound.c
    scripted_sound_new stops only the previous instance of the SAME definition, :537-540) on a mixer with more channels (simulate_pool)."""
    findings = Counter()
    rows = scene["rows"]
    for r in rows:
        r["notes"], r["status"], r["attrs"] = [], "CONFIRMED", set()
        call = r["text"].split()[0].lstrip("(") if r.get("text") else ""
        r["call"] = call
        if r["op"] == bc.SFX and call in ("effect_new", "device_set_position"):
            r["preload"] = True            # a volume 0 row: the sample goes into the scene's preload list, the effect plays it (att_part)
    # the effect_new rows: the effect's own sound parts are what the port plays (level.c att_part -> sfx_play)
    for r in rows:
        if r["op"] == bc.EFFECT:
            sounds = r.get("sounds", [])
            if not sounds:
                r["notes"].append("the effect has no sound part: nothing to play")
                continue
            r["attrs"].add("E")
            r["notes"].append(f"{len(sounds)} sound part(s) ({', '.join(s.split(chr(92))[-1] for s in sounds)}) at the flag")
            findings["effect_gain_law"] += 1
    # the voice rows
    for r in sorted((r for r in rows if r["op"] == bc.SOUND), key=lambda r: r["tick"]):   # sorted is stable: the compiler's order inside a tick stays
        if r["aux"] == 0:
            r["status"] = "DEPARTURE"
            f = r.get("facts", {})
            r["notes"].append("scale 0: the port skips the row; " + (f"the snd!'s zero gain modifier is {f['zero_gain']:g}: OpenCE plays it" if f.get("zero_gain", 0) > 0 else "the zero gain modifier is 0: silent in OpenCE too"))
            continue
        scale = r["aux"] / 255.0
        f = r.get("facts", {})
        if f and abs(f.get("zero_gain", 1.0) - f.get("one_gain", 1.0)) < 1e-6 and scale < 0.999:
            r["status"] = "DEPARTURE"
            r["notes"].append(f"scale {scale:.2f}: the snd!'s zero and one gain modifiers are both {f['one_gain']:g}, so OpenCE plays it at full gain; the port plays it at {scale:.2f}")
            findings["scale"] += 1
        elif scale < 0.999:
            r["notes"].append(f"scale {scale:.2f}: OpenCE gain = (one - zero) x scale + zero = {(f.get('one_gain', 1.0) - f.get('zero_gain', 0.0)) * scale + f.get('zero_gain', 0.0):.2f}; the port plays {scale:.2f}")
            if abs(((f.get('one_gain', 1.0) - f.get('zero_gain', 0.0)) * scale + f.get('zero_gain', 0.0)) - scale) > 0.01:
                r["status"] = "DEPARTURE"
                findings["scale"] += 1
        if r.get("source", -1) is not None and int(r["values"][0] if r["values"] else -1) >= 0:
            r["source"] = int(r["values"][0])
            if len(r["values"]) >= 3 and r["values"][2] > 0:   # piece D: the row carries the snd!'s distances, level.c / dialogue.c play it from the camera at the object's head node
                r["notes"].append(f"source object {r['source']}: heard from the camera at its head node, minimum {r['values'][1]:g} wu, maximum {r['values'][2]:g} wu (inaudible beyond)")
            else:
                r["attrs"].add("S")
                r["notes"].append(f"source object {r['source']}: the row has no distances, the port plays it centred")
                findings["unspatialized"] += 1
        if f and abs(f.get("gain", 1.0) - 1.0) > 1e-6 and not f.get("gain_applied"):
            r["attrs"].add("G")
            findings["gain_modifier_rows"] += 1
    for r in rows:
        if r["op"] == bc.SOUND and r["aux"] > 0 and row_end(r) > scene["duration"]:
            r["status"] = "DEPARTURE"
            r["notes"].append(f"ends {row_end(r) - scene['duration']} ticks after the scene: the port stops it with the scene (level.c dialogue_stop after play_campaign_scene); OpenCE lets it finish. DOCUMENTED DEPARTURE (decided 2026-10-22): the level load takes seconds of wall time and ADPCM cannot resume mid-clip")
            findings["past_end"] += 1
    # looping sounds: stream length against the next starts and the scene end, the two slots of dialogue.c
    music = sorted((r for r in rows if r["op"] == bc.MUSIC), key=lambda r: r["tick"])
    stops = {(r["arg"], r["tick"]) for r in rows if r["op"] == bc.MUSIC_STOP}
    for r in music:
        lengths = streams.get(r["arg"])
        r["stream"] = (min(lengths), max(lengths)) if lengths else None
        if r.get("facts") and abs(r["facts"].get("gain", 1.0) - 1.0) > 1e-6 and not r["facts"].get("gain_applied"):
            r["attrs"].add("G")
            findings["gain_modifier_rows"] += 1
        if not lengths:
            r["status"] = "HYPOTHESIS"
            r["notes"].append("no stream length found in the manifest")
            continue
        end_lo, end_hi = r["tick"] + min(lengths), r["tick"] + max(lengths)
        stop = min((t for a, t in stops if a == r["arg"] and t >= r["tick"]), default=None)
        if stop is not None:
            end_lo = end_hi = min(end_hi, stop)
            r["notes"].append(f"stopped by its own sound_looping_stop at {stop}")
        r["end"] = end_hi
        if end_hi > scene["duration"]:
            r["status"] = "DEPARTURE"
            r["notes"].append(f"the stream runs {end_lo - scene['duration']}..{end_hi - scene['duration']} ticks past the scene end: the port stops it with the scene (dialogue_music_kill), OpenCE lets it play on. DOCUMENTED DEPARTURE (decided 2026-10-22): OpenCE has no load gap here and the port's level load takes seconds, and ADPCM cannot resume mid-clip without decoder state")
            findings["music_past_end"] += 1
    scene["streams"] = dict(peak=simulate_pool(scene, music, findings))   # most streams in use at once (the same sound again replaces itself)
    # ducking (sound_manager.c refresh_sounds :3355-3366, :3429-3443): while a scripted dialogue sound plays, every other class is scaled toward 0.7
    dialogue = [(r["tick"], row_end(r)) for r in rows if r["op"] == bc.SOUND and r["aux"] > 0 and r.get("facts", {}).get("cls", "").startswith("scripted dialog")]
    other = [(r["tick"], r["tick"] + r["stream"][1]) for r in music if r.get("stream")] + [(r["tick"], row_end(r)) for r in rows
             if r["op"] == bc.SOUND and r["aux"] > 0 and not r.get("facts", {}).get("cls", "").startswith("scripted dialog")]
    def union(spans):
        out = []
        for a, b in sorted(spans):
            if out and a <= out[-1][1]:
                out[-1][1] = max(out[-1][1], b)
            else:
                out.append([a, b])
        return out
    d_union = union(dialogue)
    ducked = sum(max(0, min(b, d1) - max(a, d0)) for a, b in union(other) for d0, d1 in d_union)
    scene["ducking"] = dict(dialogue_ticks=sum(b - a for a, b in d_union), ducked_ticks=ducked, applied=bool(scene.get("dialogue_flagged")))
    if ducked and not scene["ducking"]["applied"]:
        findings["unducked_ticks"] += ducked
    unranked = sum(1 for r in rows if r["op"] in (bc.SOUND, bc.MUSIC) and r.get("facts") and not r["facts"].get("priority_applied", True))
    if unranked:   # an index built before piece E: dialogue.c falls back to dialogue 6, music 2, other 1
        findings["priority_rows"] += unranked
    silent = sum(len(f["events"]) for f in scene["footsteps"] if f.get("opence_foot") and not f.get("port_foot"))   # level.c cinematic_footsteps (piece C)
    if silent:
        findings["silent_foot_events"] += silent
    return findings


def index_gain_ratios(map_name, manifest):
    """{snd! tag: index gain / permutation gain} of the shipped dialogue_index.bin (DCDL entries matched to the manifest's entries by tag and offset): 1.0 when only the
    permutation gain is in the entry, the snd!'s gain modifier once build_dialogue applies it."""
    import struct
    path = ROOT / "assets_build" / "audio" / "dialogue_index.bin" if map_name == "a10" else ROOT / "assets_build" / map_name / "audio" / "dialogue_index.bin"
    if not path.exists():
        return {}
    data = path.read_bytes()
    _, _, count, _, entry_size, _ = struct.unpack_from("<4s5I", data, 0)
    perm = {(e["tag"], e["offset"]): float(e.get("gain", 1)) for e in manifest["entries"]}
    tag_gains = defaultdict(set)
    for e in manifest["entries"]:
        tag_gains[e["tag"]].add(float(e.get("gain", 1)))
    stitched = {tag: next(iter(g)) for tag, g in tag_gains.items() if len(g) == 1}   # a stitched loop (stitch_music): one pak stream at its own offset, the manifest's chunks all one permutation gain
    out = defaultdict(list)
    for i in range(count):
        tag, offset, _, _, _, _, _, gain, *_ = struct.unpack_from("<IIIIHBBHHII", data, 24 + entry_size * i)
        base = perm.get((tag, offset)) or stitched.get(tag)
        if base:
            out[tag].append(gain / 256.0 / base)
    return {tag: sum(v) / len(v) for tag, v in out.items()}


def index_dialogue_flags(map_name):
    """{snd! tag} whose index entry has pak bit 7 (src/dialogue.c PAK_DIALOGUE: a scripted dialogue class sound, the ones that duck the others); empty for an index without the bit."""
    import struct
    path = ROOT / "assets_build" / "audio" / "dialogue_index.bin" if map_name == "a10" else ROOT / "assets_build" / map_name / "audio" / "dialogue_index.bin"
    if not path.exists():
        return set()
    data = path.read_bytes()
    _, _, count, _, entry_size, _ = struct.unpack_from("<4s5I", data, 0)
    return {struct.unpack_from("<IIIIHBBHHII", data, 24 + entry_size * i)[0] for i in range(count)
            if struct.unpack_from("<IIIIHBBHHII", data, 24 + entry_size * i)[6] & 0x80}


def scene_ambience(map_name, count, options=()):
    """Per scene (the shipped campaign/cinematics.bin): the BSPs it shows in order (the start BSP, then each BSP event) with what the map's sfx/ambient.bin and ambient_report.json
    hold for them: background sound palettes with a sound, sound scenery loops, resident bytes of the BSP's loop and detail blocks. level.c cinematic_ambience_enter plays
    them (piece D2). A map whose cinematics.bin is not built yet gives each scene's start BSP (its scene row `bsp` option) only; no rows without the bank."""
    import struct
    import ambient_bank as ab
    root = ROOT / "assets_build" / map_name
    cine, bank = root / "campaign" / "cinematics.bin", root / "sfx" / "ambient.bin"
    if not bank.exists():
        return [[] for _ in range(count)]
    data, banks = cine.read_bytes() if cine.exists() else None, ab.read_bank(bank.read_bytes())
    report = json.loads((root / "ambient" / "ambient_report.json").read_text()) if (root / "ambient" / "ambient_report.json").exists() else {}
    resident = report.get("resident_bytes_per_bsp", {})
    names = [b["name"] for b in banks["bsps"]]
    if data is None:
        out = []
        for scene in range(count):
            b = int(options[scene].get("bsp", 0)) if scene < len(options) else 0
            bsp = banks["bsps"][b] if b < len(names) else None
            out.append([dict(bsp=names[b], palettes=sum(1 for p in bsp["palette"] if p >= 0), ssce=len(bsp["ssce"]), resident=resident.get(names[b], 0))] if bsp else [])
        return out
    n = struct.unpack_from("<I", data, 8)[0]
    at = 24 + 16 * n
    row = struct.Struct("<4I8f")
    out = []
    for scene in range(min(n, count)):
        first, rows, _, start = struct.unpack_from("<4I", data, 24 + 16 * scene)
        order = [start & 0xFF] + [e[2] for e in (row.unpack_from(data, at + row.size * i) for i in range(first, first + rows)) if e[1] == 1]
        seen = []
        for b in order:
            if b < len(names) and names[b] not in [s["bsp"] for s in seen]:
                bsp = banks["bsps"][b]
                seen.append(dict(bsp=names[b], palettes=sum(1 for p in bsp["palette"] if p >= 0), ssce=len(bsp["ssce"]), resident=resident.get(names[b], 0)))
        out.append(seen)
    return out


def machine_loops(map_name, tags):
    """[(machine tag path, [(lsnd path, minimum, maximum wu)])] of the machines and controls of the map's sfx/vehsfx.bin (vehicle_audio.py machine rows): the lsnd attachments a baked
    scene on a map other than a10 plays since level.c cinematic_ambience_enter loads the table (docs/archive/audio/AUDIO.md "Machine and control loops"). [] without the file."""
    path = ROOT / "assets_build" / map_name / "sfx" / "vehsfx.bin"
    if not path.exists():
        return []
    import vehicle_audio as va
    model = va.unpack(path.read_bytes())
    out = []
    for m in model.get("machines", []):
        t = model["types"][m["type"]]
        loops = [model["atts"][t["att_first"] + i] for i in range(t["att_count"])]
        out.append((tag_path(tags, m["tag"]).split(chr(92))[-1], [(tag_path(tags, a["lsnd"]).split(chr(92))[-1], a["min_dist"], a["max_dist"]) for a in loops]))
    return out


def index_priorities(map_name):
    """{snd! tag: the sound class priority} of the shipped dialogue_index.bin (pak bits 4-6, src/dialogue.c PAK_PRIO_SHIFT); 0 for an index built before piece E."""
    import struct
    path = ROOT / "assets_build" / "audio" / "dialogue_index.bin" if map_name == "a10" else ROOT / "assets_build" / map_name / "audio" / "dialogue_index.bin"
    if not path.exists():
        return {}
    data = path.read_bytes()
    _, _, count, _, entry_size, _ = struct.unpack_from("<4s5I", data, 0)
    return {struct.unpack_from("<IIIIHBBHHII", data, 24 + entry_size * i)[0]: struct.unpack_from("<IIIIHBBHHII", data, 24 + entry_size * i)[6] >> 4 & 7 for i in range(count)}


def analyze(map_name):
    """audit() + the port rules of classify(): the rows with their events, attributes and notes, and the per-scene findings."""
    data = audit(map_name)
    tags = ht.load_map(map_name).tags
    manifest = json.loads((ROOT / "assets_build/audio/audio_manifest.json" if map_name == "a10" else ROOT / "assets_build" / map_name / "audio" / "audio_manifest.json").read_text())
    streams = defaultdict(list)   # lsnd tag -> stream lengths (ticks) of the loop clips (an lsnd's loop snd!)
    by_tag = defaultdict(list)
    for e in manifest["entries"]:
        by_tag[e["tag"]].append(e)
    for loop in manifest.get("loops", []):
        for track in loop.get("tracks", []):
            for e in by_tag.get(track.get("loop"), ()):
                streams[loop["tag"]].append(round(e["samples"] / e["rate"] * 30))
    ratios = index_gain_ratios(map_name, manifest)
    loop_snd = {loop["tag"]: next((tr.get("loop") for tr in loop.get("tracks", []) if tr.get("loop") is not None), None) for loop in manifest.get("loops", [])}
    for scene in data["scenes"]:
        for r in scene["rows"]:
            f = r.get("facts")
            if f and r["op"] in (bc.SOUND, bc.MUSIC):
                snd = r["arg"] if r["op"] == bc.SOUND else loop_snd.get(r["arg"])
                f["gain_applied"] = snd in ratios and abs(ratios[snd] - f["gain"]) < 0.02
    if map_name != "a10":   # level.c cinema_devices: a scene on a map other than a10 runs the campaign's machines
        for scene in data["scenes"]:
            scene["machines"] = machine_loops(map_name, tags)
    for scene, ambience in zip(data["scenes"], scene_ambience(map_name, len(data["scenes"]), [s["options"] for s in data["scenes"]])):
        scene["ambience"] = ambience
    prios = index_priorities(map_name)
    for scene in data["scenes"]:
        for r in scene["rows"]:
            f = r.get("facts")
            if f and r["op"] in (bc.SOUND, bc.MUSIC):
                snd = r["arg"] if r["op"] == bc.SOUND else loop_snd.get(r["arg"])
                f["priority_applied"] = prios.get(snd) == bd.CLASS_PRIORITY.get(f["cls"], 1)   # the index holds the class priority the pool ranks by
    flags = index_dialogue_flags(map_name)
    for scene in data["scenes"]:
        scene["dialogue_flagged"] = bool(flags) and all(r["arg"] in flags for r in scene["rows"]
                                                       if r["op"] == bc.SOUND and r.get("facts", {}).get("cls", "").startswith("scripted dialog"))
    data["summary"] = {scene["name"]: dict(classify(scene, tags, streams)) for scene in data["scenes"]}
    return data, tags


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--write", type=Path, help="write the markdown tables here")
    ap.add_argument("--json", type=Path, help="write the rows as json")
    args = ap.parse_args(argv)
    data, tags = analyze(args.map)
    summary = data["summary"]
    if args.json:
        args.json.write_text(json.dumps(data, indent=1, default=str), encoding="utf-8", newline="\n")
    if args.write:
        args.write.write_text(render(data, tags), encoding="utf-8", newline="\n")
    for scene in data["scenes"]:
        n = Counter(r["op"] for r in scene["rows"] if not r.get("preload"))
        print(f"{scene['name']}: {scene['duration']} ticks, {n[bc.SOUND]} impulses, {n[bc.SFX]} clips, {n[bc.MUSIC]} looping starts, {n[bc.MUSIC_STOP]} stops, "
              f"{n[bc.EFFECT]} effect_new, {len(scene['not_played'])} calls not played, findings {summary[scene['name']]}")
    return data


def per_object(feet):
    """{biped object name: foot events} over the paths of a scene."""
    out = defaultdict(int)
    for f in feet:
        if f["events"]:
            out[f["object"]] += len(f["events"])
    return out


def render(data, tags):
    nl = chr(10)
    out = [f"# Cutscene audio, {data['map']}: every sound event of the baked scenes" + nl,
           "Generated by `python tools/assets/cutscene_audio_audit.py --map %s --write docs/CUTSCENE_AUDIO%s.md` from the compiler of `tools/assets/build_cinematics.py` "
           "(the rows each scene plays, with the OpenCE call and the script that made it; the same rows as `campaign/cinematics.bin`) and the tags. The rules, their "
           "OpenCE citations and the findings are in [docs/archive/audio/AUDIO.md](AUDIO.md) \"Cutscene audio\"; the other columns of the same scenes are in "
           "[docs/archive/campaign/CUTSCENE_CENSUS.md](CUTSCENE_CENSUS.md). Ticks are the compiler's (the script's sleeps, camera_time and the animation lengths of the tags)." % (data["map"], "" if data["map"] == "a10" else "_" + data["map"]) + nl,
           "Event: CONFIRMED = the port starts the same sound from the same script call at that tick, and lets it play for the length OpenCE waits for; DEPARTURE = it is cut, "
           "evicted, skipped or runs past the scene (the notes say how); HYPOTHESIS = not verifiable from the data. \"Sounds different by\" lists how the sound itself differs, "
           "whatever the event: S = a source object, OpenCE spatializes it and the port plays it centred (a row without baked distances), G = the snd!'s gain modifier is not 1 and the port does not apply it, "
           "E = an effect's sound parts play through the port's own distance law. D (the other classes duck under dialogue) and the ambience are "
           "scene-wide, listed under each scene." + nl]
    for scene in data["scenes"]:
        s = data["summary"][scene["name"]]
        out.append(nl + f"## {scene['name']} ({scene['duration']} ticks, {scene['duration'] / 30:.1f} s)" + nl)
        out.append("Findings: " + (", ".join(f"{k} {v}" for k, v in sorted(s.items())) or "none") + nl)
        out.append("| tick | s | script | OpenCE call | length | class, snd! gain modifier (zero-one scale modifiers), distances | event | sounds different by | notes |")
        out.append("|---|---|---|---|---|---|---|---|---|")
        for r in sorted(scene["rows"], key=lambda r: (r["tick"], r["op"])):
            if r["op"] == bc.SOUND_STOP or r.get("preload"):
                continue
            f = r.get("facts", {})
            gm = f"{f['cls']}, x{f['gain']:g} ({f['zero_gain']:g}-{f['one_gain']:g}), {f['dist']}" if f else ""
            how = " ".join(sorted(r["attrs"]))
            length = f"{r['len_ticks']}" if r.get("len_ticks") is not None else (f"{r['stream'][0]}..{r['stream'][1]}" if r.get("stream") else "")
            call = r["text"].replace("|", "/")
            out.append(f"| {r['tick']} | {r['tick'] / 30:.2f} | {r['script'] or 'handover'} | `{call}` | {length} | {gm} | {r['status']} | {how} | {'; '.join(r['notes'])} |")
        out.append(nl + "Other audio of the scene:" + nl)
        d, st = scene["ducking"], scene["streams"]
        out.append(f"* Ducking (OpenCE sound_manager.c :3355-3443, the other classes scale to 0.7 while a scripted dialogue sound plays): {d['dialogue_ticks']} ticks of dialogue, "
                   f"{d['ducked_ticks']} ticks of other streamed sound under it. "
                   + ("dialogue.c ducks the loop and voice streams of every other class (index pak bit 7 marks the dialogue ones) and the scene's effect clips; CONFIRMED rule, rates from the source." if d["applied"]
                      else "The shipped dialogue index has no dialogue-class flag: the port does not duck: DEPARTURE."))
        out.append(f"* Streams at once (every streamed row, lengths from the tags): peak {st['peak']} of the {STREAMS} pooled streams (voice and looping sounds alike; the same sound again replaces itself).")
        a = scene["animation_sounds"]
        out.append(f"* Animation sounds (model_animations.c animation_update_internal :481-520; units.c unit_animation_update :10137-10158): {a['used']} custom animations played, "
                   f"{len(a['with_sound'])} with a sound reference, {len(a['with_feet'])} with foot frames: " + ("; ".join(f"{n} -> {p.split(chr(92))[-1]} at frame {f}" for n, p, f in a["with_sound"]) or "none") + ".")
        feet = scene["footsteps"]
        steps = sum(len(f["events"]) for f in feet)
        played = sum(len(f["events"]) for f in feet if f.get("opence_foot") and f.get("port_foot"))
        amb = scene.get("ambience", [])
        out.append("* Ambience (game_sound.c game_sound_update :820-927; the sound code has no cinematic gate): " + (", ".join(
            f"{a['bsp']} ({a['palettes']} background sound palettes, {a['ssce']} sound scenery loops, {a['resident'] // 1024} KB of loops and details)" if a["resident"] else f"{a['bsp']} (none)" for a in amb)
            + ". Played by level.c cinematic_ambience_enter at each BSP and ambient_frame from the shot's camera: the camera's cluster background sound and the 2 nearest sound scenery loops, at most 6 loop voices (4 pooled streams + 6 loops = 10 of the AICA's 64 channels, footsteps and effect clips on top)."
            if amb else "not read (no ambient bank or cinematics file)."))
        mach = scene.get("machines")
        if mach:
            out.append("* Machines and controls with a looping sound (devices.c / vehsound.c; OpenCE objects.c attachments_new :3272-3370): " + "; ".join(
                f"{name}: " + ", ".join(f"{lsnd} ({lo:g}-{hi:g} wu)" for lsnd, lo, hi in loops) for name, loops in mach)
                + ". The scene's machines run on the scene clock (devices_update); level.c cinematic_ambience_enter loads sfx/vehsfx.bin for the BSP and vehicle_sound_frame plays the loops from the camera since 2026-10-22 (they took a voice of the 2 shared with vehicles).")
        shuffles = sum(f.get("turn_shuffles", 0) for f in feet if f.get("opence_foot"))
        no_foot = sum(len(f["events"]) for f in feet if not f.get("opence_foot"))
        silent = sum(len(f["events"]) for f in feet if f.get("opence_foot") and not f.get("port_foot"))
        out.append(f"* Footsteps of recorded-biped paths (bipeds.c :2060-2090 biped_make_footstep at the clip's left / right foot frame): {len(feet)} paths, {steps} foot events"
                   + (" (" + ", ".join(f"{name} {n}" for name, n in sorted(per_object(feet).items(), key=lambda kv: -kv[1])) + ")" if steps else "")
                   + (f". level.c cinematic_footsteps replays each path's clip frame per tick through footstep.c: {played} played (run event, floor probe, 10 wu camera cull), "
                      f"{no_foot} silent in OpenCE too (a biped tag without a footsteps tag), {silent} silent in the port" + (" (no foot for the model in sfx/footsteps.bin): DEPARTURE." if silent else ".") if steps else ".")
                   + (f" Not played: {shuffles} turn-state shuffles (both feet at frame 0, :2054) and the stopping scuff, the AI table of footsteps.bin holds the run event only: DEPARTURE." if shuffles else ""))
        if scene["not_played"]:
            out.append(nl + "Sound calls of the scripts that the compiled scene does not play:" + nl)
            for n in scene["not_played"]:
                out.append(f"* `{n['script']}`: `{n['text']}`: {n['reason']}")
    return nl.join(out) + nl


if __name__ == "__main__":
    main()
