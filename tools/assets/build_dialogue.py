#!/usr/bin/env python3
"""Build bounded campaign ADPCM index; audio bytes remain in existing paks.

DCDL v4: 24-byte header (magic, version, entries, loops, entry_size, loop_size); after the loops, one {alt_loop, alt_stop} u32 pair per
loop (NONE when the looping sound has no alternate), then source mouth-aperture curves.
Entry: <IIIIHBBHHII (32 bytes): tag, offset, bytes, samples/channel, rate,
channels, pak (bits 0-3: music=0/dialog=1/cutscene=2; bits 4-6: the snd!'s sound class priority; bit 7 = the snd! is of a scripted dialogue class), gain/256, skip/65535,
mouth-offset, mouth-bytes. Mouth offsets are relative to the curve tail.
Bit 7 of pak (src/dialogue.c PAK_DIALOGUE): the snd!'s sound class is scripted_dialog_to_player, _to_other or _force_unspatialized (44, 46, 47). OpenCE
sound/sound_manager.c refresh_sounds :3355-3366 ducks every OTHER class to 0.7 while one of those plays (:3429-3443), so the runtime needs to know which
streamed sounds are dialogue: the cutscene's foley and explosion impulses (x20_unique, bigboom) also play through the voice stream but are not.
Bits 4-6 of pak (src/dialogue.c PAK_PRIO_SHIFT): the snd!'s sound class priority from OpenCE sound/sound_classes.c (scripted dialog player / force unspatialized 6,
other 5, scripted effect 3, music 2, ambient 1 ...). sound_manager.c sound_preempts_sound :2139-2165 ranks by it when all four streams are busy.
gain = the permutation gain x the snd!'s gain modifier ("random gain modifier" in the tag, `gain_modifier` of the OpenCE struct): sound/sound_manager.c
update_channel_for_impulse_sound :2359 / :2383 and update_channel_for_looping_sound play `permutation gain x gain modifier x the scale and class gain`; the
runtime (src/dialogue.c) multiplies the entry gain by the loop track's gain. Dialogue snd!s carry 0.85, the cutscene foley loops 0.5, music 1.0.
Loop: <IIIIHHI (24 bytes): tag, start, loop, stop, gain/256, once, flags.
once = 1: the lsnd has the "not a loop" flag (OpenCE _looping_sound_fake_impulse_sound_bit, sound_manager.c:3037): after its start sound the
loop sound plays ONCE and the track ends (a10_cryoexit_foley, the cstrng stinger, the cutscene foley and music).
0xffffffff means absent sound. Only first lsnd track plays; flags=track count.
Reject broken references in selected music loops instead of writing fake success.
"""
import argparse
import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PAKS = ("music", "dialog", "cutscene")
NONE = 0xFFFFFFFF
ENTRY = struct.Struct("<IIIIHBBHHII")
LOOP = struct.Struct("<IIIIHHI")


def gain(value):
    value = float(value)
    if not math.isfinite(value):
        raise ValueError("nonfinite sound gain")
    return round(min(1, max(0, value)) * 256)


def skip(value):
    value = float(value)
    if not math.isfinite(value) or not 0 <= value <= 1:
        raise ValueError("invalid source permutation skip fraction")
    return round(value * 65535)


def source_gain_modifiers(manifest):
    """{snd! tag: gain modifier} of the streamed sounds of the manifest, from the retail snd! tags (sound_definitions.h gain_modifier, 0..1 on every map)."""
    import halotags as ht
    source = ht.load_map(manifest["map"])
    out = {}
    for entry in manifest["entries"]:
        tag = entry["tag"]
        if entry["pak"] not in PAKS or tag in out:
            continue
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            raise ValueError(f"sound {tag} does not bind to source snd! tag")
        value = source.tags[tag].node["random gain modifier"]
        value = float(value[0] if isinstance(value, (tuple, list)) else value)
        if not 0.0 <= value <= 1.0:
            raise ValueError(f"sound {tag}: gain modifier {value} outside 0..1 (the index stores gain/256, at most 1)")
        out[tag] = value
    return out


