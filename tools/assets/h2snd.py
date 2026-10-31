#!/usr/bin/env python3
r"""OUTPOST voices from the user's own Halo 2 disc: the combat dialogue banks as resident AICA clips (docs/archive/outpost/OUTPOST.md section 2, pieces O5a / O5b).

  python tools/assets/h2snd.py --census [--bank marine_tough] [--clips 3] [--listen DIR]   read-only: format, rate and size of a few clips of each bank (WAVs to listen to)
  python tools/assets/h2snd.py --map d40 [--rate 8000] [--out DIR]           export the 8 voices for one FIREFIGHT host (c40, d40, b30; ffmaw / ffc40 are copies of d40 / c40)

Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Halo 2 and no OUTPOST. The banks are the Halo 2 campaign's own marine and sergeant dialogue
(sound\dialog\combat\<bank>\<group>\<leaf>, one snd! per leaf), read from the maps extracted from the user's disc (tools/audio/xiso.py,
tools/assets/h2map.py). Never a named character's bank (miranda, cortana, masterchief, sgt_johnson, specops_com).

Format, read off the data 2026-10-25 (the dialogue snd! of 01b_spacestation.map and single_player_shared.map, every bank sampled):
  snd! body as tools/extract-h2-music.py documents it: rate index u8 at +3 (0 22050, 1 44100, 2 32000), encoding u8 at +4 (0 mono), compression u8 at +5.
  Every combat dialogue leaf is rate index 2 = 32000 Hz, encoding 0 = mono, compression 1 = Xbox ADPCM (the IMA block of 36 bytes, 64 samples, that Halo CE uses:
  tools/audio/convert_audio.py ima_wav decodes it). A permutation is its gestalt chunks joined (sound_permutations); its data is a whole number of 36 byte blocks.
  A leaf has 1 to 14 permutations of 0.15 to 3 s. A clip is 32000 Hz Xbox ADPCM = 18,000 B/s; at 11025 Hz AICA ADPCM it is 5,512 B/s, at 8000 Hz 4,000 B/s.

What is exported (the action map of src/outpost_voice.h; EVENTS below is its twin, tests/test_outpost_voice.py pins both):
  11 events (hurt, death, surprise, sighted, danger, kill, taunt, thanks, ok, vehicle, ally down), each a leaf list of the bank, the SHORTEST permutations (min 0.2 s),
  a few per event (FULL_CAPS) in the full form and only hurt / death / surprise / sighted (one or two clips) in the trimmed form. A bank that has no leaf of an event
  gets no voice for it (tag 0 in the table): no equivalent = no voice. Jump and reload are not mapped: Halo 2 has no such leaf.
  8 voices, one per bank: male marine_perez / aussie / timid / cross and the sergeants sgt_gruff / sgt_cautious, female marine_tough / sassy.
Output (assets_build/<map>/ or --out):
  outpost/clips.dat                    the AICA ADPCM clips back to back (PC only)
  sfx/play_blocks_outpost.json         two blocks per voice (ov_<bank>_f full, _t trimmed), bsps [] (no area), read by sfx_areas.py (PC only)
  sfx/outpost_voice.bin                DCOV, the runtime table (staged with the other sfx/*.bin; src/outpost_voice.c)
  outpost/voices.json                  per voice and form: bytes, clips per event (PC only, the report the numbers in docs/archive/outpost/OUTPOST.md come from)
bsps [] (area mask 0) keeps the 16 blocks out of the per-BSP residency report of tools/assets/sfx_areas.py: that report counts a block with bsps null in EVERY area, which would add
about 430 KB to every BSP of the host's campaign (a failed build or lower sound quality steps) for sounds only a FIREFIGHT run loads, explicitly, with src/outpost_voice.c (which does
not ask sfx_block_in_area: a FIREFIGHT run's area matches no index area).
A full and a trimmed block per voice, as separate tags (a block is whole or absent: sfx_preload_block fails whole when it does not fit), so the runtime budget guard
can fall back from the full form to the trimmed one and then to silence (src/outpost_voice.c).
No Halo 2 map = nothing is exported and the stale outputs are removed: OUTPOST characters are silent, nothing else changes (the h2map.require_maps rule).

DCOV (little endian):
  header  'DCOV' | version=1 | voices | rate                                   4 x u32
  voices  voices x {name char[16], gender u8 (0 male, 1 female), pad[3], forms[2]}                  148 B
          form = {block char[16], bytes u32 (32 byte aligned clip total), tags[11] u32 (0 = no clip for that event)}                 64 B
"""
from __future__ import annotations

