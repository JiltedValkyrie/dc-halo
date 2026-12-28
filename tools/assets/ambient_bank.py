#!/usr/bin/env python3
"""Ambient sound data of a Halo CE map for src/ambient.c: background sounds, sound scenery loops and their detail sounds.

  python tools/assets/ambient_bank.py [--map a10] [--plan] [--jobs N]
      --plan   census and per-BSP budget only: no audio is converted, nothing is written

Needs the Xbox disc (HALO_XISO, KOS_BASE for wav2adpcm, ffmpeg), the map's audio_manifest.json + sfx.bin (tools/audio/convert_audio.py)
and bsp/bsp_index.json + the .dcb files (convert_bsp.py). Run it before sfx_areas.py: the sfx builder takes the blocks written here.

Output (assets_build/<map>/):
  sfx/ambient.bin             'DCAB' tables the runtime reads (staged: sfx/*.bin; never any json on the disc)
  ambient/loops.bin           baked loop clips (mono AICA ADPCM, at most 65534 samples)   PC only, read by sfx_areas.py through
  ambient/details.bin         detail one-shots copied from sfx.bin (playable permutations) play_blocks.json and merged into
  sfx/play_blocks.json        blocks ambl<n> (loops) and ambd<n> (details), one per set of BSPs that need them   sfx_play.bin
  ambient/ambient_report.json census and sizes (PC only)

What the runtime plays (OpenCE source/sound/game_sound.c game_sound_update :820-927, scenario.c scenario_get_sound_environment
:1245-1390, sound_manager.c sound_refresh_looping :2601-2880, update_channel_for_looping_sound :2882-3080, process_looping_sounds
:3103-3262, objects.c attachments_new :3272-3370): the camera cluster's background sound palette entry names a looping sound (lsnd);
its tracks are the loops, its details one-shots. Sound scenery (ssce) objects are an lsnd attachment placed in the world.
Departures (docs/AUDIO.md, Ambient): one version per loop, mono, resampled to fit the 16 bit AICA loop counter and cross faded at the
seam; no start/stop/alternate sounds, no object-attached lsnd (doors, machines), no fog (underwater) background, no music-class lsnd.

DCAB (little endian). Header 84 bytes: 'DCAB', version u32 = 1, counts u32 x 9 (loops, lsnds, tracks, details, bsps, palettes, ssce,
blocks, bsp_blocks), offsets u32 x 10 (loops, lsnds, tracks, details, bsps, palettes, ssce, blocks, bsp_blocks, pas).
Sections are 4 byte aligned.
  loop    16 B  tag u32, block u16 (index into blocks), entry u16 (clip index inside that block), rate u16, flags u16 (bit0 clip missing
                (music or dialogue class, unplayable)), pad u32
  lsnd    32 B  tag u32, track_first u16, track_count u8, flags u8 (bit0 a track was left out), detail_first u16, detail_count u8, pad u8,
                period_scale f32 (one detail sound period: the scale of an lsnd that is not scripted is 1.0), max_dist f32, pad 12
  track   24 B  loop u16 (0xFFFF none), flags u8 (bit0 fade in at start, bit1 fade out at stop), pad u8, fade_in_ms u16, fade_out_ms u16,
                gain f32 (track gain x snd gain modifier at scale 1 x permutation gain), min_dist f32, max_dist f32 (the loop snd's
                distances, class table when 0), pad u32
  detail  32 B  tag u32, gain f32 (detail gain x snd gain), period_lo f32 s, period_hi f32 s, longest_ms u32, min_dist f32, max_dist f32,
                flags u16, pad u16
  bsp     40 B  name char[16], palette_first u16, palette_count u16, cluster_count u16, ssce_first u16, ssce_count u16, block_first u16,
                block_count u16, flags u16 (bit0 hear all: no pas table, every cluster hears
                every other), pas_off u32 (into the pas section), pas_len u32 (n(n-1)/2 or 0)
  palette  u16 lsnd index per background sound palette entry of the BSP (0xFFFF none)
  ssce    16 B  x y z f32 (Halo world units), lsnd u16, cluster_plus1 u16 (baked cluster + 1;
                0 = cluster_of(pos) at load)
  blocks  char[16] per distinct play block name; bsp_blocks u16 block ids (a BSP's range is block_first/block_count)
  pas     raw OpenCE sound_cluster_data of every BSP back to back (strict upper triangle, structure_bsp_definitions.c :210-268)
"""
import argparse
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import bake_limits  # total threads of all bakes <= cpu - reserve

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools" / "audio"))

MAGIC = b"DCAB"
VERSION = 1
HEADER_BYTES = 84
NONE16 = 0xFFFF
LOOP_MAX = 65534                 # AICA loop registers are 16 bit (KOS arm/aica.c :148-149)
MAX_SECONDS = 8.0                # longest version taken whole at 8.2 kHz or better
MIN_RATE, MAX_RATE = 7350, 11025
XFADE_SECONDS = 0.1              # seam cross fade, equal power
DETAIL_CAP_BYTES = 20 * 1024     # resident bytes of one detail sound (several permutations)
DETAIL_MAX_PERMS = 8
BLOCK_LOOP, BLOCK_DETAIL = "ambl", "ambd"
OWN_BLOCK = re.compile(r"^amb[ld]\d+$")
CAMPAIGN_MAPS = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}

