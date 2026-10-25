#!/usr/bin/env python3
r"""The DISCOGRAPHY songs as FIREFIGHT arena music: three AICA ADPCM looping sounds in the host map's campaign sound files (src/discography.h discog_arena_track).

  python tools/assets/discography_pack.py [--map b30] [--map d40] [--audio assets_build/<map>/audio]

DEPARTURE, not OpenCE. FIREFIGHT runs inside the campaign's sound state (src/dialogue.c: four pooled mono AICA ADPCM streams read from the map's music.bin through
audio/dialogue_index.bin, DCDL v4, see build_dialogue.py), which cannot coexist with the title stream the DISCOGRAPHY player plays the stereo DCM files on. So each
song also exists as one mono ADPCM entry in the HOST map's music.bin (the L + R downmix of the 32000 Hz DCM, wav2adpcm like convert_audio.py), with one looping sound
(lsnd-like loop row, not "once", no start or stop sound) that dialogue_music_start(tag) plays: it repeats until dialogue_music_stop (a track change is stop, start).

Tags (below 65536, as the index requires, far above any map's tag numbers; build_dialogue.py's entries are sorted by tag, so these come last):
  loop rows  0xFFF1 Svet Sinteze, 0xFFF2 No God Amongst Men, 0xFFF3 AnniH8tion   (what src/discography.h DISCOG_TAG_* name: dialogue_music_start takes these)
  sound rows 0xFFE1 .. 0xFFE3 (the ADPCM entries the loop rows play)
A map whose index exists (b30: the stitched campaign music) gets the three entries merged in and the streams appended to music.bin (32 byte aligned, at its end). A map with no
index (d40: no campaign dialogue yet) gets an arena-only index and a music.bin that holds just these three streams. Running it again first removes its own entries and
truncates music.bin to where they began, so it is idempotent. Disc cost: about 3.1 + 3.1 + 3.7 MB. The index and the pak are replaced together (temp files, then os.replace).
Source files: assets_build/menu/dce_*.dcm (tools/import-discography.py); a song whose file is missing is left out. ffmpeg on PATH; wav2adpcm from KOS_BASE/utils/wav2adpcm.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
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
# short name (tools/import-discography.py SONGS) -> (DCM file, sound row tag, loop row tag); the order is the order of src/discography.h
SONGS = {
    "svet_sinteze": ("dce_svet_sinteze.dcm", 0xFFE1, 0xFFF1),
    "no_god": ("dce_no_god_amongst_men.dcm", 0xFFE2, 0xFFF2),
    "annih8tion": ("dce_annih8tion.dcm", 0xFFE3, 0xFFF3),
}
OUR_ENTRY_TAGS = {v[1] for v in SONGS.values()}
OUR_LOOP_TAGS = {v[2] for v in SONGS.values()}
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


def encode_song(dcm, ffmpeg, wav2adpcm, work):
    """(rate, mono AICA ADPCM bytes) of a song's DCM2: the L + R downmix, normalised and trimmed as convert_audio.py does."""
    data = Path(dcm).read_bytes()
    version, rate, loop, payload, offset = dcmfile.parse(data)
    work = Path(work)
    (work / "song.pcm").write_bytes(data[offset:offset + payload])
    subprocess.run([ffmpeg, "-v", "error", "-nostdin", "-y", "-f", "s16le", "-ar", str(rate), "-ac", "2", "-i", str(work / "song.pcm"), "-ac", "1", "-c:a", "pcm_s16le",
                    "-fflags", "+bitexact", "-flags:a", "+bitexact", str(work / "song.wav")], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run([wav2adpcm, "-n", "-t", str(work / "song.wav"), str(work / "song.adpcm")], check=True, capture_output=True)
    adpcm = (work / "song.adpcm").read_bytes()
    adpcm += b"\0" * (-len(adpcm) % 4)
    return rate, adpcm


def pack_map(audio, menu, ffmpeg, wav2adpcm):
    audio, menu = Path(audio), Path(menu)
    index_path, music_path = audio / "dialogue_index.bin", audio / "music.bin"
    index = index_path.read_bytes() if index_path.is_file() else None
    music = music_path.read_bytes() if index is not None and music_path.is_file() else b""
    if index is not None and not music_path.is_file():
        raise ValueError(f"{audio}: an index without music.bin")
    audio.mkdir(parents=True, exist_ok=True)
    streams, names = [], []
    for name, (file_name, sound_tag, loop_tag) in SONGS.items():
        if not (menu / file_name).is_file():
            continue
        with tempfile.TemporaryDirectory(dir=audio.parent) as work:
            rate, adpcm = encode_song(menu / file_name, ffmpeg, wav2adpcm, work)
        streams.append((sound_tag, loop_tag, rate, adpcm))
        names.append((name, len(adpcm)))
    if not streams:
        return None   # no song imported: nothing to add, and nothing touched (a build without the DISCOGRAPHY files still works)
    new_index, new_music = merge(index, music, streams)
    audio.mkdir(parents=True, exist_ok=True)
    tmp_index, tmp_music = audio / "dialogue_index.bin.tmp", audio / "music.bin.tmp"
    tmp_index.write_bytes(new_index)
    tmp_music.write_bytes(new_music)
    os.replace(tmp_music, music_path)
    os.replace(tmp_index, index_path)
    return names, len(new_music), index is None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", action="append", help=f"a host map (default: {', '.join(FIREFIGHT_HOSTS)})")
    parser.add_argument("--audio", action="append", help="an audio folder instead of assets_build/<map>/audio (repeatable)")
    parser.add_argument("--menu", type=Path, default=ROOT / "assets_build" / "menu")
    args = parser.parse_args(argv)
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg must be on PATH")
    from launcher import load
    try:
        wav2adpcm = find_wav2adpcm(load())
        folders = [Path(a) for a in args.audio] if args.audio else [ROOT / "assets_build" / m / "audio" for m in (args.map or FIREFIGHT_HOSTS)]
        for audio in folders:
            result = pack_map(audio, args.menu, ffmpeg, wav2adpcm)
            if result is None:
                print(f"{audio.parent.name}: no dce_*.dcm in {args.menu} (tools/import-discography.py), nothing added")
                continue
            names, size, fresh = result
            print(f"{audio.parent.name}: {', '.join(f'{n} {b} B' for n, b in names)}; music.bin {size} B ({'arena-only index' if fresh else 'merged into the campaign index'})")
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Discography pack failed: {exc}\n")


if __name__ == "__main__":
    main()