import argparse
import json
import os
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import h2map  # noqa: E402

MAGIC = b"DCOV"
VERSION = 1
FORMS = 2                       # 0 full, 1 trimmed
FULL, TRIMMED = 0, 1
SND_RATES = {0: 22050, 1: 44100, 2: 32000}
XBOX_ADPCM = 1                  # snd! compression byte of the dialogue leaves
MIN_SECONDS = 0.2               # a clip shorter than this is a click: never chosen while a longer one exists
TAG_BASE = 0x4F560000           # synthetic sfx tags of the voice clips: far above any real snd! tag index (a map has under 10,000)
FORM_NAME = ("f", "t")
ALIGN = 32                      # sfx_areas.PlayGroup pads every entry to 32 bytes

# (event name, leaves "<group>\<leaf>" of the bank in the order they are tried, clips in the full form, clips in the trimmed form)
# The order of this table is the enum of src/outpost_voice.h (OV_HURT .. OV_ALLYDOWN).
EVENTS = (
    ("hurt",     (r"20_cry\pain", r"20_cry\pain_mdm", r"20_cry\pain_mjr"),                                            2, 1),
    ("death",    (r"20_cry\dth", r"20_cry\dth_mjr", r"20_cry\dth_slnt", r"20_cry\dth_slw", r"20_cry\dth_hdsht"),      2, 1),
    ("surprise", (r"21_yelp\panic", r"21_yelp\srprs"),                                                                1, 1),
    ("sighted",  (r"01_alert\seefoe", r"01_alert\foundfoe", r"01_alert\morefoe", r"01_alert\seefoe_srprs"),          2, 1),
    ("danger",   (r"02_danger\warn", r"02_danger\warn_incmn", r"02_danger\warn_incmn_grnd"),                          1, 0),
    ("kill",     (r"07_exclaim\chr_kllfoe", r"07_exclaim\chr_kllfoe_closeup", r"07_exclaim\chr"),                     2, 0),
    ("taunt",    (r"16_taunt\tnt", r"16_taunt\tnt_re"),                                                               2, 0),
    ("thanks",   (r"12_respond\thnk", r"12_respond\thnk_plr", r"12_respond\thnk_hlpme"),                              1, 0),
    ("ok",       (r"12_respond\ok", r"12_respond\ok_plr", r"12_respond\ok_sir"),                                      1, 0),
    ("vehicle",  (r"14_vehicle\entervcl", r"14_vehicle\entervcl_drvr", r"14_vehicle\entervcl_gnr", r"14_vehicle\entervcl_psngr"), 1, 0),
    ("allydown", (r"07_exclaim\lmnt_deadally",),                                                                      1, 0),
)
EVENT_COUNT = len(EVENTS)
FULL_CAPS = tuple(e[2] for e in EVENTS)
TRIMMED_CAPS = tuple(e[3] for e in EVENTS)

