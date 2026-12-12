#!/usr/bin/env python3
r"""MULTIPLAYER ambience of the hosted Halo 2 maps (F15.n; Halo: DCE DEPARTURE, OpenCE has no Halo
2): each arena of ARENAS plays the background sounds its own structure BSP names.

  python tools/assets/h2_ambience.py --map hangemhigh [--arena lockout] [--plan]

design rule (2026-11-04): ambience in EVERY map. The three Halo 2 maps (mp_maps.MP_H2_HOSTED) ride in hangemhigh's folder, whose sfx_index.bin / ambient.bin know only the host's
own BSP, so ambient_init("midship") and sfx_enter_area("midship") failed ("BSP is not an area of sfx_index.bin": no ambience, and every area-restricted play block, the match death
voices among them, skipped). This step reads each Halo 2 map's bed (tools/assets/h2map.py, h2snd.py: the maintainer's own disc, git-ignored export/h2/maps), bakes it with the rules of
ambient_bank.py and ADDS the arena to the host's sfx/ambient.bin; sfx_areas.py makes the arena an area (alias of the host BSP's sound set) and build_map.stage_mp_hosted marks the staged
.dcb's clusters with their bed (mark_clusters; the Halo 2 converter writes -1).

What plays: the background sound list of the arena's structure BSP (sbsp +0xD4, an lsnd per entry)
and the entry each cluster names (cluster +0x72), read as Halo 2's sound portals
read them (decomp 0x18ae80, 0x18d730, 0x18dc90). Each distinct lsnd is one bed; the staged clusters
name their own bed (mark_clusters).
  lsnd (H2, cache version 8): +0x1C tracks (block, 0x58 B: name sid, flags, gain dB, fade in s, fade out s, tag refs start / loop / end / alternate loop / alternate end, each group u32 + datum u32),
  +0x24 details (block, 0x34 B: name sid, snd! ref, period lo s, period hi s, gain dB (0), flags, yaw / pitch bounds, distance bounds); +0x10 maximum distance (a bed ignores it).
  The loops are 44100 Hz STEREO Xbox ADPCM (snd! encoding 1, compression 1: tools/assets/h2snd.py read_leaf) with 3 to 6 permutations.
Port rules (ambient_bank.py, docs/archive/audio/AUDIO.md Ambient): one version per loop (the longest up to 8 s), mono (L+R), 7.35 to 11.025 kHz so it fits the 16 bit AICA loop counter,
0.1 s equal power seam cross fade, no start / end / alternate sounds. Tracks whose loop audio is identical are ONE track (the AICA plays mono); none of the three maps has such a pair today (Lockout's front and rear speakers are different audio).
Details are one-shots at 11.025 kHz mono, at most 8 permutations and 20 KB each (ambient_bank.pick_detail_perms), played centred at the bed's period as the campaign's bed details are.
Not baked: the sound scenery loops (ssce: grav lift, water, flies ...), the machines' lsnds, sound
environments, an entry's own gain scales (inside / portal / outside).

Output (assets_build/<host>/):
  sfx/ambient.bin               the host's DCAB with the arena's rows appended (loops, lsnd, tracks,
                                details, bsp row `<arena>`, blocks amblh2<k> / h2d<k>: loops in an
                                ambl block, so they preload as beds); rewritten whole, idempotent
  sfx/play_blocks_h2amb.json    the play blocks (area = the arena), read by sfx_areas.py
  h2_ambience/loops.bin         the clips (PC only), report.json the numbers (PC only)
Tags: H2AMB_TAG_BASE + n (synthetic sfx tags, far above any real snd! tag; h2snd 0x4F560000,
vehicle_audio 0x4F570000, mp_banshee_audio 0x4F5A0000, mp_deathvox 0x4D440000): loops from +0,
bed lsnds +0x1000, bed details
+0x2000, emitter lsnds +0x3000, emitter details +0x4000.
No Halo 2 map: nothing is baked for that arena, the file's own rows are removed, the arena stays silent (the h2map.require_maps rule)."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import ambient_bank as ab  # noqa: E402
import bake_limits  # noqa: E402
import h2map  # noqa: E402
import h2snd  # noqa: E402
import mp_maps  # noqa: E402

B = ROOT / "assets_build"
H2AMB_TAG_BASE = 0x4F580000   # the tag ranges: the module docstring
LSND_TAG, DETAIL_TAG = 0x1000, 0x2000
SIDE_FILE = "play_blocks_h2amb.json"
OUT_DIR = "h2_ambience"
LOOP_BLOCK = "amblh2"   # loops: "ambl" first, so ambient.c preloads them as beds (the bed tier)
DETAIL_BLOCK = "h2d"
EMITTER_BLOCK = "ambsh2"   # sound scenery: "ambs", so ambient.c loads it last, 64 KB kept free
EMITTER_DETAIL = "d"       # suffix of an emitter's one-shot block: a block is all loops or none
OWN_BLOCK = re.compile(r"^(amblh2|h2a|h2d|ambsh2)\d+(_\d+d?)?$")   # h2a<k>: the old loop block
BED_RATE = 11025
BS = chr(92)
# The arenas this step bakes; block ids follow this order (amblh2<k> / h2d<k>). Their beds are the
# ones each structure BSP's clusters name. Burial Mounds is left out (a departure: its sound memory
# is full in CTF); the Map Pack arenas wait for their sound budget.
ARENAS = ("midship", "lockout", "cyclotron", "zanzibar", "foundation", "colossus", "ascension")
# Halo 2 structure BSP (sbsp) background sounds, as its sound portals read them (decomp 0x18ae80,
# 0x18d730, 0x18dc90; CONFIRMED on the data of 17 arenas)
SBSP_CLUSTERS = 0x9C    # block of clusters
CLUSTER_ROW = 0xB0
CLUSTER_BED = 0x72      # s16: the cluster's entry in the background sound list, -1 none
SBSP_BEDS = 0xD4        # block of background sounds
BED_ROW = 0x64
BED_LSND = 0x24         # datum of the entry's lsnd
NO_DATUM = 0xFFFFFFFF
NO_BED = -1
LSND_PER_BED = 0x100    # lsnd tag of bed i of arena k: LSND_TAG + k + i x LSND_PER_BED
DETAILS_PER_ARENA = 16  # detail tag: DETAIL_TAG + k x 16 + j
BEDS_PER_ARENA = (DETAIL_TAG - LSND_TAG) // LSND_PER_BED   # more would reach the detail tags

# Sound scenery (ssce) placements: scnr +0xD8 rows, palette at scnr +0xE0 (CONFIRMED, decomp
# sound_emitter.cpp object type table); the ssce tag's lsnd is its first attachment.
SCNR_SSCE_ROWS = 0xD8
SSCE_ROW = 0x50
SSCE_ROW_POS = 0x08          # f32 x 3, world units (CONFIRMED)
SSCE_ROW_DIST = 0x3C         # f32 min, max distance override; 0/0 = the tag's own (LIKELY)
SCNR_SSCE_PALETTE = 0xE0
SSCE_PALETTE_ROW = 0x28
SSCE_PALETTE_TAG = 0x04      # datum of the palette entry's ssce tag
SSCE_ATTACHMENTS = 0x94      # block of attachments, the first names the lsnd (LIKELY)
ATTACHMENT_ROW = 0x18
SSCE_DEFAULT_DIST = 0xBC     # f32 min, max distance of the ssce tag (LIKELY)
LSND_GROUP = struct.unpack("<I", b"dnsl")[0]
SSCE_LSND_TAG = 0x3000       # lsnd tag of emitter row i of arena k: + k x 0x100 + i
SSCE_DETAIL_TAG = 0x4000     # detail tag of emitter sound j of arena k: + k x 0x100 + j
SSCE_TAGS_PER_ARENA = 0x100
LOOP_TAGS = LSND_TAG         # loop tags count up from H2AMB_TAG_BASE and stay below the lsnd tags
MAX_BANK_BLOCKS = 64         # ambient.c MAX_BLOCKS: a bank with more is refused whole
BSP_HEAR_ALL = 0x0001        # ambient.c AMB_BSP_HEAR_ALL: no audibility table, every cluster hears
DCBS_CHUNKS_COUNT = 16       # DCBS header: counts[2]
DCBS_CHUNKS_OFFSET = 72      # DCBS header: the chunk section's offset
CHUNK_BYTES = 48             # chunk: cluster u16 at +0, aabb min / max f32 x 6 at +20
CHUNK_AABB = 20
CHUNK_AABB_MAX = CHUNK_AABB + 12   # after the box minimum's three f32
BOX_PAD = 0.01               # level.c cluster_at: the volume of a flat box is not 0

# The sound scenery each arena keeps, most noticeable first: the order the emitter blocks load in,
# so a mode short of sound memory drops the tail. Only what fits 64 KB free in the arena's worst
# mode (single flag CTF); the tracker row has the numbers and what is left out.
SSCE_PICK = {   # under sound/, "/" for the tag path's backslash (ssce_tag_path)
    "midship": ("ambience/sound_scenery/grav_energy/grav_energy",
                "ambience/sound_scenery/blue_plasma/blue_plasma"),
    "lockout": ("ambience/sound_scenery/lockout_offinthecanyon/lockout_offinthecanyon",
                "ambience/sound_scenery/green_hum/green_hum",
                "ambience/sound_scenery/broken_flashy/broken_flashy"),
    "cyclotron": ("ambience/sound_scenery/small_waterfall/small_waterfall",),
    "zanzibar": ("ambience/sound_scenery/zanzibar_distant_battle/zanzibar_distant_battle",
                 "ambience/sound_scenery/waves/waves",
                 "ambience/sound_scenery/zanzibar_horn/zanzibar_horn",
                 "ambience/sound_scenery/zanzibar_big_fan_center/zanzibar_big_fan_center"),
    "foundation": ("ambience/sound_scenery/humming_light/humming_light",
                   "ambience/sound_scenery/stereo_lakeshore/stereo_lakeshore",
                   "ambience/lockout/green_hum/green_hum_mp",
                   "ambience/sound_scenery/slow_turning_fan/slow_turning_fan"),
    "colossus": ("ambience/alphagasgiant/alpha_storm/alpha_storm_mp_low",),
    "ascension": ("ambience/sound_scenery/humming_light_ascension/humming_light_ascension",),
}
# arena -> a Halo CE loop imported INSTEAD of the arena's own bed (Zanzibar, 2026-11-19 ask: real wave sound, no H2 bake): the b30 map's `sound\sfxmbience\exteriors\loopsƇ0medsurf`
# (the medium surf, 7.67 s, 8,547 Hz mono, 32,336 B) read from assets_build/<map>/ambient/loops.bin at <offset>, then (keys keep_rate / keep_seconds) decoded, resampled to keep_rate and cut to keep_seconds
# with the port's seam cross fade (ambient_bank.make_loop): 6,000 Hz x 5.6 s = 16.8 KB instead of 31.6 KB (her #450 order: the fanfare and the bed both fit the tight Zanzibar load, Senior 2026-11-19; the surf has 4 % of its
# energy above 3 kHz, the AICA plays the 6 kHz loop as it is). The Halo 2 bed
# `soundmbience\zanzibar\zanzibar` (a 27 KB wind and room loop at gain 0.0631, -24 dB) is not baked then: AICA has 44 KB to spare, not 59. gain: the track gain, 0..1.
CE_LOOPS = {
    "zanzibar": dict(map="b30", file="ambient/loops.bin", offset=0, size=32336, rate=8547, samples=64672, name="6070medsurf", gain=0.5, fade_ms=1000, keep_rate=6000, keep_seconds=5.6),
}
TRACK_BYTES, DETAIL_BYTES = 0x58, 0x34
ENC_CHANNELS = {0: 1, 1: 2}     # snd! encoding byte: mono, stereo
DCBS_CLUSTERS_COUNT, DCBS_CLUSTERS_OFFSET = 12, 68   # DCBS header: counts[1] and the cluster section offset (convert_bsp.pack_dcbs)
CLUSTER_BYTES = 32              # bsp_cluster (level.c): first_chunk, chunk_count, first_portal, portal_count u32; sky, fog, sound_env, bg_sound i16; pad


def db_to_gain(db: float) -> float:
    return float(10.0 ** (db / 20.0))


def hosted(host: str) -> list:
    """The Halo 2 arenas `host` carries, in ARENAS order."""
    return [a for a in ARENAS if mp_maps.MP_H2_HOSTED.get(a) == host]


def arena_index(arena: str) -> int:
    return ARENAS.index(arena)


def read_bed_list(mp):
    """The arena's structure BSP: (the lsnd of each background sound entry, "" for none; the entry
    each cluster names, NO_BED for none)"""
    import h2bsp
    rg = h2bsp.Region(mp, 0)
    n, at = rg.block(rg.sbsp, SBSP_BEDS)
    lsnds = []
    for i in range(n):
        datum, = struct.unpack_from("<I", mp.m, at + BED_ROW * i + BED_LSND)
        lsnds.append(mp.ref_name(datum) if datum != NO_DATUM else "")
    n, at = rg.block(rg.sbsp, SBSP_CLUSTERS)
    entries = [struct.unpack_from("<h", mp.m, at + CLUSTER_ROW * c + CLUSTER_BED)[0]
               for c in range(n)]
    return lsnds, entries


def arena_beds(lsnds, entries):
    """(the distinct lsnds the clusters name, in entry order; per cluster its index in that list,
    NO_BED for none). Entries naming one lsnd with other gains play the same bed."""
    def lsnd_of(e):
        return lsnds[e] if 0 <= e < len(lsnds) else ""
    beds = []
    for e in sorted(set(entries)):
        name = lsnd_of(e)
        if name and name not in beds:
            beds.append(name)
    cluster_beds = [beds.index(lsnd_of(e)) if lsnd_of(e) else NO_BED for e in entries]
    return beds, cluster_beds


# ---------------------------------------------------------------------------------------------------- reading the lsnd
def read_bed(mp, lsnd: str) -> dict:
    """The lsnd `lsnd` of the open Halo 2 map -> {max_dist, tracks [dict(name, flags, gain_db, fade_in, fade_out, loop)], details [dict(name, snd, period_lo, period_hi, gain_db)]}."""
    m = mp.m
    base = mp.tag_offset("lsnd", lsnd)
    max_dist, = struct.unpack_from("<f", m, base + 0x10)
    out = dict(max_dist=float(max_dist), tracks=[], details=[])
    n, eo = mp.block(base, 0x1C)
    for i in range(n):
        o = eo + i * TRACK_BYTES
        sid, flags, gain, fade_in, fade_out = struct.unpack_from("<IIfff", m, o)
        group, datum = struct.unpack_from("<II", m, o + 0x1C)
        loop = mp.ref_name(datum) if datum != 0xFFFFFFFF else ""
        out["tracks"].append(dict(name=mp.sid(sid), flags=flags, gain_db=float(gain), fade_in=float(fade_in), fade_out=float(fade_out), loop=loop))
    n, eo = mp.block(base, 0x24)
    for i in range(n):
        o = eo + i * DETAIL_BYTES
        sid, group, datum, lo, hi, gain = struct.unpack_from("<IIIfff", m, o)
        snd = mp.ref_name(datum) if datum != 0xFFFFFFFF else ""
        out["details"].append(dict(name=mp.sid(sid), snd=snd, period_lo=float(lo), period_hi=float(hi), gain_db=float(gain)))
    return out


def read_perms(mp, snd: str):
    """snd! -> (rate, channels, [(label, Xbox ADPCM bytes, seconds)]); raises H2Error for a format the port does not read."""
    rate, enc, comp, perms = h2snd.read_leaf(mp, snd)
    if rate is None or comp != h2snd.XBOX_ADPCM or enc not in ENC_CHANNELS:
        raise h2map.H2Error(f"{snd}: encoding {enc} compression {comp} rate {rate} (expected mono or stereo Xbox ADPCM)")
    ch = ENC_CHANNELS[enc]
    rows = []
    for label, data in perms:
        if not data or len(data) % (36 * ch):
            raise h2map.H2Error(f"{snd}: permutation {label!r} is {len(data)} bytes, not whole {36 * ch} byte blocks")
        rows.append((label, data, len(data) // (36 * ch) * 64 / rate))
    return rate, ch, rows


# ---------------------------------------------------------------------------------------------------- baking
def bake_loop(rate, ch, rows, ffmpeg, wav2adpcm, tmp, key):
    """Loop permutations -> dict(data, rate, samples, seconds, version) of the one ambient_bank.pick_version takes, mono, seam cross faded."""
    v = ab.pick_version([dict(seconds=s, label=l, raw=d) for l, d, s in rows])
    out_rate = ab.loop_rate(v["seconds"])
    pcm = ab.decode_chain([v["raw"]], 1, rate, ch, ffmpeg, out_rate, tmp, key)
    loop, length = ab.make_loop(pcm, out_rate)
    return dict(data=ab.adpcm(loop, out_rate, wav2adpcm, tmp, key), rate=out_rate, samples=length, seconds=v["seconds"], version=v["label"])


def bake_detail(rate, ch, rows, ffmpeg, wav2adpcm, tmp, key):
    """Detail permutations -> rows of AICA ADPCM one-shots (mono, 11.025 kHz, or lower to fit 65534 samples; longer than that is skipped), then ambient_bank.pick_detail_perms."""
    import convert_audio as ca
    out = []
    for i, (label, raw, seconds) in enumerate(rows):
        r = int(min(BED_RATE, ab.LOOP_MAX / seconds))
        if r < ab.MIN_RATE:
            continue
        _, data, out_rate, samples, _rms, _peak = ca.convert_one((f"{key}_{i}", raw, 1, rate, ch, r, 1), ffmpeg, wav2adpcm, tmp)
        out.append(dict(data=data, size=len(data), rate=out_rate, samples=samples, channels=1, version=label))
    return ab.pick_detail_perms(out)


def pack_unique(rows):
    """The loops of `rows` ([(track, baked)]) with identical audio once: [(track, baked)] and the dropped track names."""
    seen, keep, dropped = {}, [], []
    for t, b in rows:
        digest = hashlib.sha1(b["data"]).hexdigest()
        if digest in seen:
            dropped.append(t["name"])
            continue
        seen[digest] = t["name"]
        keep.append((t, b))
    return keep, dropped


def source_digest(rows) -> str:
    h = hashlib.sha1()
    for label, data, _ in rows:
        h.update(label.encode() + data)
    return h.hexdigest()


def arena_clusters(arena: str) -> int:
    dcb = B / "h2" / arena / f"{arena}.dcb"
    if not dcb.is_file():
        return 0
    with open(dcb, "rb") as f:
        head = f.read(16)
    return struct.unpack_from("<I", head, DCBS_CLUSTERS_COUNT)[0] if head[:4] == b"DCBS" else 0


def plan_arena(arena: str, tmp: Path, plan_only: bool = False):
    """The arena's baked beds: dict(arena, beds [dict(lsnd, max_dist, loops, details, dropped)],
    cluster_beds: per cluster its bed, None = every cluster bed 0, emitters: plan_emitters), None
    without its Halo 2 map."""
    path = h2map.find_map(arena + ".map")
    if path is None:
        print(f"h2_ambience: {arena}: no Halo 2 map ({h2map.extract_command(arena + '.map')}): the arena stays silent")
        return None
    mp = h2map.H2Map(path)
    try:
        names, cluster_beds = arena_beds(*read_bed_list(mp))
        if not names:
            print(f"h2_ambience: {arena}: no cluster names a background sound: "
                  "the arena stays silent")
            return None
        emitters = plan_emitters(mp, arena, tmp)
        ce = ce_bed(mp, arena, names[0], tmp)
        if ce is not None:   # the imported CE loop is the whole arena's bed
            return dict(arena=arena, beds=[ce], cluster_beds=None, emitters=emitters)
        beds = [plan_bed(mp, name, tmp, bed_key(arena, i)) for i, name in enumerate(names)]
        return dict(arena=arena, beds=beds, cluster_beds=cluster_beds, emitters=emitters)
    finally:
        mp.close()


def bed_key(arena: str, i: int) -> str:
    """temp file prefix of the arena's bed i"""
    return arena if i == 0 else f"{arena}_b{i}"


