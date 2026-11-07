"""The connect check's values, and the build-time check that replaces the runtime disc hash.

The console compares only a version value at connect (src/net_version.h; her rule 11-05: "checking game data needs to not happen ... outside of a version check"). So the bytes
are checked here, once, when the image is made:

    python tools/net/net_version.py out/halo-dce-mp.elf <staged disc root>

 - the ELF holds exactly one version string, and it is the one this repository's src/version.h spells;
 - every staged map with a pvp_manifest.bin: every listed file is there, with the listed size and CRC32, and the record CRC holds;
 - every staged map with crossplay sidecars: both are there and listed, and OCCT names the staged OCID, tagindex.bin and
   weapons.bin by SHA-256 (the console reads only the sidecars, src/net/opence_content_kos.c);
 - every staged directory config (DIRDCE.CFG, DIRNATIVE.CFG) carries the version src/ builds with: the console refuses any other before it touches the network;
 - prints the build value and each staged map's value, as the console computes them.

Exit 0 only when all of it holds. This says nothing about the disc a player burns or the drive that reads it."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.assets.mp_maps import MP_MAPS  # noqa: E402
from tools.net import configure_directory, opence_content, pvp_manifest as manifest  # noqa: E402

VERSION_STRING = re.compile(rb"Halo: DCE (\d+\.\d+\.\d+)\+(\d+)\.([0-9A-Za-z-]+)\0")


DIRECTORY_CONFIGS = (("DIRDCE.CFG", "dce"), ("DIRNATIVE.CFG", "native"))


class VersionError(ValueError):
    pass


def build_value(version: str, flags: int = 0) -> int:
    crc = zlib.crc32(version.encode("ascii"))
    return zlib.crc32(b"DCV2" + bytes([flags]), crc)


def map_value(build: int, index: int, folder: str) -> int:
    crc = zlib.crc32(struct.pack("<IB", build, index))
    return zlib.crc32(folder.encode("ascii"), crc)


def source_version(root: Path = ROOT) -> str:
    text = (root / "src/version.h").read_text(encoding="utf-8")
    parts = [re.search(rf"#define HALO_VERSION_{name} (\d+)", text).group(1) for name in ("MAJOR", "MINOR", "PATCH")]
    return ".".join(parts)


def elf_version(elf: Path) -> str:
    found = {m.group(0)[:-1].decode("ascii") for m in VERSION_STRING.finditer(Path(elf).read_bytes())}
    if len(found) != 1:
        raise VersionError(f"{elf}: {len(found)} version strings, want 1: {sorted(found)}")
    return found.pop()


def check_map(stage: Path, folder: str) -> int:
    """Every file the map's manifest lists, as listed. Returns the file count."""
    data = (stage / folder / manifest.MANIFEST_NAME).read_bytes()
    magic, version, count, record_crc, total = manifest.HEADER.unpack_from(data)
    records = data[manifest.HEADER.size:]
    if magic != manifest.MAGIC or version != manifest.VERSION or len(records) != count * manifest.RECORD_SIZE:
        raise VersionError(f"{folder}: bad manifest")
    if zlib.crc32(records) & 0xFFFFFFFF != record_crc:
        raise VersionError(f"{folder}: manifest record CRC")
    seen = 0
    listed = set()
    for i in range(count):
        path_bytes, size, crc = manifest.RECORD.unpack_from(records, i * manifest.RECORD_SIZE)
        rel = path_bytes.rstrip(b"\0").decode("ascii")
        listed.add(rel)
        path = stage / rel
        if not path.is_file():
            raise VersionError(f"{folder}: {rel} is listed and not staged")
        body = path.read_bytes()
        if len(body) != size or zlib.crc32(body) & 0xFFFFFFFF != crc:
            raise VersionError(f"{folder}: {rel} differs from its manifest row")
        seen += size
    if seen != total:
        raise VersionError(f"{folder}: manifest total {total}, files {seen}")
    check_native(stage, folder, listed)
    return count