# (bank, the map that holds it, gender 0 male / 1 female). The voice index is the position here (src/outpost_voice.h OV_VOICES order).
# Never a named character: miranda, cortana, masterchief, sgt_johnson, specops_com (her rule, docs/archive/outpost/OUTPOST.md section 2.3).
BANKS = (
    ("marine_perez",   "single_player_shared.map", 0),
    ("marine_aussie",  "single_player_shared.map", 0),
    ("marine_timid",   "single_player_shared.map", 0),
    ("marine_cross",   "single_player_shared.map", 0),
    ("sgt_gruff",      "single_player_shared.map", 0),
    ("sgt_cautious",   "single_player_shared.map", 0),
    ("marine_tough",   "01b_spacestation.map",     1),
    ("marine_sassy",   "01b_spacestation.map",     1),
)
NAMED = ("miranda", "cortana", "masterchief", "sgt_johnson", "specops_com")
# 8 kHz on every host (docs/archive/outpost/OUTPOST.md section 2.3 asked for it on d40 / ffmaw; measured 2026-10-25 against the free AICA RAM after the engine loops and the footsteps: at 11025 Hz
# b30's beach arena (water footsteps, 229,957 B free) left 23 of the 70 possible four-voice casts with a silent fourth voice, at 8 kHz every one of the 70 casts loads all four full
# voices on d40 / ffmaw and both b30 cases; c40 (47,842 B free) carries four trimmed voices). `--rate 11025` is the one flag that raises a host.
RATE_BY_MAP = {}
DEFAULT_RATE = 8000
HOSTS = ("c40", "d40", "b30")


def block_name(bank: str, form: int) -> str:
    """[a-z0-9_]{1,15} (sfx_areas.BLOCK_NAME)."""
    name = f"ov_{bank.split('_', 1)[1]}_{FORM_NAME[form]}"
    assert len(name) <= 15, name
    return name


def event_tag(voice: int, form: int, event: int) -> int:
    return TAG_BASE + voice * 64 + form * 16 + event


# ---------------------------------------------------------------------------------------------------- reading
def bank_leaves(mp, bank: str) -> dict:
    """{'20_cry\\pain': snd! tag name} of sound\\dialog\\combat\\<bank>\\ in the map."""
    prefix = "sound\\dialog\\combat\\" + bank + "\\"
    return {t[4][len(prefix):]: t[4] for t in mp.tags if t[0] == "snd!" and t[4].startswith(prefix)}


def read_leaf(mp, name: str):
    """snd! `name` -> (rate, encoding, compression, [(permutation label, ADPCM bytes)]) of its first pitch range (the chunks of a permutation joined, as tools/extract-h2-music.py)."""
    import struct as st
    m = mp.m
    so = mp.tag_offset("snd!", name)
    rate_index, encoding, compression = m[so + 3], m[so + 4], m[so + 5]
    first_range, = st.unpack_from("<h", m, so + 8)
    ugh = next(t for t in mp.tags if t[0] == "ugh!")
    go = mp.off(ugh[2])
    nn, no = mp.block(go, 0x10)
    npr, pro = mp.block(go, 0x20)
    npm, pmo = mp.block(go, 0x28)
    nch, cho = mp.block(go, 0x40)
    if not 0 <= first_range < npr:
        raise h2map.H2Error(f"{name}: pitch range {first_range} of {npr}")
    first_perm, perm_count = st.unpack_from("<hh", m, pro + 12 * first_range + 8)
    out = []
    for p in range(first_perm, first_perm + perm_count):
        name_index, = st.unpack_from("<h", m, pmo + 16 * p)
        first_chunk, chunk_count = st.unpack_from("<hh", m, pmo + 16 * p + 12)
        if p >= npm or first_chunk + chunk_count > nch:
            raise h2map.H2Error(f"{name}: permutation {p} / chunks {first_chunk}+{chunk_count} past the gestalt")
        data = b""
        for c in range(first_chunk, first_chunk + chunk_count):
            locator, size = st.unpack_from("<II", m, cho + 12 * c)
            data += mp.raw(locator, size & 0x3FFFFFFF)
        label = mp.sid(mp.u32(no + 4 * name_index)) if 0 <= name_index < nn else str(p)
        out.append((label, data))
    return SND_RATES.get(rate_index), encoding, compression, out


def seconds_of(data: bytes, rate: int) -> float:
    """Length of Xbox ADPCM mono data: 64 samples per 36 byte block."""
    return len(data) // 36 * 64 / rate