def ce_bed(mp, arena: str, lsnd: str, tmp: Path):
    """CE_LOOPS: the imported Halo CE loop as the arena's one bed, None to bake its own"""
    ce = CE_LOOPS.get(arena)
    if not ce:
        return None
    src = B / ce["map"] / ce["file"]
    if not src.is_file():
        print(f"h2_ambience: {arena}: no {src} (bake {ce['map']} first): the Halo 2 bed stays")
        return None
    data = src.read_bytes()[ce["offset"]:ce["offset"] + ce["size"]]
    if len(data) != ce["size"]:
        print(f"h2_ambience: {arena}: {src} is shorter than the CE loop's bytes: "
              "the Halo 2 bed stays")
        return None
    fade = ce["fade_ms"] / 1000.0
    t = dict(name=ce["name"], flags=0, gain_db=20.0 * math.log10(ce["gain"]), fade_in=fade,
             fade_out=fade, loop="CE " + ce["name"])
    source = hashlib.sha1(data).hexdigest()
    baked = dict(data=data, rate=ce["rate"], samples=ce["samples"],
                 seconds=ce["samples"] / ce["rate"], version="ce_" + ce["name"], source=source)
    if ce.get("keep_rate"):
        baked = trim_ce_loop(ce, data, tmp)
        baked["source"] = source
    bed = read_bed(mp, lsnd)
    return dict(lsnd="Halo CE " + ce["name"], max_dist=bed["max_dist"], loops=[(t, baked)],
                details=[], dropped=[])