# OpenCE source/sound/sound_classes.c sound_classes[] minimum/maximum distance (wu), the fallback when a snd! has 0
# (sound_definitions.c sound_definition_get_minimum_distance / _maximum_distance :59-81). Rows by SoundClass enum order.
CLASS_DISTANCES = {
    "projectile impact": (1.4, 8.0), "projectile detonation": (8.0, 120.0), "weapon fire": (4.0, 70.0), "weapon ready": (1.0, 9.0),
    "weapon reload": (1.0, 9.0), "weapon empty": (1.0, 9.0), "weapon charge": (1.0, 9.0), "weapon overheat": (1.0, 9.0),
    "weapon idle": (1.0, 9.0), "object impacts": (0.5, 3.0), "particle impacts": (0.5, 3.0), "slow particle impacts": (0.5, 3.0),
    "unit footsteps": (0.9, 10.0), "unit dialog": (3.0, 20.0), "vehicle collision": (1.4, 8.0), "vehicle engine": (1.4, 8.0),
    "device door": (0.9, 5.0), "device force field": (0.9, 5.0), "device machinery": (0.9, 5.0), "device nature": (0.9, 5.0),
    "device computers": (0.5, 3.0), "music": (0.9, 5.0), "ambient nature": (0.9, 5.0), "ambient machinery": (0.9, 5.0),
    "ambient computers": (0.5, 3.0), "first person damage": (0.5, 3.0), "scripted dialog player": (3.0, 20.0),
    "scripted effect": (2.0, 5.0), "scripted dialog other": (3.0, 20.0), "scripted dialog force unspatialized": (3.0, 20.0),
    "game event": (3.0, 20.0),
}


def snd_distances(minimum, maximum, cls):
    """(min, max) of a snd!: its own values, else the sound class table."""
    cmin, cmax = CLASS_DISTANCES.get(cls, (0.0, 0.0))
    return (minimum or cmin, maximum or cmax)


# ---- sample processing -------------------------------------------------------------------------------------------------

def pick_version(versions, max_seconds=MAX_SECONDS):
    """versions: dicts with 'seconds'. The longest one up to max_seconds (least repetition), else the shortest. None when empty."""
    vs = [v for v in versions if v["seconds"] > 0]
    if not vs:
        return None
    ok = [v for v in vs if v["seconds"] <= max_seconds]
    return max(ok, key=lambda v: v["seconds"]) if ok else min(vs, key=lambda v: v["seconds"])


def loop_rate(seconds, max_rate=None):
    """Playback rate that fits the version into the AICA loop counter: 11025 Hz, lower for a long version, never below MIN_RATE
    (a longer one is cut to LOOP_MAX samples by make_loop). max_rate: a lower ceiling for one loop (an AICA budget cut), never below MIN_RATE."""
    if seconds <= 0:
        raise ValueError("empty version")
    rate = int(max(MIN_RATE, min(MAX_RATE, LOOP_MAX / seconds)))
    return min(rate, max(int(max_rate), MIN_RATE)) if max_rate else rate


