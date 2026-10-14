#!/usr/bin/env python3
"""Transcode bink/intro.bik (Halo intro) from the user's disc for Dreamcast playback.

  python tools/assets/convert_video.py [--name intro] [--fps 24 (MPEG-1 allows 23.976,24,25,29.97,30,50,59.94,60)] [--size 320x240]

Output (assets_build/a10/video/): <name>.m1v  MPEG-1 video only (no B-frames, closed GOP, ~900 kbit/s)
                                  <name>.adpcm AICA 4-bit ADPCM stereo (KOS wav2adpcm -i, 22050 Hz), 32B aligned
                                  <name>.json  fps/size/duration/audio rate (the engine syncs video to the audio clock)
Needs ffmpeg with the Bink decoders (stock builds have them) and KOS wav2adpcm (KOS_BASE in config/config.local)."""
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
from xiso import XIso  # noqa: E402


def main(argv):
    def opt(k, d):
        return argv[argv.index(k) + 1] if k in argv else d
    name, fps, size = opt("--name", "intro"), int(opt("--fps", "24")), opt("--size", "320x240")
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    wav2adpcm = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not wav2adpcm.exists():
        wav2adpcm = wav2adpcm.with_suffix("")
    out = ht.ROOT / "assets_build" / "a10" / "video"
    out.mkdir(parents=True, exist_ok=True)
    image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set")
    rate = 22050
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        src = t / f"{name}.bik"
        src.write_bytes(XIso(image).read_file(f"bink/{name}.bik"))
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-an", "-vf", f"scale={size.replace('x', ':')}:flags=lanczos,fps={fps}",
                        "-c:v", "mpeg1video", "-b:v", "900k", "-maxrate", "1100k", "-bufsize", "300k", "-g", str(fps),
                        "-bf", "0", "-f", "mpeg1video", str(out / f"{name}.m1v")], check=True)
        wav = t / "a.wav"
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(src), "-vn", "-ar", str(rate), "-ac", "2", "-c:a", "pcm_s16le", str(wav)], check=True)
        subprocess.run([str(wav2adpcm), "-n", "-i", "-t", str(wav), str(out / f"{name}.adpcm")], check=True, capture_output=True)
        probe = subprocess.run([shutil.which("ffprobe") or str(Path(ffmpeg).with_name("ffprobe")), "-v", "error", "-show_entries", "format=duration",
                                "-of", "csv=p=0", str(src)], capture_output=True, text=True).stdout.strip()
    meta = dict(name=name, fps=fps, size=size, audio_rate=rate, audio_channels=2, duration=float(probe or 0),
                video_bytes=(out / f"{name}.m1v").stat().st_size, audio_bytes=(out / f"{name}.adpcm").stat().st_size)
    (out / f"{name}.json").write_text(json.dumps(meta, indent=1))
    print(meta)


if __name__ == "__main__":
    main(sys.argv[1:])
