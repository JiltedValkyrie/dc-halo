#!/usr/bin/env python3
"""Append optional Halo CE Retail PC exclusive weapon trailer ('PCW1') to a PC MP map's weapons.bin.

Keeps every vanilla Xbox CE and Halo 2 weapons.bin 100% byte-identical (no PCW1 trailer, no version bump).
PC weapon kinds (src/weapon.h WPN_PC_FLAMETHROWER=20, WPN_PC_FUELROD=21):
  0: weapons\\flamethrower\\flamethrower
  1: weapons\\plasma_cannon\\plasma_cannon

PCW1 layout (little endian, 4-byte aligned total size):
  header 24 B: 'PCW1', u32 total_bytes, u16 n_weapons, u16 n_triggers, u16 n_projectiles,
               u16 n_responses, u16 n_damages, u16 n_items, u16 pad0, u16 pad1
  payload:
    wpn_def_t[n_weapons]
    wpn_melee_t[n_weapons]
    wpn_trigger_def_t[n_triggers]
    u32 trigger_sounds[n_triggers]
    wpn_projectile_def_t[n_projectiles]
    u32 super_sounds[n_projectiles]
    wpn_projectile_damage_t[n_projectiles]
    wpn_response_t[n_responses]
    wpn_damage_def_t[n_damages]
    wpn_item_t[n_items]
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import export_weapons as ew  # noqa: E402
import halotags as ht  # noqa: E402

PC_ORDER = (
    "weapons\\flamethrower\\flamethrower",
    "weapons\\plasma_cannon\\plasma_cannon",
)
WPN_PC_BASE = 20  # WPN_CE_TYPES (8) + WPN_H2_KINDS (12)
MAGIC = b"PCW1"
PCW_HEADER = struct.Struct("<4sI8H")


def _empty_weapon():
    return struct.pack(
        ew.WEAPON, ew.NONE, b"", 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
        0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
        ew.NONE, ew.NONE, ew.NONE, ew.NONE, ew.NONE, ew.NONE, ew.NONE,
        0, 0, *([0] * ew.FP_COUNT), *([ew.NONE] * ew.FP_COUNT),
        ew.NONE, ew.NONE, 0, 0, 0.0, 0.0, ew.NONE, ew.NONE, ew.NONE,
    )


def _empty_melee():
    return struct.pack(ew.MELEE, ew.NONE, ew.NONE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0xFF, 0xFF, 0, 0, 0)


def build_pc_trailer(name: str) -> tuple[bytes, dict]:
    m = ht.load_map(name)
    by_path = {t.path.lower(): t for t in m.find("weap")}
    reg = ew.Projectiles()
    weapons, melees, triggers, items = [], [], [], []
    ammo_rounds = {}

    for i, path in enumerate(PC_ORDER):
        tag = by_path.get(path.lower())
        if tag is None:
            weapons.append(_empty_weapon())
            melees.append(_empty_melee())
            continue
        kind = WPN_PC_BASE + i
        rec, _info = ew.pack_weapon(tag, path, kind, triggers, reg, ammo_rounds)
        weapons.append(rec)
        mrec = ew.melee_record(tag.node, reg)
        melees.append(mrec)
        w = tag.node
        mags = list(w["magazines"])
        mag = mags[0] if mags else None
        initial = int(mag["rounds total initial"]) if mag is not None else 0
        loaded = int(mag["rounds loaded maximum"]) if mag is not None else 0
        items.append(struct.pack(
            ew.ITEM, ew.idx(w["model"]), tag.index, ew.ITEM_WEAPON, kind, 0xFF, 0xFF,
            max(0, initial - min(initial, loaded)), int(w["pickup text index"]) & 0xFFFF,
        ))
        if mag is not None and mag["magazine objects"]:
            eq_dep = mag["magazine objects"][0]["equipment"]
            if eq_dep and eq_dep.tag:
                en = eq_dep.tag.node
                items.append(struct.pack(
                    ew.ITEM, ew.idx(en["model"]), eq_dep.tag.index, ew.ITEM_AMMO, kind, 0xFF, 0xFF,
                    int(mag["magazine objects"][0]["rounds"]),
                    (int(w["pickup text index"]) + 1) & 0xFFFF,
                ))

    payload = bytearray()
    for r in weapons:
        payload += r
    for r in melees:
        payload += r
    for r in triggers:
        payload += r
    payload += struct.pack(f"<{len(triggers)}I", *reg.trigger_sounds[:len(triggers)]) if triggers else b""
    for r in reg.records:
        payload += r
    payload += struct.pack(f"<{len(reg.records)}I", *reg.super_sounds) if reg.records else b""
    for r in reg.damage_rows:
        payload += r
    for r in reg.responses:
        payload += r
    for r in reg.damage.records:
        payload += r
    for r in items:
        payload += r
    while (PCW_HEADER.size + len(payload)) % 4:
        payload.append(0)

    total = PCW_HEADER.size + len(payload)
    header = PCW_HEADER.pack(
        MAGIC, total, len(weapons), len(triggers), len(reg.records),
        len(reg.responses), len(reg.damage.records), len(items), 0, 0,
    )
    stats = dict(
        weapons=len(weapons), triggers=len(triggers), projectiles=len(reg.records),
        responses=len(reg.responses), damages=len(reg.damage.records), items=len(items), bytes=total,
    )
    if hasattr(m, "close"):
        m.close()
    return header + bytes(payload), stats


def append_pc_trailer(name: str, weapons_bin: Path) -> dict:
    raw = Path(weapons_bin).read_bytes()
    # Strip any existing PCW1 trailer if re-run idempotently.
    idx = raw.rfind(MAGIC)
    if idx >= 0 and idx + 8 <= len(raw):
        sz = struct.unpack_from("<I", raw, idx + 4)[0]
        if idx + sz == len(raw):
            raw = raw[:idx]
    trailer, stats = build_pc_trailer(name)
    Path(weapons_bin).write_bytes(raw + trailer)
    return stats


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    name = argv[argv.index("--map") + 1]
    out = ROOT / "assets_build" / name / "weapons.bin"
    stats = append_pc_trailer(name, out)
    print(f"pc_weapons: {name}: appended PCW1 trailer {stats}")


if __name__ == "__main__":
    main()
