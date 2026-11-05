#!/usr/bin/env python3
"""The audio and effect statements of a map's IN-LEVEL cutscene scripts against OpenCE, one markdown file per map (docs/cutscenes/<map>_in_level_audio.md).

  python tools/assets/campaign_cutscene_audio.py --map a30 [--out docs/cutscenes] [--json]

A baked scene (build_cinematics.py) is audited by cinematic_table.py and cutscene_audio_audit.py. The cutscenes that stay in the level (a30's opening
`cutscene_intro`, the three extraction bodies `mission_extraction_*_skip`, the three `cutscene_one_rescued_*` voice scripts) run in the campaign VM: every
sound statement becomes a CAMP_DIALOGUE / CAMP_MUSIC event (convert_campaign.py) that src/level.c plays: a streamed line joins the voice queue
(campaign_voice_poll: ONE line at a time, centred), a non-streamed sound is sfx_play centred, a looping sound is dialogue_music_start. The statements and their ticks
come from the same compiler as the baked scenes (cinematic_table.Tracer run over a synthetic scene of the script: tick-exact sleeps, camera_time and
sound_impulse_time), the port's side from reading those paths and from the sound tags.

Rules audited per statement (OpenCE sound/game_sound.c scripted_sound_new :525-583, scripted_looping_sound_start :758-794, sound_manager.c
update_channel_for_impulse_sound :2332-2392): the sound, its class / gain modifier / distances, the length the script waits for, the source object (a source object is
spatialized in OpenCE; the campaign events carry none), whether the port's one voice queue delays the line, and whether the sound's gain reaches the sfx path.
Camera, fade, animation and object statements are not audited here (docs/archive/campaign/CUTSCENE_CENSUS.md).
"""
import argparse
import json
import re
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import build_cinematics as bc  # noqa: E402
import campaign_maps  # noqa: E402
import cinematic_table as ct  # noqa: E402
import cutscene_audio_audit as au  # noqa: E402
import halotags as ht  # noqa: E402

AUDIO_NAMES = ("sound_impulse_start", "sound_impulse_stop", "sound_looping_start", "sound_looping_stop", "sound_looping_set_alternate", "sound_impulse_time", "effect_new",
               "effect_new_on_object_marker", "player_effect_start", "player_effect_stop", "player_effect_set_max_rumble", "player_effect_set_max_rotation",
               "player_effect_set_max_translation", "cinematic_screen_effect_start", "cinematic_screen_effect_stop", "cinematic_screen_effect_set_filter",
               "cinematic_screen_effect_set_convolution", "sound_class_set_gain", "device_set_position", "device_set_power")
# the in-level cutscene scripts per map: (short name, script)
IN_LEVEL = {"a30": (("intro", "cutscene_intro"), ("extraction_cliff", "mission_extraction_cliff"), ("extraction_cliff_skip", "mission_extraction_cliff_skip"),
                    ("extraction_rubble", "mission_extraction_rubble"), ("extraction_rubble_skip", "mission_extraction_rubble_skip"),
                    ("extraction_river", "mission_extraction_river"), ("extraction_river_skip", "mission_extraction_river_skip"),
                    ("one_rescued_cliff", "cutscene_one_rescued_cliff"), ("one_rescued_rubble", "cutscene_one_rescued_rubble"),
                    ("one_rescued_river", "cutscene_one_rescued_river"))}
PORT_QUEUE_GAP = 0   # ticks the port's voice queue leaves between two lines (campaign_voice_poll starts the next on the poll after the stream ended)


def call_args(compiler, datum):
    r = compiler.nodes[datum]
    child = compiler.nodes[r["child"]]
    args, nxt = [], child["next"]
    while nxt != bc.NONE:
        args.append(compiler.nodes[nxt])
        nxt = compiler.nodes[nxt]["next"]
    return args


def const_float(node):
    if node["flags"] & 1 and node["type_id"] == 6:
        return struct.unpack("<f", struct.pack("<I", node["data"]))[0]
    return None


