"""Build the deterministic DPM1 file manifest for a staged PvP disc.

Records use paths relative to the staged disc root, so one manifest covers the
selected map directory and the shared root-level BIN/PAK payloads. No runtime
consumer exists yet. The staging tree must remain immutable during generation;
the before/after census detects ordinary changes but is not a security boundary
against a hostile process changing the filesystem concurrently.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path, PurePosixPath
import stat
import struct
import sys
import zlib

from tools.assets.mp_maps import MP_MAPS


MAGIC = b"DPM1"
VERSION = 1
HEADER = struct.Struct("<4sHHII")
RECORD = struct.Struct("<128sII")
RECORD_SIZE = 136
MAX_RECORDS = 4096
UINT32_MAX = 0xFFFFFFFF
MANIFEST_NAME = "pvp_manifest.bin"
# Boot and disc metadata, then root files no network match can read: gallery.pak and
# gallery_shadow_proxy.pak (viewer only; level_multiplayer_online turns the alternate
# Chief off) and scene.bin (title only). Keep in step with net_manifest_root_payload.
ROOT_EXCLUDED = {"halo.bin", "mp.bin", "1st_read.bin", "devmode.bin", "image.bin",
                 "gallery.pak", "gallery_shadow_proxy.pak", "scene.bin"}
REQUIRED_MAP_FILES = (
    "map.bin",
    "mpgame.bin",
    "weapons.bin",
    "tagindex.bin",
    "bsp/{map}.dcc",
)
_ALLOWED = frozenset("abcdefghijklmnopqrstuvwxyz0123456789_-./")
_REPARSE_POINT = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)


class ManifestError(ValueError):
    """Invalid staged input or an unrepresentable manifest."""


def _is_reparse(st: os.stat_result) -> bool:
    return stat.S_ISLNK(st.st_mode) or bool(getattr(st, "st_file_attributes", 0) & _REPARSE_POINT)


def _checked_stat(path: Path) -> os.stat_result:
    try:
        st = path.lstat()
    except OSError as exc:
        raise ManifestError(f"cannot inspect {path}: {exc}") from exc
    if _is_reparse(st):
        raise ManifestError(f"symlink or junction is not allowed: {path}")
    return st


def _check_stage_ancestry(stage: Path) -> Path:
    """Check the stage path and every parent before inspecting staged files."""
    supplied = Path(stage)
    if supplied.is_absolute():
        base = Path(supplied.anchor)
        parts = supplied.parts[1:]
    elif supplied.drive:
        drive_cwd = Path(os.path.abspath(supplied.drive + "."))
        base = Path(drive_cwd.anchor)
        parts = drive_cwd.parts[1:] + supplied.parts[1:]
    else:
        cwd = Path.cwd()
        base = Path(cwd.anchor)
        parts = cwd.parts[1:] + supplied.parts

    current = base
    st = _checked_stat(current)
    if not stat.S_ISDIR(st.st_mode):
        raise ManifestError(f"stage ancestor is not a directory: {current}")
    for part in parts:
        if part in ("", "."):
            continue
        if part == "..":
            current = current.parent
        else:
            current /= part
        st = _checked_stat(current)
        if not stat.S_ISDIR(st.st_mode):
            raise ManifestError(f"stage ancestor is not a directory: {current}")
    absolute = current
    return absolute


def _validate_relpath(path: str) -> bytes:
    """Validate one staged-disc-relative path and return its NUL-padded bytes."""
    try:
        encoded = path.encode("ascii")
    except UnicodeEncodeError as exc:
        raise ManifestError(f"path is not ASCII: {path!r}") from exc
    if not path or path.startswith("/") or "\\" in path or ":" in path:
        raise ManifestError(f"invalid relative path: {path!r}")
    if any(ch not in _ALLOWED for ch in path):
        raise ManifestError(f"path has disallowed characters: {path!r}")
    parts = path.split("/")
    if any(part in ("", ".", "..") for part in parts):
        raise ManifestError(f"path has an empty or dot component: {path!r}")
    if len(encoded) >= 128:
        raise ManifestError(f"path is too long (limit 127 bytes): {path!r}")
    return encoded.ljust(128, b"\0")


def _stage_files(stage: Path, map_dir: Path, map_name: str) -> list[tuple[str, Path, os.stat_result]]:
    found: dict[str, tuple[Path, os.stat_result]] = {}
    # Walk only the selected CE map. Check every directory entry before deciding
    # whether it is a regular file; this also rejects nested junctions safely.
    def walk_error(exc: OSError) -> None:
        raise ManifestError(f"cannot walk map folder: {exc}") from exc

    for current, dirs, files in os.walk(map_dir, topdown=True, onerror=walk_error, followlinks=False):
        current_path = Path(current)
        for dirname in tuple(dirs):
            child = current_path / dirname
            st = _checked_stat(child)
            if not stat.S_ISDIR(st.st_mode):
                raise ManifestError(f"non-directory map entry: {child}")
        for filename in files:
            child = current_path / filename
            st = _checked_stat(child)
            if not stat.S_ISREG(st.st_mode):
                raise ManifestError(f"non-regular map entry: {child}")
            rel_inside = child.relative_to(map_dir).as_posix()
            rel = f"{map_name}/{rel_inside}"
            if rel == f"{map_name}/{MANIFEST_NAME}":
                raise ManifestError(f"manifest output already exists: {child}")
            found[rel] = (child, st)

    # Shared disc-root payloads are included once. Other root files and folders
    # are outside this map's manifest contract.
    try:
        entries = list(os.scandir(stage))
    except OSError as exc:
        raise ManifestError(f"cannot scan stage root {stage}: {exc}") from exc
    for entry in entries:
        name = entry.name
        if name.lower() in ROOT_EXCLUDED:
            continue
        suffix = Path(name).suffix
        if suffix.lower() not in (".bin", ".pak"):
            continue
        child = stage / name
        st = _checked_stat(child)
        if not stat.S_ISREG(st.st_mode):
            raise ManifestError(f"root payload is not a regular file: {child}")
        if suffix not in (".bin", ".pak"):
            raise ManifestError(f"root payload extension must be lowercase: {name!r}")
        found[name] = (child, st)
    return [(rel, path, st) for rel, (path, st) in sorted(found.items())]


def _hash_file(path: Path, expected: os.stat_result) -> tuple[int, int]:
    before = _checked_stat(path)
    if not stat.S_ISREG(before.st_mode):
        raise ManifestError(f"not a regular file: {path}")
    if not _same_file_state(expected, before):
        raise ManifestError(f"file changed after initial census: {path}")
    size = 0
    crc = 0
    try:
        with path.open("rb") as stream:
            opened = os.fstat(stream.fileno())
            if _is_reparse(opened) or not stat.S_ISREG(opened.st_mode):
                raise ManifestError(f"file changed type while opening: {path}")
            if not _same_identity(before, opened):
                raise ManifestError(f"file changed while opening: {path}")
            while True:
                chunk = stream.read(1024 * 1024)
                if not chunk:
                    break
                size += len(chunk)
                if size > UINT32_MAX:
                    raise ManifestError(f"file exceeds 32-bit size: {path}")
                crc = zlib.crc32(chunk, crc)
            after_fd = os.fstat(stream.fileno())
    except OSError as exc:
        raise ManifestError(f"cannot read {path}: {exc}") from exc
    after = _checked_stat(path)
    # On Windows, lstat() and fstat() can report distinct ctime precision, so
    # compare each API's before/after snapshots separately.
    if not _same_file_state(opened, after_fd) or not _same_file_state(before, after) or size != before.st_size:
        raise ManifestError(f"file changed while hashing: {path}")
    return size, crc & UINT32_MAX


def _same_file_state(a: os.stat_result, b: os.stat_result) -> bool:
    return _state(a) == _state(b)


def _same_identity(a: os.stat_result, b: os.stat_result) -> bool:
    return (a.st_dev, a.st_ino, a.st_mode, a.st_size) == (b.st_dev, b.st_ino, b.st_mode, b.st_size)


def _state(st: os.stat_result) -> tuple[int, int, int, int, int, int]:
    return st.st_dev, st.st_ino, st.st_mode, st.st_size, st.st_mtime_ns, st.st_ctime_ns


def build(stage: Path, map_name: str) -> Path:
    """Create stage/<map>/pvp_manifest.bin exclusively and return its path."""
    if map_name not in MP_MAPS:
        raise ManifestError(f"unsupported CE multiplayer map: {map_name!r}")
    stage = _check_stage_ancestry(Path(stage))
    map_dir = stage / map_name
    map_stat = _checked_stat(map_dir)
    if not stat.S_ISDIR(map_stat.st_mode):
        raise ManifestError(f"map folder is not a directory: {map_dir}")

    # Walk and validate the whole selected map first, including all directory
    # entries, so no required file is inspected through a nested junction.
    files = _stage_files(stage, map_dir, map_name)
    for required in REQUIRED_MAP_FILES:
        rel = required.format(map=map_name)
        path = map_dir / PurePosixPath(rel)
        try:
            st = _checked_stat(path)
        except ManifestError as exc:
            raise ManifestError(f"required map file missing or unsafe: {map_name}/{rel}") from exc
        if not stat.S_ISREG(st.st_mode):
            raise ManifestError(f"required map file is not regular: {map_name}/{rel}")

    if not files or len(files) > MAX_RECORDS:
        raise ManifestError(f"record count must be 1..{MAX_RECORDS}, got {len(files)}")
    records: list[bytes] = []
    total_size = 0
    for rel, path, initial_stat in files:
        path_bytes = _validate_relpath(rel)
        size, crc = _hash_file(path, initial_stat)
        total_size += size
        if total_size > UINT32_MAX:
            raise ManifestError("total manifest data exceeds 32-bit size")
        records.append(RECORD.pack(path_bytes, size, crc))

    # Recheck ancestry and take a fresh complete census before opening the
    # exclusive output. This catches files changed earlier in the hash order
    # and newly added or removed manifest entries.
    stage = _check_stage_ancestry(stage)
    current_map_dir = stage / map_name
    current_map_stat = _checked_stat(current_map_dir)
    if not stat.S_ISDIR(current_map_stat.st_mode) or not _same_file_state(map_stat, current_map_stat):
        raise ManifestError(f"map folder changed while hashing: {current_map_dir}")
    current_files = _stage_files(stage, current_map_dir, map_name)
    initial_by_rel = {rel: (path, st) for rel, path, st in files}
    current_by_rel = {rel: (path, st) for rel, path, st in current_files}
    if initial_by_rel.keys() != current_by_rel.keys():
        raise ManifestError("staged file census changed while hashing")
    for rel, (path, initial_stat) in initial_by_rel.items():
        current_path, current_stat = current_by_rel[rel]
        if path != current_path or not _same_file_state(initial_stat, current_stat):
            raise ManifestError(f"staged file changed while hashing: {rel}")

    data = b"".join(records)
    record_crc = zlib.crc32(data) & UINT32_MAX
    header = HEADER.pack(MAGIC, VERSION, len(records), record_crc, total_size)
    output = map_dir / MANIFEST_NAME
    try:
        with output.open("xb") as stream:
            stream.write(header)
            stream.write(data)
    except FileExistsError as exc:
        raise ManifestError(f"manifest output already exists: {output}") from exc
    return output


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path, help="staged disc root")
    parser.add_argument("map", help="CE multiplayer map folder name")
    args = parser.parse_args(argv)
    try:
        output = build(args.stage, args.map)
    except (ManifestError, OSError) as exc:
        print(f"pvp_manifest: {exc}", file=sys.stderr)
        return 2
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
