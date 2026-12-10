#!/usr/bin/env python3
"""Census of the sound categories of the campaign maps (docs/DIALOGUE_CENSUS.md): what the retail maps carry, what the Dreamcast pak would hold, and which map has a
dialogue stream.

  python tools/assets/dialogue_census.py [--maps a10,a30,...,d40] [--out docs/DIALOGUE_CENSUS.md] [--json]

Reads only the maintainer's disc image (HALO_XISO, config/config.local): no build output, nothing converted. Per map and per pak (tools/audio/convert_audio.py category:
dialog = sound\\dialog\\ scripted lines, music, cutscene = sound\\sinomatixx, aivox = sound class 19 unit vocalizations (PC only: tools/assets/aivox.py picks the clips the
engine can use), sfx): snd! tags, permutations, the length of every permutation, the length OpenCE waits for (longest permutation per tag), and the bytes the pak would
hold at the converter's rates (every permutation, AICA ADPCM 4 bit per sample and channel; a stereo clip keeps both channels in the pak, the runtime plays the left nibbles).
Scripted dialogue classes (sound_classes.c 44 scripted_dialog_player, 46 _other, 47 _force_unspatialized) are counted apart: they duck the other classes
(dialogue.c PAK_DIALOGUE). The estimate is calibrated against the paks a30 was built with (tests/test_dialogue_census.py when a built a30 exists).
"""
import argparse
import json
import math
import os
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import convert_audio as ca  # noqa: E402

MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
DISC = {"a10": 1, "a30": 1, "a50": 1, "b30": 1, "b40": 1, "c10": 2, "c20": 2, "c40": 2, "d20": 2, "d40": 2}
DIALOGUE_STREAM_MAPS = MAPS   # src/map.c map_has_dialogue: the maps with audio/dialogue_index.bin and the dialog, music and cutscene streams
SCRIPTED_CLASSES = {44: "scripted dialog player", 46: "scripted dialog other", 47: "scripted dialog force unspatialized"}
PAKS = ("dialog", "cutscene", "music", "aivox", "sfx")
# tools/audio/convert_audio.py DEFAULT_ENCODING (dialog 22050 Hz, cutscene 44100 Hz mono, music 22050 Hz, sfx and aivox 11025 Hz) and LEGACY_ENCODING (what a30 was built with until 2026-10-22:
# dialog 11025 Hz, cutscene 22050 Hz stereo): census() takes either.


def source_samples(perm, channels, compression):
    """Samples per channel of one permutation: Xbox IMA ADPCM (compression 1) packs 64 samples per 36 byte block per channel, compression 0 is 16 bit PCM."""
    if compression == 1:
        return perm["size"] // (36 * channels) * 64
    return perm["size"] // (2 * channels)


def census(sounds, encoding=None):
    """sounds: the dicts HaloMap.sounds() yields; encoding: convert_audio's rates and channels (default: DEFAULT_ENCODING). -> {pak: dict(sounds, perms, ms, longest_ms, bytes, stereo)}
    and {class: count} of the scripted dialogue classes of the dialog pak."""
    encoding = encoding or ca.DEFAULT_ENCODING
    out = {p: dict(sounds=0, perms=0, ms=0, longest_ms=0, bytes=0, stereo=0) for p in PAKS}
    classes = defaultdict(int)
    for s in sounds:
        pak = ca.category(s["name"], s["sound_class"])
        row = out[pak]
        used = [p for p in s["perms"] if p["size"] and s["compression"] in (0, 1)]
        if not used:
            continue
        row["sounds"] += 1
        row["longest_ms"] += s["longest_permutation_ms"]
        row["stereo"] += s["channels"] == 2
        out_rate = min(s["rate"], ca.pak_rate(pak, encoding))
        out_channels = ca.pak_channels(pak, s["channels"], encoding)
        for p in used:
            n = source_samples(p, s["channels"], s["compression"])
            row["perms"] += 1
            row["ms"] += n * 1000 // s["rate"]
            row["bytes"] += math.ceil(n * out_rate / s["rate"]) * out_channels // 2
        if pak == "dialog" and s["sound_class"] in SCRIPTED_CLASSES:
            classes[SCRIPTED_CLASSES[s["sound_class"]]] += 1
    return out, dict(classes)


def folders(sounds):
    """{folder: tags} of the dialog pak by its second path component (sound\\dialog\\<folder>\\...), to see which mission or character a line belongs to."""
    out = defaultdict(int)
    for s in sounds:
        if ca.category(s["name"], s["sound_class"]) == "dialog":
            parts = s["name"].lower().split("\\")
            out[parts[2] if len(parts) > 3 else "(root)"] += 1
    return dict(out)


def read_map(name):
    from xiso import XIso
    from halomap import HaloMap
    cfg = ca.config()
    image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set (config/config.local)")
    return HaloMap(XIso(image).read_file(f"maps/{name}.map"))


def build(names, encoding=None):
    """encoding: the rates and channels for 'paks' (default DEFAULT_ENCODING, what the census page shows); a map's audio_manifest.json 'encoding' (disc profile cuts applied) to check a bake."""
    data = []
    for name in names:
        sounds = list(read_map(name).sounds())
        paks, classes = census(sounds, encoding)
        data.append(dict(map=name, disc=DISC.get(name), stream=name in DIALOGUE_STREAM_MAPS, tags=len(sounds), paks=paks, was=census(sounds, ca.LEGACY_ENCODING)[0],
                         scripted=classes, folders=folders(sounds)))
    return data


def mb(n):
    return f"{n / 1048576:.1f}"


def clock(ms):
    s = ms / 1000
    return f"{int(s // 60)}:{s % 60:04.1f}"


