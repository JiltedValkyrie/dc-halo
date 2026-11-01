#!/usr/bin/env python3
"""Join Xbox music permutation chunks into whole AICA streams, one per version.

Halo's long music tags hold many ~1.3 s chunks. The first "actual permutation
count" permutations are the real versions; every other chunk is reached through
"next permutation index" (-1 ends a chain). Each version is the chain from its
head permutation. Re-encode each chain as ONE stream so playback never restarts
at a chunk boundary, and the runtime picks among whole versions, not chunks.
"""
import json
import os
import shutil
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

from convert_audio import LEGACY_ENCODING, config, convert_one, pak_channels, pak_rate
import disc_profile  # convert_audio put tools/assets on sys.path
from halomap import HaloMap
from xiso import XIso

ROOT = Path(__file__).resolve().parents[2]


def chain(perms, head):
    """permutation indexes from head, following next links (loop-safe)"""
    out, seen, i = [], set(), head
    while 0 <= i < len(perms) and i not in seen:
        seen.add(i)
        out.append(i)
        i = perms[i]["next"]
    return out


def versions(sound):
    """[(version name, gain, [chunk perms])] for a sound, or [] when it needs no stitching"""
    if not sound["ranges"]:
        return []
    rng = sound["ranges"][0]
    perms = rng["perms"]
    if not any(p["next"] >= 0 for p in perms):
        # No links: only a run of same-named chunks is one continuous stream.
        usable = [p for p in perms if p["size"]]
        if len(usable) > 1 and len({p["name"] for p in usable}) == 1:
            return [(usable[0]["name"], usable[0]["gain"], usable)]
        return []
    heads = range(rng["actual"] or 1)
    return [(perms[h]["name"], perms[h]["gain"], [perms[i] for i in chain(perms, h)]) for h in heads]


def compact(pak_data, manifest):
    """drop bytes no manifest entry references, rewriting offsets"""
    for name, pak in pak_data.items():
        rows = sorted((e for e in manifest["entries"] if e["pak"] == name), key=lambda e: e["offset"])
        old, new = bytes(pak), bytearray()
        for e in rows:
            new.extend(b"\0" * (-len(new) % 32))
            data = old[e["offset"]:e["offset"] + e["size"]]
            e["offset"] = len(new)
            new.extend(data)
        pak_data[name] = new


def stitch(audio=None):
    audio = Path(audio) if audio else ROOT / "assets_build" / "audio"
    manifest_path = audio / "audio_manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    groups = defaultdict(list)
    for entry in manifest["entries"]:
        if entry["pak"] in ("music", "cutscene"):
            groups[entry["tag"]].append(entry)
    pending = {tag: rows for tag, rows in groups.items() if not any(r.get("stitched") for r in rows)}
    if not pending:
        print("Music already stitched")
        return 0
    encoding = manifest.get("encoding") or LEGACY_ENCODING   # what convert_audio encoded this pak set with (a manifest from before 2026-10-22: the old rates)
    cfg = config()
    image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set")
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    encoder = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not encoder.exists():
        encoder = encoder.with_suffix("")
    soxr = disc_profile.ffmpeg_has_soxr(ffmpeg)
    map_data = HaloMap(XIso(image).read_file(f"maps/{manifest['map']}.map"))
    sounds = {s["index"]: s for s in map_data.sounds() if s["index"] in pending}
    pak_data = {name: bytearray((audio / f"{name}.bin").read_bytes()) for name in ("music", "cutscene")}
    replacement = {}
    with tempfile.TemporaryDirectory(prefix="halo_stitch_") as tmp:
        for tag, rows in sorted(pending.items()):
            sound = sounds.get(tag)
            if not sound:
                continue
            made = []
            for number, (name, gain, chunks) in enumerate(versions(sound)):
                chunks = [p for p in chunks if p["size"] and p["compression"] in (0, 1)]
                if not chunks:
                    continue
                if (len({p["compression"] for p in chunks}) != 1 or
                        any(p["compression"] == 1 and p["size"] % (36 * sound["channels"]) for p in chunks)):
                    raise ValueError(f"music tag {tag} version {name} has incompatible chunks")
                raw = b"".join(map_data.data[p["file_offset"]:p["file_offset"] + p["size"]] for p in chunks)
                pak_name = rows[0]["pak"]
                out_channels = pak_channels(pak_name, sound["channels"], encoding)
                _, encoded, rate, samples, rms, peak = convert_one(
                    (f"music_{tag}_{number}", raw, chunks[0]["compression"], sound["rate"], sound["channels"], pak_rate(pak_name, encoding), out_channels),
                    ffmpeg, str(encoder), Path(tmp), soxr)
                pak = pak_data[pak_name]
                pak.extend(b"\0" * (-len(pak) % 32))
                made.append(dict(rows[0], perm=name, gain=round(gain, 4), skip=round(chunks[0]["skip_fraction"], 6),
                                 offset=len(pak), size=len(encoded), rate=rate,
                                 channels=out_channels, samples=samples, rms=rms, peak=peak, stitched=True))
                pak.extend(encoded)
                print(f"stitched {tag} {name}: {len(chunks)} chunks, {samples / rate:.1f}s", flush=True)
            if made:
                replacement[tag] = made
    manifest["entries"] = [e for e in manifest["entries"] if e["tag"] not in replacement]
    for made in replacement.values():
        manifest["entries"].extend(made)
    compact(pak_data, manifest)
    for name, data in pak_data.items():
        target = audio / f"{name}.bin"
        staged = target.with_suffix(".stitched.tmp")
        staged.write_bytes(data)
        os.replace(staged, target)
    staged = manifest_path.with_suffix(".stitched.tmp")
    staged.write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    os.replace(staged, manifest_path)
    print(f"Stitched {len(replacement)} music streams")
    return len(replacement)


def main(argv=None):
    """stitch_music.py [--map a30]: a10 keeps assets_build/audio, every other map its own folder (tools/assets/halotags.py audio_dir)."""
    import argparse
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--map", default="a10")
    a = ap.parse_args(argv)
    stitch(None if a.map == "a10" else ROOT / "assets_build" / a.map / "audio")


if __name__ == "__main__":
    main()
