#!/usr/bin/env python3
"""Join chronological Xbox music permutations into one AICA stream per sound.

Halo's long music tags use many ~1.3 s permutations with the same name. They
are consecutive chunks, not random alternatives. Re-encode their decoded
Xbox blocks as one stream so playback never restarts at each chunk boundary.
"""
import json
import os
import shutil
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

from convert_audio import config, convert_one
from halomap import HaloMap
from xiso import XIso

ROOT = Path(__file__).resolve().parents[2]


def stitch(audio=None):
    audio = Path(audio) if audio else ROOT / "assets_build" / "audio"
    manifest_path = audio / "audio_manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    groups = defaultdict(list)
    for entry in manifest["entries"]:
        if entry["pak"] in ("music", "cutscene"):
            groups[entry["tag"]].append(entry)
    candidates = {tag: rows for tag, rows in groups.items()
                  if len(rows) > 1 and len({r["perm"] for r in rows}) == 1}
    if not candidates:
        print("Music already stitched")
        return 0
    cfg = config()
    image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set")
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    encoder = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not encoder.exists():
        encoder = encoder.with_suffix("")
    map_data = HaloMap(XIso(image).read_file(f"maps/{manifest['map']}.map"))
    sounds = {s["index"]: s for s in map_data.sounds() if s["index"] in candidates}
    pak_data = {name: bytearray((audio / f"{name}.bin").read_bytes()) for name in ("music", "cutscene")}
    replacement = {}
    with tempfile.TemporaryDirectory(prefix="halo_stitch_") as tmp:
        for tag, rows in sorted(candidates.items()):
            sound = sounds.get(tag)
            if not sound:
                raise ValueError(f"music tag {tag} absent from Xbox map")
            perms = [p for p in sound["perms"] if p["size"] and p["compression"] in (0, 1)]
            if (len(perms) != len(rows) or len({p["name"] for p in perms}) != 1 or
                    len({p["compression"] for p in perms}) != 1 or
                    any(p["compression"] == 1 and p["size"] % (36 * sound["channels"]) for p in perms)):
                raise ValueError(f"music tag {tag} has incompatible chunks")
            raw = b"".join(map_data.data[p["file_offset"]:p["file_offset"] + p["size"]] for p in perms)
            _, encoded, rate, samples, rms, peak = convert_one(
                (f"music_{tag}", raw, perms[0]["compression"], sound["rate"], sound["channels"], 22050),
                ffmpeg, str(encoder), Path(tmp))
            pak = pak_data[rows[0]["pak"]]
            pak.extend(b"\0" * (-len(pak) % 32))
            entry = dict(rows[0], offset=len(pak), size=len(encoded), rate=rate,
                         channels=sound["channels"], samples=samples, rms=rms, peak=peak,
                         stitched=True)
            pak.extend(encoded)
            replacement[tag] = entry
            print(f"stitched {tag}: {len(rows)} chunks, {samples / rate:.1f}s", flush=True)
    manifest["entries"] = [e for e in manifest["entries"] if e["tag"] not in replacement]
    manifest["entries"].extend(replacement.values())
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


if __name__ == "__main__":
    stitch()
