#!/usr/bin/env python3
r"""The old FIREFIGHT arena copies OUT of the host maps' campaign sound files, and the DCDL helpers tools/assets/outpost_music.py builds FIREFIGHT's own music folder with.

  python tools/assets/discography_pack.py [--map b30] [--map d40] [--audio assets_build/<map>/audio]

DEPARTURE, not OpenCE. Until 2026-10-27 each FIREFIGHT host map (c40, d40, b30) carried the DISCOGRAPHY songs as mono AICA ADPCM loops appended to its music.bin (9.98 MB a host,
two hosts a disc), and an OUTPOST contract on any other map had none. Her ruling 2026-10-27 replaced the songs (Svet Sinteze and AnniH8tion are gone; HOLD THE DOOR, THE WELD
GIVES WAY and the QUARANTINE playlist came) and the fight music moved to ONE folder per disc, /cd/ffmusic (outpost_music.py, level.c FF_MUSIC_DIR), that every run opens. This
step, still in build_map.py's FIREFIGHT host steps, now only takes the old copies back out: the rows with the discography tags (sound rows 0xFFE1 .. 0xFFE5, loop rows 0xFFF1 ..
0xFFF6) leave the index and music.bin is cut to where they began. A campaign index (b30) keeps everything else; an arena-only one (c40, d40) is left with no row, which
dialogue_init refuses, so a run there plays /cd/ffmusic or nothing. Running it again changes nothing. The index and the pak are replaced together (temp files, then os.replace).
"""
import argparse
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import dcmfile  # noqa: E402

NONE = 0xFFFFFFFF
ENTRY = struct.Struct("<IIIIHBBHHII")   # src/dialogue.c entry_t
LOOP = struct.Struct("<IIIIHHI")        # loop_t
ALT = struct.Struct("<II")              # alt_t
HEAD = struct.Struct("<4sIIIII")
PAK_MUSIC = 0
PRIO_MUSIC = 2   # sound class music priority (sound/sound_classes.c), entry pak bits 4-6
# The tags the discography ever wrote (src/discography.h DISCOG_TAG_*, outpost_music.py FIGHT_SOUNDS / FIGHT_LOOPS): 0xFFE1 / 0xFFF1 Svet Sinteze and 0xFFE3 / 0xFFF3 AnniH8tion
# (retired), 0xFFE2 / 0xFFF2 No God Amongst Men, 0xFFE4 / 0xFFF4 HOLD THE DOOR, 0xFFE5 / 0xFFF5 THE WELD GIVES WAY, 0xFFF6 the QUARANTINE playlist.
OUR_ENTRY_TAGS = set(range(0xFFE1, 0xFFE6))
OUR_LOOP_TAGS = set(range(0xFFF1, 0xFFF7))
FIREFIGHT_HOSTS = ("c40", "d40", "b30")   # tools/assets/build_map.py FIREFIGHT_HOSTS


def parse_index(data):
    """(entries, loops, alts, mouth bytes) of a DCDL v4 file's bytes; each entry / loop is the tuple of its struct."""
    if len(data) < HEAD.size:
        raise ValueError("short index")
    magic, version, entries, loops, entry_size, loop_size = HEAD.unpack_from(data, 0)
    if magic != b"DCDL" or version != 4 or entry_size != ENTRY.size or loop_size != LOOP.size:
        raise ValueError("not a DCDL v4 index")
    pos = HEAD.size
    ent = [ENTRY.unpack_from(data, pos + i * ENTRY.size) for i in range(entries)]
    pos += entries * ENTRY.size
    lp = [LOOP.unpack_from(data, pos + i * LOOP.size) for i in range(loops)]
    pos += loops * LOOP.size
    alts = [ALT.unpack_from(data, pos + i * ALT.size) for i in range(loops)]
    pos += loops * ALT.size
    if pos > len(data):
        raise ValueError("truncated index")
    return ent, lp, alts, data[pos:]


def emit_index(entries, loops, alts, mouth):
    out = HEAD.pack(b"DCDL", 4, len(entries), len(loops), ENTRY.size, LOOP.size)
    out += b"".join(ENTRY.pack(*e) for e in entries) + b"".join(LOOP.pack(*l) for l in loops) + b"".join(ALT.pack(*a) for a in alts) + mouth
    return out


