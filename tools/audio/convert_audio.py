#!/usr/bin/env python3
"""Convert every sound of a Halo CE Xbox map (default a10, Pillar of Autumn) to Dreamcast AICA ADPCM.

Reads the maintainer's own disc image. Output (private, git-ignored) goes to --out:
  sfx.bin, music.bin, dialog.bin, cutscene.bin, aivox.bin  headerless AICA ADPCM blobs (interleaved when stereo)
                                                aivox.bin = sound class 19 "unit dialog" (every enemy and ally vocalization),
                                                PC only: tools/assets/aivox.py picks the clips the engine can use from it
  audio_manifest.json                           every permutation: pak, offset, size, rate, channels, samples, gain
                                                plus looping sounds (lsnd) track layout

Paths come from config/config.local (or env): HALO_XISO, KOS_BASE. ffmpeg must be on PATH (or FFMPEG).
Usage: python tools/audio/convert_audio.py [--map a10] [--max-rate 22050] [--dialog-rate 22050] [--cutscene-rate 44100] [--cutscene-stereo] [--sfx-rate 11025] [--jobs N] [--out DIR]

Rates (docs/AUDIO.md "Audio quality"): dialog 22050 Hz (the retail rate of sound\\dialog\\, mono), cutscene 44100 Hz MONO (the retail sinomatixx sounds are 44100 Hz stereo, but
dialogue.c plays only the left nibbles of a stereo stream: the pak keeps one channel, a L+R downmix, at the same bytes as 22050 Hz stereo), music 22050 Hz (untouched), sfx and unit
vocalizations (aivox, AICA RAM) 11025 Hz. The settings go into audio_manifest.json ("encoding") so tools/audio/stitch_music.py re-encodes the stitched cutscene streams alike.
"""
import argparse
import array
import functools
import math
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from halomap import HaloMap  # noqa: E402
from xiso import XIso  # noqa: E402
import sfx_quality as sfxq  # noqa: E402  (per-class sfx rates, docs/AUDIO.md "Sound effect quality")
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import disc_profile  # noqa: E402  (the disc-space cuts, default none: AGENTS.md "Disc profiles")
import bake_limits  # noqa: E402  (BAKE_RESERVE_THREADS)


def audio_dir(name):
    """tools/assets/halotags.py audio_dir: a10 keeps assets_build/audio, any other map assets_build/<map>/audio."""
    return ROOT / "assets_build" / "audio" if name == "a10" else ROOT / "assets_build" / name / "audio"


def config():
    cfg = {}
    p = ROOT / "config" / "config.local"
    if p.exists():
        for line in p.read_text(encoding="utf-8").splitlines():
            if "=" in line and not line.startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    cfg.update({k: v for k, v in os.environ.items() if k in ("HALO_XISO", "HALO_PC_DIR", "KOS_BASE", "FFMPEG", "DC_OUT")})
    return cfg


# What each pak is encoded with, unless the command line says otherwise. A manifest written before 2026-10-22 has no "encoding": stitch_music then uses LEGACY.
DEFAULT_ENCODING = dict(max_rate=22050, dialog_rate=22050, cutscene_rate=44100, cutscene_mono=True, sfx_rate=11025, aivox_rate=11025)
LEGACY_ENCODING = dict(max_rate=22050, dialog_rate=11025, cutscene_rate=22050, cutscene_mono=False, sfx_rate=11025, aivox_rate=11025)


def pak_rate(pak, enc):
    """The highest sample rate a pak is encoded at (a lower source rate is kept)."""
    return {"sfx": enc["sfx_rate"], "dialog": enc["dialog_rate"], "aivox": enc["aivox_rate"], "cutscene": enc["cutscene_rate"]}.get(pak, enc["max_rate"])


def pak_channels(pak, source_channels, enc):
    """Channels of the encoded clip: a cutscene clip is downmixed to mono (L+R) unless --cutscene-stereo; every other pak keeps the source's."""
    if pak == "music" and enc.get("music_mono"):   # disc_profile map_mono: the missions' music is an L+R downmix (dialogue.c plays a mono clip centred, a stereo one as its left channel)
        return 1
    return 1 if pak == "cutscene" and enc["cutscene_mono"] else source_channels


UNIT_DIALOG_CLASS = 19   # snd! sound class "unit dialog" (OpenCE sound/sound_classes.c): the vocalizations of units


