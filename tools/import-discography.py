#!/usr/bin/env python3
r"""Import the DC EVOLVED songs of the DISCOGRAPHY menu (src/discography.h) into DCM2 files (tools/assets/dcmfile.py, src/musicstream.h).

  python tools/import-discography.py [--output assets_build/menu] [--rate 32000] [--only no_god]

Each song's source file comes from a config key, never from the repo: config/config.local (git-ignored) or an environment variable of the same name,
the way HALO_XISO and HALO2_XISO do. The key holds the full path of ONE WAV file (any rate, stereo or mono, PCM16 or float: ffmpeg decodes it):

  DISCOGRAPHY_NO_GOD         No God Amongst Men (Grimfel)

Svet Sinteze and AnniH8tion left the game on 2026-10-27 (her ruling: OUTPOST's fights play her own songs, tools/assets/outpost_music.py, which also makes the OUTPOST album).

Output: dce_no_god_amongst_men.dcm, PCM16 stereo at RATE (32000 Hz, the lead's call 2026-10-24: 24.9 MB), the whole file loops (loop byte 0), the payload on a disc
sector. It goes in the disc root of disc 2 next to music.dat (tools/stage_discs.py ROOT_ONE_DISC, tools/disc_sort.py ROOT_STREAMS); FIREFIGHT's fight copy is made from it by
tools/assets/outpost_music.py. A key that is not set skips its song (the menu hides a song whose file is not on the disc); a failed decode never replaces
a file. Only the game titles are printed or stored: no source path, file name or user name reaches the output, the log or the DCM header.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import dcmfile  # noqa: E402
import disc_profile  # noqa: E402  (the disc-space cuts, default none)

RATE = disc_profile.song_rate(32000)   # 32000; the gdrom profile's music_rates cut: 22050 (tools/assets/disc_profile.py)
# short name -> (config key, output file, game title); src/discography.h lists the same output files (tests/test_discography.py pins that)
SONGS = {
    "no_god": ("DISCOGRAPHY_NO_GOD", "dce_no_god_amongst_men.dcm", "No God Amongst Men"),
}


def source_of(key, config):
    """The configured source path of a key: the environment wins over config.local; None when unset or empty."""
    value = os.environ.get(key) or config.get(key)
    return value.strip() if value and value.strip() else None


def decode(source, rate, ffmpeg, work):
    """The PCM16 stereo bytes of the source at `rate` (whole stereo frames)."""
    out = Path(work) / "song.pcm"
    subprocess.run([ffmpeg, "-v", "error", "-nostdin", "-y", "-i", str(source), "-vn", *disc_profile.resample_args(rate, 32000, disc_profile.ffmpeg_has_soxr(ffmpeg)),
                    "-ac", "2", "-f", "s16le", str(out)], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    pcm = out.read_bytes()
    if not pcm or len(pcm) % 4:
        raise ValueError("decoded audio is empty or not whole stereo frames")
    return pcm


def import_song(name, config, output, rate, ffmpeg):
    """Writes the song's DCM2 into `output`; returns (title, bytes, seconds) or None when its key is unset."""
    key, file_name, title = SONGS[name]
    source = source_of(key, config)
    if source is None:
        return None
    if not Path(source).is_file():
        raise ValueError(f"{title}: the file named by {key} does not exist")
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as work:
        pcm = decode(source, rate, ffmpeg, work)
        data = dcmfile.pack(pcm, rate, loop_byte=0)
        tmp = Path(work) / file_name
        tmp.write_bytes(data)
        os.replace(tmp, output / file_name)
    disc_profile.write_record(output, "discography")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
    return title, len(data), len(pcm) / (rate * 4)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    parser.add_argument("--rate", type=int, choices=dcmfile.RATES, default=RATE)
    parser.add_argument("--only", choices=sorted(SONGS), action="append", help="import only this song (repeatable)")
    args = parser.parse_args(argv)
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg must be on PATH")
    from launcher import load
    config = load()
    done = 0
    for name in args.only or SONGS:
        try:
            result = import_song(name, config, args.output, args.rate, ffmpeg)
        except (OSError, ValueError, subprocess.CalledProcessError) as exc:
            parser.exit(1, f"Import failed for {SONGS[name][2]}: {exc}\n")
        if result is None:
            print(f"{SONGS[name][2]}: {SONGS[name][0]} is not set, skipped")
            continue
        title, size, seconds = result
        print(f"{title}: {SONGS[name][1]}, {size} bytes ({size / 1048576:.1f} MiB), {seconds:.2f} s at {args.rate} Hz")
        done += 1
    if not done:
        parser.exit(1, "No song imported: set the DISCOGRAPHY_* keys in config/config.local (see config/paths.example.cfg)\n")


if __name__ == "__main__":
    main()