# ---------------------------------------------------------------------------------------------------- the choice (pure, host tested)
def choose_clips(candidates, cap: int):
    """candidates: [(leaf, label, seconds, size)] of one event in the order of its leaf list. The `cap` shortest clips of at least MIN_SECONDS (all of
    them when too few are long enough): the shortest clip of each leaf first (the shortest of those win when the cap is smaller than the leaf count), a leaf's
    second shortest only when every leaf has given one; stable on (size, leaf order, label).
    Returns the chosen rows in the order they are stored."""
    if cap <= 0 or not candidates:
        return []
    leaves = []
    for c in candidates:
        if c[0] not in leaves:
            leaves.append(c[0])
    pool = [c for c in candidates if c[2] >= MIN_SECONDS] or sorted(candidates, key=lambda c: -c[2])[:cap]
    by_leaf = {leaf: sorted((c for c in pool if c[0] == leaf), key=lambda c: (c[3], c[1])) for leaf in leaves}
    chosen = []
    for rnd in range(cap):
        layer = sorted((rows[rnd] for rows in by_leaf.values() if len(rows) > rnd), key=lambda c: (c[3], leaves.index(c[0]), c[1]))
        chosen += layer[:cap - len(chosen)]
        if len(chosen) >= cap:
            break
    return sorted(chosen, key=lambda c: (leaves.index(c[0]), c[3], c[1]))


def aligned(n: int) -> int:
    return (n + ALIGN - 1) // ALIGN * ALIGN


def pack_dcov(voices, rate: int) -> bytes:
    """voices: [{name, gender, forms: [{block, bytes, tags: [u32 x EVENT_COUNT]}, {...}]}]"""
    out = MAGIC + struct.pack("<4I", VERSION, len(voices), rate, 0)
    for v in voices:
        out += struct.pack("<16sB3x", v["name"].encode(), v["gender"])
        assert len(v["forms"]) == FORMS
        for f in v["forms"]:
            assert len(f["tags"]) == EVENT_COUNT
            out += struct.pack("<16sI", f["block"].encode(), f["bytes"]) + struct.pack(f"<{EVENT_COUNT}I", *f["tags"])
    return out


VOICE_BYTES = 16 + 4 + FORMS * (16 + 4 + 4 * EVENT_COUNT)


def read_dcov(data: bytes) -> dict:
    """Inverse of pack_dcov (the host test and src/outpost_voice.c's reader are pinned against each other)."""
    if data[:4] != MAGIC:
        raise ValueError("bad DCOV magic")
    version, n, rate, _ = struct.unpack_from("<4I", data, 4)
    if version != VERSION or len(data) != 20 + n * VOICE_BYTES:
        raise ValueError("bad DCOV size or version")
    at, voices = 20, []
    for _ in range(n):
        name, gender = struct.unpack_from("<16sB", data, at)
        at += 20
        forms = []
        for _f in range(FORMS):
            block, size = struct.unpack_from("<16sI", data, at)
            tags = list(struct.unpack_from(f"<{EVENT_COUNT}I", data, at + 20))
            forms.append(dict(block=block.split(b"\0")[0].decode(), bytes=size, tags=tags))
            at += 20 + 4 * EVENT_COUNT
        voices.append(dict(name=name.split(b"\0")[0].decode(), gender=gender, forms=forms))
    return dict(rate=rate, voices=voices)


# ---------------------------------------------------------------------------------------------------- export
def kos_wav2adpcm() -> str:
    import convert_audio as ca
    cfg = ca.config()
    base = cfg.get("KOS_BASE")
    if not base:
        raise SystemExit("KOS_BASE is not set (config/config.local): it names the KallistiOS folder that holds utils/wav2adpcm")
    exe = Path(base) / "utils/wav2adpcm/wav2adpcm.exe"
    return str(exe if exe.exists() else exe.with_suffix(""))


def ffmpeg_path() -> str:
    import shutil
    ff = os.environ.get("FFMPEG") or shutil.which("ffmpeg")
    if not ff:
        raise SystemExit("FFmpeg must be on PATH (or FFMPEG set)")
    return ff