def trim_ce_loop(ce: dict, data: bytes, tmp: Path) -> dict:
    """The CE loop decoded from AICA ADPCM, resampled to keep_rate and looped at keep_seconds (the
    seam blends the head with the samples after the cut: the source continues), encoded again"""
    import numpy as np
    import preview
    key = "ce_" + ce["name"]
    rate = ce["keep_rate"]
    pcm = np.asarray(preview.decode_aica(data, 1), "<i2").tobytes()
    x = ab.decode_chain([pcm], 0, ce["rate"], 1, h2snd.ffmpeg_path(), rate, tmp, key)
    want = int(ce["keep_seconds"] * rate)
    xf = int(ab.XFADE_SECONDS * rate)
    loop, length = ab.make_loop(x[:want + xf], rate)
    keep = ab.adpcm(loop, rate, h2snd.kos_wav2adpcm(), tmp, key)
    return dict(data=keep, rate=rate, samples=length, seconds=length / rate,
                version=key + "_trim")


def plan_bed(mp, lsnd: str, tmp: Path, key: str) -> dict:
    """One lsnd baked: dict(lsnd, max_dist, loops [(track, baked)], details [(detail, rows)],
    dropped); key names its temp files"""
    ffmpeg = h2snd.ffmpeg_path()
    wav2adpcm = h2snd.kos_wav2adpcm()
    bed = read_bed(mp, lsnd)
    loops = []
    for t in bed["tracks"]:   # a track without a loop snd has nothing to play
        if not t["loop"]:
            continue
        rate, ch, rows = read_perms(mp, t["loop"])
        baked = bake_loop(rate, ch, rows, ffmpeg, wav2adpcm, tmp, f"{key}_t{len(loops)}")
        baked["source"] = source_digest(rows)
        loops.append((t, baked))
    loops, dropped = pack_unique(loops)
    details = []
    for d in bed["details"]:
        if not d["snd"]:
            continue
        rate, ch, rows = read_perms(mp, d["snd"])
        picked = bake_detail(rate, ch, rows, ffmpeg, wav2adpcm, tmp, f"{key}_d{len(details)}")
        if picked:
            details.append((d, picked))
    return dict(lsnd=lsnd, max_dist=bed["max_dist"], loops=loops, details=details, dropped=dropped)


