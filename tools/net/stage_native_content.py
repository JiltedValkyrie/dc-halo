#!/usr/bin/env python3
"""Stage the native (crossplay) content of every stock MP map into a staged disc folder (#424).

A console joins a PC host only after opence_content_verify (src/net/opence_content_kos.c) reads <map>/pvp_manifest.bin, opence_source.bin and opence_content.bin
off the disc. Without them the join dies in about 30 ms with "GAME DATA CHECK FAILED" (MPDATA done phase=native error=1, NET_DATA_IO). The normal MP staging
(stage_discs.py) does not write them: they come from the maintainer's own retail map, which never goes on the disc. This step reads each stock map from the maintainer's disc
(HALO_XISO), writes it to a scratch file OUTSIDE the stage, runs tools/net/opence_stage.py's build over it and the map's bake weapons.json, and removes the scratch.

    python tools/net/stage_native_content.py <staged disc folder> [--bake assets_build] [--maps a,b,...] [--xiso FILE]

The three outputs are the build's own and are rewritten each time (a rebake changes tagindex.bin / weapons.bin, which the sidecar hashes). A map the stage does not hold
(or whose bake has no weapons.json) is skipped with a line. Exit 1 when a map it should stage fails.
"""
from __future__ import annotations

import argparse
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

from tools.net import opence_stage, pvp_manifest  # noqa: E402


def config_value(key: str) -> str | None:
    cfg = ROOT / "config" / "config.local"
    if cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(key + "="):
                return line.split("=", 1)[1].strip() or None
    return None


def stage_maps(stage: Path, bakes: list[Path], names: tuple[str, ...], read_map, scratch: Path) -> dict:
    """read_map(name) -> the retail map's bytes. Returns {map: evidence}; skips are listed under '_skipped'."""
    done: dict = {"_skipped": []}
    for name in names:
        folder = stage / name
        weapons = next((b / name / "weapons.json" for b in bakes if (b / name / "weapons.json").is_file()), None)
        if not folder.is_dir() or not (folder / "tagindex.bin").is_file() or not (folder / "weapons.bin").is_file():
            done["_skipped"].append(f"{name}: not staged")
            continue
        if weapons is None:
            done["_skipped"].append(f"{name}: no weapons.json in the bakes")
            continue
        for out in (opence_stage.CONTENT_NAME, opence_stage.IDENTITY_NAME, pvp_manifest.MANIFEST_NAME):
            target = folder / out
            if target.exists():
                target.unlink()   # the build's own output (a stage rewrites it; opence_stage.build creates exclusively)
        source = scratch / (name + ".map")
        source.write_bytes(read_map(name))
        try:
            done[name] = opence_stage.build(stage, name, source, weapons)
        finally:
            source.unlink()
    return done


REQUIRED = (opence_stage.CONTENT_NAME, opence_stage.IDENTITY_NAME, pvp_manifest.MANIFEST_NAME)


def missing(stage: Path, names: tuple[str, ...] = opence_stage.STOCK_MAPS) -> list[str]:
    """'<map>/<file>' of every native file a staged stock MP map lacks (a map the stage does not hold is not asked)."""
    out = []
    for name in names:
        folder = stage / name
        if folder.is_dir() and (folder / "tagindex.bin").is_file():
            out += [f"{name}/{f}" for f in REQUIRED if not (folder / f).is_file()]
    return out


def stage_all(stage: Path, bakes: list[Path] | None = None, names: tuple[str, ...] = opence_stage.STOCK_MAPS, xiso_path=None) -> dict:
    """The build's step (tools/stage_discs.py --add-mp / --mp-stage): stage every stock MP map the folder holds, then refuse (ValueError) when any native file is
    still missing. Needs HALO_XISO (config/config.local) and the bake's weapons.json."""
    xiso_path = xiso_path or config_value("HALO_XISO")
    if not xiso_path:
        raise ValueError("HALO_XISO is not set (config/config.local): the native content of the MP maps is read from the retail disc")
    from xiso import XIso
    iso = XIso(str(xiso_path))
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="native-stage-", dir=ROOT / "build") as scratch:   # on the repo drive, outside the staged disc
        result = stage_maps(Path(stage).resolve(), bakes or [ROOT / "assets_build"], names, lambda n: iso.read_file(f"maps/{n}.map"), Path(scratch))
    gone = missing(Path(stage).resolve(), names)
    if gone:
        raise ValueError("native content missing after the stage (a console cannot join without it): " + ", ".join(gone[:6]) + (" ..." if len(gone) > 6 else ""))
    return result


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stage", type=Path)
    ap.add_argument("--bake", type=Path, action="append", help="assets_build folder holding <map>/weapons.json (default: assets_build)")
    ap.add_argument("--maps", help="comma list (default: every stock map)")
    ap.add_argument("--xiso", type=Path, help="the retail disc image (default: HALO_XISO of config/config.local)")
    ap.add_argument("--check", action="store_true", help="only verify that every staged stock map has the three files (the mp-disc recipe); exit 1 when one is missing")
    args = ap.parse_args()
    names = tuple(args.maps.split(",")) if args.maps else opence_stage.STOCK_MAPS
    if args.check:
        gone = missing(args.stage.resolve(), names)
        if gone:
            print("stage_native_content: native content missing (run tools/net/stage_native_content.py <stage>; stage_discs.py does it): " + ", ".join(gone[:8]), file=sys.stderr)
            return 1
        print(f"stage_native_content: {args.stage}: every staged stock map has {', '.join(REQUIRED)}")
        return 0
    try:
        result = stage_all(args.stage, args.bake, names, args.xiso)
    except (OSError, ValueError) as exc:
        print(f"stage_native_content: {exc}", file=sys.stderr)
        return 1
    for name, info in result.items():
        if name != "_skipped":
            print(f"stage_native_content: {name}: sidecar {info['content_bytes']} B, tags {info['tags']}")
    for line in result["_skipped"]:
        print(f"stage_native_content: skipped {line}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