def make_loop(pcm, rate, align_zero=False):
    """int16 mono samples -> (loop int16, length). The loop is at most LOOP_MAX samples (a multiple of 8) and its seam is cross faded:
    the first XFADE samples blend the head (fading in, equal power) with the samples that follow the loop end (fading out), so the
    wrap from the last sample to the first continues the source instead of jumping. Source longer than LOOP_MAX + the fade is cut.
    align_zero (PC maps): remove DC bias and circularly rotate the seamless loop to a near-zero low-slope crossing so KOS wav2adpcm's
    initial (history=0, step=127) encoder state cannot introduce a wrap click."""
    x = np.asarray(pcm, np.float64)
    n = len(x)
    xf = min(int(XFADE_SECONDS * rate), n // 4)
    length = min(n - xf, LOOP_MAX) & ~7
    if length < 64:
        raise ValueError(f"sound too short to loop ({n} samples)")
    out = x[:length].copy()
    if xf > 0:
        t = (np.arange(xf) + 0.5) / xf
        out[:xf] = x[:xf] * np.sin(t * math.pi / 2) + x[length:length + xf] * np.cos(t * math.pi / 2)
    if align_zero and length > 8:
        out -= float(np.mean(out))
        prev = np.roll(out, 1)
        nxt = np.roll(out, -1)
        cost = np.abs(out) + np.abs(prev) + np.abs(out - prev) + 0.5 * np.abs(nxt - out)
        k = int(np.argmin(cost))
        if k:
            out = np.roll(out, -k)
    return np.clip(np.rint(out), -32768, 32767).astype(np.int16), length


def pick_detail_perms(rows, cap=DETAIL_CAP_BYTES, max_perms=DETAIL_MAX_PERMS):
    """rows: dicts with size/samples/channels (a snd!'s permutations, manifest order). The playable ones (mono, up to LOOP_MAX
    samples), spread evenly, at most max_perms and cap bytes. Returns the chosen rows in order."""
    ok = [r for r in rows if r["channels"] == 1 and 0 < r["samples"] <= LOOP_MAX]
    if len(ok) > max_perms:
        ok = [ok[int(i * len(ok) / max_perms)] for i in range(max_perms)]
    while len(ok) > 1 and sum(r["size"] for r in ok) > cap:
        ok.remove(max(ok, key=lambda r: r["size"]))
    return ok


def group_by_bsps(uses):
    """uses: {tag: set(bsp names)} -> [(sorted bsp tuple, [tags])] ordered by the BSP tuple. One block per distinct set."""
    groups = {}
    for tag, bsps in uses.items():
        groups.setdefault(tuple(sorted(bsps)), []).append(tag)
    return [(k, sorted(v)) for k, v in sorted(groups.items())]


def pas_size(clusters):
    """OpenCE structure_bsp_definitions.c :42: n(n-1)/2 bytes."""
    return clusters * (clusters - 1) // 2


def pas_distance(pas, clusters, a, b):
    """Encoded distance of two clusters (strict upper triangle; same cluster 0; missing 255), structure_bsp_get_cluster_encoded_sound_data."""
    if a == b:
        return 0
    r, c = (a, b) if a < b else (b, a)
    off = r * (clusters - 1) - r * (r + 1) // 2 + c - 1
    return pas[off] if 0 <= off < len(pas) else 255


def pas_audible(enc):
    """game_sound.c compute_combined_pas :1054-1113: distance = (enc & 0x7F) x 256/127 must be below 256."""
    return (enc & 0x7F) * 256.0 / 127.0 < 256.0


# ---- the DCAB writer / reader --------------------------------------------------------------------------------------------

def align4(b):
    while len(b) % 4:
        b.append(0)


def pack_bank(bank):
    """bank dict -> bytes. See the module docstring for the row layouts.
    bank: blocks [name], loops [dict(tag, block, entry, rate, flags)], lsnds [dict(tag, flags, period_scale, max_dist, tracks, details)],
    bsps [dict(name, clusters, palette [lsnd or -1], ssce [dict(pos, lsnd)], blocks [block id], pas bytes)]."""
    loops, lsnds, blocks, bsps = bank["loops"], bank["lsnds"], bank["blocks"], bank["bsps"]
    tracks = [t for l in lsnds for t in l["tracks"]]
    details = [d for l in lsnds for d in l["details"]]
    for name in blocks:
        if not re.match(r"^[a-z0-9_]{1,15}$", name):
            raise ValueError(f"bad block name {name!r}")
    sections = {k: bytearray() for k in ("loops", "lsnds", "tracks", "details", "bsps", "palettes", "ssce", "blocks", "bsp_blocks", "pas")}
    for l in loops:
        sections["loops"] += struct.pack("<IHHHHI", l["tag"], l["block"], l["entry"], l["rate"], l["flags"], 0)
    tf = df = 0
    for l in lsnds:
        sections["lsnds"] += struct.pack("<IHBBHBBff12x", l["tag"], tf, len(l["tracks"]), l["flags"], df, len(l["details"]), 0,
                                         l["period_scale"], l["max_dist"])
        tf += len(l["tracks"])
        df += len(l["details"])
    for t in tracks:
        sections["tracks"] += struct.pack("<HBBHHfffI", NONE16 if t["loop"] < 0 else t["loop"], t["flags"], 0, t["fade_in_ms"],
                                          t["fade_out_ms"], t["gain"], t["min_dist"], t["max_dist"], 0)
    for d in details:
        sections["details"] += struct.pack("<IfffIffHH", d["tag"], d["gain"], d["period_lo"], d["period_hi"], d["longest_ms"],
                                           d["min_dist"], d["max_dist"], d["flags"], 0)
    pf = sf = bf = po = 0
    for b in bsps:
        n = b["clusters"]
        pas = b["pas"]
        if pas and len(pas) != pas_size(n):
            raise ValueError(f"{b['name']}: pas data is {len(pas)} bytes, {n} clusters need {pas_size(n)}")
        sections["bsps"] += struct.pack("<16sHHHHHHHHII", b["name"].encode()[:15], pf, len(b["palette"]), n, sf, len(b["ssce"]), bf,
                                        len(b["blocks"]), b.get("flags", 0), po, len(pas))
        for p in b["palette"]:
            sections["palettes"] += struct.pack("<H", NONE16 if p < 0 else p)
        for s in b["ssce"]:
            sections["ssce"] += struct.pack("<fffHH", *s["pos"], s["lsnd"],
                                            s.get("cluster_plus1", 0))
        for blk in b["blocks"]:
            sections["bsp_blocks"] += struct.pack("<H", blk)
        sections["pas"] += pas
        pf += len(b["palette"])
        sf += len(b["ssce"])
        bf += len(b["blocks"])
        po += len(pas)
    for name in blocks:
        sections["blocks"] += name.encode().ljust(16, b"\0")
    counts = [len(loops), len(lsnds), len(tracks), len(details), len(bsps), pf, sf, len(blocks), bf]
    order = ["loops", "lsnds", "tracks", "details", "bsps", "palettes", "ssce", "blocks", "bsp_blocks", "pas"]
    out = bytearray(HEADER_BYTES)
    offsets = []
    for k in order:
        align4(out)
        offsets.append(len(out))
        out += sections[k]
    align4(out)
    struct.pack_into("<4sI9I10I", out, 0, MAGIC, VERSION, *counts, *offsets)
    return bytes(out)


def read_bank(data):
    """bytes -> the same dict pack_bank takes (plus 'pas_total'); the reader the tests use."""
    if data[:4] != MAGIC or struct.unpack_from("<I", data, 4)[0] != VERSION:
        raise ValueError("not a DCAB version 1 file")
    counts = struct.unpack_from("<9I", data, 8)
    offs = struct.unpack_from("<10I", data, 44)
    pas_off = offs[9]
    n_loops, n_lsnds, n_tracks, n_details, n_bsps, n_pal, n_ssce, n_blocks, n_bb = counts
    loops = [dict(zip(("tag", "block", "entry", "rate", "flags", "_"), struct.unpack_from("<IHHHHI", data, offs[0] + 16 * i))) for i in range(n_loops)]
    raw_l = [struct.unpack_from("<IHBBHBBff12x", data, offs[1] + 32 * i) for i in range(n_lsnds)]
    tracks = []
    for i in range(n_tracks):
        loop, flags, _, fi, fo, gain, mn, mx, _ = struct.unpack_from("<HBBHHfffI", data, offs[2] + 24 * i)
        tracks.append(dict(loop=-1 if loop == NONE16 else loop, flags=flags, fade_in_ms=fi, fade_out_ms=fo, gain=gain, min_dist=mn, max_dist=mx))
    details = []
    for i in range(n_details):
        tag, gain, lo, hi, longest, mn, mx, flags, _ = struct.unpack_from("<IfffIffHH", data, offs[3] + 32 * i)
        details.append(dict(tag=tag, gain=gain, period_lo=lo, period_hi=hi, longest_ms=longest, min_dist=mn, max_dist=mx, flags=flags))
    lsnds = [dict(tag=tag, flags=fl, period_scale=ps, max_dist=md, tracks=tracks[tf:tf + tc], details=details[df:df + dc])
             for tag, tf, tc, fl, df, dc, _, ps, md in raw_l]
    palette = [struct.unpack_from("<H", data, offs[5] + 2 * i)[0] for i in range(n_pal)]
    ssce = [struct.unpack_from("<fffHH", data, offs[6] + 16 * i) for i in range(n_ssce)]
    blocks = [data[offs[7] + 16 * i:offs[7] + 16 * i + 16].rstrip(b"\0").decode() for i in range(n_blocks)]
    bb = [struct.unpack_from("<H", data, offs[8] + 2 * i)[0] for i in range(n_bb)]
    bsps = []
    for i in range(n_bsps):
        row = struct.unpack_from("<16sHHHHHHHHII", data, offs[4] + 40 * i)
        name, pf, pc, cl, sf, sc, bf, bc, fl, po, pl = row
        bsps.append(dict(name=name.rstrip(b"\0").decode(), clusters=cl, palette=[-1 if p == NONE16 else p for p in palette[pf:pf + pc]],
                         ssce=[dict(pos=s[:3], lsnd=s[3], cluster_plus1=s[4])
                               for s in ssce[sf:sf + sc]],
                         blocks=bb[bf:bf + bc], flags=fl,
                         pas=data[pas_off + po:pas_off + po + pl]))
    return dict(blocks=blocks, loops=loops, lsnds=lsnds, bsps=bsps)


# ---- play_blocks.json merge (several exporters write it: footsteps, vocals, this one) --------------------------------------

def merge_play_blocks(path, blocks):
    """Replace this exporter's blocks (ambl<n>/ambd<n>) in sfx/play_blocks.json by `blocks`, keep everyone else's. Returns the dict written."""
    data = {}
    if path.exists():
        data = json.loads(path.read_text(encoding="utf-8"))
    keep = [b for b in data.get("blocks", []) if not OWN_BLOCK.match(b.get("name", ""))]
    data["blocks"] = keep + list(blocks)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=1), encoding="utf-8")
    return data