# ----------------------------------------------------------------------------------- sound scenery
def ssce_tag_path(path: str) -> str:
    """SSCE_PICK's short path -> the ssce tag's name"""
    return "sound" + BS + path.replace("/", BS)


def read_ssce_rows(mp) -> list:
    """The scenario's sound scenery placements: [dict(tag, pos, dist)], dist the placement's
    (min, max) override, (0, 0) for the tag's own"""
    m = mp.m
    scnr = next(t for t in mp.tags if t[0] == "scnr")
    so = mp.off(scnr[2])
    n, at = mp.block(so, SCNR_SSCE_PALETTE)
    palette = []
    for i in range(n):
        datum, = struct.unpack_from("<I", m, at + SSCE_PALETTE_ROW * i + SSCE_PALETTE_TAG)
        palette.append(mp.ref_name(datum) if datum != NO_DATUM else "")
    n, at = mp.block(so, SCNR_SSCE_ROWS)
    rows = []
    for i in range(n):
        row = at + SSCE_ROW * i
        kind, = struct.unpack_from("<h", m, row)
        if not 0 <= kind < len(palette) or not palette[kind]:
            continue
        pos = struct.unpack_from("<3f", m, row + SSCE_ROW_POS)
        dist = struct.unpack_from("<2f", m, row + SSCE_ROW_DIST)
        rows.append(dict(tag=palette[kind], pos=[float(v) for v in pos],
                         dist=(float(dist[0]), float(dist[1]))))
    return rows


