#!/usr/bin/env python3
"""The music of the credits roll (src/credits.h): the audio track of the Xbox credits movie bink/credits.bik.

  python tools/assets/export_credits_audio.py [--map d40] [--source credits.bik]

OpenCE plays bink/credits.bik past the last level (main.c:1934 main_roll_credits, attract_mode.c:222 game_end_credits_start). The Dreamcast draws the
picture in engine (src/credits_play.c) and streams only the sound: <map>/audio/credits.dcm (staged to the ROOT of every disc by build_map.stage_credits), DCM1 like the title music (16-byte header 'DCM1' | 22050 |
loop byte 0 | payload bytes, then 22.05 kHz stereo signed 16-bit little endian PCM), played once. About 15 MB for the movie's 2:55. Only the last campaign
map (d40) carries it. A failed decode never replaces an existing file.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import disc_profile  # noqa: E402  (the disc-space cuts, default none)
import halotags as ht  # noqa: E402
from xiso import XIso  # noqa: E402

RATE = 22050            # the default: the quality raise to 44100 (the movie's own rate) is the --rate flag, off until the user says (+15.4 MB on disc 2)
CREDITS_RATES = (22050, 44100)


def dcm1(pcm, rate=RATE):
    if not pcm or len(pcm) % 4:
        raise ValueError("credits audio needs nonempty stereo PCM")
    return struct.pack("<4sIII", b"DCM1", rate, 0, len(pcm)) + pcm


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="d40")
    parser.add_argument("--source", type=Path, help="a local copy of credits.bik (default: read from HALO_XISO)")
    parser.add_argument("--rate", type=int, default=RATE, choices=CREDITS_RATES, help="sample rate of credits.dcm (default 22050; 44100 = the movie's rate, twice the size)")
    args = parser.parse_args(argv)
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    out = ht.ROOT / "assets_build" / args.map / "audio"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".credits_", dir=out) as t:
        t = Path(t)
        src = args.source
        if src is None:
            disc = XIso(cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set"))
            try:
                src = t / "credits.bik"
                src.write_bytes(disc.read_file("bink/credits.bik"))
            finally:
                disc.f.close()
        pcm = t / "credits.pcm"
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-vn", *disc_profile.resample_args(args.rate, 44100, disc_profile.ffmpeg_has_soxr(ffmpeg)),
                        "-ac", "2", "-f", "s16le", str(pcm)], check=True)
        data = dcm1(pcm.read_bytes(), args.rate)
        tmp = t / "credits.dcm"
        tmp.write_bytes(data)
        os.replace(tmp, out / "credits.dcm")
    disc_profile.write_record(out, "credits")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
    print(f"{args.map}: audio/credits.dcm {len(data)} bytes ({(len(data) - 16) / (args.rate * 4):.1f} s)")


if __name__ == "__main__":
    main()
