#!/usr/bin/env python3
"""Optional Halo CE PC retail files / CD / ISO installer & validator for Halo: Dreamcast Evolved.

Usage:
  python tools/assets/pc_install.py --source <dir|iso|cd-drive> [--dest <maps-dir>] [--write-config]
  python tools/assets/pc_install.py --check

Copies/validates the 6 PC-exclusive MP maps plus bitmaps.map and sounds.map (never modifies the
source). For an ISO/CD image containing MAPS\\*.map directly, extracts them into --dest (default
assets_editable/pc-maps). For an existing installed Halo PC folder (or its MAPS\\ folder), validates
and optionally records HALO_PC_DIR in config/config.local without copying.
"""
from __future__ import annotations

import argparse
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pc_map  # noqa: E402

REQUIRED_FILES = ("bitmaps.map", "sounds.map", *(f"{m}.map" for m in pc_map.PC_MP_MAPS))
DEFAULT_DEST = ROOT / "assets_editable" / "pc-maps"


def _set_config_key(key: str, value: str) -> None:
    cfg_path = ROOT / "config" / "config.local"
    cfg_path.parent.mkdir(parents=True, exist_ok=True)
    lines = cfg_path.read_text(encoding="utf-8").splitlines() if cfg_path.exists() else []
    out, found = [], False
    for line in lines:
        if line.strip().startswith(f"{key}="):
            out.append(f"{key}={value}")
            found = True
        else:
            out.append(line)
    if not found:
        out.append(f"{key}={value}")
    cfg_path.write_text("\n".join(out) + "\n", encoding="utf-8")


def _is_pc_cache(path: Path) -> bool:
    if not path.is_file() or path.stat().st_size < 0x800:
        return False
    with path.open("rb") as f:
        head, ver = struct.unpack("<4sI", f.read(8))
    return head == b"daeh" and ver == pc_map.PC_HEADER_VERSION


def validate_dir(src_dir: Path) -> tuple[bool, list[str]]:
    missing = [name for name in REQUIRED_FILES if not (src_dir / name).is_file()]
    if missing:
        return False, missing
    bad = [f"{m}.map" for m in pc_map.PC_MP_MAPS if not _is_pc_cache(src_dir / f"{m}.map")]
    return (not bad), bad


def install_from_folder(source: Path, dest: Path | None, copy: bool) -> Path:
    resolved = pc_map.resolve_pc_maps_dir(source)
    if resolved is None:
        raise FileNotFoundError(f"No Halo PC MAPS folder (bitmaps.map + sounds.map) found under {source}")
    ok, issues = validate_dir(resolved)
    if not ok:
        raise ValueError(f"Halo PC source {resolved} missing/invalid files: {', '.join(issues)}")
    if not copy:
        return resolved
    target = dest or DEFAULT_DEST
    target.mkdir(parents=True, exist_ok=True)
    for name in REQUIRED_FILES:
        src = resolved / name
        dst = target / name
        if dst.is_file() and dst.stat().st_size == src.stat().st_size:
            continue
        tmp = target / (name + ".tmp")
        shutil.copy2(src, tmp)
        tmp.replace(dst)
        print(f"copied {name} ({dst.stat().st_size:,} B)")
    return target


def install_from_iso(iso_path: Path, dest: Path) -> Path:
    """Extract MAPS/*.map from an ISO9660 Halo PC disc image using 7-Zip if present."""
    seven = shutil.which("7z") or shutil.which("7z.exe")
    if not seven:
        for cand in (Path(r"C:\Program Files\7-Zip\7z.exe"), Path(r"C:\Program Files (x86)\7-Zip\7z.exe")):
            if cand.is_file():
                seven = str(cand)
                break
    if not seven:
        raise RuntimeError(
            "7-Zip is required to extract a Halo PC .iso directly (or mount the ISO / insert the CD "
            "and pass the drive letter, e.g. --source E:\\)."
        )
    import subprocess
    dest.mkdir(parents=True, exist_ok=True)
    # Try direct MAPS/ layout first (common on ripped/extracted discs).
    patterns = [f"MAPS/{name}" for name in REQUIRED_FILES] + [f"maps/{name}" for name in REQUIRED_FILES]
    subprocess.run([seven, "e", "-y", f"-o{dest}", str(iso_path), *patterns], check=False)
    ok, missing = validate_dir(dest)
    if not ok:
        raise RuntimeError(
            f"ISO {iso_path} does not expose loose MAPS/*.map files (missing: {', '.join(missing)}). "
            "Retail Halo PC CDs pack MAPS inside InstallShield/CAB — run the Halo PC installer on Windows "
            "and point --source at the installed Halo\\MAPS folder."
        )
    return dest


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--source", type=Path, help="Halo PC install dir, MAPS dir, mounted CD drive, or .iso")
    ap.add_argument("--dest", type=Path, default=DEFAULT_DEST, help="Destination directory when copying/extracting")
    ap.add_argument("--copy", action="store_true", help="Copy files from --source directory into --dest")
    ap.add_argument("--write-config", action="store_true", help="Write HALO_PC_DIR to config/config.local")
    ap.add_argument("--check", action="store_true", help="Validate currently configured HALO_PC_DIR")
    args = ap.parse_args(argv)

    if args.check:
        return pc_map.main(["--check"])
    if not args.source:
        ap.error("--source or --check required")
    if not args.source.exists():
        print(f"ERROR: source not found: {args.source}", file=sys.stderr)
        return 1

    if args.source.is_file() and args.source.suffix.lower() in (".iso", ".bin"):
        target = install_from_iso(args.source, args.dest)
    else:
        target = install_from_folder(args.source, args.dest, copy=args.copy)

    print(f"Halo PC maps ready: {target}")
    if args.write_config:
        _set_config_key("HALO_PC_DIR", str(target))
        print(f"Updated config/config.local: HALO_PC_DIR={target}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
