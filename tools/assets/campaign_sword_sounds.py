#!/usr/bin/env python3
"""The Halo 2 energy sword's sounds for the campaign maps where the player can hold one.

  python tools/assets/campaign_sword_sounds.py --map a50
  (campaign_sword_weapons.py runs it with the weapons step)

The sword has three sounds, from the Halo 2 disc named by HALO2_XISO, the same ones the
multiplayer sword plays: the ready sound, the swing and the drop (the soft drop plays the same
one). Each is mixed down to mono, resampled to 11,025 Hz and encoded as AICA ADPCM, one
variation each, 19,592 bytes in all.

They are not part of the sound plan (sfx_areas.py). The file sfx/h2sword.bin holds them and the
game keeps it in main RAM, copying the clips into sound memory only while a sword is in play
(src/sfx.c sfx_ram_*). File layout: u32 "DSWC", u32 clip count, then per clip u32 tag, rate,
size and offset (a multiple of 32 from the file start), then the clips, each padded to 32.
The tags are the synthetic ones of mp_h2_sounds, so sound_tags() gives weapons.bin their ids."""
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mp_h2_guns as guns  # noqa: E402
import mp_h2_sounds as sounds  # noqa: E402

GUN_KEY = "energy_sword"
CLIPS_FILE = "h2sword.bin"
SOUND_MAP = "zanzibar"   # the sound files are the same on every Halo 2 map
MAGIC = b"DSWC"
ROW = struct.Struct("<4I")
ALIGN = 32


def gun() -> dict:
    return next(g for g in guns.GUNS if g["key"] == GUN_KEY)


def sound_tags() -> dict:
    """What weapons.bin needs of the sword: the same shape as mp_h2_sounds.sound_tags, without
    the slots the sword has no sound for."""
    return {k: v for k, v in sounds.sound_tags(gun()).items() if v is not None}


def bake_clips(g: dict) -> dict:
    """{sound name: its first variation}, the Halo 2 sounds baked as the multiplayer sword's."""
    import h2map
    clips = {}
    path = h2map.find_map(SOUND_MAP + ".map")
    with h2map.H2Map(path) as mp, tempfile.TemporaryDirectory() as tmp:
        for s in g["sounds"]:
            clips[s["name"]] = sounds.bake_sound(mp, g, s, Path(tmp))[0]
    return clips


def padded(n: int) -> int:
    return (n + ALIGN - 1) // ALIGN * ALIGN


def pack(rows: list) -> bytes:
    """The file of `rows` [dict(tag, rate, size, data)]."""
    head = 8 + ROW.size * len(rows)
    at = padded(head)
    table, body = [], bytearray()
    for r in rows:
        table.append(ROW.pack(r["tag"], r["rate"], r["size"], at + len(body)))
        body += r["data"] + bytes(padded(r["size"]) - r["size"])
    return (MAGIC + struct.pack("<I", len(rows)) + b"".join(table)).ljust(at, b"\0") + bytes(body)


def export(name: str) -> int:
    """Write sfx/h2sword.bin of campaign map `name`; the AICA bytes of the clips."""
    import halotags as ht
    g = gun()
    clips = bake_clips(g)
    rows = [dict(tag=sounds.tag_of(g, n), rate=c["rate"], size=c["size"], data=c["data"])
            for n, c in clips.items()]
    out = ht.ROOT / "assets_build" / name / "sfx"
    out.mkdir(parents=True, exist_ok=True)
    (out / CLIPS_FILE).write_bytes(pack(rows))
    total = sum(r["size"] for r in rows)
    print(f"campaign_sword_sounds {name}: {len(rows)} clips, {total} B of AICA, kept in RAM")
    return total


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    export(argv[argv.index("--map") + 1])
    return 0


if __name__ == "__main__":
    sys.exit(main())
