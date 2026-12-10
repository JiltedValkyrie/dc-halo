#!/usr/bin/env python3
r"""MULTIPLAYER ambience of the hosted Halo 2 maps (F15.n; Halo: DCE DEPARTURE, OpenCE has no Halo 2): Midship, Lockout, Cyclotron play the background sound their own scenario names.

  python tools/assets/h2_ambience.py --map hangemhigh [--arena lockout] [--plan]

design rule (2026-11-04): ambience in EVERY map. The three Halo 2 maps (mp_maps.MP_H2_HOSTED) ride in hangemhigh's folder, whose sfx_index.bin / ambient.bin know only the host's
own BSP, so ambient_init("midship") and sfx_enter_area("midship") failed ("BSP is not an area of sfx_index.bin": no ambience, and every area-restricted play block, the match death
voices among them, skipped). This step reads each Halo 2 map's bed (tools/assets/h2map.py, h2snd.py: the maintainer's own disc, git-ignored export/h2/maps), bakes it with the rules of
ambient_bank.py and ADDS the arena to the host's sfx/ambient.bin; sfx_areas.py makes the arena an area (alias of the host BSP's sound set) and build_map.stage_mp_hosted marks the staged
.dcb's clusters with background sound palette 0 (mark_clusters; the Halo 2 converter writes -1).

What plays (read off the maps 2026-11-04, CONFIRMED by the scnr / sbsp references of each tag): the lsnd BEDS below, the looping sound the scenario's background sound palette names.
  lsnd (H2, cache version 8): +0x1C tracks (block, 0x58 B: name sid, flags, gain dB, fade in s, fade out s, tag refs start / loop / end / alternate loop / alternate end, each group u32 + datum u32),
  +0x24 details (block, 0x34 B: name sid, snd! ref, period lo s, period hi s, gain dB (0), flags, yaw / pitch bounds, distance bounds); +0x10 maximum distance (a bed ignores it).
  The loops are 44100 Hz STEREO Xbox ADPCM (snd! encoding 1, compression 1: tools/assets/h2snd.py read_leaf) with 3 to 6 permutations.
Port rules (ambient_bank.py, docs/archive/audio/AUDIO.md Ambient): one version per loop (the longest up to 8 s), mono (L+R), 7.35 to 11.025 kHz so it fits the 16 bit AICA loop counter,
0.1 s equal power seam cross fade, no start / end / alternate sounds. Tracks whose loop audio is identical are ONE track (the AICA plays mono); none of the three maps has such a pair today (Lockout's front and rear speakers are different audio).
Details are one-shots at 11.025 kHz mono, at most 8 permutations and 20 KB each (ambient_bank.pick_detail_perms), played centred at the bed's period as the campaign's bed details are.
Not baked: the sound scenery loops (ssce: grav lift, water, flies ...), the machines' lsnds, Cyclotron's cyclo_water_room second bed (its cluster map is in the sbsp), sound environments.

Output (assets_build/<host>/):
  sfx/ambient.bin               the host's DCAB with the arena's rows appended (loops, lsnd, tracks, details, bsp row `<arena>`, blocks h2a<k> / h2d<k>); rewritten whole, idempotent
  sfx/play_blocks_h2amb.json    the play blocks (area = the arena), read by sfx_areas.py
  h2_ambience/loops.bin         the clips (PC only), report.json the numbers (PC only)
Tags: H2AMB_TAG_BASE + n (synthetic sfx tags, far above any real snd! tag; h2snd 0x4F560000, vehicle_audio 0x4F570000, mp_deathvox 0x4D440000).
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
H2AMB_TAG_BASE = 0x4F580000   # loops from +0, lsnds from +0x1000, details from +0x2000
LSND_TAG, DETAIL_TAG = 0x1000, 0x2000
SIDE_FILE = "play_blocks_h2amb.json"
OUT_DIR = "h2_ambience"
OWN_BLOCK = re.compile(r"^h2[ad]\d+$")
BED_RATE = 11025
BS = chr(92)
# arena -> the bed lsnd its scenario names (scnr / sbsp refs, 2026-11-04). Block ids follow this order: h2a0 / h2d0 Midship, h2a1 / h2d1 Lockout, h2a2 / h2d2 Cyclotron, h2a3 / h2d3 Zanzibar.
BEDS = {
    "midship": BS.join(("sound", "ambience", "midship", "midship")),
    "lockout": BS.join(("sound", "ambience", "lockout", "lockout", "lockout")),
    "cyclotron": BS.join(("sound", "ambience", "cyclotron", "cyclotron", "cyclotron")),
    "zanzibar": BS.join(("sound", "ambience", "zanzibar", "zanzibar")),   # #52, host bloodgulch (h2a3 / h2d3); the ocean loop and shaft are sound scenery: not baked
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
    """The Halo 2 arenas `host` carries, in BEDS order."""
    return [a for a in BEDS if mp_maps.MP_H2_HOSTED.get(a) == host]


def arena_index(arena: str) -> int:
    return list(BEDS).index(arena)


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
    """The arena's baked bed: dict(lsnd, max_dist, tracks, details, dropped, loops, detail_rows) or None when its Halo 2 map is not extracted."""
    path = h2map.find_map(arena + ".map")
    if path is None:
        print(f"h2_ambience: {arena}: no Halo 2 map ({h2map.extract_command(arena + '.map')}): the arena stays silent")
        return None
    ffmpeg = h2snd.ffmpeg_path()
    wav2adpcm = h2snd.kos_wav2adpcm()
    mp = h2map.H2Map(path)
    try:
        bed = read_bed(mp, BEDS[arena])
        # tracks: the loops the port plays (a track without a loop snd has nothing to play)
        loops = []
        ce = CE_LOOPS.get(arena)
        src = B / ce["map"] / ce["file"] if ce else None
        if ce and src.is_file():   # the imported CE loop is the whole bed
            data = src.read_bytes()[ce["offset"]:ce["offset"] + ce["size"]]
            if len(data) == ce["size"]:
                t = dict(name=ce["name"], flags=0, gain_db=20.0 * math.log10(ce["gain"]), fade_in=ce["fade_ms"] / 1000.0, fade_out=ce["fade_ms"] / 1000.0, loop="CE " + ce["name"])
                baked = dict(data=data, rate=ce["rate"], samples=ce["samples"], seconds=ce["samples"] / ce["rate"], version="ce_" + ce["name"], source=hashlib.sha1(data).hexdigest())
                if ce.get("keep_rate"):   # trimmed: decode the AICA ADPCM, resample, loop at keep_seconds (the seam blends the head with the samples that follow the cut: the source continues), encode again
                    import numpy as np
                    import preview
                    pcm = np.asarray(preview.decode_aica(data, 1), "<i2").tobytes()
                    x = ab.decode_chain([pcm], 0, ce["rate"], 1, ffmpeg, ce["keep_rate"], tmp, "ce_" + ce["name"])
                    want = int(ce["keep_seconds"] * ce["keep_rate"])
                    xf = int(ab.XFADE_SECONDS * ce["keep_rate"])
                    loop, length = ab.make_loop(x[:want + xf], ce["keep_rate"])
                    keep = ab.adpcm(loop, ce["keep_rate"], wav2adpcm, tmp, "ce_" + ce["name"])
                    baked = dict(data=keep, rate=ce["keep_rate"], samples=length, seconds=length / ce["keep_rate"], version="ce_" + ce["name"] + "_trim", source=hashlib.sha1(data).hexdigest())
                return dict(arena=arena, lsnd="Halo CE " + ce["name"], max_dist=bed["max_dist"], loops=[(t, baked)], details=[], dropped=[])
            print(f"h2_ambience: {arena}: {src} is shorter than the CE loop's bytes: the Halo 2 bed stays")
        elif ce:
            print(f"h2_ambience: {arena}: no {src} (bake {ce['map']} first): the Halo 2 bed stays")
        for t in bed["tracks"]:
            if not t["loop"]:
                continue
            rate, ch, rows = read_perms(mp, t["loop"])
            baked = bake_loop(rate, ch, rows, ffmpeg, wav2adpcm, tmp, f"{arena}_t{len(loops)}")
            baked["source"] = source_digest(rows)
            loops.append((t, baked))
        loops, dropped = pack_unique(loops)
        details = []
        for d in bed["details"]:
            if not d["snd"]:
                continue
            rate, ch, rows = read_perms(mp, d["snd"])
            picked = bake_detail(rate, ch, rows, ffmpeg, wav2adpcm, tmp, f"{arena}_d{len(details)}")
            if picked:
                details.append((d, picked))
        return dict(arena=arena, lsnd=BEDS[arena], max_dist=bed["max_dist"], loops=loops, details=details, dropped=dropped)
    finally:
        mp.close()


