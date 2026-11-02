#!/usr/bin/env python3
"""Transcode a named movie for Dreamcast playback with no CPU decoding at runtime.

  python tools/assets/convert_video.py [--name intro] [--fps 24] [--side 256] [--jobs N]
  python tools/assets/convert_video.py --name x10 --source /path/to/owned-capture.mp4

Original x10/x20/x30 are in-engine cinematics, not disc Bink movies. Without
--source their absent files produce an error; intro is never substituted.

Every frame becomes a PowerVR texture: RGB565, twiddled, VQ (a 256-entry codebook per frame), square --side x --side,
stretched over the screen at playback (the converter squeezes the 4:3 picture into the square, the quad un-squeezes it).
Output (assets_build/a10/video/):
  <name>.vqv   32-byte header: 'DCVV' | frames u32 | fps u32 | side u32 | frame_bytes u32 | reserved[12], then VQ frames
  <name>.pcm   16-bit signed little endian stereo, 22050 Hz (played through snd_stream; no ADPCM so no codec work either)
  <name>.json  frames, fps, side, frame_bytes, duration, audio rate/channels
Size at defaults: 256x256 -> 18 KB per frame, ~430 KB/s; 512 needs ~1.6 MB/s.
Conversion stages outputs first. A failed encode never replaces existing movie files.
"""
import argparse
import json
import multiprocessing
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import bake_limits  # total threads of all bakes <= cpu - reserve

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402
from xiso import XIso  # noqa: E402

AUDIO_RATE = 22050


def encode_frame(path):
    img = Image.open(path).convert("RGBA")
    px = cbm.pack_pixels(np.asarray(img), cbm.FMT_565)
    return cbm.vq_encode([px], cbm.FMT_565)


def movie_name(value):
    if not re.fullmatch(r"[a-z0-9_-]{1,31}", value):
        raise argparse.ArgumentTypeError("name must be 1..31 lowercase letters, digits, '_' or '-'")
    return value


def arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", type=movie_name, default="intro")
    parser.add_argument("--source", type=Path, help="local captured movie (required for original in-engine cinematics)")
    parser.add_argument("--fps", type=int, choices=range(1, 61), default=24)
    parser.add_argument("--side", type=int, choices=(16, 32, 64, 128, 256, 512), default=256)
    parser.add_argument("--jobs", type=int, default=0)
    parser.add_argument("--out", type=Path, default=ht.ROOT / "assets_build" / "a10" / "video")
    args = parser.parse_args(argv)
    if args.jobs < 0:
        parser.error("--jobs must be nonnegative")
    if args.source and not args.source.is_file():
        parser.error(f"source movie missing: {args.source}")
    return args


def main(argv):
    args = arguments(argv)
    name, fps, side = args.name, args.fps, args.side
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=f".{name}_", dir=out) as t:
        t = Path(t)
        src = args.source
        if src is None:
            disc = XIso(cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set"))
            try:
                src = t / f"{name}.bik"
                src.write_bytes(disc.read_file(f"bink/{name}.bik"))
            except FileNotFoundError:
                raise SystemExit(f"bink/{name}.bik absent on disc; supply --source for a captured in-engine cinematic") from None
            finally:
                disc.f.close()
        frames = t / "frames"
        frames.mkdir()
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-an", "-vf",
                        f"fps={fps},scale={side}:{side}:flags=lanczos", str(frames / "%05d.png")], check=True)
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-vn", "-ar", str(AUDIO_RATE), "-ac", "2",
                        "-f", "s16le", str(t / f"{name}.pcm")], check=True)
        files = sorted(frames.glob("*.png"))
        frame_bytes = 2048 + (side // 2) ** 2
        audio_bytes = (t / f"{name}.pcm").stat().st_size
        if not files or not audio_bytes or audio_bytes % 4:
            raise ValueError("movie needs nonempty video and stereo PCM audio")
        with multiprocessing.Pool(args.jobs or bake_limits.worker_threads()) as pool, (t / f"{name}.vqv").open("wb") as f:
            f.write(b"DCVV" + struct.pack("<4I12x", len(files), fps, side, frame_bytes))
            # Consume each result while encoding; don't retain the whole movie in RAM.
            for blob in pool.imap(encode_frame, files, chunksize=4):
                if len(blob) != frame_bytes:
                    raise ValueError(f"wrong VQ frame size: {len(blob)} != {frame_bytes}")
                f.write(blob)
        meta = dict(name=name, frames=len(files), fps=fps, side=side, frame_bytes=frame_bytes,
                    duration=len(files) / fps, audio_rate=AUDIO_RATE, audio_channels=2,
                    source=args.source.name if args.source else f"bink/{name}.bik",
                    video_bytes=(t / f"{name}.vqv").stat().st_size, audio_bytes=audio_bytes)
        (t / f"{name}.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
        for suffix in ("vqv", "pcm", "json"):
            (t / f"{name}.{suffix}").replace(out / f"{name}.{suffix}")
    print(meta)


if __name__ == "__main__":
    multiprocessing.freeze_support()
    bake_limits.apply()   # BelowNormal and the thread share when run alone
    main(sys.argv[1:])