def convert_clip(key: str, raw: bytes, rate_in: int, rate_out: int, tmp: Path):
    """Xbox ADPCM -> AICA ADPCM at rate_out: (data, samples)."""
    import convert_audio as ca
    _, data, out_rate, samples, _rms, _peak = ca.convert_one((key, raw, 1, rate_in, 1, rate_out), ffmpeg_path(), kos_wav2adpcm(), tmp)
    assert out_rate == rate_out
    return data, samples


def missing_maps():
    return [m for m in sorted({b[1] for b in BANKS}) if h2map.find_map(m) is None]


def census(banks, clips: int, listen: Path | None = None) -> int:
    """O5a, read only: per bank the leaf counts, then `clips` sampled leaves: rate, encoding, compression, permutations, sizes, seconds. listen: a folder that gets
    <bank>_<event>.wav of each sampled leaf's shortest permutation at the source rate, for the by-ear gender check (nothing is written otherwise)."""
    h2map.require_maps(*sorted({b[1] for b in BANKS if b[0] in banks}))
    opened = {}
    for bank, mapname, gender in BANKS:
        if bank not in banks:
            continue
        mp = opened.setdefault(mapname, h2map.H2Map(h2map.find_map(mapname)))
        leaves = bank_leaves(mp, bank)
        print(f"{bank} ({'female' if gender else 'male'}, {mapname}): {len(leaves)} leaves")
        shown = 0
        for ev, paths, _, _ in EVENTS:
            for leaf in paths:
                if leaf in leaves and shown < clips:
                    rate, enc, comp, perms = read_leaf(mp, leaves[leaf])
                    sizes = [len(d) for _, d in perms]
                    print(f"  {ev:9s} {leaf:26s} rate {rate} enc {enc} comp {comp}: {len(perms)} perms, "
                          f"{min(sizes)}..{max(sizes)} B = {seconds_of(perms[sizes.index(min(sizes))][1], rate):.2f}..{seconds_of(perms[sizes.index(max(sizes))][1], rate):.2f} s")
                    if listen is not None:
                        import convert_audio as ca
                        listen.mkdir(parents=True, exist_ok=True)
                        wav, _ = ca.ima_wav(min(perms, key=lambda p: len(p[1]))[1], rate, 1)
                        (listen / f"{bank}_{ev}.wav").write_bytes(wav)
                    shown += 1
                    break
    return 0


def gather(mp, bank: str):
    """{event index: [(leaf, label, seconds, size, rate, data)]} of the bank's mapped leaves (a leaf the bank lacks adds nothing)."""
    leaves = bank_leaves(mp, bank)
    out = {}
    for i, (ev, paths, _, _) in enumerate(EVENTS):
        rows = []
        for leaf in paths:
            if leaf not in leaves:
                continue
            rate, enc, comp, perms = read_leaf(mp, leaves[leaf])
            if enc != 0 or comp != XBOX_ADPCM or rate is None:
                raise h2map.H2Error(f"{leaves[leaf]}: expected mono Xbox ADPCM, got encoding {enc} compression {comp} rate {rate}")
            for label, data in perms:
                if len(data) >= 36 and len(data) % 36 == 0:
                    rows.append((leaf, label, seconds_of(data, rate), len(data), rate, data))
        out[i] = rows
    return out


def stale(out: Path):
    return [out / "sfx" / "outpost_voice.bin", out / "sfx" / "play_blocks_outpost.json", out / "outpost" / "clips.dat", out / "outpost" / "voices.json"]