# ---------------------------------------------------------------------------------------------------- the bank
def strip_own(bank: dict) -> dict:
    """The bank without any row this step wrote (they are the tail of every table): a re-run replaces, never doubles."""
    arenas = set(BEDS)
    return dict(blocks=[b for b in bank["blocks"] if not OWN_BLOCK.match(b)],
                loops=[l for l in bank["loops"] if l["tag"] < H2AMB_TAG_BASE],
                lsnds=[l for l in bank["lsnds"] if l["tag"] < H2AMB_TAG_BASE],
                bsps=[b for b in bank["bsps"] if b["name"] not in arenas])


def add_arena(bank: dict, plan: dict, blocks_json: list, clips: bytearray, clusters: int) -> dict:
    """Append one baked arena to `bank` (strip_own'd) and its play blocks to blocks_json; clips is the PC-side loops.bin. Returns the arena's numbers."""
    k = arena_index(plan["arena"])
    arena = plan["arena"]
    loop_block, detail_block = f"h2a{k}", f"h2d{k}"
    loop_ids, bsp_blocks = [], []
    entries = []
    for i, (t, b) in enumerate(plan["loops"]):
        while len(clips) % 32:
            clips.append(0)
        tag = H2AMB_TAG_BASE + len([l for l in bank["loops"] if l["tag"] >= H2AMB_TAG_BASE])
        entries.append(dict(tag=tag, file=f"{OUT_DIR}/loops.bin", offset=len(clips), size=len(b["data"]), rate=b["rate"], channels=1, samples=b["samples"], loop=True))
        clips += b["data"]
        if not bank["blocks"] or loop_block not in bank["blocks"]:
            bank["blocks"].append(loop_block)
        bank["loops"].append(dict(tag=tag, block=bank["blocks"].index(loop_block), entry=i, rate=b["rate"], flags=0))
        loop_ids.append(len(bank["loops"]) - 1)
    if entries:
        blocks_json.append(dict(name=loop_block, bsps=[arena], entries=entries))
        bsp_blocks.append(bank["blocks"].index(loop_block))
    tracks = [dict(loop=loop_ids[i], flags=t["flags"] & 3, fade_in_ms=min(65535, int(t["fade_in"] * 1000)), fade_out_ms=min(65535, int(t["fade_out"] * 1000)),
                   gain=db_to_gain(t["gain_db"]), min_dist=0.0, max_dist=0.0) for i, (t, _b) in enumerate(plan["loops"])]
    details, d_entries = [], []
    for j, (d, rows) in enumerate(plan["details"]):
        tag = H2AMB_TAG_BASE + DETAIL_TAG + k * 16 + j
        for r in rows:
            while len(clips) % 32:
                clips.append(0)
            d_entries.append(dict(tag=tag, file=f"{OUT_DIR}/loops.bin", offset=len(clips), size=r["size"], rate=r["rate"], channels=1, samples=r["samples"]))
            clips += r["data"]
        details.append(dict(tag=tag, gain=db_to_gain(d["gain_db"]), period_lo=d["period_lo"], period_hi=d["period_hi"],
                            longest_ms=int(max(1000.0 * r["samples"] / r["rate"] for r in rows)), min_dist=0.0, max_dist=0.0, flags=0))
    if d_entries:
        bank["blocks"].append(detail_block)
        blocks_json.append(dict(name=detail_block, bsps=[arena], entries=d_entries))
        bsp_blocks.append(len(bank["blocks"]) - 1)
    lsnd_tag = H2AMB_TAG_BASE + LSND_TAG + k
    bank["lsnds"].append(dict(tag=lsnd_tag, flags=0, period_scale=1.0, max_dist=plan["max_dist"], tracks=tracks, details=details))
    bank["bsps"].append(dict(name=arena, clusters=clusters, palette=[len(bank["lsnds"]) - 1] if tracks or details else [-1], ssce=[], blocks=bsp_blocks, pas=b""))
    return dict(lsnd=plan["lsnd"], loops=[dict(track=t["name"], gain=round(db_to_gain(t["gain_db"]), 4), rate=b["rate"], samples=b["samples"], seconds=round(b["seconds"], 2),
                                              version=b["version"], bytes=len(b["data"])) for t, b in plan["loops"]],
                dropped_duplicate_tracks=plan["dropped"],
                details=[dict(snd=d["snd"], period=[d["period_lo"], d["period_hi"]], perms=len(rows), bytes=sum(r["size"] for r in rows)) for d, rows in plan["details"]],
                loop_bytes=sum(e["size"] for e in entries), detail_bytes=sum(e["size"] for e in d_entries), clusters=clusters)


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
        print(f"{host}: {arena} ambience {r['loop_bytes'] / 1024:.1f} KB loops ({len(r['loops'])}) + {r['detail_bytes'] / 1024:.1f} KB details ({len(r['details'])}), "
              f"{r['clusters']} clusters, AICA {(r['loop_bytes'] + r['detail_bytes']) / 1024:.1f} KB")
    return report