def port_status(row, facts, port):
    """(status, note) of one audio statement. row: name, tick, args; facts: snd_facts + length; port: the state of the voice queue simulation for this script."""
    name = row["name"]
    if name == "sound_impulse_time":
        return "CONFIRMED", "convert_campaign.py token sound_time: the script's own timer from the snd!'s longest permutation (game_sound.c scripted_sound_time :585-603), not the playing stream"
    if name == "sound_impulse_start":
        notes, status = [], "CONFIRMED"
        if row["source"] is not None:
            status = "DEPARTURE"
            notes.append(f"source object {row['source']}: OpenCE hears it from its head node (spatialized); a campaign event carries no source, the port plays it centred (the baked scenes do since D1)")
        if row["streamed"]:
            if port.get("delay", 0) > 0:
                status = "DEPARTURE"
                notes.append(f"the voice queue holds it {port['delay']} ticks behind {port['behind']}: OpenCE starts every impulse at once (different definitions overlap)")
            if row.get("scale") is not None and row["scale"] < 0.999 and facts and abs(facts.get("zero_gain", 1.0) - facts.get("one_gain", 1.0)) < 1e-6:
                status = "DEPARTURE"
                notes.append(f"scale {row['scale']:.2f}: the zero and one gain modifiers are both {facts['one_gain']:g}, OpenCE plays it at full gain, the port at {row['scale']:.2f}")
            if not notes:
                notes.append("the voice queue (campaign_voice_poll) starts it at once: no line before it still plays; centred as a `none` source is")
        else:
            product = facts.get("gain", 1.0) * row.get("perm_gain", 1.0) if facts else 1.0
            if abs(product - 1.0) > 0.01:
                status = "DEPARTURE"
                notes.append(f"sfx_play(tag, scale x 255, centre): the clip's gain x{product:.2f} (permutation gain x the snd!'s gain modifier) is not applied on the sfx path (the sfx index has no gain)")
            else:
                notes.append("sfx_play centred at the scale; the clip's gain product is 1")
        return status, "; ".join(notes)
    if name == "sound_looping_start":
        return "CONFIRMED", ("CAMP_MUSIC -> dialogue_music_start: one of the four pooled streams, the lsnd's own track gain and the snd!'s gain modifier in the index entry; a "
                             "'not a loop' lsnd (flag 2) plays its loop sound once and ends by itself (dialogue.c LOOP_ONCE); it keeps playing after the cutscene as in OpenCE. "
                             "campaign_music names only the latest looping start (what a checkpoint or zone change restarts)")
    if name in ("sound_looping_stop", "sound_looping_set_alternate", "sound_impulse_stop"):
        return "CONFIRMED", "CAMP_MUSIC / CAMP_DIALOGUE event (dialogue.c stop_tag / set_alternate)"
    if name in ("cinematic_screen_effect_start", "cinematic_screen_effect_stop", "cinematic_screen_effect_set_filter", "cinematic_screen_effect_set_convolution"):
        return "DEPARTURE", "DEPARTURE F-X1-CONVOLUTION (Lead ruling 2026-11-04): needs a front-buffer read or render-to-texture (150-600 KB VRAM, 3+ ms), no cheap PVR form; not compiled (an in-level audio table: the effect is the convolution blur alone, F-X1-CONVOLUTION)"
    if name.startswith("player_effect"):
        return "HYPOTHESIS", "CAMP_SHAKE / CAMP_RUMBLE_* events (level.c rumble_scripted_*, shake_translation / shake_rotation): played, the effect ramp not compared with OpenCE player_effects.c here"
    if name == "sound_class_set_gain":
        return "MISSING", "the port has no per-class gain script call"
    return "HYPOTHESIS", "not audited here"


def simulate_queue(rows, durations):
    """The port's voice queue over the streamed lines of one script in tick order: each line starts when the one before it has ended (dialogue_busy false)."""
    end, last = 0, None
    for r in sorted((r for r in rows if r["name"] == "sound_impulse_start" and r["streamed"]), key=lambda r: r["tick"]):
        start = max(r["tick"], end)
        r["port"] = dict(delay=start - r["tick"], behind=last, start=start)
        end = start + durations.get(r["tag"], 0) + PORT_QUEUE_GAP
        last = r["short"]


