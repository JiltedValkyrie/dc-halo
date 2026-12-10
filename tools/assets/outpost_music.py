#!/usr/bin/env python3
r"""OUTPOST's own songs (Jilted Valkyrie): the DISCOGRAPHY / story reader files and FIREFIGHT's fight music folder.

  python tools/assets/outpost_music.py [--output assets_build/menu] [--only dcm|fight]

Halo: DCE DEPARTURE, not OpenCE (OpenCE has no OUTPOST, no FIREFIGHT and no music player). Sources: original four WAV files, by their exact names, in the folder the config key
OUTPOST_MUSIC_DIR names (config/config.local or the environment), else import/music of the project. Only the game titles are printed or stored: no path reaches the output.

1. The stream files (src/musicstream.h DCM2, PCM16 stereo at DCM_RATE, the whole file loops: loop byte 0), in the disc root next to music.dat:
     dce_outpost_opening.dcm   A ROOM WITH A DOOR    (the OUTPOST opening and the reader's ROOM pages; BOTH discs, tools/stage_discs.py ROOT_ONE_DISC)
     dce_outpost_covenant.dcm  HOLD THE DOOR         (DISCOGRAPHY only: disc 2)
     dce_outpost_flood.dcm     THE WELD GIVES WAY    (DISCOGRAPHY only: disc 2)
     dce_outpost_endtheme.dcm  THE LONG WATCH        (the ending, document 29; BOTH discs)
   The rate follows the disc profile (AGENTS.md "Disc profiles"): 44100 Hz (her WAVs' own rate) for the emulator / GDemu single image, 22050 Hz only for PLAY_MODE gdrom
   with the music_rates cut (32000 Hz stereo PCM16 would be 93.1 MB for the four and disc 2 has room for about 72 MB after Svet Sinteze and AnniH8tion go, docs/AUDIO.md
   "OUTPOST songs and FIREFIGHT's fight music"). The DCM reader takes PCM16 only (22050 / 32000 / 44100 Hz). A profile_record.json in the output folder says which profile
   baked them (tools/verify_build_inputs.py refuses a disc whose songs were baked with another).
2. FIREFIGHT's fight music: <output>/ffmusic/dialogue_index.bin + music.bin, a DCDL v4 index (src/dialogue.c, build_dialogue.py) of its own that every FIREFIGHT run and
   OUTPOST contract opens first (level.c FF_MUSIC_DIR, ONE copy per disc instead of one per host map). Mono AICA ADPCM at FIGHT_RATE, encoded from the WAV (not from the 22050 Hz
   DCM), the digital silence at the end of each song cut to TAIL_KEEP_S so the loop joins the next pass without a pause:
     sound rows 0xFFE2 No God Amongst Men (from dce_no_god_amongst_men.dcm, tools/import-discography.py), 0xFFE4 HOLD THE DOOR, 0xFFE5 THE WELD GIVES WAY
     loop rows  0xFFF2 No God Amongst Men, 0xFFF4 COVENANT (HOLD THE DOOR), 0xFFF5 FLOOD (THE WELD GIVES WAY), 0xFFF6 QUARANTINE (the playlist: HOLD THE DOOR, THE WELD
                GIVES WAY, HOLD THE DOOR, ...: the loop sound HOLD THE DOOR, its alternate THE WELD GIVES WAY, LOOP_PLAYLIST swaps them after every pass)
   Every loop row is LOOP_GAPLESS: dialogue.c's fill reads the next pass (or the other song) into the running AICA stream, no stop and no restart. The songs end in digital
   silence, so the ADPCM decoder enters each join at rest (the state a fresh encode starts from) and the join has no click. Both songs live once in music.bin: the playlist
   costs no copy.
A failed decode never replaces a file (temp files, then os.replace). ffmpeg on PATH; wav2adpcm from KOS_BASE/utils/wav2adpcm.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import dcmfile  # noqa: E402
import discography_pack as dpack  # noqa: E402
import disc_profile  # noqa: E402  (the disc-space cuts: music_rates is gdrom only)

FULL_DCM_RATE = 44100          # the WAVs are 44100 Hz stereo float: emulator / GDemu keep it
DCM_RATE = disc_profile.song_rate(FULL_DCM_RATE)   # 44100; the gdrom profile's music_rates cut: 22050 (the old fixed rate, 61 MB less for the four)
FIGHT_RATE = 32000
FIGHT_DIR = "ffmusic"          # src/level.c FF_MUSIC_DIR
TAIL_KEEP_S = 0.10             # the silence kept after the last sound of a fight song
TAIL_LEVEL = 8                 # |sample| at or under this (-72 dBFS) counts as silence
NONE = dpack.NONE
LOOP_GAPLESS = 2               # src/dialogue.c loop_t.reserved bits
LOOP_PLAYLIST = 4
# short name -> (source WAV file name, output DCM, game title)
SONGS = {
    "room": ("A Room With a Door - Outpost Opening Theme.wav", "dce_outpost_opening.dcm", "A ROOM WITH A DOOR"),
    "hold": ("Hold the Door - Outpost Covenant Fight.wav", "dce_outpost_covenant.dcm", "HOLD THE DOOR"),
    "weld": ("The Weld Gives Way - Outpost Flood Fight.wav", "dce_outpost_flood.dcm", "THE WELD GIVES WAY"),
    "watch": ("The Long Watch - Outpost End Theme - Instrumental.wav", "dce_outpost_endtheme.dcm", "THE LONG WATCH"),
}
# the fight folder: sound tag -> source ("hold" / "weld": her WAV; "no_god": the DISCOGRAPHY DCM); the tags are src/discography.h DISCOG_TAG_* and DISCOG_SOUND_*
FIGHT_SOUNDS = {0xFFE2: "no_god", 0xFFE4: "hold", 0xFFE5: "weld"}
# loop rows: (loop tag, loop sound, alternate loop sound, reserved bits)
FIGHT_LOOPS = (
    (0xFFF2, 0xFFE2, NONE, LOOP_GAPLESS),                    # No God Amongst Men: TERMINUS from wave 8
    (0xFFF4, 0xFFE4, NONE, LOOP_GAPLESS),                    # COVENANT
    (0xFFF5, 0xFFE5, NONE, LOOP_GAPLESS),                    # FLOOD
    (0xFFF6, 0xFFE4, 0xFFE5, LOOP_GAPLESS | LOOP_PLAYLIST),  # QUARANTINE: the two in turn
)
NO_GOD_DCM = "dce_no_god_amongst_men.dcm"


def source_dir(config):
    value = os.environ.get("OUTPOST_MUSIC_DIR") or config.get("OUTPOST_MUSIC_DIR")
    return Path(value.strip()) if value and value.strip() else ROOT / "import" / "music"


def run(cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def decode(source, rate, channels, ffmpeg, out):
    """PCM16 little endian bytes of the source at `rate` with `channels` channels (written to `out` on the way)."""
    run([ffmpeg, "-v", "error", "-nostdin", "-y", "-i", str(source), "-vn", "-ar", str(rate), "-ac", str(channels), "-f", "s16le",
         "-fflags", "+bitexact", "-flags:a", "+bitexact", str(out)])
    pcm = Path(out).read_bytes()
    if not pcm or len(pcm) % (2 * channels):
        raise ValueError("decoded audio is empty or not whole frames")
    return pcm


def make_dcm(source, ffmpeg, work):
    """The DCM2 bytes of a song: PCM16 stereo at DCM_RATE, looping from byte 0."""
    pcm = decode(source, DCM_RATE, 2, ffmpeg, Path(work) / "song.pcm")
    return dcmfile.pack(pcm, DCM_RATE, loop_byte=0), len(pcm) / (DCM_RATE * 4)


def trim_tail(mono):
    """Mono PCM16 bytes without the silence after the last sound, TAIL_KEEP_S kept, cut to a multiple of 8 samples (whole 32 bit ADPCM words, no padding byte the decoder
    would play)."""
    n = len(mono) // 2
    samples = struct.unpack("<%dh" % n, mono)
    last = n - 1
    while last > 0 and -TAIL_LEVEL <= samples[last] <= TAIL_LEVEL:
        last -= 1
    keep = min(n, last + 1 + int(TAIL_KEEP_S * FIGHT_RATE))
    keep -= keep % 8
    return mono[:keep * 2]


def fight_adpcm(mono, wav2adpcm, work):
    """(samples, mono AICA ADPCM bytes) of trimmed mono PCM16 at FIGHT_RATE (wav2adpcm, as convert_audio.py and discography_pack.py encode)."""
    mono = trim_tail(mono)
    work = Path(work)
    head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(mono), b"WAVE", b"fmt ", 16, 1, 1, FIGHT_RATE, FIGHT_RATE * 2, 2, 16, b"data", len(mono))
    (work / "fight.wav").write_bytes(head + mono)
    subprocess.run([wav2adpcm, "-n", "-t", str(work / "fight.wav"), str(work / "fight.adpcm")], check=True, capture_output=True)
    adpcm = (work / "fight.adpcm").read_bytes()
    samples = len(mono) // 2
    if len(adpcm) != samples // 2:
        raise ValueError(f"wav2adpcm wrote {len(adpcm)} bytes for {samples} samples")
    return samples, adpcm


def fight_mono(name, src_dir, menu, ffmpeg, work):
    """Mono PCM16 at FIGHT_RATE of a fight song: her WAV, or No God Amongst Men from its DISCOGRAPHY DCM (the L + R downmix, as discography_pack.encode_song did)."""
    if name == "no_god":
        data = (Path(menu) / NO_GOD_DCM).read_bytes()
        _version, rate, _loop, payload, offset = dcmfile.parse(data)
        raw = Path(work) / "nogod.pcm"
        raw.write_bytes(data[offset:offset + payload])
        run([ffmpeg, "-v", "error", "-nostdin", "-y", "-f", "s16le", "-ar", str(rate), "-ac", "2", "-i", str(raw), "-ar", str(FIGHT_RATE), "-ac", "1", "-f", "s16le",
             "-fflags", "+bitexact", "-flags:a", "+bitexact", str(Path(work) / "nogod_mono.pcm")])
        return (Path(work) / "nogod_mono.pcm").read_bytes()
    return decode(Path(src_dir) / SONGS[name][0], FIGHT_RATE, 1, ffmpeg, Path(work) / f"{name}_mono.pcm")


def fight_index(streams):
    """(index bytes, music.bin bytes) of the fight folder. streams: {sound tag: (samples, adpcm)}; a loop row whose sounds are missing is left out (a disc without
    No God Amongst Men still has the side songs), a playlist missing its alternate plays its loop sound alone."""
    pak = bytearray()
    entries = []
    for tag in sorted(streams):
        samples, adpcm = streams[tag]
        pak.extend(b"\0" * (-len(pak) % 32))
        entries.append((tag, len(pak), len(adpcm), samples, FIGHT_RATE, 1, dpack.PAK_MUSIC | dpack.PRIO_MUSIC << 4, 256, 0, 0, 0))
        pak.extend(adpcm)
    loops, alts = [], []
    for tag, loop, alt, bits in FIGHT_LOOPS:
        if loop not in streams:
            continue
        has_alt = alt != NONE and alt in streams
        loops.append((tag, NONE, loop, NONE, 256, bits if has_alt or not bits & LOOP_PLAYLIST else bits & ~LOOP_PLAYLIST, 1))
        alts.append((alt if has_alt else NONE, NONE))
    if not entries:
        raise ValueError("no fight song")
    return dpack.emit_index(entries, loops, alts, b""), bytes(pak)


def build(output, src_dir, ffmpeg, wav2adpcm, parts=("dcm", "fight"), log=print):
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    missing = [SONGS[k][0] for k in SONGS if not (Path(src_dir) / SONGS[k][0]).is_file()]
    if missing:
        raise ValueError(f"{len(missing)} of her songs are not in the OUTPOST_MUSIC_DIR folder: " + ", ".join(SONGS[k][2] for k in SONGS if SONGS[k][0] in missing))
    with tempfile.TemporaryDirectory(dir=output) as work:
        if "dcm" in parts:
            for name, (wav, dcm, title) in SONGS.items():
                data, seconds = make_dcm(Path(src_dir) / wav, ffmpeg, work)
                tmp = Path(work) / dcm
                tmp.write_bytes(data)
                os.replace(tmp, output / dcm)
                disc_profile.write_record(output, "outpost_songs")   # PC only: a PLAY_MODE / DISC_CUTS switch makes these stale (verify_build_inputs)
                log(f"{title}: {dcm}, {len(data)} bytes ({(len(data) + 2047) // 2048} sectors), {seconds:.2f} s, PCM16 stereo {DCM_RATE} Hz")
        if "fight" in parts:
            streams = {}
            for tag, name in FIGHT_SOUNDS.items():
                if name == "no_god" and not (output / NO_GOD_DCM).is_file():
                    log(f"No God Amongst Men: no {NO_GOD_DCM} (tools/import-discography.py), TERMINUS keeps the side's song")
                    continue
                streams[tag] = fight_adpcm(fight_mono(name, src_dir, output, ffmpeg, work), wav2adpcm, work)
                log(f"fight {tag:#06x} {SONGS[name][2] if name in SONGS else 'No God Amongst Men'}: {streams[tag][0] / FIGHT_RATE:.2f} s, {len(streams[tag][1])} bytes mono ADPCM {FIGHT_RATE} Hz")
            index, music = fight_index(streams)
            folder = output / FIGHT_DIR
            folder.mkdir(exist_ok=True)
            (Path(work) / "music.bin").write_bytes(music)
            (Path(work) / "dialogue_index.bin").write_bytes(index)
            os.replace(Path(work) / "music.bin", folder / "music.bin")
            os.replace(Path(work) / "dialogue_index.bin", folder / "dialogue_index.bin")
            log(f"{FIGHT_DIR}/: music.bin {len(music)} bytes ({(len(music) + 2047) // 2048} sectors), dialogue_index.bin {len(index)} bytes")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    parser.add_argument("--only", choices=("dcm", "fight"), action="append")
    args = parser.parse_args(argv)
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("FFmpeg must be on PATH")
    from launcher import load
    config = load()
    try:
        build(args.output, source_dir(config), ffmpeg, dpack.find_wav2adpcm(config), tuple(args.only or ("dcm", "fight")))
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"OUTPOST music failed: {exc}\n")


if __name__ == "__main__":
    main()