# ---------------------------------------------------------------------------------------------------- the staged BSP
def mark_clusters(dcb: bytes) -> bytes:
    """A DCBS with every cluster's sound environment and background sound palette set to 0 (convert_h2bsp writes -1 for both): ambient.c bed_update then takes palette entry 0 of the
    arena's bsp row. Idempotent; the rest of the file is byte for byte."""
    if dcb[:4] != b"DCBS":
        raise ValueError("not a DCBS bsp")
    count, = struct.unpack_from("<I", dcb, DCBS_CLUSTERS_COUNT)
    off, = struct.unpack_from("<I", dcb, DCBS_CLUSTERS_OFFSET)
    if off + count * CLUSTER_BYTES > len(dcb):
        raise ValueError("cluster table past the end of the file")
    out = bytearray(dcb)
    for c in range(count):
        struct.pack_into("<hh", out, off + c * CLUSTER_BYTES + 20, 0, 0)   # sound_env, bg_sound
    return bytes(out)


def mark_staged(host_dir: Path, staged_root: Path, arena: str) -> bool:
    """stage_mp_hosted: when the host's bake gave `arena` a bed (h2_ambience/report.json), mark the staged bsp/<arena>.dcb. False when there is none (the arena stays as converted)."""
    report = host_dir / OUT_DIR / "report.json"
    if not report.is_file() or arena not in json.loads(report.read_text(encoding="utf-8")):
        return False
    dcb = Path(staged_root) / "bsp" / f"{arena}.dcb"
    dcb.write_bytes(mark_clusters(dcb.read_bytes()))
    return True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True, help="the host map folder (assets_build/<map>), e.g. hangemhigh")
    ap.add_argument("--arena", choices=sorted(BEDS), help="one hosted Halo 2 map only")
    ap.add_argument("--plan", action="store_true", help="bake in a temp folder and print the numbers; writes nothing")
    a = ap.parse_args(argv)
    bake_limits.apply()
    build(a.map, a.arena, a.plan)


if __name__ == "__main__":
    main()