def build(map_name):
    """-> dict(scripts=[dict(name, short, rows=[...], ticks)], ...) from the compiler of build_cinematics with a synthetic scene per in-level script."""
    from cinematic_anims import Catalog
    from inspect_campaign import load_scenario
    bc.MAP = map_name
    assets = ROOT / "assets_build" / map_name
    module = campaign_maps.load(map_name)
    scenes = list(campaign_maps.cinematic_scenes(module))
    synthetic = [(short, script, {"bsp": 0}) for short, script in IN_LEVEL.get(map_name, ())]
    inventory = json.loads((assets / "campaign/inventory.json").read_text(encoding="utf-8"))
    scripts = json.loads((assets / "campaign/scripts.json").read_text(encoding="utf-8"))
    audio_path = ROOT / "assets_build/audio/audio_manifest.json" if map_name == "a10" else assets / "audio/audio_manifest.json"
    audio = json.loads(audio_path.read_text(encoding="utf-8"))
    models = json.loads((assets / "models.json").read_text(encoding="utf-8"))
    scenario, _, _ = load_scenario(assets)
    recordings = [(r["length of animation"], r["version"], r["recorded animation event stream"].size, r["unit control data version"],
                   r["recorded animation event stream"].bytes(), r["name"]) for r in scenario["recorded animations"]]
    c = ct.Tracer(inventory, scripts, audio, bc.object_models(assets), Catalog(assets, map_name), recordings, None,
                  model_names={int(r["tag"]): r["name"] for r in models}, bounding_offsets=bc.object_bounding_offsets(assets), scenes=scenes + synthetic, map_name=map_name, baker=None)
    c.model_tags = {int(r["tag"]) for r in models}
    c.tag_paths = {t: v.path for t, v in bc.map_tags().items()}
    tags = ht.load_map(map_name).tags
    streamed = {e["tag"] for e in audio["entries"] if e["pak"] in ("dialog", "music", "cutscene")}
    perm_gain = defaultdict(list)
    for e in audio["entries"]:
        perm_gain[e["tag"]].append(float(e.get("gain", 1.0)))
    skipped = json.loads((assets / "campaign/runtime_audit.json").read_text(encoding="utf-8")).get("skipped", [])
    oce = ct.OpenCE()
    out = []
    for short, script in IN_LEVEL.get(map_name, ()):
        c.rows, c.thread = [], []
        try:
            c.compile_scene(short)
        except (ValueError, KeyError, IndexError, RecursionError) as error:   # a voice-only script has no source camera: the statements were traced all the same
            note = str(error)
        else:
            note = ""
        rows = []
        for r in c.rows:
            if r["name"] not in AUDIO_NAMES:
                continue
            args = call_args(c, r["datum"])
            row = dict(tick=r["tick"], thread=r["thread"], name=r["name"], text=r["text"], datum=r["datum"], oce=oce.where(r["name"]), streamed=False, source=None, scale=None, tag=None)
            if r["name"] in ("sound_impulse_start", "sound_looping_start", "sound_looping_stop", "sound_looping_set_alternate", "sound_impulse_time", "sound_impulse_stop") and args:
                tag = args[0]["data"] & 0xFFFF
                row["tag"] = tag
                row["path"] = au.tag_path(tags, tag)
                row["short"] = row["path"].split(chr(92))[-1]
                row["streamed"] = tag in streamed
                row["facts"] = au.snd_facts(tags, tag)
                row["perm_gain"] = min(perm_gain[tag]) if perm_gain.get(tag) else 1.0
                row["length"] = c.durations.get(tag)
            if r["name"] == "sound_impulse_start" and len(args) >= 3:
                if args[1]["data"] != bc.NONE:
                    names = inventory["object names"]
                    index = args[1]["data"] & 0xFFFF
                    row["source"] = names[index]["name"] if index < len(names) else index
                row["scale"] = const_float(args[2])
            rows.append(row)
        simulate_queue(rows, c.durations)
        for row in rows:
            row["status"], row["note"] = port_status(row, row.get("facts"), row.get("port", {}))
            if any(s["script"] == script and s["op"] == row["name"] for s in skipped):
                row["status"], row["note"] = "MISSING", "convert_campaign skips it: " + next(s["reason"] for s in skipped if s["script"] == script and s["op"] == row["name"])
        out.append(dict(short=short, script=script, ticks=c.tick, rows=rows, note=note))
    return dict(map=map_name, scripts=out)