def read_ssce_tag(mp, tag: str) -> dict:
    """The ssce tag: dict(lsnd, dist), its first attachment's lsnd and its own (min, max)"""
    m = mp.m
    base = mp.tag_offset("ssce", tag)
    n, at = mp.block(base, SSCE_ATTACHMENTS)
    lsnd = ""
    for i in range(n):
        group, datum = struct.unpack_from("<II", m, at + ATTACHMENT_ROW * i)
        if group == LSND_GROUP and datum != NO_DATUM:
            lsnd = mp.ref_name(datum)
            break
    if not lsnd:
        raise h2map.H2Error(f"{tag}: no lsnd attachment")
    dist = struct.unpack_from("<2f", m, base + SSCE_DEFAULT_DIST)
    return dict(lsnd=lsnd, dist=(float(dist[0]), float(dist[1])))


def placement_dist(row: dict, tag: dict) -> tuple:
    """(min, max) of one placement: its override, else the tag's"""
    return row["dist"] if any(row["dist"]) else tag["dist"]


def plan_emitters(mp, arena: str, tmp: Path) -> list:
    """SSCE_PICK's sound scenery of the arena, baked: [dict(tag, sound, places [dict(pos,
    dist)])] in priority order"""
    rows = read_ssce_rows(mp)
    out = []
    for n, short in enumerate(SSCE_PICK.get(arena, ())):
        tag = ssce_tag_path(short)
        places = [r for r in rows if r["tag"] == tag]
        if not places:
            raise h2map.H2Error(f"{arena}: {tag} is not placed")
        info = read_ssce_tag(mp, tag)
        sound = plan_bed(mp, info["lsnd"], tmp, f"{arena}_e{n}")
        out.append(dict(tag=tag, sound=sound,
                        places=[dict(pos=r["pos"], dist=placement_dist(r, info))
                                for r in places]))
    return out


def read_cluster_boxes(arena: str) -> list:
    """The arena's .dcb cluster boxes [(lo, hi) or None], grown from its chunks as level.c
    builds cluster_lo / cluster_hi. The staged objects variant (<arena>.objects.dcb) keeps the
    same clusters."""
    dcb = (B / "h2" / arena / f"{arena}.dcb").read_bytes()
    clusters, = struct.unpack_from("<I", dcb, DCBS_CLUSTERS_COUNT)
    chunks, = struct.unpack_from("<I", dcb, DCBS_CHUNKS_COUNT)
    at, = struct.unpack_from("<I", dcb, DCBS_CHUNKS_OFFSET)
    boxes = [None] * clusters
    for i in range(chunks):
        row = at + CHUNK_BYTES * i
        c, = struct.unpack_from("<H", dcb, row)
        if c >= clusters:
            continue
        lo = struct.unpack_from("<3f", dcb, row + CHUNK_AABB)
        hi = struct.unpack_from("<3f", dcb, row + CHUNK_AABB_MAX)
        if boxes[c] is None:
            boxes[c] = (list(lo), list(hi))
            continue
        for k in range(3):
            boxes[c][0][k] = min(boxes[c][0][k], lo[k])
            boxes[c][1][k] = max(boxes[c][1][k], hi[k])
    return boxes