def merge(index, music, streams):
    """(new index bytes, new music.bin bytes). index None / music b"" start an arena-only pair. streams: [(sound tag, loop tag, rate, adpcm bytes)]."""
    entries, loops, alts, mouth = parse_index(index) if index else ([], [], [], b"")
    ours = [e for e in entries if e[0] in OUR_ENTRY_TAGS]
    if ours:   # an earlier run: its streams are the last bytes of the pak; cut them off and drop its rows
        cut = min(e[1] for e in ours)
        if cut + sum(e[2] for e in ours) > len(music) or any(e[1] + e[2] > cut for e in entries if e[0] not in OUR_ENTRY_TAGS):
            raise ValueError("music.bin changed since the last discography pack: rebuild the map's audio steps")
        music = music[:cut]
        entries = [e for e in entries if e[0] not in OUR_ENTRY_TAGS]
    keep = [i for i, l in enumerate(loops) if l[0] not in OUR_LOOP_TAGS]
    loops, alts = [loops[i] for i in keep], [alts[i] for i in keep]
    pak = bytearray(music)
    for sound_tag, loop_tag, rate, adpcm in streams:
        if sound_tag >= 65536 or loop_tag >= 65536 or any(e[0] == sound_tag for e in entries) or any(l[0] == loop_tag for l in loops):
            raise ValueError(f"tag {sound_tag:#x} / {loop_tag:#x} is already in the index")
        if not adpcm or len(adpcm) % 4 or rate not in dcmfile.RATES:
            raise ValueError("a stream needs whole ADPCM words and a DCM rate")
        pak.extend(b"\0" * (-len(pak) % 32))
        offset = len(pak)
        pak.extend(adpcm)
        entries.append((sound_tag, offset, len(adpcm), len(adpcm) * 2, rate, 1, PAK_MUSIC | PRIO_MUSIC << 4, 256, 0, 0, 0))
        loops.append((loop_tag, NONE, sound_tag, NONE, 256, 0, 1))
        alts.append((NONE, NONE))
    entries.sort(key=lambda e: (e[0], e[1]))
    loops.sort(key=lambda l: l[0])
    # alts follow their loop: re-pair after the sort (our loop rows are the only ones moved, and they are the highest tags, so the order already agrees)
    return emit_index(entries, loops, alts, mouth), bytes(pak)


def find_wav2adpcm(config):
    base = config.get("KOS_BASE") or os.environ.get("KOS_BASE")
    if not base:
        raise ValueError("KOS_BASE is not set (wav2adpcm lives in utils/wav2adpcm of the KallistiOS checkout)")
    for name in ("wav2adpcm.exe", "wav2adpcm"):
        p = Path(base) / "utils" / "wav2adpcm" / name
        if p.is_file():
            return str(p)
    raise ValueError("wav2adpcm is not built in KOS_BASE/utils/wav2adpcm")


def strip_map(audio):
    """Takes the discography rows out of a map's audio folder. (rows removed, music.bin bytes after) or None when the folder has no index or none of ours (nothing touched)."""
    audio = Path(audio)
    index_path, music_path = audio / "dialogue_index.bin", audio / "music.bin"
    if not index_path.is_file() or not music_path.is_file():
        return None
    index, music = index_path.read_bytes(), music_path.read_bytes()
    entries, loops, _alts, _mouth = parse_index(index)
    gone = sum(1 for e in entries if e[0] in OUR_ENTRY_TAGS) + sum(1 for l in loops if l[0] in OUR_LOOP_TAGS)
    if not gone:
        return None
    new_index, new_music = merge(index, music, [])
    tmp_index, tmp_music = audio / "dialogue_index.bin.tmp", audio / "music.bin.tmp"
    tmp_index.write_bytes(new_index)
    tmp_music.write_bytes(new_music)
    os.replace(tmp_music, music_path)
    os.replace(tmp_index, index_path)
    return gone, len(new_music)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", action="append", help=f"a host map (default: {', '.join(FIREFIGHT_HOSTS)})")
    parser.add_argument("--audio", action="append", help="an audio folder instead of assets_build/<map>/audio (repeatable)")
    args = parser.parse_args(argv)
    try:
        folders = [Path(a) for a in args.audio] if args.audio else [ROOT / "assets_build" / m / "audio" for m in (args.map or FIREFIGHT_HOSTS)]
        for audio in folders:
            result = strip_map(audio)
            if result is None:
                print(f"{audio.parent.name}: no old arena copy, nothing changed")
                continue
            rows, size = result
            print(f"{audio.parent.name}: {rows} old arena rows taken out; music.bin {size} B (the fight music is /cd/ffmusic: tools/assets/outpost_music.py)")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"Discography strip failed: {exc}\n")


if __name__ == "__main__":
    main()