def lsnd_fades(manifest, sound, track):
    """(fade in, fade out) seconds of the looping sound's first track: the manifest's (convert_audio.py writes them since 2026-10-30), else the source lsnd tag's
    `fade in duration` / `fade out duration` (sound/sound_manager.c ~2700-2790)."""
    if "fade_in" in track or "fade_out" in track:
        return float(track.get("fade_in", 0.0)), float(track.get("fade_out", 0.0))
    try:
        import halotags as ht
        source = lsnd_fades.cache.get(manifest["map"]) or lsnd_fades.cache.setdefault(manifest["map"], ht.load_map(manifest["map"]))
    except (ImportError, KeyError):   # a test fixture or a manifest without its source map: no fades; a map that fails to load raises
        return 0.0, 0.0
    tag = sound["tag"]
    if tag >= len(source.tags) or source.tags[tag].cls != "lsnd":
        return 0.0, 0.0
    tracks = source.tags[tag].node["tracks"]
    first = tracks[0] if len(tracks) else None
    return (float(first["fade in duration"]), float(first["fade out duration"])) if first is not None else (0.0, 0.0)


lsnd_fades.cache = {}


def fade_bits(fade_in, fade_out):
    """loop_t.reserved bits 4-9 the fade out and 10-15 the fade in, in half seconds (src/dialogue.c LOOP_FADE_MASK); at most 31.5 s each."""
    return (min(63, max(0, int(round(fade_out * 2.0)))) << 4) | (min(63, max(0, int(round(fade_in * 2.0)))) << 10)


DIALOGUE_CLASSES = ("scripted dialog player", "scripted dialog other", "scripted dialog force unspatialized")   # sound_classes.h 44, 46, 47
PAK_DIALOGUE = 0x80
PAK_PRIO_SHIFT = 4
# sound/sound_classes.c sound_classes[] priority (vehicle_audio.SOUND_CLASS_PRIORITY holds the classes of the vehicle and machine sounds), by the snd! `sound class` name
CLASS_PRIORITY = {"projectile impact": 4, "projectile detonation": 5, "weapon fire": 4, "weapon ready": 4, "weapon reload": 4, "weapon empty": 4, "weapon charge": 4,
                  "weapon overheat": 4, "weapon idle": 4, "object impacts": 3, "particle impacts": 3, "slow particle impacts": 3, "unit footsteps": 3, "unit dialog": 3,
                  "vehicle collision": 3, "vehicle engine": 3, "device door": 2, "device force field": 2, "device machinery": 1, "device nature": 1,
                  "device computers": 1, "music": 2, "ambient nature": 1, "ambient machinery": 1, "ambient computers": 1, "first person damage": 4,
                  "scripted dialog player": 6, "scripted effect": 3, "scripted dialog other": 5, "scripted dialog force unspatialized": 6, "game event": 5}


def source_dialogue_classes(manifest):
    """{snd! tag} of the streamed sounds of the manifest whose sound class is a scripted dialogue class, from the retail snd! tags."""
    import halotags as ht
    source = ht.load_map(manifest["map"])
    out = set()
    for entry in manifest["entries"]:
        tag = entry["tag"]
        if entry["pak"] not in PAKS or tag in out:
            continue
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            raise ValueError(f"sound {tag} does not bind to source snd! tag")
        if str(source.tags[tag].node["sound class"]).replace("_", " ") in DIALOGUE_CLASSES:
            out.add(tag)
    return out


def source_sound_priorities(manifest):
    """{snd! tag: the sound class priority (pak bits 4-6)} of the streamed sounds of the manifest, from the retail snd! tags."""
    import halotags as ht
    source = ht.load_map(manifest["map"])
    out = {}
    for entry in manifest["entries"]:
        tag = entry["tag"]
        if entry["pak"] not in PAKS or tag in out:
            continue
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            raise ValueError(f"sound {tag} does not bind to source snd! tag")
        name = str(source.tags[tag].node["sound class"]).replace("_", " ")
        if name not in CLASS_PRIORITY:
            raise ValueError(f"sound {tag}: sound class {name!r} has no priority in CLASS_PRIORITY (sound/sound_classes.c)")
        out[tag] = CLASS_PRIORITY[name]
    return out