def render(data):
    nl = chr(10)
    lines = [f"# {data['map']} in-level cutscenes: the sound and effect statements against OpenCE", "",
             f"Generated by `python tools/assets/campaign_cutscene_audio.py --map {data['map']}` (do not edit by hand). The cutscenes that stay in the level run in the campaign VM; their "
             "statements and ticks are the compiler's of `build_cinematics.py` over a synthetic scene of each script (the same sleeps, `camera_time` and `sound_impulse_time` the baked "
             "tables use), the port's side is `src/level.c` (campaign_voice_poll, CAMP_DIALOGUE / CAMP_MUSIC, sfx_play) and the sound tags. Only sound, effect and screen-effect statements "
             "are rows here; cameras, fades and animations are in [docs/archive/campaign/CUTSCENE_CENSUS.md](../CUTSCENE_CENSUS.md). The rules and the OpenCE citations are in [docs/archive/audio/AUDIO.md](../AUDIO.md) "
             "\"Cutscene audio\" and \"In-level cutscenes\". A baked scene of the map (`bridge`) has its own table: [a30_bridge.md](a30_bridge.md) and [../CUTSCENE_AUDIO.md](../CUTSCENE_AUDIO.md).", ""]
    total = Counter()
    for s in data["scripts"]:
        total.update(r["status"] for r in s["rows"])
    lines += ["## Summary", "", "| status | statements |", "| --- | ---: |"] + [f"| {k} | {v} |" for k, v in sorted(total.items())] + [""]
    for s in data["scripts"]:
        waits = s["ticks"] > 30 * 600   # the compiler timed out a wait that depends on the player (a recording's end, a seat test, sleep_until): its later ticks are its model of the wait
        lines += [f"## `{s['script']}` (" + ("ends on a wait for the player; the ticks after such a wait are the compiler's model of it" if waits else f"{s['ticks']} ticks, {ct.clock(s['ticks'])}") + ")", ""]
        if s["note"]:
            lines += [f"Compiler note: {s['note']} (the statements are traced all the same).", ""]
        lines += ["| tick | time | statement | OpenCE | sound class, gain modifier, distances | length | status | note |", "| ---: | ---: | --- | --- | --- | ---: | --- | --- |"]
        for r in s["rows"]:
            f = r.get("facts") or {}
            fact = f"{f['cls']}, x{f['gain']:g}, {f['dist']}" if f else ""
            text = r["text"].replace("|", "\\|")
            length = "" if r.get("length") is None else str(r["length"])
            lines.append(f"| {r['tick']} | {ct.clock(r['tick'])} | `{text}` | {r['oce']} | {fact} | {length} | {r['status']} | {r['note']} |")
        lines.append("")
    return nl.join(lines) + nl


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a30")
    ap.add_argument("--out", type=Path, default=ROOT / "docs" / "cutscenes")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)
    data = build(args.map)
    if args.json:
        print(json.dumps(data, indent=1, default=str))
        return
    path = args.out / f"{args.map}_in_level_audio.md"
    args.out.mkdir(parents=True, exist_ok=True)
    path.write_text(render(data), encoding="utf-8", newline="\n")
    print(f"{path}: " + ", ".join(f"{s['short']} {len(s['rows'])} statements" for s in data["scripts"]))


if __name__ == "__main__":
    main()