# ---- the census ---------------------------------------------------------------------------------------------------------------

def category(name):
    import convert_audio
    return convert_audio.category(name)


def dep_index(d):
    return d.tag.index if d else None


# DEPARTURE (F-B40-SILENT-BEDS, 2026-11-01: no dead-silent moments): these retail BSPs have an empty background sound palette (OpenCE game_sound.c:836 then plays none);
# the same rooms in c40 name beds, and their tags are in the b40 map. Each cluster takes the bed of the same cluster in the twin.
BED_TWINS = {"b40": {"b40_a3": "c40_a3", "b40_b1": "c40_b1", "b40_b2": "c40_b2", "b40_c2": "c40_c2"}}
BED_TWIN_MAP = "c40"
TWIN_CENTRE_TOLERANCE = 1.0      # wu: a cluster's bounds centre against the twin's; further is another room (the four twins: 0 but one cluster of b40_b1 at 0.70, one of b40_c2 at 0.45)


def cluster_centres(clusters):
    """(C,3) centre of each cluster's subcluster world bounds (convert_bsp.subcluster_bounds)."""
    import convert_bsp as cb
    out = []
    for c in clusters:
        b = cb.subcluster_bounds(c)
        out.append((b[:, :3].min(0) + b[:, 3:].max(0)) * 0.5 if len(b) else (0.0, 0.0, 0.0))
    return np.array(out, np.float32).reshape(-1, 3)


def twin_cluster_beds(short, own_centres, twin_centres, twin_cluster_bg, twin_paths, tag_of_path):
    """BED_TWINS: (palette of tag indices of this map, cluster palette index per cluster) from the twin BSP. ValueError (the bake fails) when the clusters are not the same rooms or a tag is not in this map."""
    if len(own_centres) != len(twin_centres):
        raise ValueError(f"{short}: {len(own_centres)} clusters, its bed twin has {len(twin_centres)}")
    far = float(np.abs(np.asarray(own_centres) - np.asarray(twin_centres)).max()) if len(own_centres) else 0.0
    if far > TWIN_CENTRE_TOLERANCE:
        raise ValueError(f"{short}: a cluster centre is {far:.2f} wu from its bed twin's, the rooms differ")
    palette = []
    for path in twin_paths:
        if path is not None and path not in tag_of_path:
            raise ValueError(f"{short}: bed twin sound {path} is not in this map")
        palette.append(None if path is None else tag_of_path[path])
    return palette, list(twin_cluster_bg)