def fill_source_skips(manifest):
    """Upgrade an older audio manifest using the original snd! tag fields."""
    missing = [entry for entry in manifest["entries"] if entry["pak"] in PAKS and "skip" not in entry]
    if not missing:
        return
    import halotags as ht
    source = ht.load_map(manifest["map"])
    by_tag = {}
    for entry in missing:
        tag = entry["tag"]
        if tag not in by_tag:
            if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
                raise ValueError(f"sound {tag} does not bind to source snd! tag")
            definition = source.tags[tag]
            choices = {}
            for pitch_range in definition.node["pitch ranges"]:
                for permutation in pitch_range["permutations"][:pitch_range["actual permutation count"]]:
                    name = permutation["name"]
                    fraction = permutation["skip fraction"]
                    if name in choices and choices[name] != fraction:
                        raise ValueError(f"ambiguous source permutation {tag}/{name}")
                    choices[name] = fraction
            by_tag[tag] = definition.path, choices
        path, choices = by_tag[tag]
        if entry["sound"] != path or entry["perm"] not in choices:
            raise ValueError(f"converted permutation does not match source {tag}/{entry['perm']}")
        entry["skip"] = choices[entry["perm"]]


def source_mouth_curves(manifest):
    """Retail snd! mouth bytes keyed by converted (tag, permutation name)."""
    import halotags as ht
    source = ht.load_map(manifest["map"])
    wanted = {(entry["tag"], entry["perm"]) for entry in manifest["entries"] if entry["pak"] in PAKS}
    curves = {}
    for tag, name in wanted:
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            raise ValueError(f"sound {tag} does not bind to source snd! tag")
        found = []
        for pitch_range in source.tags[tag].node["pitch ranges"]:
            for permutation in pitch_range["permutations"]:
                if permutation["name"] == name:
                    data = permutation["mouth data"].bytes()
                    if len(data) > 8192:
                        raise ValueError(f"sound {tag}/{name} mouth data exceeds OpenCE bound")
                    found.append(data)
        if not found:
            raise ValueError(f"sound {tag}/{name} source permutation missing")
        if any(data != found[0] for data in found[1:]):
            raise ValueError(f"ambiguous mouth data for source permutation {tag}/{name}")
        curves[tag, name] = found[0]
    return curves


