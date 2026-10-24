#!/usr/bin/env python3
"""Refuse to build a disc image from forbidden or stale inputs (docs/BUILD.md "Strict build requirements").

Run by `make disc` before the ELF is scrubbed and the image is written, so every route to an image passes it
(tools/build-game.ps1, tools/build-game.sh, bare make).  Standard library only: it runs under the MSYS2 python too.

Checks, each a hard failure:
  1. Cortana is the Halo 2 model, never Halo CE's.  In a10, b40, c40 and d40 the Cortana model row of assets_build/<map>/models.json
     carries `preferred` = import/prefer/characters/cortana/cortana.dcactor (tools/assets/apply_preferred_models.py wrote it),
     and the staged copy of that map's models.pak on the disc is byte for byte the built one.
  2. The staged disc holds every built map's models.pak (a stale restage would ship the old model).

usage: verify_build_inputs.py <disc assets dir> [assets_build dir]
"""
import hashlib
import json
import sys
from pathlib import Path

CORTANA_MODELS = {   # map -> the retail model path the H2 package is built onto (apply_preferred_models.py PREFER_ALSO)
    "a10": "characters\\cortana\\cortana",
    "b40": "characters\\cortana\\halo_enhanced\\halo_enhanced",
    "c40": "characters\\cortana\\halo_enhanced\\halo_enhanced",
    "d40": "characters\\cortana\\cortana",
}
PACKAGE = "import\\prefer\\characters\\cortana\\cortana.dcactor"
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def sha1(path: Path) -> str:
    return hashlib.sha1(path.read_bytes()).hexdigest()


def main(argv) -> int:
    if len(argv) < 2:
        print(__doc__)
        return 2
    disc = Path(argv[1])
    built = Path(argv[2]) if len(argv) > 2 else Path(__file__).resolve().parents[1] / "assets_build"
    bad = []
    for map_name, model in CORTANA_MODELS.items():
        models_json = built / map_name / "models.json"
        if not models_json.is_file():
            continue   # a map that is not built is not on the image either; check 2 catches a staged one
        rows = [r for r in json.loads(models_json.read_text(encoding="utf-8")) if r.get("name") == model]
        if not rows:
            bad.append(f"{map_name}: no {model} row in models.json")
        elif any(r.get("preferred") != PACKAGE for r in rows):
            bad.append(f"{map_name}: {model} is the HALO CE Cortana (no H2 package applied). Run: python tools/assets/apply_preferred_models.py --map {map_name}")
    for map_name in MAPS:
        src, dst = built / map_name / "models.pak", disc / map_name / "models.pak"
        if not src.is_file():
            continue
        if not dst.is_file():
            bad.append(f"{map_name}: models.pak is built but not staged in {disc}")
        elif sha1(src) != sha1(dst):
            bad.append(f"{map_name}: staged models.pak differs from assets_build (stale stage). Run: python tools/assets/build_a10.py --stage-only")
    if bad:
        print("verify_build_inputs: REFUSING TO BUILD")
        for line in bad:
            print("  - " + line)
        return 1
    print("verify_build_inputs: ok (Halo 2 Cortana in a10 b40 c40 d40, staged models.pak current)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