def census(m, name, index, by_tag, boxes):
    """Everything the map says about ambient sound, without any audio. m: halotags map; index: bsp_index.json; by_tag: manifest
    entries per snd! tag; boxes: {bsp: (lo, hi)} per-cluster union boxes of the converted .dcb (sfx_areas.chunk_boxes)."""
    import convert_bsp as cb
    import halotags as ht
    scn = m.find("scnr")[0].node
    classes = ht.schema().defs["SoundClass"]["options"]
    snds, lsnds, notes = {}, {}, []

    def snd(tag):
        if tag not in snds:
            t = m.tags[tag]
            n = t.node
            cls = n["sound class"]
            cls = classes[cls] if isinstance(cls, int) and cls < len(classes) else cls
            mn, mx = snd_distances(n["minimum distance"], n["maximum distance"], cls)
            gm = n["random gain modifier"]
            gm = gm[0] if isinstance(gm, tuple) else gm
            ents = by_tag.get(tag, [])
            snds[tag] = dict(tag=tag, name=t.path, cls=cls, min_dist=mn, max_dist=mx, gain=float(n["one gain modifier"]) * float(gm),
                             longest_ms=int(n["longest permutation length"]), entries=ents,
                             pak=ents[0].get("pak") if ents else category(t.path))   # the manifest knows the pak (unit dialog goes to aivox)
        return snds[tag]

    def lsnd(tag):
        if tag in lsnds:
            return tag
        n = m.tags[tag].node
        tracks, details, left_out = [], [], 0
        for t in n["tracks"]:
            loop = dep_index(t["loop"])
            left_out += sum(1 for k in ("start", "end", "alternate loop", "alternate end") if t[k])
            tracks.append(dict(loop_tag=loop, gain=float(t["gain"]), fade_in=float(t["fade in duration"]), fade_out=float(t["fade out duration"]),
                               flags=int(t["flags"]) & 3))
        for d in n["detail sounds"]:
            if not d["sound"]:
                continue
            dist = d["distance bounds"]
            if dist[0] or dist[1]:
                notes.append(f"{m.tags[tag].path}: detail offset distance {dist} ignored")
            lo, hi = d["random period bounds"]
            details.append(dict(tag=dep_index(d["sound"]), gain=float(d["gain"]), period_lo=float(lo), period_hi=float(hi)))
        lsnds[tag] = dict(tag=tag, name=m.tags[tag].path, tracks=tracks, details=details, left_out=left_out,
                          period_scale=float(n["one detail sound period"]), max_dist=float(n["maximum distance"]))
        return tag

    def attached(t):
        """lsnd tags among the attachments of an object tag."""
        out = []
        if t is None or t.cls not in ht.CLASS_STRUCT or "attachments" not in t.node:
            return out
        for a in t.node["attachments"]:
            d = a["type"]
            if d and d.cls == "lsnd":
                out.append(d.tag.index)
        return out

    ssce_palette = []
    for e in scn["sound scenery palette"]:
        t = e["name"].tag if e["name"] else None
        ssce_palette.append([lsnd(i) for i in attached(t)])
    placements = []
    for p in scn["sound scenery"]:
        k = p["type"]
        if p["not placed"] & 1 or not 0 <= k < len(ssce_palette):   # not automatic: only a script creates it
            continue
        placements.append((tuple(float(v) for v in p["position"]), ssce_palette[k]))
    # FEATURE_GAPS "Looping sfx" G1 (2026-10-30): scenery objects whose tag carries an lsnd ATTACHMENT (burning_flame, steam jets, sparks, heavysmoke, c_field_generator, c_uplink ...) are
    # sound emitters exactly like a sound scenery: OpenCE attachments_new makes the looping sound with the object (the attachment's function scales it; the ones with a changing
    # function are treated as always on, the ssce rule). Automatic placements only (a not-automatic one is made by a script).
    scenery_palette = []
    for e in scn["scenery palette"]:
        t = e["name"].tag if e["name"] else None
        scenery_palette.append([lsnd(i) for i in attached(t)])
    for p in scn["scenery"]:
        k = p["type"]
        if p["not placed"] & 1 or not 0 <= k < len(scenery_palette) or not scenery_palette[k]:
            continue
        placements.append((tuple(float(v) for v in p["position"]), scenery_palette[k]))

    bsps = {}
    for entry in scn["structure bsps"]:
        short = entry["structure bsp"].path.split("\\")[-1]
        if short not in index:
            continue
        bn = cb.bsp_node(m, entry)
        clusters = bn["clusters"]
        bg = [dep_index(e["background sound"]) for e in bn["background sound palette"]]
        cluster_bg = [c["background sound"] for c in clusters]
        twin = BED_TWINS.get(name, {}).get(short)
        if twin:
            if bg:
                raise ValueError(f"{short}: has its own background sounds, BED_TWINS is stale")
            twin_map = ht.load_map(BED_TWIN_MAP)
            twin_entry = next(e for e in twin_map.find("scnr")[0].node["structure bsps"] if e["structure bsp"].path.split("\\")[-1] == twin)
            tn = cb.bsp_node(twin_map, twin_entry)
            twin_paths = [e["background sound"].path if e["background sound"] else None for e in tn["background sound palette"]]
            bg, cluster_bg = twin_cluster_beds(short, cluster_centres(clusters), cluster_centres(tn["clusters"]), [c["background sound"] for c in tn["clusters"]],
                                               twin_paths, {t.path: t.index for t in m.find("lsnd")})
            notes.append(f"{short}: beds from {twin} (DEPARTURE, F-B40-SILENT-BEDS)")
        used = sorted({b for b in cluster_bg if b >= 0})
        palette = [lsnd(bg[i]) if i in used and 0 <= i < len(bg) and bg[i] is not None else None for i in range(len(bg))]
        bsps[short] = dict(name=short, clusters=len(clusters), palette=palette, used=used,
                           pas=bn["sound pas data"].bytes(), cluster_bg=cluster_bg, ssce=[])
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    for pos, lids in placements:
        if not lids:
            continue
        for short, b in bsps.items():
            lo, hi = boxes[short]
            if (is_pc and len(bsps) == 1) or bool(((lo - 0.5 <= pos) & (np.array(pos) <= hi + 0.5)).all(1).any()):
                b["ssce"].append(dict(pos=pos, lsnds=lids))
    for tag in list(lsnds):   # resolve the snd! behind every track and detail
        for t in lsnds[tag]["tracks"]:
            if t["loop_tag"] is not None:
                snd(t["loop_tag"])
        for d in lsnds[tag]["details"]:
            snd(d["tag"])
    return dict(snds=snds, lsnds=lsnds, bsps=bsps, notes=notes)