def render(data):
    nl = chr(10)
    lines = ["# Dialogue and sound census of the campaign maps", "",
             "Generated by `python tools/assets/dialogue_census.py` (do not edit by hand) from the retail maps on the user's disc image: no build output is read. Per map and per pak "
             "(`tools/audio/convert_audio.py category()`): the snd! tags, their permutations, the total length of every permutation, the length OpenCE waits for per tag (the "
             "longest permutation, `scripted_sound_time`), and the megabytes the pak would hold at the converter's rates since 2026-10-22 (dialog 22050 Hz, the retail rate; cutscene 44100 Hz mono, "
             "the retail rate with a L+R downmix; music 22050 Hz; unit vocals and sfx 11025 Hz; every permutation, AICA ADPCM 4 bit) and, as 'was', what dialog and cutscene took before "
             "(dialog 11025 Hz, cutscene 22050 Hz stereo: the runtime plays only the left nibbles of a stereo stream). `dialog` = `sound\\dialog\\` scripted "
             "lines, `cutscene` = `sound\\sinomatixx`, `aivox` = sound class 19 unit vocalizations (PC only: `aivox.py` picks the few clips the engine can use). The scripted "
             "dialogue classes (44, 46, 47) duck the other classes (dialogue.c). A map has a dialogue stream when `src/map.c map_has_dialogue` lists it.", "",
             "## Per map", "",
             "| map | disc | dialogue stream | snd! tags | dialog tags (scripted classes) | dialog perms | dialog min:s | dialog MB (was) | cutscene tags / MB (was) | music tags / MB | aivox tags / MB | sfx tags / MB |",
             "| --- | ---: | --- | ---: | --- | ---: | ---: | --- | --- | --- | --- | --- |"]
    for d in data:
        p = d["paks"]
        sc = ", ".join(f"{n} {c}" for c, n in sorted(d["scripted"].items())) or "none"
        lines.append(f"| {d['map']} | {d['disc']} | {'yes' if d['stream'] else 'NO'} | {d['tags']} | {p['dialog']['sounds']} ({sc}) | {p['dialog']['perms']} | {clock(p['dialog']['ms'])} | {mb(p['dialog']['bytes'])} ({mb(d['was']['dialog']['bytes'])}) | "
                     f"{p['cutscene']['sounds']} / {mb(p['cutscene']['bytes'])} ({mb(d['was']['cutscene']['bytes'])}) | {p['music']['sounds']} / {mb(p['music']['bytes'])} | {p['aivox']['sounds']} / {mb(p['aivox']['bytes'])} | {p['sfx']['sounds']} / {mb(p['sfx']['bytes'])} |")
    lines += ["", "## What the disc would carry per disc", "", "Dialogue streams (dialog + cutscene + music paks) and sound effects, megabytes at the rates above (unit vocalizations are not staged).", "",
              "| disc | maps | dialog + cutscene + music MB (was) | sfx MB (all permutations, before the engine's 3 permutation cap) |", "| ---: | --- | --- | ---: |"]
    for disc in (1, 2):
        rows = [d for d in data if d["disc"] == disc]
        if rows:
            streams = sum(d["paks"][k]["bytes"] for d in rows for k in ("dialog", "cutscene", "music"))
            was = sum(d["was"][k]["bytes"] for d in rows for k in ("dialog", "cutscene", "music"))
            sfx = sum(d["paks"]["sfx"]["bytes"] for d in rows)
            lines.append(f"| {disc} | {', '.join(d['map'] for d in rows)} | {mb(streams)} ({mb(was)}) | {mb(sfx)} |")
    lines += ["", "## What a disc-2 map needs before its dialogue plays", "",
              "The gates in the code (each is a one-line list or a build step, none is data work by itself):", "",
              "1. `tools/assets/build_map.py` `DIALOGUE_MAPS`: converts every audio category, stitches the music chains, builds `audio/dialogue_index.bin` (`build_dialogue.py`) and stages `dialogue_index`, `music`, `dialog`, `cutscene` bins.",
              "2. `src/map.c` `map_has_dialogue`: the map ids that load the index and run `dialogue_init` (a10 and ids 1 to 4 today; disc 2 is ids 5 to 9).",
              "3. `tools/assets/sfx_areas.py` and `tools/assets/ambient_bank.py` `CAMPAIGN_MAPS`: the map reserves the 64 KB of the four dialogue streams in its AICA budget (`DIALOGUE_STREAMS`).",
              "4. `tools/assets/aivox.py` `NO_VOCALS_YET`: the units' vocalizations (aivox pak, PC only; the engine uses the few clips `aivox.py` exports into an sfx play block) are listed as silent for c10, c20, c40, d20 and d40 until their AICA budget is measured.",
              "5. The scripts' `sound_impulse_start` / `ai_conversation` lines and the `lsnd` music must be present in the campaign events (`convert_campaign.py`); a map module with `SILENT_CONVERSATIONS` times conversations from the tags without a voice.", ""]
    lines += ["", "## Dialog folders (`sound\\dialog\\<folder>`, tags)", ""]
    for d in data:
        lines.append(f"* {d['map']}: " + (", ".join(f"{k} {v}" for k, v in sorted(d["folders"].items(), key=lambda kv: -kv[1])) or "none"))
    return nl.join(lines) + nl


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--maps", default=",".join(MAPS))
    ap.add_argument("--out", type=Path, help="write the markdown here (default: print)")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)
    data = build([m for m in args.maps.split(",") if m])
    text = json.dumps(data, indent=1) if args.json else render(data)
    if args.out:
        args.out.write_text(text, encoding="utf-8", newline="\n")
    else:
        print(text)


if __name__ == "__main__":
    main()
