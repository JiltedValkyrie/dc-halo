#!/usr/bin/env python3
"""CAMPAIGN audio step (F-GRUNT-BIRTHDAY, #23): convert_audio.py plus the Grunt Birthday Party fanfare in the sfx pak.

The skull fanfare is not a retail tag: the Halo 2 Grunt Birthday Party sound, 2.64 s, mono, 11025 Hz, AICA ADPCM, kept as tools/audio/data/grunt_birthday_party.json
(base64, sha256; the build decodes it, the recording itself is not needed). After convert_audio.main() this wrapper appends it to sfx.bin (32-byte aligned),
adds its manifest entry (no `cls` / `src_*` keys, so sfx_areas.rates_sizer keeps the size: 14553 B, 14560 aligned) and a tagindex.bin row named
sound\\sfx\\ui\\grunt_birthday_party (a new tag past the retail count, or past the rows custom_models / ff-terminal appended; the row is found by name on a re-run, never doubled).
sfx_areas.py PICKUP_SOUNDS pins that name at every campaign load, level.c pickup_sounds_find plays it. convert_audio.py stays untouched; build_map.py steps() and A10_STEPS use this file for the campaign maps.
  python tools/assets/fanfare_audio.py [convert_audio args]   [--fanfare-tagindex FILE]  (a dry run into --out: the tagindex to edit)"""
import argparse
import base64
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "audio"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_audio as ca  # noqa: E402
import custom_models as cm  # noqa: E402
from halotags import audio_dir  # noqa: E402

NAME = "sound\\sfx\\ui\\grunt_birthday_party"
DATA = ROOT / "tools" / "audio" / "data" / "grunt_birthday_party.json"
SOUND_CLASS = b"!dns"   # tagindex.bin class (reversed fourcc "snd!")


def load():
    try:
        d = json.loads(DATA.read_text(encoding="utf-8"))
        adpcm = base64.b64decode(d["adpcm_b64"], validate=True)
        keys = (d["sha256"], d["sound"], d["samples"], d["rate"], d["channels"], d["rms"], d["peak"])
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise SystemExit(f"{DATA.name}: missing or corrupt ({type(error).__name__}: {error}); it is the fanfare's ADPCM, tools/audio/data/")
    if hashlib.sha256(adpcm).hexdigest() != keys[0] or keys[1] != NAME:
        raise SystemExit(f"{DATA.name}: sha256 / name do not match its ADPCM")
    if keys[2] != 2 * len(adpcm) or keys[3] != 11025 or keys[4] != 1:
        raise SystemExit(f"{DATA.name}: samples {keys[2]} (need 2 x {len(adpcm)} B), rate {keys[3]} (need 11025), channels {keys[4]} (need 1) do not describe 4-bit mono ADPCM")
    return d, adpcm


def apply(out: Path, tagindex: Path) -> dict:
    """Append the fanfare to <out>/sfx.bin + audio_manifest.json and its row to `tagindex`; returns the manifest entry."""
    d, adpcm = load()
    manifest = json.loads((out / "audio_manifest.json").read_text(encoding="utf-8"))
    entries = [e for e in manifest["entries"] if e.get("sound") != NAME]
    sfx = bytearray((out / "sfx.bin").read_bytes())
    sfx.extend(b"\0" * (-len(sfx) % 32))
    offset = len(sfx)
    sfx.extend(adpcm)
    rows = cm.read_tagindex(tagindex.read_bytes())
    tag = next((i for i, r in enumerate(rows) if r[1] == NAME), None)
    if tag is None:
        tag = len(rows)
        rows.append((SOUND_CLASS, NAME, 1))
    entry = dict(sound=NAME, tag=tag, perm="grunt_birthday_party", gain=1.0, skip=0.0, pak="sfx", offset=offset, size=len(adpcm), rate=d["rate"],
                 channels=d["channels"], samples=d["samples"], rms=d["rms"], peak=d["peak"])
    entries.append(entry)
    manifest["entries"] = entries
    (out / "sfx.bin").write_bytes(bytes(sfx))
    (out / "audio_manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    tagindex.write_bytes(cm.write_tagindex(rows))
    return entry


def main():
    own = argparse.ArgumentParser(add_help=False)
    own.add_argument("--fanfare-tagindex")
    a, rest = own.parse_known_args()
    sys.argv = [sys.argv[0], *rest]
    peek = argparse.ArgumentParser(add_help=False)
    peek.add_argument("--map", default="a10")
    peek.add_argument("--out")
    p, _ = peek.parse_known_args(rest)
    ca.bake_limits.apply()
    ca.main()
    out = Path(p.out) if p.out else audio_dir(p.map)
    tagindex = Path(a.fanfare_tagindex) if a.fanfare_tagindex else ROOT / "assets_build" / p.map / "tagindex.bin"
    e = apply(out, tagindex)
    print(f"fanfare: tag {e['tag']} {e['size']} B at sfx.bin +{e['offset']} ({NAME})")


if __name__ == "__main__":
    main()