def check_native(stage: Path, folder: str, listed: set[str]) -> bool:
    """The crossplay sidecars of one map, what the console no longer hashes. False: this map has none."""
    base = stage / folder
    content, source = base / "opence_content.bin", base / "opence_source.bin"
    if not content.exists() and not source.exists():
        return False
    for path in (content, source):
        if not path.is_file():
            raise VersionError(f"{folder}: {path.name} is missing, its partner is staged")
        if f"{folder}/{path.name}" not in listed:
            raise VersionError(f"{folder}: {path.name} is not in the manifest")
    identity = source.read_bytes()
    if len(identity) != 48 or identity[:4] != b"OCID" or struct.unpack_from("<HH", identity, 4) != (1, 48):
        raise VersionError(f"{folder}: bad opence_source.bin")
    try:
        parsed = opence_content.decode(content.read_bytes())
    except (ValueError, struct.error) as exc:
        raise VersionError(f"{folder}: bad opence_content.bin: {exc}") from exc
    want = [identity[16:48].hex(), hashlib.sha256((base / "tagindex.bin").read_bytes()).hexdigest(),
            hashlib.sha256((base / "weapons.bin").read_bytes()).hexdigest()]
    if parsed["hashes"] != want:
        raise VersionError(f"{folder}: opence_content.bin names other files than the staged source, tagindex.bin or weapons.bin")
    return True


def check_directory_configs(stage: Path) -> list[str]:
    """A staged directory config survives a version bump unless it is made again. Returns the names checked."""
    seen = []
    for name, family in DIRECTORY_CONFIGS:
        path = Path(stage) / name
        if not path.is_file():
            continue
        data = path.read_bytes()
        if len(data) < 10 or data[:7] != b"DCEDIR0":
            raise VersionError(f"{name}: not a directory config")
        have, want = struct.unpack_from("<H", data, 8)[0], configure_directory.network_version(family)
        if have != want:
            raise VersionError(f"{name}: version {have}, source says {want}; make it again with tools/net/configure_directory.py --replace")
        seen.append(name)
    return seen


def check(elf: Path, stage: Path, flags: int = 0, root: Path = ROOT) -> dict:
    stage = Path(stage)
    check_directory_configs(stage)
    long_version = elf_version(elf)
    core = source_version(root)
    if not long_version.startswith(f"Halo: DCE {core}+"):
        raise VersionError(f"{elf} says {long_version}, src/version.h says {core}")
    build = build_value(long_version, flags)
    maps = {}
    for index, folder in enumerate(MP_MAPS):
        if (stage / folder / manifest.MANIFEST_NAME).is_file():
            maps[folder] = (map_value(build, index, folder), check_map(stage, folder))
    if not maps:
        raise VersionError(f"{stage}: no staged map has a manifest")
    return {"version": long_version, "build": build, "maps": maps}


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("elf", type=Path, nargs="?")
    parser.add_argument("stage", type=Path, nargs="?")
    parser.add_argument("--configs-only", type=Path, metavar="STAGE", help="check only the staged directory configs, for a stage script that calls mkdcdisc itself")
    parser.add_argument("--flags", type=int, default=0, help="1 MP_OPENCE, 2 MP_OPENCE_WORLD_PROBE (src/net/mp_data_kos.c)")
    args = parser.parse_args(argv)
    if args.configs_only:
        try:
            print("net_version: directory configs match:", ", ".join(check_directory_configs(args.configs_only)) or "none staged")
            return 0
        except (VersionError, OSError) as exc:
            print(f"net_version: {exc}", file=sys.stderr)
            return 2
    if not args.elf or not args.stage:
        parser.error("elf and stage are required")
    try:
        r = check(args.elf, args.stage, args.flags)
    except (VersionError, manifest.ManifestError, OSError) as exc:
        print(f"net_version: {exc}", file=sys.stderr)
        return 2
    print(f"net_version: {r['version']} build {r['build']:08x}")
    for folder, (value, count) in r["maps"].items():
        print(f"net_version: {folder} map {value:08x}, {count} files match")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