def bsp_lsnds(b):
    """lsnd tags a BSP can use: its palette entries in use and its sound scenery."""
    out = {l for l in b["palette"] if l is not None}
    for s in b["ssce"]:
        out.update(s["lsnds"])
    return out


def usage(c):
    """({loop snd tag: {bsp}}, {detail snd tag: {bsp}}) over the playable (sfx pak) sounds."""
    loops, details = {}, {}
    for short, b in c["bsps"].items():
        for l in bsp_lsnds(b):
            for t in c["lsnds"][l]["tracks"]:
                s = c["snds"].get(t["loop_tag"]) if t["loop_tag"] is not None else None
                if s and s["pak"] == "sfx" and s["entries"]:
                    loops.setdefault(s["tag"], set()).add(short)
            for d in c["lsnds"][l]["details"]:
                s = c["snds"][d["tag"]]
                if s["pak"] == "sfx" and s["entries"]:
                    details.setdefault(s["tag"], set()).add(short)
    for t in set(loops) & set(details):   # a loop sound that is also a detail stays a loop: sfx_play cannot start a loop entry
        details.pop(t)
    return loops, details


# ---- audio ------------------------------------------------------------------------------------------------------------------

def ima_wav(raw, rate, channels):
    import convert_audio
    return convert_audio.ima_wav(raw, rate, channels)[0]


def decode_chain(chunks, comp, rate, channels, ffmpeg, out_rate, tmp, key):
    """Source chunks of one version (raw bytes, playback order) -> int16 mono at out_rate (ffmpeg: decode, mix down, resample)."""
    src = tmp / f"{key}.src"
    if comp == 1:
        align = 36 * channels
        if any(len(c) % align for c in chunks):
            raise ValueError("Xbox ADPCM chunk is not block aligned")
        src.write_bytes(ima_wav(b"".join(chunks), rate, channels))
        args = [ffmpeg, "-v", "error", "-y", "-i", str(src)]
    elif comp == 3:
        ogg = tmp / f"{key}.ogg"
        if len(chunks) == 1:
            ogg.write_bytes(chunks[0])
            args = [ffmpeg, "-v", "error", "-y", "-i", str(ogg)]
            r = subprocess.run([*args, "-ar", str(out_rate), "-ac", "1", "-f", "s16le", "-"], check=True, capture_output=True)
            ogg.unlink(missing_ok=True)
            return np.frombuffer(r.stdout, "<i2")
        parts = []
        for ci, chunk in enumerate(chunks):
            pfile = tmp / f"{key}_{ci}.ogg"
            pfile.write_bytes(chunk)
            r = subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(pfile), "-ar", str(out_rate), "-ac", "1", "-f", "s16le", "-"], check=True, capture_output=True)
            pfile.unlink(missing_ok=True)
            parts.append(np.frombuffer(r.stdout, "<i2"))
        return np.concatenate(parts) if parts else np.zeros(0, "<i2")
    else:
        src.write_bytes(b"".join(chunks))
        args = [ffmpeg, "-v", "error", "-y", "-f", "s16le", "-ar", str(rate), "-ac", str(channels), "-i", str(src)]
    r = subprocess.run([*args, "-ar", str(out_rate), "-ac", "1", "-f", "s16le", "-"], check=True, capture_output=True)
    src.unlink(missing_ok=True)
    return np.frombuffer(r.stdout, "<i2")


