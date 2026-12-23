#!/usr/bin/env python3
"""Extract title music/UI sounds from the maintainer's Halo CE Xbox disc.

Format reference: https://github.com/SnowyMouse/invader (HEK sound/map structs).
Only generated, git-ignored files contain game data. FFmpeg decodes Xbox IMA.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from launcher import load
import dcmfile
import disc_profile  # the disc-space cuts (default none)


MUSIC_RATE = disc_profile.song_rate(44100)   # 44100 unless the gdrom profile's music_rates cut is on (22050, tools/assets/disc_profile.py). The retail rate of sound\music\title1 (44100 Hz stereo); the title music was resampled to 22050 Hz until 2026-10-22. The three menu sounds stay 22050 Hz mono.


def checked_slice(data, offset, size):
    if offset < 0 or size < 0 or offset + size > len(data):
        raise ValueError("Disc/map contains an out-of-range reference")
    return data[offset:offset + size]


def read_ui(source):
    if source.is_dir():
        candidates = [p for p in source.rglob("*") if p.name.lower() == "ui.map"]
        if len(candidates) != 1:
            raise ValueError("Expected exactly one ui.map in extracted disc")
        return candidates[0].read_bytes()
    if source.suffix.lower() == ".map":
        return source.read_bytes()
    with source.open("rb") as disc:
        length = source.stat().st_size

        def read(offset, size):
            if offset < 0 or size < 0 or offset + size > length:
                raise ValueError("XISO entry outside disc")
            disc.seek(offset)
            data = disc.read(size)
            if len(data) != size:
                raise ValueError("Truncated disc")
            return data

        for base in (0, 0x18300000, 0xFD90000, 0x2080000):
            if base + 33 * 2048 > length:
                continue
            header = read(base + 32 * 2048, 2048)
            if header[:20] == b"MICROSOFT*XBOX*MEDIA":
                break
        else:
            raise ValueError("No Xbox filesystem found; supply XISO or extracted ui.map")
        sector, size = struct.unpack_from("<II", header, 20)
        for wanted in ("maps", "ui.map"):
            if size > 16 * 1024 * 1024:
                raise ValueError("Unreasonable XISO directory size")
            directory = read(base + sector * 2048, size)
            pending, visited, found = [0], set(), None
            while pending:
                off = pending.pop()
                if off in visited:
                    raise ValueError("Cyclic XISO directory")
                visited.add(off)
                left, right, sec, count, attr, n = struct.unpack(
                    "<HHIIBB", checked_slice(directory, off, 14))
                name = checked_slice(directory, off + 14, n).decode("ascii")
                if name.lower() == wanted:
                    found = sec, count, attr
                    break
                pending.extend(p * 4 for p in (left, right) if p)
            if found is None:
                raise ValueError(f"Disc missing {wanted}")
            sector, size, attr = found
            if bool(attr & 16) != (wanted == "maps"):
                raise ValueError("Unexpected XISO entry type")
        if size > 64 * 1024 * 1024:
            raise ValueError("Unexpectedly large Xbox ui.map")
        return read(base + sector * 2048, size)


class XboxMap:
    def __init__(self, raw):
        header = checked_slice(raw, 0, 2048)
        if header[:4] != b"daeh" or struct.unpack_from("<I", header, 4)[0] != 5:
            raise ValueError("Only retail Halo CE Xbox maps are supported")
        expected, _, tag_offset = struct.unpack_from("<III", header, 8)
        if not 2048 < expected <= 64 * 1024 * 1024:
            raise ValueError("Invalid UI map size")
        # Xbox cache files can also be supplied already decompressed.
        if len(raw) == expected:
            self.data = raw
        else:
            dec = zlib.decompressobj()
            body = dec.decompress(raw[2048:], expected - 2048 + 1)
            if not dec.eof or len(body) != expected - 2048:
                raise ValueError("Invalid compressed Xbox UI map")
            self.data = header + body
        self.bias = 0x803A6000 - tag_offset
        array, _, _, count = self.unpack("<4I", tag_offset)
        if count > 65535:
            raise ValueError("Invalid tag count")
        self.tags = {}
        for i in range(count):
            cls, _, _, _, name, data = self.unpack("<6I", array - self.bias + i * 32)
            start = name - self.bias
            end = self.data.find(b"\0", start, min(start + 1024, len(self.data)))
            if start < 0 or end < start:
                raise ValueError("Invalid tag path")
            path = self.data[start:end].decode("latin1")
            self.tags[(cls.to_bytes(4, "big"), path)] = data - self.bias

    def unpack(self, fmt, offset):
        return struct.unpack(fmt, checked_slice(self.data, offset, struct.calcsize(fmt)))

    def sound(self, path, permutation=None):
        tag = self.tags[(b"snd!", path)]
        rate = self.unpack("<H", tag + 6)[0]
        channels, codec = self.unpack("<HH", tag + 108)
        if rate not in (0, 1) or channels not in (0, 1) or codec != 1:
            raise ValueError("Expected Xbox ADPCM sound")
        ranges, pointer = self.unpack("<II", tag + 152)
        if ranges != 1:
            raise ValueError("Expected one title sound pitch range")
        pitch = pointer - self.bias
        actual = self.unpack("<H", pitch + 44)[0]
        count, pointer = self.unpack("<II", pitch + 60)
        array = pointer - self.bias
        if not 0 < actual <= count <= 32767:
            raise ValueError("Invalid sound permutation count")
        index = None
        for i in range(actual):
            name = checked_slice(self.data, array + i * 124, 32).split(b"\0")[0].decode("latin1")
            if permutation is None or name == permutation:
                index = i
                break
        if index is None:
            raise ValueError(f"Missing music permutation: {permutation}")
        chunks, seen = [], set()
        while index != -1:
            if index in seen or not 0 <= index < count:
                raise ValueError("Invalid/cyclic sound permutation chain")
            seen.add(index)
            off = array + index * 124
            encoding, next_index = self.unpack("<Hh", off + 40)
            size, flags, file_offset = self.unpack("<III", off + 64)
            if encoding != 1 or flags or size % (36 * (channels + 1)):
                raise ValueError("Invalid Xbox ADPCM sample block")
            chunks.append(checked_slice(self.data, file_offset, size))
            index = next_index
        return b"".join(chunks), (22050, 44100)[rate], channels + 1


def xbox_wav(data, rate, channels):
    align = 36 * channels
    fmt = struct.pack("<HHIIHHHH", 0x69, channels, rate, rate * align // 64,
                      align, 4, 2, 64)
    body = b"WAVEfmt " + struct.pack("<I", len(fmt)) + fmt
    body += b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", len(body)) + body


def extract(source, output, ffmpeg):
    raw = read_ui(source)
    sig = disc_profile.signature()
    fingerprint = hashlib.sha256(raw + Path(__file__).read_bytes() + (b"" if sig == "full" else sig.encode())).hexdigest()   # another disc profile re-extracts
    manifest = output / "audio-manifest.json"
    if manifest.exists():
        old = json.loads(manifest.read_text())
        if old.get("fingerprint") == fingerprint and all(
            (output / f).is_file() and hashlib.sha256((output / f).read_bytes()).hexdigest() == digest
            for f, digest in old.get("files", {}).items()
        ) and len(old.get("files", {})) == 4:
            print("Menu audio up to date")
            return
    game = XboxMap(raw)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as work:
        work = Path(work)
        soxr = disc_profile.ffmpeg_has_soxr(ffmpeg)
        def convert(path, permutation=None, stereo=True, rate=22050, song=False):
            data, rate, channels = game.sound(path, permutation)
            want = disc_profile.song_rate(rate) if song else rate   # the source rate, as this function always used; only the title music is lowered, by the music_rates cut
            source_wav = work / "source.wav"
            source_wav.write_bytes(xbox_wav(data, rate, channels))
            decoded = work / "decoded.pcm"
            subprocess.run([ffmpeg, "-v", "error", "-nostdin", "-y", "-i", str(source_wav),
                            "-ac", "2" if stereo else "1", *disc_profile.resample_args(want, rate, soxr),
                            "-f", "s16le", str(decoded)], check=True)
            pcm = decoded.read_bytes()
            if not pcm or len(pcm) % (4 if stereo else 2):
                raise ValueError("Invalid decoded audio")
            return pcm
        intro = convert(r"sound\music\title1\in", rate=MUSIC_RATE, song=True)
        theme = convert(r"sound\music\title1\loops", "halo_orig_title", rate=MUSIC_RATE, song=True)
        # DCM2 (tools/assets/dcmfile.py, src/musicstream.h): stereo signed LE PCM16 at MUSIC_RATE Hz, the payload on a disc sector; the intro once, then the theme from the
        # loop byte for ever. A DCM1 file made before 2026-10-22 (16 byte header, 22050 Hz before that) still plays.
        files = {"music.dat": dcmfile.pack(intro + theme, MUSIC_RATE, loop_byte=len(intro))}
        for name in ("cursor", "forward", "back"):
            files[name + ".pcm"] = convert("sound\\sfx\\ui\\" + name, stereo=False)
        for name, data in files.items():
            tmp = work / name
            tmp.write_bytes(data)
            os.replace(tmp, output / name)
        result = {"fingerprint": fingerprint,
                  "intro_seconds": len(intro) / (MUSIC_RATE * 4),
                  "loop_seconds": len(theme) / (MUSIC_RATE * 4),
                  "files": {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}}
        manifest.write_text(json.dumps(result, indent=2) + "\n")
        disc_profile.write_record(output, "menu_music")   # PC only: verify_build_inputs refuses a disc whose songs were baked with another profile
        print(f"Extracted chant ({result['intro_seconds']:.1f}s), Halo theme "
              f"({result['loop_seconds']:.1f}s), and three menu sounds")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", help="Xbox XISO, extracted disc directory, or ui.map")
    parser.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    args = parser.parse_args()
    source = args.source or load().get("HALO_XISO")
    if not source:
        parser.error("Set HALO_XISO in launcher setup or pass --source")
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg with adpcm_ima_xbox decoder must be on PATH")
    try:
        extract(Path(source), args.output, ffmpeg)
    except (OSError, ValueError, KeyError, zlib.error, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Menu audio extraction failed: {exc}\n")


if __name__ == "__main__":
    main()
