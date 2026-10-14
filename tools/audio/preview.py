#!/usr/bin/env python3
"""Decode converted Dreamcast audio back to WAV so you can listen to it.
  python tools/audio/preview.py <substring-of-sound-name> [max-files]
Writes assets_build/audio/preview/*.wav (private, git-ignored). AICA ADPCM = YMZ280B ADPCM, low nibble first."""
import array
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
AUDIO = ROOT / "assets_build" / "audio"
STEP = (230, 230, 230, 230, 307, 409, 512, 614)


def decode_aica(data, channels):
    """headerless AICA ADPCM -> interleaved PCM16.
    Mono: low nibble first. Stereo (wav2adpcm -i): every byte holds one sample of each channel, left in the high nibble."""
    hist = [0] * channels
    step = [127] * channels
    out = array.array("h")

    def one(c, nib):
        delta = ((nib & 7) * 2 + 1) * step[c] >> 3
        hist[c] = max(-32768, min(32767, hist[c] + (-delta if nib & 8 else delta)))
        step[c] = max(127, min(24576, step[c] * STEP[nib & 7] >> 8))
        return hist[c]

    for byte in data:
        if channels == 2:
            out.append(one(0, byte >> 4))
            out.append(one(1, byte & 15))
        else:
            out.append(one(0, byte & 15))
            out.append(one(0, byte >> 4))
    return out


def write_wav(path, pcm, rate, channels):
    raw = pcm.tobytes()
    path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(raw)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * 2 * channels, 2 * channels, 16) + b"data" + struct.pack("<I", len(raw)) + raw)


if __name__ == "__main__":
    pick = sys.argv[1] if len(sys.argv) > 1 else "music"
    limit = int(sys.argv[2]) if len(sys.argv) > 2 else 5
    manifest = json.loads((AUDIO / "audio_manifest.json").read_text(encoding="utf-8"))
    out = AUDIO / "preview"
    out.mkdir(exist_ok=True)
    paks = {}
    n = 0
    for e in manifest["entries"]:
        if pick.lower() not in e["sound"].lower():
            continue
        blob = paks.setdefault(e["pak"], (AUDIO / f"{e['pak']}.bin").read_bytes())
        pcm = decode_aica(blob[e["offset"]:e["offset"] + e["size"]], e["channels"])
        name = e["sound"].replace("\\", "_") + "_" + e["perm"] + ".wav"
        write_wav(out / name, pcm, e["rate"], e["channels"])
        print(name, f"{len(pcm) // e['channels'] / e['rate']:.1f}s rms={e['rms']}")
        n += 1
        if n >= limit:
            break