def box_gap(box, p) -> float:
    """distance from p to the box, 0 inside"""
    lo, hi = box
    return math.sqrt(sum(max(lo[k] - p[k], 0.0, p[k] - hi[k]) ** 2 for k in range(3)))


def box_volume(box) -> float:
    """the box's volume, each side padded as level.c cluster_at does"""
    lo, hi = box
    return math.prod(hi[k] - lo[k] + BOX_PAD for k in range(3))


def emitter_cluster(boxes: list, p) -> tuple:
    """(cluster, inside): the smallest box around p (level.c cluster_at), else the nearest box"""
    found = [(box_volume(b), c) for c, b in enumerate(boxes) if b and box_gap(b, p) == 0.0]
    if found:
        return min(found)[1], True
    near = min((box_gap(b, p), c) for c, b in enumerate(boxes) if b)
    return near[1], False


# ---------------------------------------------------------------------------------------------------- the bank
def strip_own(bank: dict) -> dict:
    """The bank without any row this step wrote (they are the tail of every table): a re-run replaces, never doubles."""
    arenas = set(ARENAS)
    return dict(blocks=[b for b in bank["blocks"] if not OWN_BLOCK.match(b)],
                loops=[l for l in bank["loops"] if l["tag"] < H2AMB_TAG_BASE],
                lsnds=[l for l in bank["lsnds"] if l["tag"] < H2AMB_TAG_BASE],
                bsps=[b for b in bank["bsps"] if b["name"] not in arenas])


def pad32(clips: bytearray):
    while len(clips) % 32:
        clips.append(0)


def add_loop(bank: dict, baked: dict, block: str, entries: list, ids: dict,
             clips: bytearray) -> int:
    """The bank loop row of `baked`: added with its clip, or the row of the same audio the arena
    already added (beds that share a loop play one copy)"""
    digest = hashlib.sha1(baked["data"]).hexdigest()
    if digest in ids:
        return ids[digest]
    pad32(clips)
    tag = H2AMB_TAG_BASE + len([l for l in bank["loops"] if l["tag"] >= H2AMB_TAG_BASE])
    entries.append(dict(tag=tag, file=f"{OUT_DIR}/loops.bin", offset=len(clips),
                        size=len(baked["data"]), rate=baked["rate"], channels=1,
                        samples=baked["samples"], loop=True))
    clips += baked["data"]
    if block not in bank["blocks"]:
        bank["blocks"].append(block)
    bank["loops"].append(dict(tag=tag, block=bank["blocks"].index(block), entry=len(entries) - 1,
                              rate=baked["rate"], flags=0))
    ids[digest] = len(bank["loops"]) - 1
    return ids[digest]


def bed_track(t: dict, loop: int, dist=(0.0, 0.0)) -> dict:
    """A track row; a bed plays at any distance (0, 0), an emitter within dist (min, max)"""
    return dict(loop=loop, flags=t["flags"] & 3, fade_in_ms=min(65535, int(t["fade_in"] * 1000)),
                fade_out_ms=min(65535, int(t["fade_out"] * 1000)), gain=db_to_gain(t["gain_db"]),
                min_dist=dist[0], max_dist=dist[1])


def add_detail_clips(tag: int, rows: list, entries: list, clips: bytearray):
    """the permutations of one detail sound into the play block's entries and loops.bin"""
    for r in rows:
        pad32(clips)
        entries.append(dict(tag=tag, file=f"{OUT_DIR}/loops.bin", offset=len(clips),
                            size=r["size"], rate=r["rate"], channels=1, samples=r["samples"]))
        clips += r["data"]


def detail_row(d: dict, rows: list, tag: int, dist=(0.0, 0.0)) -> dict:
    """the lsnd detail row; a bed's plays at any distance (0, 0), an emitter's within dist"""
    longest = max(1000.0 * r["samples"] / r["rate"] for r in rows)
    return dict(tag=tag, gain=db_to_gain(d["gain_db"]), period_lo=d["period_lo"],
                period_hi=d["period_hi"], longest_ms=int(longest), min_dist=dist[0],
                max_dist=dist[1], flags=0)


def add_detail(d: dict, rows: list, k: int, entries: list, tags: dict, clips: bytearray) -> dict:
    """The lsnd detail row of `d`; its clips are added once per arena (shared by its beds)"""
    if d["snd"] not in tags:
        if len(tags) >= DETAILS_PER_ARENA:
            raise ValueError(f"more than {DETAILS_PER_ARENA} detail sounds in one arena")
        tags[d["snd"]] = H2AMB_TAG_BASE + DETAIL_TAG + k * DETAILS_PER_ARENA + len(tags)
        add_detail_clips(tags[d["snd"]], rows, entries, clips)
    return detail_row(d, rows, tags[d["snd"]])


def emitter_detail(d: dict, rows: list, k: int, entries: list, tags: dict, bed_tags: dict,
                   clips: bytearray, dist) -> dict:
    """An emitter's detail row: a sound the beds already hold keeps their tag (no new clip)"""
    snd = d["snd"]
    if snd in bed_tags:
        return detail_row(d, rows, bed_tags[snd], dist)
    if snd not in tags:
        if len(tags) >= SSCE_TAGS_PER_ARENA:
            raise ValueError(f"more than {SSCE_TAGS_PER_ARENA} emitter detail sounds in one arena")
        tags[snd] = H2AMB_TAG_BASE + SSCE_DETAIL_TAG + k * SSCE_TAGS_PER_ARENA + len(tags)
        add_detail_clips(tags[snd], rows, entries, clips)
    return detail_row(d, rows, tags[snd], dist)


