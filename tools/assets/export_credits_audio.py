#!/usr/bin/env python3
"""The music of the credits roll (src/credits.h): the audio track of the Xbox credits movie bink/credits.bik.

  python tools/assets/export_credits_audio.py [--map d40] [--source credits.bik]
  python tools/assets/export_credits_audio.py --multiplayer [--source credits_60.bik]

OpenCE plays bink/credits.bik past the last level (main.c:1934 main_roll_credits, attract_mode.c:222 game_end_credits_start). The Dreamcast draws the
picture in engine (src/credits_play.c) and streams only the sound: <map>/audio/credits.dcm (staged to the ROOT of every disc by build_map.stage_credits), DCM1 like the title music (16-byte header 'DCM1' | 22050 |
loop byte 0 | payload bytes, then 22.05 kHz stereo signed 16-bit little endian PCM), played once. About 15 MB for the movie's 2:55. Only the last campaign
map (d40) carries it. A failed decode never replaces an existing file.

--multiplayer: the MULTIPLAYER roll plays the audio of the Halo 2 credits movie
(bink/credits_60.bik on HALO2_XISO, an XISO or an extracted folder) cut at 175 s with a
2 s fade out, the length of the campaign roll, so the file is the same size. It is
written next to the campaign file as credits_mp.dcm. tools/stage_discs.py puts it on the
image of both halves under that name (the multiplayer program tries it first) and on the
MULTIPLAYER-only disc as credits.dcm.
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

RATE = 22050            # the default: the quality raise to 44100 (the movie's own rate) is the --rate flag, off until requested (+15.4 MB on disc 2)
CREDITS_RATES = (22050, 44100)
MP_SOURCE = "bink/credits_60.bik"   # the Halo 2 credits movie on the Halo 2 disc
MP_FILE = "credits_mp.dcm"
MP_SECONDS = 175                    # the campaign roll's length
MP_FADE = 2                         # seconds of fade out at the end of the cut


def dcm1(pcm, rate=RATE):
    if not pcm or len(pcm) % 4:
        raise ValueError("credits audio needs nonempty stereo PCM")
    return struct.pack("<4sIII", b"DCM1", rate, 0, len(pcm)) + pcm


def read_source(spec, name, t):
    """The movie `name` from the disc `spec` (an XISO image or a folder), into the folder `t`."""
    folder = Path(spec)
    out = t / Path(name).name
    if folder.is_dir():
        out.write_bytes((folder / name).read_bytes())
        return out
    disc = XIso(spec)
    try:
        out.write_bytes(disc.read_file(name))
    finally:
        disc.f.close()
    return out


def filter_args(resample, seconds, fade):
    """The ffmpeg arguments for the MULTIPLAYER cut: stop after `seconds`, fade the last `fade`
    seconds out. One -af only: the resampler's filter (when it has one) goes first."""
    fade_filter = f"afade=t=out:st={seconds - fade}:d={fade}"
    if "-af" in resample:
        at = resample.index("-af")
        resample = resample[:at + 1] + [resample[at + 1] + "," + fade_filter] + resample[at + 2:]
    else:
        resample = resample + ["-af", fade_filter]
    return ["-t", str(seconds)] + resample


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="d40")
    parser.add_argument("--source", type=Path, help="a local copy of credits.bik (default: read from HALO_XISO)")
    parser.add_argument("--multiplayer", action="store_true",
                        help="the MULTIPLAYER roll's music: Halo 2 credits audio, 175 s, 2 s fade")
    parser.add_argument("--rate", type=int, default=RATE, choices=CREDITS_RATES, help="sample rate of credits.dcm (default 22050; 44100 = the movie's rate, twice the size)")
    args = parser.parse_args(argv)
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    out = ht.ROOT / "assets_build" / args.map / "audio"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".credits_", dir=out) as t:
        t = Path(t)
        src = args.source
        if src is None and args.multiplayer:
            disc = cfg.get("HALO2_XISO") or sys.exit("HALO2_XISO not set")
            src = read_source(disc, MP_SOURCE, t)
        elif src is None:
            disc = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set")
            src = read_source(disc, "bink/credits.bik", t)
        pcm = t / "credits.pcm"
        soxr = disc_profile.ffmpeg_has_soxr(ffmpeg)
        resample = disc_profile.resample_args(args.rate, 44100, soxr)
        audio = filter_args(resample, MP_SECONDS, MP_FADE) if args.multiplayer else resample
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-vn", *audio,
                        "-ac", "2", "-f", "s16le", str(pcm)], check=True)
        data = dcm1(pcm.read_bytes(), args.rate)
        name = MP_FILE if args.multiplayer else "credits.dcm"
        tmp = t / name
        tmp.write_bytes(data)
        os.replace(tmp, out / name)
    disc_profile.write_record(out, "credits")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
    seconds = (len(data) - 16) / (args.rate * 4)
    print(f"{args.map}: audio/{name} {len(data)} bytes ({seconds:.1f} s)")


if __name__ == "__main__":
    main()
