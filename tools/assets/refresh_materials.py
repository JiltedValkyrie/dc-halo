#!/usr/bin/env python3
"""Refresh DC material bindings without rebuilding geometry or animation.

python tools/assets/refresh_materials.py [--map a10] [--stage]
Only bitmap IDs and material kinds change. Geometry, skin weights, winding,
section offsets, and file lengths remain byte-identical.
"""
import argparse
import struct
from types import SimpleNamespace

import convert_bsp
import halotags


def span(data, offset, count, stride, minimum=0):
    if offset < minimum or offset + count * stride > len(data):
        raise ValueError("material table outside asset")


def binding(tag, lookup):
    if tag == 0xFFFFFFFF:
        return None
    shader = lookup[tag]
    base, kind = convert_bsp.base_map(shader)
    return 0xFFFFFFFF if base is None else base, kind


def refresh_models(data, lookup):
    if len(data) < 8 or data[:4] != b"DCMP":
        raise ValueError("not a DCMP model archive")
    count, = struct.unpack_from("<I", data, 4)
    span(data, 8, count, 12)
    out = bytearray(data)
    changed = 0
    for i in range(count):
        _, offset, size = struct.unpack_from("<III", data, 8 + 12 * i)
        span(data, offset, size, 1, 8 + count * 12)
        blob = data[offset:offset + size]
        if size < 96 or blob[:4] != b"DCMD":
            raise ValueError("invalid DCMD model")
        shaders, = struct.unpack_from("<H", blob, 12)
        table, = struct.unpack_from("<I", blob, 52)
        span(blob, table, shaders, 16, 96)
        for j in range(shaders):
            at = offset + table + 16 * j
            tag, = struct.unpack_from("<I", data, at)
            values = binding(tag, lookup)
            if values is None:
                continue
            base, kind = values
            old = bytes(out[at + 6:at + 12])
            struct.pack_into("<HI", out, at + 6, kind, base)
            changed += old != bytes(out[at + 6:at + 12])
    return bytes(out), changed


def refresh_bsp(data, lookup):
    if len(data) < 128 or data[:4] != b"DCBS":
        raise ValueError("not a DCBS level")
    version, count = struct.unpack_from("<II", data, 4)
    if version not in (2, 3, 4, 5):   # 5 adds the detail_layers side blob; material stride stays 16 B
        raise ValueError("unsupported DCBS version")
    table, = struct.unpack_from("<I", data, 64)
    span(data, table, count, 16, 128)
    out = bytearray(data)
    changed = 0
    for j in range(count):
        at = table + 16 * j
        tag, = struct.unpack_from("<I", data, at)
        values = binding(tag, lookup)
        if values is None:
            continue
        base, kind = values
        old = bytes(out[at + 8:at + 14])
        struct.pack_into("<IH", out, at + 8, base, kind)
        changed += old != bytes(out[at + 8:at + 14])
    return bytes(out), changed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--stage", action="store_true", help="also copy changed files into existing disc staging")
    args = parser.parse_args()
    source = halotags.ROOT / "assets_build" / args.map
    staged = halotags.ROOT / "assets_build" / "disc" / args.map
    game_map = halotags.load_map(args.map)
    lookup = {t.index: SimpleNamespace(tag=t, cls=t.cls, path=t.path) for t in game_map.tags}
    jobs = [(source / "models.pak", refresh_models)]
    jobs.extend((path, refresh_bsp) for path in sorted((source / "bsp").glob("*.dcb")))
    # Validate every asset before touching any output.
    updates = []
    for path, refresh in jobs:
        before = path.read_bytes()
        after, count = refresh(before, lookup)
        assert len(before) == len(after)
        if args.stage and not (staged / path.relative_to(source)).is_file():
            raise ValueError(f"disc staging file absent: {staged / path.relative_to(source)}")
        updates.append((path, after, count))
    for path, after, count in updates:
        if count:
            path.write_bytes(after)
        if args.stage:
            target = staged / path.relative_to(source)
            target.write_bytes(after)
        print(f"{path.relative_to(source)}: {count} material bindings updated")


if __name__ == "__main__":
    main()
