"""Prepare a PRIVATE crossplay stage and validate a real Dreamcast ELF.

No game assets are fetched. No server, emulator, build, deployment, or network
query is started. Output is a fresh directory; existing files are never replaced.
Run in the configured repository with: python -m tools.net.chupathingy_testkit.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import struct
from typing import Callable

ROOT = Path(__file__).resolve().parents[2]
RECEIPT = 'tools/net/chupathingy_runtime_receipt.json'
MAP = 'bloodgulch'
NATIVE_FILES = ('opence_content.bin', 'opence_source.bin', 'pvp_manifest.bin')
SYMBOLS = ('opence_authority_begin', 'opence_prediction_correct',
           'opence_weapons_ready', 'opence_reports_observe',
           'opence_transport_start', 'opence_lobby_begin')


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def regular(path: Path) -> None:
    info = path.lstat()
    reparse = getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 0x400)
    if (not stat.S_ISREG(info.st_mode) or path.is_symlink() or
            getattr(info, 'st_file_attributes', 0) & reparse):
        raise ValueError('A regular, non-symlink input is required: ' + str(path))


def checked_tree(path: Path) -> Path:
    supplied = Path(os.path.abspath(path))
    for parent in (*reversed(supplied.parents), supplied):
        info = parent.lstat()
        if (parent.is_symlink() or not stat.S_ISDIR(info.st_mode) or
                getattr(info, 'st_file_attributes', 0) & 0x400):
            raise ValueError('Stage ancestry must contain real directories only.')
    for base, directories, files in os.walk(supplied, followlinks=False):
        for name in directories:
            entry = Path(base) / name
            info = entry.lstat()
            if entry.is_symlink() or getattr(info, 'st_file_attributes', 0) & 0x400:
                raise ValueError('Stage contains a symlink or junction.')
        for name in files:
            entry = Path(base) / name
            regular(entry)
            if entry.suffix.lower() == '.map':
                raise ValueError('Original Halo maps must not be copied to the Dreamcast stage.')
    return supplied


def build_commands(stage: Path, image: Path) -> list[list[str]]:
    if not image.name.endswith('-PARITYTEST.cdi'):
        raise ValueError('The test image name must end in -PARITYTEST.cdi.')
    if image.exists() or image.is_symlink():
        raise ValueError('Image already exists; choose a new numbered filename.')
    flags = ['MP_CHUPATHINGY=1', 'MP_OPENCE=1', 'MP_OPENCE_WORLD_PROBE=1']
    return [['make', 'mp-elf', *flags],
            ['make', 'mp-disc', *flags, 'MP_DISC_ASSETS=' + str(stage),
             'MP_CDI_OUT=' + str(image), 'MP_SERIAL_VERBOSE=1', 'MP_PADDING=0']]


def _map_inputs(name: str, source_maps: Path, bakes: list[Path]) -> tuple[Path, Path]:
    """Per-map private inputs: <folder>/<map>.map, and the first bake holding <map>/weapons.json."""
    for bake in bakes:
        if (bake / name / 'weapons.json').is_file():
            return source_maps / (name + '.map'), bake / name / 'weapons.json'
    raise ValueError('No bake holds weapons.json of ' + name)


def prepare(source: Path, output: Path, source_map: Path | None, weapons_json: Path | None,
            image: Path, *, root: Path = ROOT, exporter: Callable | None = None,
            maps: tuple[str, ...] | None = None, source_maps: Path | None = None,
            bakes: list[Path] | None = None) -> dict:
    """One map (source_map + weapons_json) or several (maps + source_maps folder + bakes). Maps with
    no native sidecar stay on the stage but are refused at runtime: verify needs OCCT and OCID."""
    names = tuple(maps) if maps else (MAP,)
    if not (root / RECEIPT).is_file():
        raise ValueError('Native runtime recovery is not present; use the integrated POC branch.')
    commands = build_commands(output, image)
    source = checked_tree(source)
    parent = Path(os.path.abspath(output)).parent
    for item in (*reversed(parent.parents), parent):
        info = item.lstat()
        if item.is_symlink() or not stat.S_ISDIR(info.st_mode) or getattr(info, 'st_file_attributes', 0) & 0x400:
            raise ValueError('Output ancestry must contain real directories only.')
    output = parent / output.name
    if output.exists() or output.is_symlink():
        raise ValueError('Output already exists; use a fresh private stage.')
    if output.is_relative_to(source) or source.is_relative_to(output):
        raise ValueError('Input and output stages must not contain each other.')
    inputs = {}
    for name in names:
        pair = _map_inputs(name, source_maps, bakes) if maps else (source_map, weapons_json)
        regular(pair[0]); regular(pair[1])
        if pair[0].resolve().is_relative_to(source) or pair[0].resolve().is_relative_to(output):
            raise ValueError('The original source map must be outside both staged discs.')
        for file in ('tagindex.bin', 'weapons.bin', 'map.bin', 'mpgame.bin'):
            regular(source / name / file)
        inputs[name] = pair
    if (source / 'CROSSPLAY_TEST.json').exists():
        raise ValueError('Use the original stage, not an earlier generated test kit.')
    # Rebuild native identity/manifest in the NEW copy, never remove originals.
    def ignore(directory: str, entries: list[str]) -> list[str]:
        return [n for n in entries if n in NATIVE_FILES] if Path(directory).parent == source and Path(directory).name in inputs else []
    shutil.copytree(source, output, ignore=ignore)
    if exporter is None:
        from tools.net import opence_stage
        exporter = opence_stage.build
    evidence = {name: exporter(output, name, *inputs[name]) for name in names}
    # The public game list's root certificate; public data, no secret.
    from tools.net.prepare_crossplay_ca import stage as stage_list_anchor
    stage_list_anchor(output)
    result = {'scope': 'private staged inputs and build instructions, not a built or played image',
              'native_network_version': 42, 'maps': list(names), 'max_players': 2,
              'profile': 'Slayer; stock maps; map weapons per host; no vehicles',
              'transport': 'direct native TCP/UDP; no internet invite tunnel',
              'content': evidence, 'commands': commands,
              'gameplay_accepted': False, 'target_qualified': False}
    with (output / 'CROSSPLAY_TEST.json').open('x', encoding='utf-8') as stream:
        json.dump(result, stream, indent=2); stream.write('\n')
    return result


def inspect_elf(path: Path) -> dict:
    """Check ELF32 little-endian SH executable and compiled native owners.

    This verifies static artifact identity only: it cannot prove runtime memory,
    hardware correctness, game settings compatibility or a successful match.
    """
    regular(path)
    data = path.read_bytes()
    if len(data) < 52 or data[:7] != b'\x7fELF\x01\x01\x01':
        raise ValueError('Expected an ELF32 little-endian executable.')
    header = struct.unpack_from('<HHIIIIIHHHHHH', data, 16)
    kind, machine = header[:2]
    section_offset, section_size, count = header[5], header[10], header[11]
    if kind != 2 or machine != 42 or section_size != 40 or not 0 < count <= 8192:
        raise ValueError('Expected an unstripped SH executable with a section table.')
    if section_offset + count * section_size > len(data):
        raise ValueError('ELF section table exceeds the file.')
    sections = [struct.unpack_from('<IIIIIIIIII', data, section_offset + i * 40) for i in range(count)]
    names = set()
    for section in sections:
        if section[1] != 2:
            continue
        offset, size, link, stride = section[4], section[5], section[6], section[9]
        if stride != 16 or size % 16 or offset + size > len(data) or link >= count:
            raise ValueError('Invalid ELF symbol table.')
        strings = sections[link]
        start, length = strings[4], strings[5]
        if strings[1] != 3 or start + length > len(data):
            raise ValueError('Invalid ELF symbol string table.')
        table = data[start:start + length]
        for at in range(offset, offset + size, stride):
            name, value, symbol_size, info, other, index = struct.unpack_from('<IIIBBH', data, at)
            if not index:
                continue
            if name >= len(table):
                raise ValueError('ELF symbol name is out of bounds.')
            end = table.find(b'\0', name)
            if end < 0:
                raise ValueError('ELF symbol name is unterminated.')
            # SH-4 C symbols carry the ABI's leading underscore.
            names.add(table[name:end].decode('ascii', errors='replace').removeprefix('_'))
    missing = sorted(set(SYMBOLS) - names)
    if missing:
        raise ValueError('Native runtime symbols absent: ' + ', '.join(missing))
    return {'architecture': 'SH/ELF32/little-endian', 'elf_sha256': sha256(path),
            'bytes': len(data), 'native_symbols': list(SYMBOLS),
            'static_artifact_checked': True, 'gameplay_accepted': False,
            'hardware_qualified': False, 'runtime_memory_measured': False}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    p = commands.add_parser('prepare')
    p.add_argument('--stage', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--source-map', type=Path, help='one map: its original file')
    p.add_argument('--weapons-json', type=Path, help='one map: its bake weapons.json')
    p.add_argument('--maps', help='several maps: comma list, or "all" for every stock map')
    p.add_argument('--source-maps', type=Path, help='with --maps: folder of original <map>.map files')
    p.add_argument('--bake', type=Path, action='append', help='with --maps: assets_build folder, first match wins')
    p.add_argument('--image', type=Path, required=True)
    e = commands.add_parser('check-elf')
    e.add_argument('elf', type=Path)
    args = parser.parse_args()
    try:
        if args.command == 'check-elf':
            result = inspect_elf(args.elf)
        elif args.maps:
            from tools.net.opence_stage import STOCK_MAPS
            names = STOCK_MAPS if args.maps == 'all' else tuple(args.maps.split(','))
            if not args.source_maps or not args.bake:
                raise ValueError('--maps needs --source-maps and --bake.')
            result = prepare(args.stage, args.out, None, None, args.image, maps=names,
                             source_maps=args.source_maps, bakes=args.bake)
        else:
            if not args.source_map or not args.weapons_json:
                raise ValueError('Give --source-map and --weapons-json, or --maps.')
            result = prepare(args.stage, args.out, args.source_map, args.weapons_json, args.image)
    except (OSError, ValueError) as exc:
        parser.exit(2, 'chupathingy_testkit: ' + str(exc) + '\n')
    print(json.dumps(result, indent=2))
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