def export(name: str, out: Path, rate: int | None = None, quiet=False):
    """Write the voices of host `name` under `out`. Returns the report dict, None when a Halo 2 map is missing (stale outputs removed, nothing else changes)."""
    out = Path(out)
    rate = rate or RATE_BY_MAP.get(name, DEFAULT_RATE)
    gone = missing_maps()
    if gone:
        for f in stale(out):
            f.unlink(missing_ok=True)
        print(f"h2snd {name}: Halo 2 map(s) missing ({', '.join(gone)}): OUTPOST voices are silent. " + h2map.extract_command(gone[0]))
        return None
    opened, voices, blocks, clips, report = {}, [], [], bytearray(), []
    with tempfile.TemporaryDirectory(dir=out if out.is_dir() else None) as t:
        tmp = Path(t)
        for vi, (bank, mapname, gender) in enumerate(BANKS):
            assert bank not in NAMED
            mp = opened.setdefault(mapname, h2map.H2Map(h2map.find_map(mapname)))
            have = gather(mp, bank)
            cache = {}
            forms, rep = [], dict(voice=bank, gender=gender, forms=[])
            for form, caps in ((FULL, FULL_CAPS), (TRIMMED, TRIMMED_CAPS)):
                entries, tags, total, per_event = [], [0] * EVENT_COUNT, 0, []
                for ev in range(EVENT_COUNT):
                    chosen = choose_clips([(c[0], c[1], c[2], c[3]) for c in have[ev]], caps[ev])
                    per_event.append(len(chosen))
                    if not chosen:
                        continue
                    tags[ev] = event_tag(vi, form, ev)
                    for row in chosen:
                        src = next(c for c in have[ev] if c[0] == row[0] and c[1] == row[1])
                        key = f"{bank}|{src[0]}|{src[1]}"
                        if key not in cache:
                            cache[key] = convert_clip(f"v{vi}c{len(cache)}", src[5], src[4], rate, tmp)
                        data, samples = cache[key]
                        entries.append(dict(tag=tags[ev], file="outpost/clips.dat", offset=len(clips), size=len(data), rate=rate, channels=1, samples=samples))
                        clips += data
                        total += aligned(len(data))
                if entries:
                    blocks.append(dict(name=block_name(bank, form), bsps=[], entries=entries))
                forms.append(dict(block=block_name(bank, form) if entries else "", bytes=total, tags=tags))
                rep["forms"].append(dict(block=block_name(bank, form), bytes=total, clips=per_event))
            voices.append(dict(name=bank, gender=gender, forms=forms))
            report.append(rep)
            if not quiet:
                print(f"h2snd {name} {bank}: full {rep['forms'][0]['bytes']} B ({sum(rep['forms'][0]['clips'])} clips), trimmed {rep['forms'][1]['bytes']} B", flush=True)
    for d in ("sfx", "outpost"):
        (out / d).mkdir(parents=True, exist_ok=True)
    (out / "outpost" / "clips.dat").write_bytes(bytes(clips))
    (out / "sfx" / "play_blocks_outpost.json").write_text(json.dumps({"blocks": blocks}, indent=1), encoding="utf-8")
    (out / "sfx" / "outpost_voice.bin").write_bytes(pack_dcov(voices, rate))
    (out / "outpost" / "voices.json").write_text(json.dumps(dict(map=name, rate=rate, events=[e[0] for e in EVENTS], voices=report), indent=1), encoding="utf-8")
    if not quiet:
        full = [v["forms"][0]["bytes"] for v in voices]
        print(f"h2snd {name}: {len(voices)} voices at {rate} Hz, {len(clips) / 1024:.0f} KB of clips; one full voice {min(full) // 1024} to {max(full) // 1024} KB of AICA RAM")
    return dict(rate=rate, voices=report)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--census", action="store_true", help="read-only: format, rate and size of a few clips of each bank")
    ap.add_argument("--bank", action="append", help="census: only this bank (repeatable)")
    ap.add_argument("--clips", type=int, default=3, help="census: clips decoded per bank")
    ap.add_argument("--listen", type=Path, help="census: write one WAV per sampled leaf here (the by-ear gender check)")
    ap.add_argument("--map", choices=HOSTS, help="export the voices for this FIREFIGHT host")
    ap.add_argument("--rate", type=int, help=f"AICA clip rate (default {DEFAULT_RATE} on every host)")
    ap.add_argument("--out", type=Path, help="write here instead of assets_build/<map>")
    a = ap.parse_args(argv)
    if a.census:
        return census(a.bank or [b[0] for b in BANKS], a.clips, a.listen)
    if not a.map:
        ap.error("--map or --census")
    export(a.map, a.out or ROOT / "assets_build" / a.map, a.rate)
    return 0


if __name__ == "__main__":
    sys.exit(main())