def chain_seconds(chunks, comp, rate, channels):
    if comp == 1:
        return sum(len(c) // (36 * channels) * 64 for c in chunks) / rate
    if comp == 3:
        import sfx_quality as sfxq
        return sum(sfxq.ogg_samples(c) for c in chunks) / rate
    return sum(len(c) // (2 * channels) for c in chunks) / rate


def adpcm(pcm, rate, wav2adpcm, tmp, key):
    """int16 mono -> headerless AICA ADPCM bytes (KOS utils/wav2adpcm)."""
    wav, out = tmp / f"{key}.wav", tmp / f"{key}.adpcm"
    with wave.open(str(wav), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        pcm = np.asarray(pcm, "<i2")
        w.writeframes((np.append(pcm, np.int16(0)) if len(pcm) % 2 else pcm).astype("<i2").tobytes())   # odd: one silent sample, else wav2adpcm leaves the last byte unwritten (convert_audio.even_wav)
    subprocess.run([str(wav2adpcm), "-n", "-t", str(wav), str(out)], check=True, capture_output=True)
    data = out.read_bytes()
    wav.unlink(missing_ok=True)
    out.unlink(missing_ok=True)
    return data


def bake_loop(sound, ffmpeg, wav2adpcm, tmp, hm_data, max_rate=None, align_zero=False, max_seconds=None):
    """One loop snd! (tools/audio/halomap.py record) -> dict(data, rate, samples, seconds, version) or None when it has no data.
    hm_data may be either raw map bytes (Xbox v5) or a HaloMap instance (supports PC v7 external sounds.map)."""
    import halomap
    use_map = hasattr(hm_data, "sound_raw")
    versions = []
    for r in sound["ranges"]:
        for v in range(r["actual"]):
            chunks = halomap.version_chain(r, v)
            if not chunks or any(not p["size"] or p["compression"] not in (0, 1, 3) for p in chunks):
                continue
            raw = [hm_data.sound_raw(p) if use_map else hm_data[p["file_offset"]:p["file_offset"] + p["size"]] for p in chunks]
            comp = chunks[0]["compression"]
            versions.append(dict(seconds=chain_seconds(raw, comp, sound["rate"], sound["channels"]), raw=raw, comp=comp,
                                 name=chunks[0]["name"], gain=chunks[0]["gain"]))
        if versions:
            break   # the first pitch range that has data
    v = pick_version(versions)
    if not v:
        return None
    target_secs = min(v["seconds"], max_seconds) if max_seconds is not None else v["seconds"]
    rate = loop_rate(target_secs, max_rate)
    key = f"l{sound['index']}"
    pcm = decode_chain(v["raw"], v["comp"], sound["rate"], sound["channels"], ffmpeg, rate, tmp, key)
    if max_seconds is not None:
        cap_samples = int((max_seconds + XFADE_SECONDS) * rate)
        if len(pcm) > cap_samples:
            pcm = pcm[:cap_samples]
    loop, length = make_loop(pcm, rate, align_zero=align_zero)
    return dict(data=adpcm(loop, rate, wav2adpcm, tmp, key), rate=rate, samples=length, seconds=len(pcm) / rate if v["comp"] == 3 else v["seconds"], version=v["name"],
                perm_gain=float(v["gain"]), source_versions=len(versions))


# ---- the build --------------------------------------------------------------------------------------------------------------

def other_users(m, reach, scn):
    """snd tags the globals or the scenario's scripts/encounters/... (not object palettes) reach: sfx_areas.py's common and script
    groups. A loop or detail sound found there is also played as a one-shot by someone else and stays out of the ambient blocks."""
    import sfx_areas as sa
    glob = reach.sounds(m.find("matg"))
    rest = []
    for k, (off, sz, f) in scn.f.items():
        if k in sa.PALETTES or f["type"] not in ("TagReflexive", "TagDependency"):
            continue
        v = scn[k]
        if f["type"] == "TagDependency":
            if v:
                rest.append(v.tag)
        else:
            for ch in v:
                rest.extend(sa.node_deps(m, ch))
    return glob | reach.sounds(rest)


def build(name, plan_only=False, jobs=None):
    import halotags as ht
    import sfx_areas as sa
    from halomap import HaloMap
    from xiso import XIso
    cfg = ht.config()
    base = ROOT / "assets_build" / name
    audio = ht.audio_dir(name)
    manifest = json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))
    sfx_bin = (audio / "sfx.bin").read_bytes()
    index = json.loads((base / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
    by_tag = {}
    for e in manifest["entries"]:
        by_tag.setdefault(e["tag"], []).append(e)
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    boxes = {short: sa.chunk_boxes(base / "bsp" / f"{short}.dcb") for short in index}
    c = census(m, name, index, by_tag, boxes)
    loops_use, details_use = usage(c)
    shared = other_users(m, sa.Reach(m), scn)
    dropped_loops = sorted(t for t in loops_use if t in shared)
    dropped_details = sorted(t for t in details_use if t in shared)
    for t in dropped_loops:
        loops_use.pop(t)
    for t in dropped_details:
        details_use.pop(t)
    loop_groups = group_by_bsps(loops_use)
    detail_groups = group_by_bsps(details_use)
    report = dict(map=name, notes=c["notes"], dropped_loops_shared=dropped_loops, dropped_details_shared=dropped_details,
                  bsps={s: dict(clusters=b["clusters"], palettes_used=len(b["used"]), ssce=len(b["ssce"])) for s, b in c["bsps"].items()})
    if plan_only:
        print(json.dumps({k: v for k, v in report.items() if k != "bsps"}, indent=1))
        print(f"{name}: {len(loops_use)} loop sounds in {len(loop_groups)} blocks, {len(details_use)} detail sounds in {len(detail_groups)} blocks, "
              f"{sum(len(b['ssce']) for b in c['bsps'].values())} ssce placements")
        return report

    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found")
    wav2adpcm = Path(cfg.get("KOS_BASE") or sys.exit("KOS_BASE not set")) / "utils/wav2adpcm/wav2adpcm.exe"
    if not wav2adpcm.exists():
        wav2adpcm = wav2adpcm.with_suffix("")
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    if is_pc:
        hm = HaloMap.from_pc(pc_map.resolve_pc_maps_dir() / f"{name}.map")
    else:
        hm = HaloMap(XIso(cfg["HALO_XISO"]).read_file(f"maps/{name}.map"))
    sounds = {s["index"]: s for s in hm.sounds() if s["index"] in loops_use}
    baked = {}
    with tempfile.TemporaryDirectory(prefix="haloamb_") as t, ThreadPoolExecutor(jobs or bake_limits.worker_threads()) as ex:
        tmp = Path(t)
        tags = sorted(loops_use)
        for tag, r in zip(tags, ex.map(lambda tag: bake_loop(sounds[tag], ffmpeg, str(wav2adpcm), tmp, hm, align_zero=is_pc) if tag in sounds else None, tags)):
            if r:
                baked[tag] = r
    out_dir = base / "ambient"
    out_dir.mkdir(parents=True, exist_ok=True)

    # blocks: loops first, then details. Entry offsets inside the two PC-side files.
    loops_bin, details_bin = bytearray(), bytearray()
    blocks_json, block_names, block_of, entry_of = [], [], {}, {}
    sets = []
    for k, (bsps, tags) in enumerate(loop_groups):
        tags = [t for t in tags if t in baked]
        if not tags:
            continue
        bname = f"{BLOCK_LOOP}{k}"
        entries = []
        for i, tag in enumerate(tags):
            b = baked[tag]
            while len(loops_bin) % 32:
                loops_bin.append(0)
            entries.append(dict(tag=tag, file="ambient/loops.bin", offset=len(loops_bin), size=len(b["data"]), rate=b["rate"], channels=1,
                                samples=b["samples"], loop=True))
            loops_bin += b["data"]
            block_of[("loop", tag)], entry_of[("loop", tag)] = len(block_names), i
        blocks_json.append(dict(name=bname, bsps=list(bsps), entries=entries))
        sets.append(bsps)
        block_names.append(bname)
    for k, (bsps, tags) in enumerate(detail_groups):
        entries, kept = [], []
        for tag in tags:
            rows = pick_detail_perms(c["snds"][tag]["entries"])
            for r in rows:
                while len(details_bin) % 32:
                    details_bin.append(0)
                entries.append(dict(tag=tag, file="ambient/details.bin", offset=len(details_bin), size=r["size"], rate=r["rate"], channels=1,
                                    samples=r["samples"]))
                details_bin += sfx_bin[r["offset"]:r["offset"] + r["size"]]
            if rows:
                kept.append(tag)
        if not entries:
            continue
        blocks_json.append(dict(name=f"{BLOCK_DETAIL}{k}", bsps=list(bsps), entries=entries))
        sets.append(bsps)
        block_names.append(f"{BLOCK_DETAIL}{k}")
        for tag in kept:
            block_of[("detail", tag)] = len(block_names) - 1
    (out_dir / "loops.bin").write_bytes(loops_bin)
    (out_dir / "details.bin").write_bytes(details_bin)
    merge_play_blocks(base / "sfx" / "play_blocks.json", blocks_json)

    # tables
    loop_rows, loop_id = [], {}
    for tag in sorted(loops_use):
        if tag in baked:
            loop_id[tag] = len(loop_rows)
            loop_rows.append(dict(tag=tag, block=block_of[("loop", tag)], entry=entry_of[("loop", tag)], rate=baked[tag]["rate"], flags=0))
    lsnd_ids, lsnd_rows = {}, []
    needed = sorted({l for b in c["bsps"].values() for l in bsp_lsnds(b)})
    for tag in needed:
        src = c["lsnds"][tag]
        tracks, flags = [], 1 if src["left_out"] else 0
        for t in src["tracks"]:
            if t["loop_tag"] is None:
                flags |= 1
                continue
            s = c["snds"][t["loop_tag"]]
            if t["loop_tag"] not in loop_id:
                flags |= 1   # music or dialogue class loop, shared with a script, or no audio: the track stays silent
                continue
            tracks.append(dict(loop=loop_id[t["loop_tag"]], flags=t["flags"], fade_in_ms=min(65535, int(t["fade_in"] * 1000)),
                               fade_out_ms=min(65535, int(t["fade_out"] * 1000)),
                               gain=t["gain"] * s["gain"] * float(baked[t["loop_tag"]]["perm_gain"]), min_dist=s["min_dist"], max_dist=s["max_dist"]))
        dets = []
        for d in src["details"]:
            s = c["snds"][d["tag"]]
            if ("detail", d["tag"]) not in block_of:
                flags |= 1
                continue
            dets.append(dict(tag=d["tag"], gain=d["gain"] * s["gain"], period_lo=d["period_lo"], period_hi=d["period_hi"],
                             longest_ms=s["longest_ms"], min_dist=s["min_dist"], max_dist=s["max_dist"], flags=0))
        lsnd_ids[tag] = len(lsnd_rows)
        lsnd_rows.append(dict(tag=tag, flags=flags, period_scale=src["period_scale"], max_dist=src["max_dist"], tracks=tracks, details=dets))
    bsp_rows = []
    for short, b in c["bsps"].items():
        loopsets = [i for i, s in enumerate(sets) if short in s]
        bsp_rows.append(dict(name=short, clusters=b["clusters"], palette=[lsnd_ids[p] if p is not None else -1 for p in b["palette"]],
                             ssce=[dict(pos=s["pos"], lsnd=lsnd_ids[l]) for s in b["ssce"] for l in s["lsnds"]],
                             blocks=loopsets, pas=b["pas"] if len(b["pas"]) == pas_size(b["clusters"]) else b""))
    bank = dict(blocks=block_names, loops=loop_rows, lsnds=lsnd_rows, bsps=bsp_rows)
    data = pack_bank(bank)
    (base / "sfx").mkdir(parents=True, exist_ok=True)
    (base / "sfx" / "ambient.bin").write_bytes(data)

    per_bsp = {}
    for r in bsp_rows:
        size = 0
        for blk in r["blocks"]:
            j = next(x for x in blocks_json if x["name"] == block_names[blk])
            size += sum(e["size"] for e in j["entries"])
        per_bsp[r["name"]] = size
    report.update(bank_bytes=len(data), loops_bytes=len(loops_bin), details_bytes=len(details_bin), resident_bytes_per_bsp=per_bsp,
                  loops={str(t): dict(name=c["snds"][t]["name"], rate=b["rate"], samples=b["samples"], seconds=round(b["seconds"], 2),
                                      version=b["version"], versions=b["source_versions"]) for t, b in baked.items()},
                  blocks=[dict(name=b["name"], bsps=b["bsps"], bytes=sum(e["size"] for e in b["entries"])) for b in blocks_json],
                  unbaked=[c["snds"][t]["name"] for t in loops_use if t not in baked],
                  silent_bsps=[s for s, b in c["bsps"].items() if not b["used"] and not b["ssce"]])
    (out_dir / "ambient_report.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    worst = max(per_bsp.items(), key=lambda kv: kv[1], default=("-", 0))
    print(f"{name}: {len(loop_rows)} loops ({len(loops_bin) / 1024:.0f} KB), {len(details_bin) / 1024:.0f} KB details, "
          f"{len(lsnd_rows)} lsnd, {sum(len(r['ssce']) for r in bsp_rows)} ssce, ambient.bin {len(data) / 1024:.0f} KB, "
          f"worst BSP {worst[0]} {worst[1] / 1024:.0f} KB")
    for n in c["notes"][:6]:
        print("  note:", n)
    return report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--plan", action="store_true", help="census only")
    ap.add_argument("--jobs", type=int, default=0)
    a = ap.parse_args(argv)
    build(a.map, a.plan, a.jobs or None)


if __name__ == "__main__":
    bake_limits.apply()   # BelowNormal and the thread share when run alone
    main()
