"""Provision PRIVATE native content before the final DPM1 manifest.

This is an explicit extra stage for an opt-in native image. Read the original
map locally, export full salted identities from those bytes and the already
staged DCTI/weapons, write a separate source identity, then build DPM1. Never
copy the source map onto the disc. Every output is exclusive; a failed stage
may leave its new files for diagnosis and must be retried in a fresh stage.
OCID/DPM1 establish local consistency, not remote identity or authentication.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import stat
import struct

from tools.net import opence_content as content
from tools.net import pvp_manifest as manifest

# tools/assets/mp_maps.py MP_MAPS order; src/net/opence_stock_maps.inc. Custom maps have no bake and no row.
STOCK_MAPS = ("beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel",
              "boardingaction", "bloodgulch", "wizard", "putput", "longest")
CONTENT_NAME = "opence_content.bin"
IDENTITY_NAME = "opence_source.bin"
IDENTITY = struct.Struct("<4sHHQ32s")


def source_identity(source: bytes) -> bytes:
    """Independent build identity: hash the input, never the exported sidecar."""
    if not source:
        raise ValueError("empty source map")
    return IDENTITY.pack(b"OCID", 1, IDENTITY.size, len(source), hashlib.sha256(source).digest())


def _read_input(path: Path) -> tuple[bytes, object]:
    manifest._check_stage_ancestry(path.parent)
    before = manifest._checked_stat(path)
    if not stat.S_ISREG(before.st_mode):
        raise ValueError("input is not a regular file")
    data = path.read_bytes()
    if len(data) != before.st_size or not manifest._same_file_state(before, manifest._checked_stat(path)):
        raise ValueError("input changed while reading")
    return data, before


def build(stage: Path, map_name: str, source_map: Path, weapons_json: Path,
          definitions: Path | None = None) -> dict:
    """Add OCCT + independently provisioned OCID, then create final DPM1."""
    if map_name not in STOCK_MAPS:
        raise ValueError("native content supports stock maps only, not " + repr(map_name))
    stage = manifest._check_stage_ancestry(Path(stage))
    folder = manifest._check_stage_ancestry(stage / map_name)
    if Path(source_map).resolve().is_relative_to(stage):
        raise ValueError("original source map must remain outside the staged disc")
    if any(path.suffix.lower() == ".map" for path in folder.rglob("*")):
        raise ValueError("native cache maps do not belong on the staged disc")
    for name in (CONTENT_NAME, IDENTITY_NAME, manifest.MANIFEST_NAME):
        if (folder / name).exists() or (folder / name).is_symlink():
            raise ValueError("native stage output already exists: " + name)
    paths = [Path(source_map), folder / "tagindex.bin", folder / "weapons.bin", Path(weapons_json)]
    inputs = [_read_input(p) for p in paths]
    source, tags, weapons, info = [v[0] for v in inputs]
    identity = source_identity(source)
    sidecar = content.export(source, tags, weapons, json.loads(info), definitions, map_name)
    parsed = content.decode(sidecar)
    expected = [hashlib.sha256(b).hexdigest() for b in (source, tags, weapons)]
    if parsed["hashes"] != expected:
        raise ValueError("export identity differs from independent inputs")
    for path, (_, before) in zip(paths, inputs):
        if not manifest._same_file_state(before, manifest._checked_stat(path)):
            raise ValueError("native input changed during export")
    # Exclusive creation, no replacement, and OCID is generated from source
    # before OCCT. A partial failure is retained rather than silently deleted.
    for name, data in ((IDENTITY_NAME, identity), (CONTENT_NAME, sidecar)):
        with (folder / name).open("xb") as stream:
            stream.write(data)
    output = manifest.build(stage, map_name)
    return {
        "native_revision": content.REVISION,
        "source_sha256": expected[0], "source_bytes": len(source),
        "tagindex_sha256": expected[1], "weapons_sha256": expected[2],
        "content_sha256": hashlib.sha256(sidecar).hexdigest(), "content_bytes": len(sidecar),
        "identity_sha256": hashlib.sha256(identity).hexdigest(), "identity_bytes": len(identity),
        "manifest_sha256": hashlib.sha256(output.read_bytes()).hexdigest(),
        "tags": len(parsed["tags"]), "damage": len(parsed["damage"]),
        "projectiles": len(parsed["projectiles"]),
        "evidence": "Private staged local content only; no runtime readiness or peer authentication.",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--map", default="bloodgulch")
    parser.add_argument("--source-map", required=True, type=Path)
    parser.add_argument("--weapons-json", required=True, type=Path)
    parser.add_argument("--definitions", type=Path)
    args = parser.parse_args()
    try:
        result = build(args.stage, args.map, args.source_map, args.weapons_json, args.definitions)
    except (OSError, ValueError) as exc:
        parser.exit(2, f"opence_stage: {exc}\n")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