def emitter_lsnd(bank: dict, k: int, n: int, tracks: list, details: list, dist) -> int:
    """One lsnd row per (emitter kind, distance): its index in the bank"""
    if n >= SSCE_TAGS_PER_ARENA:
        raise ValueError(f"more than {SSCE_TAGS_PER_ARENA} emitter rows in one arena")
    bank["lsnds"].append(dict(tag=H2AMB_TAG_BASE + SSCE_LSND_TAG + k * SSCE_TAGS_PER_ARENA + n,
                              flags=0, period_scale=1.0, max_dist=dist[1], tracks=tracks,
                              details=details))
    return len(bank["lsnds"]) - 1


def add_emitters(bank: dict, plan: dict, k: int, loop_ids: dict, bed_tags: dict,
                 blocks_json: list, clips: bytearray) -> tuple:
    """Append the arena's sound scenery: one play block per kind, in SSCE_PICK order. Returns
    (ssce rows, block ids, report rows)."""
    arena = plan["arena"]
    boxes = read_cluster_boxes(arena)
    tags = {}
    lsnd_of = {}
    rows = []
    block_ids = []
    report = []
    for n, em in enumerate(plan["emitters"]):
        block = f"{EMITTER_BLOCK}{k}_{n}"
        detail_block = block + EMITTER_DETAIL
        entries = []
        detail_entries = []
        sound = em["sound"]
        loops = [(t, add_loop(bank, b, block, entries, loop_ids, clips)) for t, b in sound["loops"]]
        for place in em["places"]:
            dist = place["dist"]
            key = (n, dist)
            if key not in lsnd_of:
                tracks = [bed_track(t, loop, dist) for t, loop in loops]
                details = [emitter_detail(d, r, k, detail_entries, tags, bed_tags, clips, dist)
                           for d, r in sound["details"]]
                lsnd_of[key] = emitter_lsnd(bank, k, len(lsnd_of), tracks, details, dist)
            cluster, inside = emitter_cluster(boxes, place["pos"])
            rows.append(dict(pos=place["pos"], lsnd=lsnd_of[key], cluster_plus1=cluster + 1))
            report.append(dict(tag=em["tag"].split(BS)[-1], pos=[round(v, 2) for v in place["pos"]],
                               dist=list(dist), cluster=cluster, inside=inside, block=block))
        for name, block_entries in ((block, entries), (detail_block, detail_entries)):
            if not block_entries:
                continue
            if name not in bank["blocks"]:
                bank["blocks"].append(name)
            blocks_json.append(dict(name=name, bsps=[arena], entries=block_entries))
            block_ids.append(bank["blocks"].index(name))
        report.append(dict(block=block, loop_bytes=sum(e["size"] for e in entries),
                           detail_bytes=sum(e["size"] for e in detail_entries)))
    return rows, block_ids, report


def bed_report(bed: dict) -> dict:
    loops = [dict(track=t["name"], gain=round(db_to_gain(t["gain_db"]), 4), rate=b["rate"],
                  samples=b["samples"], seconds=round(b["seconds"], 2), version=b["version"],
                  bytes=len(b["data"])) for t, b in bed["loops"]]
    details = [dict(snd=d["snd"], period=[d["period_lo"], d["period_hi"]], perms=len(rows),
                    bytes=sum(r["size"] for r in rows)) for d, rows in bed["details"]]
    return dict(lsnd=bed["lsnd"], loops=loops, details=details,
                dropped_duplicate_tracks=bed["dropped"])


def add_arena(bank: dict, plan: dict, blocks_json: list, clips: bytearray, clusters: int) -> dict:
    """Append one baked arena to `bank` (strip_own'd) and its play blocks to blocks_json: one lsnd
    per bed, the bsp row's palette in bed order; clips is the PC-side loops.bin. Returns the
    arena's numbers."""
    k = arena_index(plan["arena"])
    arena = plan["arena"]
    loop_block = f"{LOOP_BLOCK}{k}"
    detail_block = f"{DETAIL_BLOCK}{k}"
    loop_entries, loop_ids = [], {}
    detail_entries, detail_tags = [], {}
    palette = []
    if len(plan["beds"]) > BEDS_PER_ARENA:
        raise ValueError(f"more than {BEDS_PER_ARENA} beds in one arena")
    for i, bed in enumerate(plan["beds"]):
        tracks = [bed_track(t, add_loop(bank, b, loop_block, loop_entries, loop_ids, clips))
                  for t, b in bed["loops"]]
        details = [add_detail(d, rows, k, detail_entries, detail_tags, clips)
                   for d, rows in bed["details"]]
        bank["lsnds"].append(dict(tag=H2AMB_TAG_BASE + LSND_TAG + k + i * LSND_PER_BED, flags=0,
                                  period_scale=1.0, max_dist=bed["max_dist"], tracks=tracks,
                                  details=details))
        palette.append(len(bank["lsnds"]) - 1 if tracks or details else -1)
    bsp_blocks = []
    if loop_entries:
        blocks_json.append(dict(name=loop_block, bsps=[arena], entries=loop_entries))
        bsp_blocks.append(bank["blocks"].index(loop_block))
    if detail_entries:
        bank["blocks"].append(detail_block)
        blocks_json.append(dict(name=detail_block, bsps=[arena], entries=detail_entries))
        bsp_blocks.append(len(bank["blocks"]) - 1)
    ssce, emitter_blocks, emitters = add_emitters(bank, plan, k, loop_ids, detail_tags,
                                                  blocks_json, clips)
    flags = BSP_HEAR_ALL if ssce else 0
    bank["bsps"].append(dict(name=arena, clusters=clusters, palette=palette, ssce=ssce,
                             blocks=bsp_blocks + emitter_blocks, pas=b"", flags=flags))
    blocks = [e for e in emitters if "loop_bytes" in e]
    return dict(beds=[bed_report(bed) for bed in plan["beds"]],
                loop_bytes=sum(e["size"] for e in loop_entries),
                detail_bytes=sum(e["size"] for e in detail_entries), clusters=clusters,
                cluster_beds=plan["cluster_beds"],
                emitter_bytes=sum(e["loop_bytes"] + e["detail_bytes"] for e in blocks),
                emitters=emitters)


