#!/usr/bin/env python3
"""Transcode bink/intro.bik (Halo intro) for Dreamcast playback with no CPU decoding at runtime.

  python tools/assets/convert_video.py [--name intro] [--fps 24] [--side 256] [--jobs N]

Every frame becomes a PowerVR texture: RGB565, twiddled, VQ (a 256-entry codebook per frame), square --side x --side,
stretched over the screen at playback (the converter squeezes the 4:3 picture into the square, the quad un-squeezes it).
Output (assets_build/a10/video/):
  <name>.vqv   'DCVV' | frames u32 | fps u32 | side u32 | frame_bytes u32 | frames x frame_bytes (2048 codebook + (side/2)^2 indices)
  <name>.pcm   16-bit signed little endian stereo, 22050 Hz (played through snd_stream; no ADPCM so no codec work either)
  <name>.json  frames, fps, side, frame_bytes, duration, audio rate/channels
Size at the defaults: 256x256 -> 18 KB per frame, ~430 KB/s from the CD; --side 512 doubles the quality and the rate."""
import json
import multiprocessing
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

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


def main(argv):
    def opt(k, d):
        return argv[argv.index(k) + 1] if k in argv else d
    name, fps, side = opt("--name", "intro"), int(opt("--fps", "24")), int(opt("--side", "256"))
    jobs = int(opt("--jobs", "0")) or None
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set")
    out = ht.ROOT / "assets_build" / "a10" / "video"
    out.mkdir(parents=True, exist_ok=True)
    for old in ("intro.m1v", "intro.adpcm"):   # earlier MPEG-1 experiment, no player exists for it
        (out / old).unlink(missing_ok=True)
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        src = t / f"{name}.bik"
        src.write_bytes(XIso(image).read_file(f"bink/{name}.bik"))
        frames = t / "frames"
        frames.mkdir()
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-an", "-vf",
                        f"fps={fps},scale={side}:{side}:flags=lanczos", str(frames / "%05d.png")], check=True)
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-vn", "-ar", str(AUDIO_RATE), "-ac", "2",
                        "-f", "s16le", str(out / f"{name}.pcm")], check=True)
        files = sorted(frames.glob("*.png"))
        with multiprocessing.Pool(jobs) as pool:
            blobs = pool.map(encode_frame, files, chunksize=4)
        probe = subprocess.run([shutil.which("ffprobe") or str(Path(ffmpeg).with_name("ffprobe")), "-v", "error", "-show_entries",
                                "format=duration", "-of", "csv=p=0", str(src)], capture_output=True, text=True).stdout.strip()
    frame_bytes = len(blobs[0])
    assert all(len(b) == frame_bytes for b in blobs) and frame_bytes % 32 == 0
    with open(out / f"{name}.vqv", "wb") as f:
        f.write(b"DCVV" + struct.pack("<4I", len(blobs), fps, side, frame_bytes))
        f.write(b"\0" * (32 - 20))
        for b in blobs:
            f.write(b)
    meta = dict(name=name, frames=len(blobs), fps=fps, side=side, frame_bytes=frame_bytes, duration=float(probe or 0),
                audio_rate=AUDIO_RATE, audio_channels=2, video_bytes=(out / f"{name}.vqv").stat().st_size,
                audio_bytes=(out / f"{name}.pcm").stat().st_size)
    (out / f"{name}.json").write_text(json.dumps(meta, indent=1))
    print(meta)


if __name__ == "__main__":
    multiprocessing.freeze_support()
    main(sys.argv[1:])
