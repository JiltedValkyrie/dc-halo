#!/usr/bin/env python3
"""Build bounded campaign ADPCM index; audio bytes remain in existing paks.

DCDL v1: 24-byte header (magic, version, entries, loops, entry_size, loop_size).
Entry: <IIIIHBBHH (24 bytes): tag, offset, bytes, samples/channel, rate,
channels, pak (music=0/dialog=1/cutscene=2), gain/256, reserved.
Loop: <IIIIHHI (24 bytes): tag, start, loop, stop, gain/256, reserved, flags.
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
ENTRY = struct.Struct("<IIIIHBBHH")
LOOP = struct.Struct("<IIIIHHI")


def gain(value):
    value = float(value)
    if not math.isfinite(value):
        raise ValueError("nonfinite sound gain")
    return round(min(1, max(0, value)) * 256)


def build_index(manifest, pak_sizes):
    rows = []
    for entry in manifest["entries"]:
        if entry["pak"] not in PAKS:
            continue
        tag, offset, size, samples, rate, channels = (
            entry[key] for key in ("tag", "offset", "size", "samples", "rate", "channels"))
        if not (0 <= tag < 65536 and 0 <= offset <= 0x7FFFFFFF and offset % 32 == 0 and
                0 < size <= pak_sizes[entry["pak"]] - offset and channels in (1, 2) and
                4000 <= rate <= 48000 and 0 < samples <= rate * 3600 and samples * channels == size * 2):
            raise ValueError(f"invalid sound range/format for tag {tag}")
        rows.append((tag, offset, size, samples, rate, channels, PAKS.index(entry["pak"]), gain(entry.get("gain", 1)), 0))
    rows.sort(key=lambda row: (row[0], row[1]))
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
        loops.append((sound["tag"], *refs, gain(track.get("gain", 1)), 0, len(sound["tracks"])))
    loops.sort()
    if not rows or len(rows) > 8192 or len(loops) > 256 or len({x[0] for x in loops}) != len(loops):
        raise ValueError("index exceeds bounded runtime counts or duplicates loop tags")
    return (struct.pack("<4s5I", b"DCDL", 1, len(rows), len(loops), ENTRY.size, LOOP.size) +
            b"".join(ENTRY.pack(*row) for row in rows) + b"".join(LOOP.pack(*row) for row in loops))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audio", type=Path, default=ROOT / "assets_build" / "audio")
    args = parser.parse_args(argv)
    manifest = json.loads((args.audio / "audio_manifest.json").read_text(encoding="utf-8"))
    blob = build_index(manifest, {name: (args.audio / f"{name}.bin").stat().st_size for name in PAKS})
    target = args.audio / "dialogue_index.bin"
    staged = target.with_suffix(".tmp")
    staged.write_bytes(blob)
    staged.replace(target)
    _, _, entries, loops, _, _ = struct.unpack_from("<4s5I", blob)
    print(f"Campaign audio index: {entries} clips, {loops} music loops, {len(blob)} bytes -> {target}")


if __name__ == "__main__":
    main()
