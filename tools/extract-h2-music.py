#!/usr/bin/env python3
r"""Extract the Halo 2 main menu theme from the maintainer's own Halo 2 Xbox mainmenu.map into a DCM2 file for the DREAMCAST MAGIC viewer (tools/assets/dcmfile.py).

  python tools/extract-h2-music.py [--output assets_build/menu]

The Halo 2 main menu plays the looping sound sound\ui\main_menu_music\main_menu_music (lsnd): one track, in = snd! ...\menu_music\in, loop =
snd! ...\menu_music\loop, no out. Read off mainmenu.map 2026-10-23 (shared.map carries the same three tags):
  in    1 permutation  'end1_vox'                                                     29.69 s
  loop  4 permutations '15strings', 'mid_wmel', 'remem_wstrings', 'sadvox_piano'      56.49 / 35.39 / 75.51 / 149.94 s
Every permutation is one WMA v2 file (ASF container, 44100 Hz stereo, 128 kbps), decoded with ffmpeg's wmav2. The game picks loop permutations at
random; a file cannot, so this joins in, then the four loop permutations in tag order (346.98 s), and the whole file loops (loop byte 0).
Output: gallery_h2theme.dcm, PCM16 stereo 44100 Hz DCM2, about 61 MB. A failed decode never replaces a file (temp file, then os.replace).

Maps come from export/h2/maps (h2map.find_map; DCE_H2_MAPS may name more folders); a missing one is named with the exact extract command.
OpenCE has no Halo 2 anything: this is an asset for the user-requested viewer, never gameplay behaviour.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import dcmfile  # noqa: E402
import disc_profile  # noqa: E402  (the disc-space cuts, default none)
import h2map  # noqa: E402

RATE = 44100            # the source rate of the retail tracks
OUT_RATE = disc_profile.song_rate(RATE)   # what the DCM is baked at: RATE unless the gdrom profile's music_rates cut is on
OUTPUT = "gallery_h2theme.dcm"
MAP = "mainmenu.map"
LOOPING = r"sound\ui\main_menu_music\main_menu_music"
# Play order: the lsnd track's in sound, then its loop sound (each sound's permutations in tag order).
TAGS = (r"sound\ui\main_menu_music\menu_music\in", r"sound\ui\main_menu_music\menu_music\loop")
ASF_GUID = bytes.fromhex("3026b2758e66cf11a6d900aa0062ce6c")

# ---------------------------------------------------------------------------------------------------- Halo 2 Xbox sound reading
# Layout: XboxChaos Assembly src/Assembly/Plugins/Halo2/{snd!,ugh!}.xml field order; element sizes and the values below read off mainmenu.map
# 2026-10-23 (block address deltas, then checked by decoding every music permutation with ffmpeg).
# snd! (20 bytes): flags u16, class u8, sample rate u8 (1 = 44100), encoding u8 (0 mono, 1 stereo, 2 codec: the music, WMA), compression u8,
#   playback i16, first pitch range i16 (into the ugh! gestalt), pitch range count u8, scale u8, promotion u8, custom playback u8, extra info i16, i32.
# ugh! (one per map, the sound cache gestalt): tag blocks of (count i32, address u32) at 0x00 playbacks (56 B), 0x08 scales (20), 0x10 import
#   names (string id), 0x18 pitch range parameters (12), 0x20 pitch ranges (12), 0x28 permutations (16), 0x30 custom playbacks,
#   0x38 runtime permutation flags, 0x40 permutation chunks (12).
# pitch range (12 B): name i16, parameters i16, encoded permutation data i16, first runtime flag i16, first permutation i16, permutation count i16.
# permutation (16 B): import name index i16, encoded skip fraction i16, gain u8, permutation info index u8, language neutral time i16,
#   sample size u32, first chunk i16, chunk count i16.
# chunk (12 B): file offset u32 (a raw locator: the top two bits pick the map, as h2map.raw), size u32 (low 30 bits; the top bits are flags), runtime i32.
SND_RATES = {0: 22050, 1: 44100, 2: 32000}


def sound_permutations(mp, name):
    """snd! `name` -> (rate, encoding, [(permutation name, bytes of its chunks joined)]) of its first pitch range."""
    m = mp.m
    so = mp.tag_offset("snd!", name)
    rate_index, encoding = m[so + 3], m[so + 4]
    first_range, = struct.unpack_from("<h", m, so + 8)
    ugh = next(t for t in mp.tags if t[0] == "ugh!")
    go = mp.off(ugh[2])
    nn, no = mp.block(go, 0x10)
    npr, pro = mp.block(go, 0x20)
    npm, pmo = mp.block(go, 0x28)
    nch, cho = mp.block(go, 0x40)
    if not 0 <= first_range < npr:
        raise h2map.H2Error(f"{name}: pitch range {first_range} of {npr}")
    first_perm, perm_count = struct.unpack_from("<hh", m, pro + 12 * first_range + 8)
    out = []
    for p in range(first_perm, first_perm + perm_count):
        name_index, = struct.unpack_from("<h", m, pmo + 16 * p)
        first_chunk, chunk_count = struct.unpack_from("<hh", m, pmo + 16 * p + 12)
        if p >= npm or first_chunk + chunk_count > nch:
            raise h2map.H2Error(f"{name}: permutation {p} / chunks {first_chunk}+{chunk_count} past the gestalt")
        data = b""
        for c in range(first_chunk, first_chunk + chunk_count):
            locator, size = struct.unpack_from("<II", m, cho + 12 * c)
            data += mp.raw(locator, size & 0x3FFFFFFF)
        label = mp.sid(mp.u32(no + 4 * name_index)) if 0 <= name_index < nn else str(p)
        out.append((label, data))
    return SND_RATES.get(rate_index), encoding, out


# ---------------------------------------------------------------------------------------------------- decode + join
def decode_wma(data, ffmpeg, work):
    """One WMA permutation -> PCM16 stereo 44100 Hz bytes."""
    if data[:16] != ASF_GUID:
        raise ValueError("permutation is not an ASF (WMA) file")
    src, pcm = work / "perm.wma", work / "perm.pcm"
    src.write_bytes(data)
    subprocess.run([ffmpeg, "-v", "error", "-nostdin", "-y", "-i", str(src), *disc_profile.resample_args(OUT_RATE, RATE, disc_profile.ffmpeg_has_soxr(ffmpeg)),
                    "-ac", "2", "-f", "s16le", str(pcm)], check=True)
    out = pcm.read_bytes()
    if not out or len(out) % 4:
        raise ValueError("decode gave no whole stereo frames")
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    args = parser.parse_args(argv)
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg with the wmav2 decoder must be on PATH")
    mp = h2map.H2Map(h2map.require_maps(MAP)[MAP])
    mp.tag("lsnd", LOOPING)   # the menu's looping sound must be there (H2Error otherwise)
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output) as t:
        work = Path(t)
        pieces = []
        for tag in TAGS:
            rate, encoding, perms = sound_permutations(mp, tag)
            if rate != RATE or encoding != 2 or not perms:
                raise ValueError(f"{tag}: expected 44100 Hz codec (WMA) permutations, got {rate} Hz encoding {encoding}, {len(perms)} permutations")
            for label, data in perms:
                pieces.append(decode_wma(data, ffmpeg, work))
                print(f"{tag} '{label}': {len(pieces[-1]) / (OUT_RATE * 4):.2f} s", flush=True)
        data = dcmfile.pack(b"".join(pieces), OUT_RATE, loop_byte=0)
        tmp = work / OUTPUT
        tmp.write_bytes(data)
        os.replace(tmp, args.output / OUTPUT)
    disc_profile.write_record(args.output, "h2_music")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
    print(f"{args.output / OUTPUT}: {len(data)} bytes, {(len(data) - dcmfile.SECTOR) / (OUT_RATE * 4):.2f} s, loops whole")


if __name__ == "__main__":
    main()
