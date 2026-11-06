#!/usr/bin/env python3
"""Found-skull pickup places -> assets_build/<map>/skulls.bin (GitHub #33; tools side only, no runtime reader yet).

  python tools/assets/export_skulls.py [--map c40] [--out DIR]    (default: every map named in skull_places.json)

skull_places.json is the one source of the places (final picks of the session skull table; every row names the placed object or collision probe it came from).
skulls.bin, little endian:
  header 8 B   'DCSK', u16 version = 1, u16 count
  row 20 B     u8 skull id (index in the json "skulls" list), u8 bsp (index in the scenario structure bsps, 255 = unknown), u16 flags (0), f32 x, f32 y, f32 z, u32 reserved (0)
The file is PC-side data for the runtime pickup (GP_PICKUP_SKULL): one row per place of the map; a map without places writes no file."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLACES = Path(__file__).with_name("skull_places.json")
MAGIC, VERSION, ROW = b"DCSK", 1, struct.Struct("<BBHfffI")
CAMPAIGN = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def load(path=PLACES):
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
        skulls, places = list(data["skulls"]), list(data["places"])
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise SystemExit(f"{Path(path).name}: missing or corrupt ({type(error).__name__}: {error})")
    for p in places:
        for key in ("map", "skull", "bsp", "x", "y", "z", "confidence", "source"):
            if key not in p:
                raise SystemExit(f"{Path(path).name}: a place lacks '{key}': {p}")
        if p["map"] not in CAMPAIGN or p["skull"] not in skulls or not (0 <= p["bsp"] <= 255):
            raise SystemExit(f"{Path(path).name}: bad map / skull / bsp in {p}")
    return skulls, places


def encode(skulls, places, name):
    rows = [p for p in places if p["map"] == name]
    out = bytearray(MAGIC + struct.pack("<HH", VERSION, len(rows)))
    for p in rows:
        out += ROW.pack(skulls.index(p["skull"]), p["bsp"], 0, float(p["x"]), float(p["y"]), float(p["z"]), 0)
    return bytes(out) if rows else b""


def decode(data):
    """[(skull id, bsp, x, y, z)]"""
    if len(data) < 8 or data[:4] != MAGIC:
        raise ValueError("not a DCSK file")
    version, count = struct.unpack_from("<HH", data, 4)
    if version != VERSION:
        raise ValueError(f"DCSK version {version}")
    if len(data) != 8 + ROW.size * count:
        raise ValueError(f"DCSK length {len(data)} B, {count} rows need {8 + ROW.size * count} B")
    rows = []
    for i in range(count):
        sid, bsp, _flags, x, y, z, _res = ROW.unpack_from(data, 8 + ROW.size * i)
        rows.append((sid, bsp, x, y, z))
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--map")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    skulls, places = load()
    for name in ([a.map] if a.map else sorted({p["map"] for p in places})):
        data = encode(skulls, places, name)
        dest = Path(a.out) if a.out else ROOT / "assets_build" / name
        if not data:   # a removed place must not leave an old pickup behind
            (dest / "skulls.bin").unlink(missing_ok=True)
            print(f"{name}: no skull places")
            continue
        dest.mkdir(parents=True, exist_ok=True)
        (dest / "skulls.bin").write_bytes(data)
        print(f"{name}: {len(decode(data))} skull place(s) -> {dest / 'skulls.bin'}")


if __name__ == "__main__":
    main()
