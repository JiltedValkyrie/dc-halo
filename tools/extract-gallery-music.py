#!/usr/bin/env python3
r"""Extract the DREAMCAST MAGIC viewer's songs from the maintainer's Halo CE Xbox disc into DCM2 files (tools/assets/dcmfile.py, src/musicstream.h).

  python tools/extract-gallery-music.py night --pieces 2 [--output assets_build/menu]
  python tools/extract-gallery-music.py opening --pieces 1   (also: long, ending; one tag each)

night = "Under Cover of Night". The retail game plays it as two one-shot tags (sound\music\misc\night_trvl in a50 and c40, 117.71 s, byte identical in both;
night_trvl_lite in c40, 105.39 s; both 44100 Hz stereo Xbox ADPCM). Whether the OST song is the first piece alone or both joined (223.1 s against the OST's 3:41) is
the maintainer's call after listening (<scratch>/gallery_music/FINDINGS.md), so --pieces has no default. Output: gallery_night.dcm, PCM16 stereo 44100 Hz, the whole
file loops (loop byte 0): 20.8 MB (1 piece) or 39.4 MB (2 pieces) per disc, in the disc root next to music.dat (src/audio.c track 1). A failed decode never replaces a file.
the maintainer's three more (2026-10-23, census in <scratch>/gallery_music/census.json; one tag each, 44100 Hz stereo Xbox ADPCM): opening = a10's
sound\sinomatixx\x10_music01 (114.30 s, the opening cutscene), long = d40's sound\music\misc\long (160.68 s), ending = d40's
sound\sinomatixx_music\x70_music (167.70 s, the ending cutscene): gallery_opening / gallery_long / gallery_ending.dcm, about 20 / 28 / 30 MB per disc (tracks 2-4).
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
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import dcmfile  # noqa: E402
import disc_profile  # noqa: E402  (the disc-space cuts, default none)

RATE = 44100            # the source rate of the retail tracks
OUT_RATE = disc_profile.song_rate(RATE)   # what the DCM is baked at: RATE unless the gdrom profile's music_rates cut is on
# track -> (output name, [(map, sound tag) in play order])
TRACKS = {
    "night": ("gallery_night.dcm", [("a50", r"sound\music\misc\night_trvl"), ("c40", r"sound\music\misc\night_trvl_lite")]),
    "opening": ("gallery_opening.dcm", [("a10", r"sound\sinomatixx\x10_music01")]),
    "long": ("gallery_long.dcm", [("d40", r"sound\music\misc\long")]),
    "ending": ("gallery_ending.dcm", [("d40", r"sound\sinomatixx_music\x70_music")]),
}


def xbox_wav(data, rate, channels):
    """Xbox ADPCM (IMA, 64 samples per 36 * channels byte block) in a WAV for ffmpeg."""
    align = 36 * channels
    fmt = struct.pack("<HHIIHHHH", 0x69, channels, rate, rate * align // 64, align, 4, 2, 64)
    body = b"WAVEfmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", len(body)) + body


def join(pieces):
    """The PCM of the pieces back to back; every piece must be whole stereo frames."""
    if not pieces or any(not p or len(p) % 4 for p in pieces):
        raise ValueError("every piece needs whole stereo PCM16 frames")
    return b"".join(pieces)


def decode_piece(maps, name, tag, ffmpeg, work):
    from halomap import version_chain
    m = maps[name]
    sound = next((s for s in m.sounds() if s["name"] == tag), None)
    if sound is None:
        raise ValueError(f"{tag} is not in {name}.map")
    if sound["rate"] != RATE or sound["channels"] != 2 or sound["compression"] != 1:
        raise ValueError(f"{tag}: expected 44100 Hz stereo Xbox ADPCM, got {sound['rate']} Hz {sound['channels']} ch compression {sound['compression']}")
    chunks = version_chain(sound["ranges"][0], 0)
    raw = b"".join(m.data[p["file_offset"]:p["file_offset"] + p["size"]] for p in chunks)
    if not raw or len(raw) % 72:
        raise ValueError(f"{tag}: the chunks are not whole ADPCM blocks")
    wav = work / "piece.wav"
    wav.write_bytes(xbox_wav(raw, RATE, 2))
    pcm = work / "piece.pcm"
    subprocess.run([ffmpeg, "-v", "error", "-nostdin", "-y", "-i", str(wav), *disc_profile.resample_args(OUT_RATE, RATE, disc_profile.ffmpeg_has_soxr(ffmpeg)),
                    "-ac", "2", "-f", "s16le", str(pcm)], check=True)
    return pcm.read_bytes()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("track", choices=sorted(TRACKS))
    parser.add_argument("--pieces", type=int, choices=(1, 2), required=True, help="how many of the track's tags to join (see the module note: the user decides)")
    parser.add_argument("--source", help="Xbox XISO (default HALO_XISO of the launcher setup)")
    parser.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    args = parser.parse_args(argv)
    from halomap import HaloMap
    from xiso import XIso
    if args.source:
        image = args.source
    else:
        from launcher import load
        image = load().get("HALO_XISO")
    if not image:
        parser.error("Set HALO_XISO in launcher setup or pass --source")
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg with adpcm_ima_xbox decoder must be on PATH")
    name, tags = TRACKS[args.track]
    tags = tags[:args.pieces]
    args.output.mkdir(parents=True, exist_ok=True)
    iso = XIso(image)
    maps = {}
    with tempfile.TemporaryDirectory(dir=args.output) as t:
        work = Path(t)
        pieces = []
        for map_name, tag in tags:
            if map_name not in maps:
                maps[map_name] = HaloMap(iso.read_file(f"maps/{map_name}.map"))
            pieces.append(decode_piece(maps, map_name, tag, ffmpeg, work))
            print(f"{tag} ({map_name}): {len(pieces[-1]) / (OUT_RATE * 4):.2f} s", flush=True)
        data = dcmfile.pack(join(pieces), OUT_RATE, loop_byte=0)
        tmp = work / name
        tmp.write_bytes(data)
        os.replace(tmp, args.output / name)
    disc_profile.write_record(args.output, "gallery_music")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
    print(f"{args.output / name}: {len(data)} bytes, {(len(data) - dcmfile.SECTOR) / (OUT_RATE * 4):.2f} s, loops whole")


if __name__ == "__main__":
    main()