def check_bank(bank: dict):
    """The limits ambient.c and the tag ranges set"""
    if len(bank["blocks"]) > MAX_BANK_BLOCKS:
        raise ValueError(f"{len(bank['blocks'])} play blocks, ambient.c takes {MAX_BANK_BLOCKS}")
    own = [loop["tag"] for loop in bank["loops"] if loop["tag"] >= H2AMB_TAG_BASE]
    if own and max(own) >= H2AMB_TAG_BASE + LOOP_TAGS:
        raise ValueError("loop tags reach the lsnd tags")


def build(host: str, only: str | None = None, plan_only: bool = False) -> dict:
    arenas = [a for a in hosted(host) if only in (None, a)]
    if not arenas:
        print(f"h2_ambience: {host} hosts no Halo 2 map: nothing to do")
        return {}
    base = B / host
    sfx = base / "sfx"
    bank_path = sfx / "ambient.bin"
    bank = ab.read_bank(bank_path.read_bytes()) if bank_path.is_file() else dict(blocks=[], loops=[], lsnds=[], bsps=[])
    bank = strip_own(bank)
    blocks_json, clips, report = [], bytearray(), {}
    with tempfile.TemporaryDirectory(prefix="h2amb_") as t:
        for arena in arenas:
            plan = plan_arena(arena, Path(t), plan_only)
            if plan is None:
                continue
            report[arena] = add_arena(bank, plan, blocks_json, clips, arena_clusters(arena))
    check_bank(bank)
    if plan_only:
        print(json.dumps(report, indent=1))
        return report
    sfx.mkdir(parents=True, exist_ok=True)
    (base / OUT_DIR).mkdir(parents=True, exist_ok=True)
    (base / OUT_DIR / "loops.bin").write_bytes(clips)
    (sfx / SIDE_FILE).write_text(json.dumps({"blocks": blocks_json}, indent=1), encoding="utf-8")
    bank_path.write_bytes(ab.pack_bank(bank))
    (base / OUT_DIR / "report.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    for arena, r in report.items():
        aica = (r["loop_bytes"] + r["detail_bytes"]) / 1024
        print(f"{host}: {arena} ambience: {len(r['beds'])} beds, {r['loop_bytes'] / 1024:.1f} KB "
              f"loops + {r['detail_bytes'] / 1024:.1f} KB details, {r['clusters']} clusters, "
              f"AICA {aica:.1f} KB; emitters {r['emitter_bytes'] / 1024:.1f} KB")
    return report


# ---------------------------------------------------------------------------------------------------- the staged BSP
def mark_clusters(dcb: bytes, cluster_beds=None) -> bytes:
    """A DCBS with every cluster's sound environment set to 0 and its background sound palette to
    its bed (cluster_beds, the Halo 2 cluster order the converter keeps; None: bed 0 everywhere).
    convert_h2bsp writes -1 for both; ambient.c bed_update plays the bed of the camera's cluster.
    Idempotent; the rest of the file is byte for byte."""
    if dcb[:4] != b"DCBS":
        raise ValueError("not a DCBS bsp")
    count, = struct.unpack_from("<I", dcb, DCBS_CLUSTERS_COUNT)
    off, = struct.unpack_from("<I", dcb, DCBS_CLUSTERS_OFFSET)
    if off + count * CLUSTER_BYTES > len(dcb):
        raise ValueError("cluster table past the end of the file")
    if cluster_beds is not None and len(cluster_beds) != count:
        raise ValueError(f"{len(cluster_beds)} cluster beds for {count} clusters")
    out = bytearray(dcb)
    for c in range(count):
        bed = 0 if cluster_beds is None else cluster_beds[c]
        struct.pack_into("<hh", out, off + c * CLUSTER_BYTES + 20, 0, bed)   # sound_env, bg_sound
    return bytes(out)


def mark_staged(host_dir: Path, staged_root: Path, arena: str) -> bool:
    """stage_mp_hosted: when the host's bake gave `arena` a bed (h2_ambience/report.json), mark the staged bsp/<arena>.dcb. False when there is none (the arena stays as converted)."""
    report = host_dir / OUT_DIR / "report.json"
    if not report.is_file():
        return False
    row = json.loads(report.read_text(encoding="utf-8")).get(arena)
    if row is None:
        return False
    dcb = Path(staged_root) / "bsp" / f"{arena}.dcb"
    dcb.write_bytes(mark_clusters(dcb.read_bytes(), row.get("cluster_beds")))
    return True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True, help="the host map folder (assets_build/<map>), e.g. hangemhigh")
    ap.add_argument("--arena", choices=sorted(ARENAS), help="one hosted Halo 2 map only")
    ap.add_argument("--plan", action="store_true", help="bake in a temp folder and print the numbers; writes nothing")
    a = ap.parse_args(argv)
    bake_limits.apply()
    build(a.map, a.arena, a.plan)


if __name__ == "__main__":
    main()