def category(name, sound_class=None):
    """The pak a sound goes to. Class 19 vocalizations used to land in dialog.bin (a CD stream pak where nothing plays them: 30 MB
    on a10); they go to 'aivox' now and tools/assets/aivox.py exports the few the engine can use. Scripted dialogue (classes 44,
    46, 47) stays in dialog.bin."""
    n = name.lower()
    if sound_class == UNIT_DIALOG_CLASS:
        return "aivox"
    if n.startswith("sound\\music\\"):
        return "music"
    if n.startswith("sound\\dialog\\"):
        return "dialog"
    if n.startswith("sound\\sinomatixx"):
        return "cutscene"
    return "sfx"


def ima_wav(raw, rate, channels):
    """wrap Xbox ADPCM (IMA, 64 samples per 36*channels byte block) in a WAV for ffmpeg"""
    align = 36 * channels
    raw = raw[:len(raw) // align * align]
    fmt = struct.pack("<HHIIHHHH", 0x69, channels, rate, rate * align // 64, align, 4, 2, 64)
    return (b"RIFF" + struct.pack("<I", 4 + 8 + len(fmt) + 8 + len(raw)) + b"WAVEfmt " + struct.pack("<I", len(fmt))
            + fmt + b"data" + struct.pack("<I", len(raw)) + raw), len(raw) // align * 64


def even_wav(wav, channels):
    """The 44-byte header PCM16 wav with one silent frame more when its frame count is odd (else unchanged). KOS utils/wav2adpcm pcm2adpcm
    writes a byte every second sample: an odd last sample is never written and that byte is uninitialised memory, a different byte every bake
    (MEASURED 2026-11-13: a30 aivox.bin, 618 clips, each its last byte). Mono keeps its size: the byte is the last sample and a silent one."""
    assert wav[36:40] == b"data", "even_wav: not a 44-byte header PCM wav"
    if (len(wav) - 44) // (2 * channels) % 2 == 0:
        return wav
    pad = b"\0" * (2 * channels)
    return wav[:4] + struct.pack("<I", struct.unpack_from("<I", wav, 4)[0] + len(pad)) + wav[8:40] + struct.pack("<I", struct.unpack_from("<I", wav, 40)[0] + len(pad)) + wav[44:] + pad


@functools.lru_cache(maxsize=None)
def ffmpeg_soxr(ffmpeg):
    """Whether this ffmpeg was built with the soxr resampler (asked once per ffmpeg)."""
    return disc_profile.ffmpeg_has_soxr(ffmpeg)


def convert_one(job, ffmpeg, wav2adpcm, tmp, soxr=None):
    """job: (key, raw, compression, rate, source channels, max rate[, output channels]). An output of one channel from a stereo source is ffmpeg's L+R downmix.
    soxr: the caller's answer to ffmpeg_has_soxr; None asks here, so a caller that does not know never asks an ffmpeg without soxr for it."""
    if soxr is None:
        soxr = ffmpeg_soxr(str(ffmpeg))
    key, raw, comp, rate, channels, max_rate, *extra = job
    out_channels = extra[0] if extra else channels
    src, pcm, out = (tmp / f"{key}.{e}" for e in ("src.wav", "pcm.wav", "adpcm"))
    out_rate = min(rate, max_rate)
    if comp == 1:
        wav, _ = ima_wav(raw, rate, channels)
        src.write_bytes(wav)
        args = [ffmpeg, "-v", "error", "-y", "-i", str(src)]
    elif comp == 3:  # Ogg Vorbis (Halo PC retail)
        ogg = tmp / f"{key}.ogg"
        ogg.write_bytes(raw)
        src = ogg
        args = [ffmpeg, "-v", "error", "-y", "-i", str(src)]
    else:  # 0: 16 bit little endian PCM
        src.write_bytes(raw)
        args = [ffmpeg, "-v", "error", "-y", "-f", "s16le", "-ar", str(rate), "-ac", str(channels), "-i", str(src)]
    subprocess.run([*args, *disc_profile.resample_args(out_rate, rate, soxr), "-ac", str(out_channels), "-c:a", "pcm_s16le",
                    "-fflags", "+bitexact", "-flags:a", "+bitexact", str(pcm)], check=True)
    flags = ["-n", "-i", "-t"] if out_channels == 2 else ["-n", "-t"]
    wav = pcm.read_bytes()
    pcm_samples = array.array("h")
    pcm_samples.frombytes(wav[44:])
    pcm.write_bytes(even_wav(wav, out_channels))   # an odd count: one silent sample, so the encoder writes every byte (reproducible bakes)
    subprocess.run([wav2adpcm, *flags, str(pcm), str(out)], check=True, capture_output=True)
    data = out.read_bytes()
    samples = len(pcm_samples) // out_channels
    rms = math.sqrt(sum(x * x for x in pcm_samples) / max(1, len(pcm_samples)))
    peak = max((abs(x) for x in pcm_samples), default=0)
    for f in (src, pcm, out):
        f.unlink(missing_ok=True)
    return key, data, out_rate, samples, round(rms), peak


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default="a10")
    ap.add_argument("--max-rate", type=int, default=22050)
    ap.add_argument("--sfx-rate", type=int, default=11025, help="max rate for sound effects (half of 22050 by default)")
    ap.add_argument("--dialog-rate", type=int, default=DEFAULT_ENCODING["dialog_rate"],
                    help="max rate for dialogue: 22050 by default, the retail rate (it was 11025 until 2026-10-22), docs/AUDIO.md \"Audio quality\"")
    ap.add_argument("--cutscene-rate", type=int, default=DEFAULT_ENCODING["cutscene_rate"],
                    help="max rate for the cutscene pak (sinomatixx foley and music): 44100 by default, the retail rate (22050 until 2026-10-22)")
    ap.add_argument("--cutscene-stereo", action="store_true",
                    help="keep the cutscene pak stereo (the default is a mono L+R downmix: dialogue.c plays only the left nibbles of a stereo stream)")
    ap.add_argument("--categories", default="sfx,music,dialog,cutscene,aivox",
                    help="comma-separated paks to convert (an Alpha map without scripts needs only sfx)")
    ap.add_argument("--aivox-rate", type=int, default=DEFAULT_ENCODING["aivox_rate"],
                    help="max rate for unit vocalizations (11025: AICA RAM, docs/AUDIO.md Vocals; they follow --dialog-rate only when 0)")
    ap.add_argument("--sfx-quality", choices=sfxq.MODES, default="record",
                    help="per-class sfx rates (tools/audio/sfx_tiers.json): record = the map's assets_build/<map>/sfx/sfx_quality.json (written by tools/assets/sfx_areas.py, "
                         "every step when there is none), max = every step, off = every sfx at --sfx-rate")
    ap.add_argument("--sfx-tiers", help="tier table (default tools/audio/sfx_tiers.json)")
    ap.add_argument("--jobs", type=int, default=bake_limits.worker_threads())
    ap.add_argument("--out")
    ap.add_argument("--limit", type=int, default=0, help="only first N sounds (testing)")
    a = ap.parse_args()
    cfg = config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    wav2adpcm = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not wav2adpcm.exists():
        wav2adpcm = wav2adpcm.with_suffix("")
    out = Path(a.out) if a.out else audio_dir(a.map)
    wanted = {c.strip() for c in a.categories.split(",") if c.strip()}
    tiers = sfxq.load_tiers(a.sfx_tiers)
    class_rates = sfxq.start_rates(tiers, None if a.out else ROOT / "assets_build" / a.map / "sfx", a.sfx_quality)
    encoding = dict(max_rate=a.max_rate, dialog_rate=a.dialog_rate, cutscene_rate=a.cutscene_rate, cutscene_mono=not a.cutscene_stereo, sfx_rate=a.sfx_rate,
                    aivox_rate=a.aivox_rate or a.dialog_rate, sfx_classes=class_rates, sfx_tiers=tiers["digest"])
    encoding = disc_profile.encoding_extra(encoding)   # nothing active (the default): the same dict, a byte-identical manifest
    soxr = disc_profile.ffmpeg_has_soxr(ffmpeg)
    out.mkdir(parents=True, exist_ok=True)

    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import pc_map
    is_pc = a.map in pc_map.PC_MP_MAPS
    if is_pc:
        m = HaloMap.from_pc(pc_map.resolve_pc_maps_dir() / f"{a.map}.map") if pc_map.resolve_pc_maps_dir() else sys.exit("HALO_PC_DIR not set or missing maps")
    else:
        image = cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set (config/config.local)")
        m = HaloMap(XIso(image).read_file(f"maps/{a.map}.map"))
    sounds = list(m.sounds())[:a.limit or None]
    jobs, meta = [], {}
    for s in sounds:
        for pi, p in enumerate(s["perms"]):
            if not p["size"] or p["compression"] not in (0, 1, 3):
                continue
            key = f"{s['index']}_{pi}"
            raw = m.sound_raw(p) if hasattr(m, "sound_raw") else m.data[p["file_offset"]:p["file_offset"] + p["size"]]
            kind = category(s["name"], s.get("sound_class"))
            if kind not in wanted:
                continue
            max_rate = pak_rate(kind, encoding)
            meta[key] = dict(sound=s["name"], tag=s["index"], perm=p["name"], gain=round(p["gain"], 4),
                             skip=round(p["skip_fraction"], 6), pak=kind)
            out_ch = 1 if (is_pc and kind == "sfx" and s["channels"] > 1) else pak_channels(kind, s["channels"], encoding)
            if kind == "sfx":   # a rate per sound class, kept inside the AICA counter; sfx_areas.py scales sizes to other class rates from these fields
                src_samples = sfxq.source_samples(raw, p["compression"], s["channels"])
                max_rate = sfxq.clip_rate(tiers, s["sound_class"], s["rate"], src_samples, out_ch, class_rates, a.sfx_rate)
                meta[key].update(cls=s["sound_class"], src_rate=s["rate"], src_samples=src_samples)
            jobs.append((key, raw, p["compression"], s["rate"], s["channels"], max_rate, out_ch))
    print(f"{len(sounds)} sounds, {len(jobs)} permutations, jobs={a.jobs}, sfx classes above {a.sfx_rate} Hz: {len(class_rates)} (tiers {tiers['digest']}, {a.sfx_quality})")

    paks = {c: bytearray() for c in ("sfx", "music", "dialog", "cutscene", "aivox")}
    entries = []
    with tempfile.TemporaryDirectory(prefix="haloaudio_") as t, ThreadPoolExecutor(a.jobs) as ex:
        tmp = Path(t)
        for n, (key, data, rate, samples, rms, peak) in enumerate(ex.map(lambda j: convert_one(j, ffmpeg, str(wav2adpcm), tmp, soxr), jobs)):
            e = meta[key]
            pak = paks[e["pak"]]
            pad = -len(pak) % 32  # keep every sample 32-byte aligned for SH4 DMA
            pak.extend(b"\0" * pad)
            e.update(offset=len(pak), size=len(data), rate=rate, channels=jobs[n][6], samples=samples, rms=rms, peak=peak)
            pak.extend(data)
            entries.append(e)
            if n % 500 == 0:
                print(f"  {n}/{len(jobs)}", flush=True)

    # looping sounds (lsnd): tracks with start/loop/stop sound tag indices
    loops = []
    for idx, group, name, addr in m.tags:
        if group != "lsnd":
            continue
        o = m.a2o(addr)
        tracks = []
        for t_ in m.block(o + 0x3C, 0xA0):
            ref = lambda off: (lambda i: None if i == 0xFFFFFFFF else (i & 0xFFFF))(m.u32(t_ + off + 12))
            tracks.append(dict(gain=struct.unpack_from("<f", m.data, t_ + 4)[0], start=ref(0x30), loop=ref(0x40), stop=ref(0x50),
                               fade_in=struct.unpack_from("<f", m.data, t_ + 8)[0], fade_out=struct.unpack_from("<f", m.data, t_ + 12)[0],   # fade in / out duration (sound_manager.c ~2700-2790)
                               alt_loop=ref(0x80), alt_stop=ref(0x90)))
        # lsnd flags (bit 1: OpenCE _looping_sound_fake_impulse_sound_bit, tag name "not a loop"): the loop sound plays once, sound_manager.c:3056
        loops.append(dict(tag=idx, name=name, flags=m.u32(o), tracks=tracks))

    for c, blob in paks.items():
        (out / f"{c}.bin").write_bytes(blob)
    # OpenCE game_sound.c scripted_sound_new uses the tag's longest-permutation
    # millisecond field for sound_impulse_time, not decoded playback duration.
    source_sound_duration_ms = {str(s["index"]): s["longest_permutation_ms"] for s in sounds}
    (out / "audio_manifest.json").write_text(json.dumps(dict(map=a.map, entries=entries, loops=loops, encoding=encoding,
                                                                source_sound_duration_ms=source_sound_duration_ms), indent=1), encoding="utf-8")
    print("done:", {c: f"{len(b) / 1e6:.1f} MB" for c, b in paks.items()}, "->", out)


if __name__ == "__main__":
    bake_limits.apply()   # the desktop stays usable during a bake
    main()