def build_index(manifest, pak_sizes, mouths=None, modifiers=None, dialogue=None, priorities=None):
    """mouths: {(tag, permutation name): the OpenCE 30 Hz mouth bytes}; None reads them from the source map (source_mouth_curves).
    A permutation without a curve gets an empty one (no mouth movement).
    modifiers: {tag: the snd!'s gain modifier} multiplied into the entry gain; None reads them from the source map (source_gain_modifiers) unless the
    caller gave its own mouths (a test fixture without a source map): then every modifier is 1.
    dialogue: {snd! tags of a scripted dialogue class} (pak bit 7); None reads them from the source map, or from the entries' `dialogue_class` flag of a fixture.
    priorities: {snd! tag: sound class priority 0..7} (pak bits 4-6); None reads them from the source map, or from the entries' `priority` of a fixture (0 when absent)."""
    if mouths is None:
        mouths = source_mouth_curves(manifest)
        if modifiers is None:
            modifiers = source_gain_modifiers(manifest)
        if dialogue is None:
            dialogue = source_dialogue_classes(manifest)
        if priorities is None:
            priorities = source_sound_priorities(manifest)
    modifiers = modifiers or {}
    if priorities is None:
        priorities = {entry["tag"]: entry["priority"] for entry in manifest["entries"] if entry.get("priority")}
    if dialogue is None:
        dialogue = {entry["tag"] for entry in manifest["entries"] if entry.get("dialogue_class")}
    rows = []
    mouth_blob = bytearray()
    for entry in manifest["entries"]:
        if entry["pak"] not in PAKS:
            continue
        tag, offset, size, samples, rate, channels = (
            entry[key] for key in ("tag", "offset", "size", "samples", "rate", "channels"))
        if not (0 <= tag < 65536 and 0 <= offset <= 0x7FFFFFFF and offset % 32 == 0 and
                0 < size <= pak_sizes[entry["pak"]] - offset and channels in (1, 2) and
                4000 <= rate <= 48000 and 0 < samples <= rate * 3600 and samples * channels == size * 2):
            raise ValueError(f"invalid sound range/format for tag {tag}")
        mouth = bytes(mouths.get((tag, entry.get("perm")), b""))
        if len(mouth) > 8192:   # src/dialogue.c entry bound (OpenCE's mouth data is a short 30 Hz byte array)
            raise ValueError(f"sound {tag} mouth data exceeds the runtime bound")
        mouth_offset = len(mouth_blob)
        mouth_blob += mouth
        rows.append((tag, offset, size, samples, rate, channels, PAKS.index(entry["pak"]) | (priorities.get(tag, 0) << PAK_PRIO_SHIFT) | (PAK_DIALOGUE if tag in dialogue else 0),
                     gain(float(entry.get("gain", 1)) * modifiers.get(tag, 1.0)), skip(entry.get("skip", 0)), mouth_offset, len(mouth)))
    rows.sort(key=lambda row: (row[0], row[1]))
    for i, row in enumerate(rows):
        if i >= 32 and row[0] == rows[i - 32][0]:
            raise ValueError(f"sound {row[0]} exceeds OpenCE's 32 random permutations")
    tags = {row[0] for row in rows}
    loops = []
    for sound in manifest["loops"]:
        if not sound["tracks"]:
            continue
        track = sound["tracks"][0]
        refs = tuple(NONE if track.get(key) is None else track[key] for key in ("start", "loop", "stop"))
        # lsnd tags also live under levels/a10/music and sinomatixx_foley.
        # Select by referenced streamed sounds, not the looping tag's directory.
        if not any(ref in tags for ref in refs):
            continue
        if refs[1] == NONE or any(ref != NONE and ref not in tags for ref in refs):
            raise ValueError(f"music loop {sound['tag']} references missing streamed sound")
        fade_in, fade_out = lsnd_fades(manifest, sound, track)
        loops.append((sound["tag"], *refs, gain(track.get("gain", 1)),
                      (1 if int(sound.get("flags", 0)) & 2 else 0) | (8 if int(sound.get("flags", 0)) & 4 else 0) | fade_bits(fade_in, fade_out), len(sound["tracks"])))
    loops.sort()
    alternates = {}   # lsnd tag -> (alt_loop, alt_stop): sound_looping_set_alternate (sound/game_sound.c:688, sound_manager.c:2711)
    for sound in manifest["loops"]:
        track = sound["tracks"][0] if sound["tracks"] else {}
        alt = tuple(NONE if track.get(key) is None else track[key] for key in ("alt_loop", "alt_stop"))
        if any(a != NONE for a in alt):
            if any(a != NONE and a not in tags for a in alt):
                raise ValueError(f"music loop {sound['tag']} references a missing alternate stream")
            alternates[sound["tag"]] = alt
    alt_rows = [alternates.get(loop[0], (NONE, NONE)) for loop in loops]
    if not rows or len(rows) > 8192 or len(loops) > 256 or len({x[0] for x in loops}) != len(loops):
        raise ValueError("index exceeds bounded runtime counts or duplicates loop tags")
    return (struct.pack("<4s5I", b"DCDL", 4, len(rows), len(loops), ENTRY.size, LOOP.size) +
            b"".join(ENTRY.pack(*row) for row in rows) + b"".join(LOOP.pack(*row) for row in loops) +
            b"".join(struct.pack("<II", *alt) for alt in alt_rows) + mouth_blob)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audio", type=Path, default=ROOT / "assets_build" / "audio")
    args = parser.parse_args(argv)
    manifest = json.loads((args.audio / "audio_manifest.json").read_text(encoding="utf-8"))
    fill_source_skips(manifest)
    blob = build_index(manifest, {name: (args.audio / f"{name}.bin").stat().st_size for name in PAKS})
    target = args.audio / "dialogue_index.bin"
    staged = target.with_suffix(".tmp")
    staged.write_bytes(blob)
    staged.replace(target)
    _, _, entries, loops, _, _ = struct.unpack_from("<4s5I", blob)
    print(f"Campaign audio index: {entries} clips, {loops} music loops, {len(blob)} bytes -> {target}")


if __name__ == "__main__":
    main()
