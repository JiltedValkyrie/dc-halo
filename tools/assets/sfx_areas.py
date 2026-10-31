#!/usr/bin/env python3
"""Split the a10 sound effects into residency groups that fit the 2 MB AICA sound RAM.

  python tools/assets/sfx_areas.py [--map a10] [--budget KB] [--out DIR]
      --budget  runtime budget in KB; default = AICA pool - driver - dialogue streams (campaign map only) - margin
      --out     write the outputs here instead of assets_build/<map>/sfx (dry runs)

Needs assets_build/audio/{sfx.bin,audio_manifest.json} (tools/audio/convert_audio.py) and assets_build/<map>/bsp/bsp_index.json
(run convert_bsp.py for all BSPs, not with --bsp).
Output (assets_build/<map>/sfx/): sfx_common.bin, sfx_script.bin, sfx_<bsp>.bin, sfx_play.bin (when blocks exist), sfx_index.bin
(DCSX version 2) and sfx_areas.json (PC only, never staged: staging copies *.bin).

Groups (only the "sfx" category sounds; music/dialog/cutscene audio streams from the CD):
  common  reachable from the globals tag (player, weapons, projectiles, damage ...) or used by 2+ areas
  script  reachable from the scenario outside the object palettes (script sound_impulse, effects, conversations ...);
          scripts cannot be tied to an area without simulating them, so this group is global
  <bsp>   sounds only needed by objects placed inside that BSP (position in bounds), encounters assigned to it, and the BSP's
          background-sound / sound-environment palettes
  play    contiguous blocks written by the feature exporters (footsteps, ambient loops, vocals); see PlayGroup
Every snd! tag is stored in exactly ONE group (the index addresses a tag as first entry + count): a tag two areas need is
promoted to common, a tag a play block carries leaves common/script/area, and write_index fails on a duplicate.

Side files (all optional, JSON, PC only; absent = the old behaviour), written by the feature exporters into the sfx folder.
Every exporter may own a file of its own, play_blocks_<exporter>.json / play_tags_<exporter>.json (tools/assets/aivox.py writes
play_blocks_aivox.json), all of them are read, in name order, next to the plain play_blocks.json / play_tags.json:
  play_tags.json    {"exclude": {"footsteps": [tag, ...], ...} | [tag, ...], "resident": [tag, ...]}
                    exclude  tags that leave common/script/area although no play block carries them (tags in a block leave anyway)
                    resident tags the runtime pins at level load (weapons, HUD ...); counted in the per-BSP runtime budget
  play_blocks.json  {"blocks": [{"name": "footsteps", "bsps": null | ["a10a", ...], "entries": [
                        {"tag": 12, "max_perms": 3},                     the tag's entries from the sfx pak (manifest order)
                        {"tag": 99, "file": "ambient/loop.bin", "offset": 0, "size": 4096, "rate": 8000, "channels": 1,
                         "samples": 8192, "loop": true}]}]}                raw AICA ADPCM from a file under assets_build/<map>
Residency at run time is NOT "what is in the pak": the engine loads an explicit list (sfx_preload, sfx_preload_block). The
per-BSP runtime report counts the play blocks of the BSP plus the `resident` tags and fails the build above the budget.
The `resident` tags also include what level.c pins without an exporter saying so: every sound weapons.json names and the HUD warning sounds
(resident_sound_tags). Sound effect quality (docs/archive/audio/AUDIO.md): the steps of tools/audio/sfx_tiers.json (class -> A 16538 / S 22050 Hz) that keep every BSP
under budget - margin_kb are chosen here (tools/audio/sfx_quality.py plan_quality) and written to sfx/sfx_quality.json; when the audio was converted with
other class rates the build stops with exit code 2: run tools/audio/convert_audio.py again (it reads that record), then the steps after it.
The legacy `preload` lists in sfx_areas.json (smallest sounds first, 60% of the budget) are kept for the index but are
not used by the engine."""
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "audio"))
import convert_bsp as cb  # noqa: E402
import halotags as ht  # noqa: E402
import sfx_quality as sfxq  # noqa: E402  (the per-class rates and the step plan, docs/archive/audio/AUDIO.md "Sound effect quality")

PRELOAD_SHARE = 0.6   # of the AICA budget kept resident per area; the rest is the on-demand cache
INDEX_VERSION = 3   # 3: + u32 gain_count, then gain_count x {entry u32, gain x1000 u16, pad u16} ascending by entry (an entry not listed plays at 1.0)
GROUP_CAP = 24                  # src/sfx.h SFX_MAX_GROUPS
FLAG_UNPLAYABLE, FLAG_LOOP = 1, 2   # src/sfx.h SFX_ENTRY_UNPLAYABLE / SFX_ENTRY_LOOP
AICA_POOL = 1856 * 1024         # 2048 KB sound RAM - 192 KB KOS driver image (AICA_RAM_START 0x30000)
MARGIN = 64 * 1024              # allocator safety margin
DEVICE_SOUND_PERMS = 2            # permutations of a machine's effect sound kept resident (src/level.c DEVICE_SOUND_PERMS); c10 / c40 lifts have 8 or 9 of 21-31 KB
ESTIMATE_SLACK = 4 * 1024         # sfx quality plan: bytes kept clear of the line for the rounding of the rate-scaled size estimates
DIALOGUE_STREAMS = 64 * 1024    # dialogue_aica_reserved_bytes(): two KOS streams of 2 x 16 KB, started by campaign maps only
CAMPAIGN_MAPS = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}  # the maps with dialogue (docs/archive/campaign/MAPS.md, src/map.c map_has_dialogue): they reserve the two KOS streams; every Alpha map reserves nothing
ALL_AREAS = 0xFFFFFFFF
BLOCK_NAME = re.compile(r"^[a-z0-9_]{1,15}$")


def runtime_budget_bytes(campaign):
    """src/sfx.c sfx_budget_bytes(): pool - dialogue streams (campaign only) - margin."""
    return AICA_POOL - MARGIN - (DIALOGUE_STREAMS if campaign else 0)
OBJECTS = [("scenery", "scenery palette"), ("bipeds", "biped palette"), ("vehicles", "vehicle palette"),
           ("equipment", "equipment palette"), ("weapons", "weapon palette"), ("machines", "machine palette"),
           ("controls", "control palette"), ("light fixtures", "light fixture palette"),
           ("sound scenery", "sound scenery palette")]
PALETTES = {p for _, p in OBJECTS} | {"actor palette"}


class Reach:
    def __init__(self, m):
        self.m = m
        self.cache = {}

    def deps_of(self, tag):
        if tag.index not in self.cache:
            skip = tag.cls not in ht.CLASS_STRUCT or tag.cls in ("sbsp", "bitm", "mode", "snd!")
            self.cache[tag.index] = [] if skip else [d.tag for d in self.m.deps(tag.node)]
        return self.cache[tag.index]

    def sounds(self, tags):
        """snd! tag indices reachable from the given tags (dependency graph, cycle safe)."""
        seen, out, stack = set(), set(), [t for t in tags if t]
        while stack:
            t = stack.pop()
            if t.index in seen:
                continue
            seen.add(t.index)
            if t.cls == "snd!":
                out.add(t.index)
                continue
            stack.extend(x for x in self.deps_of(t) if x)
        return out


def chunk_boxes(path):
    """(lo, hi) arrays, one box per cluster of a converted BSP (DCBS): the union of the cluster's render chunk AABBs, the
    placement-in-BSP test. Per cluster, not per chunk: chunks are subcluster cells (convert_bsp.cell_partition), and a
    placement on a floor need not lie within 0.5 wu of any single cell's box."""
    d = path.read_bytes()
    n, off = struct.unpack_from("<I", d, 16)[0], struct.unpack_from("<I", d, 72)[0]
    boxes = np.frombuffer(d, dtype=np.dtype([("h", "<u2", 2), ("i", "<u4", 4), ("lo", "<f4", 3), ("hi", "<f4", 3), ("p", "<u4")]), count=n, offset=off)
    return cluster_union(boxes["h"][:, 0], boxes["lo"], boxes["hi"])


def cluster_union(cluster, lo, hi):
    """Per cluster (in ascending cluster order) the union box of the chunks with that cluster index -> (lo (C,3), hi (C,3))."""
    ids = np.unique(cluster)
    ulo = np.array([lo[cluster == c].min(0) for c in ids]).reshape(-1, 3)
    uhi = np.array([hi[cluster == c].max(0) for c in ids]).reshape(-1, 3)
    return ulo, uhi


def weapon_sound_tags(path):
    """Every snd! / effect tag id weapons.json names (trigger fire / misfire / empty, first person slots, ...): the build gate's
    list. Collects the integer values of the keys that hold sounds; NONE and a missing file give nothing."""
    if not path.exists():
        return set()
    keys = {"fire", "misfire", "empty", "pickup_sound", "throw_sound", "explosion_sound", "detonation_sound", "started_sound",
            "default_sound", "potential_sound", "anim_sound", "damage_sound",
            "charge_sound", "super_sound", "charging_sound", "zoom_in_sound", "zoom_out_sound"}   # weapons.bin v6 (CE fidelity G): the charge attachment start, the super detonation, a trigger's charging effect
    out = set()

    def walk(v, key=None):
        if isinstance(v, dict):
            for k, x in v.items():
                if k == "fp_sound" and isinstance(x, dict):
                    out.update(s for s in x.values() if isinstance(s, int))
                else:
                    walk(x, k)
        elif isinstance(v, list):
            for x in v:
                walk(x, key)
        elif isinstance(v, int) and key in keys:
            out.add(v)
    walk(json.loads(path.read_text()))
    out.discard(NONE_TAG)
    return out


NONE_TAG = 0xFFFFFFFF


def node_deps(m, node):
    return [d.tag for d in m.deps(node) if d.tag]


def entry_flags(e):
    """Index flags: bit0 the engine cannot play it (stereo, or over 65534 samples = the AICA loop counter), bit1 loop entry."""
    flags = FLAG_UNPLAYABLE if (e["channels"] > 1 or e["samples"] > 65534) else 0
    return flags | (FLAG_LOOP if e.get("loop") else 0) | ((int(e.get("cls", 0)) & 255) << 8)   # bits 8-15: the snd!'s sound class (sound_classes.c: the instance limit, src/sfx.c class_admit)


def check_unique_tags(rows, order):
    """One group per tag, and a tag's entries adjacent: the index addresses a tag as (first entry, count)."""
    where = {}
    for r in rows:
        where.setdefault(r[0], set()).add(r[6])
    dup = {t: sorted(order[g] for g in gs) for t, gs in where.items() if len(gs) > 1}
    if dup:
        shown = ", ".join(f"{t}: {'+'.join(g)}" for t, g in sorted(dup.items())[:8])
        raise ValueError(f"{len(dup)} sfx tags are stored in more than one group ({shown})")
    last = {}
    for i, r in enumerate(rows):
        if r[0] in last and last[r[0]] != i - 1:
            raise ValueError(f"sfx tag {r[0]}: entries are not adjacent in the index (a tag must be stored once, in one run)")
        last[r[0]] = i


def area_mask(bsps, areas):
    """Block area bitmask: bit i = areas[i]; None = every area."""
    if bsps is None:
        return ALL_AREAS
    if len(areas) > 32:
        raise ValueError("a block area mask holds at most 32 areas")
    mask = 0
    for a in bsps:
        if a not in areas:
            raise ValueError(f"block names unknown area {a!r}")
        mask |= 1 << areas.index(a)
    return mask


def write_index(path, groups, preload, areas, blocks=()):
    """Binary index the engine reads (src/sfx.c); little endian.
      'DCSX' | version=2 | groups | entries | areas | tags | preload_total            (7 x u32)
      groups  : groups x char[24]   name -> file sfx_<name>.bin; common, script, one per area, then "play" if present (max 24)
      entries : entries x {tag u32, offset u32, size u32, samples u32, rate u16, channels u8, group u8, perm u16, flags u16}
                flags bit0 = the engine cannot play it (stereo, or over 65534 samples = the AICA loop counter)
                      bit1 = loop entry (sfx_loop_start)
      tags    : tags x {tag u32, first_entry u32, count u32}     sorted by tag
      areas   : areas x {name char[16], first u32, count u32}    first/count index the preload array
      preload : u32 entry ids, per area ordered by (group, offset) so the CD reads are sequential
      blocks  : (version 2) u32 block_count, then blocks x {name char[16], first_entry u32, count u32, area_mask u32, flags u32}
                the entries first..first+count-1 are contiguous in one pak (sfx_preload_block reads them in one go);
                area_mask bit i = areas[i] (all ones = every area); flags bit0 = loop block
    Version 1 (no block table) is what older builds wrote; the engine loads both. `blocks` are the PlayGroup.blocks dicts
    (first is relative to the play group's entries). Raises ValueError when a tag is stored in two groups."""
    order = ["common", "script"] + list(areas) + (["play"] if "play" in groups else [])
    if len(order) > GROUP_CAP:
        raise ValueError(f"{len(order)} sfx groups, the engine takes {GROUP_CAP}")
    base, entries, gains = {}, [], []
    for gi, g in enumerate(order):
        base[g] = len(entries)
        for perm_idx, e in enumerate(groups[g]["entries"]):
            q = int(round(float(e.get("gain", 1.0)) * 1000.0))   # OpenCE sound_manager.c :2332-2392: the permutation's gain x the snd!'s gain modifier
            if q != 1000 and not e.get("loop"): gains.append((len(entries), max(0, min(65535, q))))
            entries.append((e["tag"], e["offset"], e["size"], e["samples"], e["rate"], e["channels"], gi, perm_idx, entry_flags(e)))
    # perm number within its sound
    seen, rows = {}, []
    for tag, off, size, samples, rate, ch, gi, _, flags in entries:
        perm = seen.get(tag, 0)
        seen[tag] = perm + 1
        rows.append((tag, off, size, samples, rate, ch, gi, perm, flags))
    check_unique_tags(rows, order)
    tags = {}
    for i, r in enumerate(rows):
        t = tags.setdefault(r[0], [i, 0])
        t[1] += 1
    pre, area_rows = [], []
    for a in areas:
        ids = sorted((base[g] + i for g, i in preload[a]["entries"]), key=lambda i: (rows[i][6], rows[i][1]))
        area_rows.append((a, len(pre), len(ids)))
        pre.extend(ids)
    block_rows = []
    for b in blocks:
        if not BLOCK_NAME.match(b["name"]):
            raise ValueError(f"bad block name {b['name']!r}")
        first = base["play"] + b["first"]
        run = rows[first:first + b["count"]]
        if len(run) != b["count"] or not run or any(r[6] != order.index("play") for r in run):
            raise ValueError(f"block {b['name']} is not inside the play group")
        if any(run[i][1] < run[i - 1][1] + run[i - 1][2] for i in range(1, len(run))) or any(r[1] % 32 for r in run):
            raise ValueError(f"block {b['name']} is not a contiguous, 32 byte aligned run")
        block_rows.append((b["name"], first, b["count"], area_mask(b.get("bsps"), list(areas)), 1 if b.get("loop") else 0))
    out = bytearray(b"DCSX" + struct.pack("<6I", INDEX_VERSION, len(order), len(rows), len(areas), len(tags), len(pre)))
    for g in order:
        out += g.encode()[:23].ljust(24, b"\0")
    for r in rows:
        out += struct.pack("<IIIIHBBHH", *r)
    for t in sorted(tags):
        out += struct.pack("<III", t, *tags[t])
    for a, first, count in area_rows:
        out += a.encode()[:15].ljust(16, b"\0") + struct.pack("<II", first, count)
    for i in pre:
        out += struct.pack("<I", i)
    out += struct.pack("<I", len(block_rows))
    for name, first, count, mask, flags in block_rows:
        out += name.encode().ljust(16, b"\0") + struct.pack("<IIII", first, count, mask, flags)
    out += struct.pack("<I", len(gains))
    for entry, q in gains:
        out += struct.pack("<IHH", entry, q, 0)
    path.write_bytes(bytes(out))


class PlayGroup:
    """The 'play' residency group: named, contiguous blocks that the feature exporters (footsteps, ambient loops, vocals)
    add, in this process (add_block) or through play_blocks.json (load_play_blocks). Each entry is 32 byte aligned and the
    entries of a block follow each other in sfx_play.bin, so the engine loads a block with one sequential read. A tag lives
    in one block and its permutations stay together; a loop block holds only loop entries (mono, at most 65534 samples)."""
    NAME = "play"

    def __init__(self):
        self.pak = bytearray()
        self.entries = []
        self.metas = []   # per entry: the manifest row of an sfx pak clip, None for a clip baked elsewhere (ambient, vehicle, vocal)
        self.blocks = []

    @property
    def tags(self):
        return {e["tag"] for e in self.entries}

    def add_block(self, name, entries, bsps=None):
        """entries: dicts with tag, data (AICA ADPCM bytes), rate, channels, samples, optional loop/sound/perm/gain, optional meta (the manifest row
        of a clip taken from the sfx pak: sizes at other quality rungs are estimated from it, block_entries).
        bsps: area (BSP) names the block loads for, None = every area. Returns the block dict."""
        if not BLOCK_NAME.match(name) or any(b["name"] == name for b in self.blocks):
            raise ValueError(f"block name {name!r} is invalid or already used")
        if not entries:
            raise ValueError(f"block {name} is empty")
        loop = [bool(e.get("loop")) for e in entries]
        if any(loop) and not all(loop):
            raise ValueError(f"block {name} mixes loop and one-shot entries")
        known, seen = self.tags, set()
        for i, e in enumerate(entries):
            tag = e["tag"]
            if tag in known:
                raise ValueError(f"block {name}: tag {tag} already lives in another block")
            if tag in seen and entries[i - 1]["tag"] != tag:
                raise ValueError(f"block {name}: tag {tag} permutations are not adjacent")
            seen.add(tag)
            if not e["data"] or e["samples"] <= 0 or e["rate"] <= 0 or e["channels"] < 1:
                raise ValueError(f"block {name}: tag {tag} has no data/samples/rate")
            if e.get("loop") and (e["channels"] != 1 or e["samples"] > 65534):
                raise ValueError(f"block {name}: loop tag {tag} must be mono and at most 65534 samples")
        first = len(self.entries)
        for e in entries:
            while len(self.pak) % 32:
                self.pak.append(0)
            self.entries.append(dict(tag=e["tag"], sound=e.get("sound"), perm=e.get("perm", 0), offset=len(self.pak),
                                     size=len(e["data"]), rate=e["rate"], channels=e["channels"], samples=e["samples"],
                                     gain=e.get("gain", 1.0), cls=e.get("cls", 0), loop=bool(e.get("loop"))))
            self.metas.append(e.get("meta"))
            self.pak += e["data"]
        block = dict(name=name, first=first, count=len(entries), bsps=None if bsps is None else sorted(set(bsps)), loop=all(loop))
        self.blocks.append(block)
        return block

    def group(self):
        return dict(file="sfx_play.bin", bytes=len(self.pak), sounds=len(self.tags), entries=self.entries)

    def block_bytes(self, block):
        run = self.entries[block["first"]:block["first"] + block["count"]]
        return sum(e["size"] for e in run)

    def block_entries(self, block):
        """[(entry, manifest row or None)] of a block."""
        first, last = block["first"], block["first"] + block["count"]
        return list(zip(self.entries[first:last], self.metas[first:last]))


def play_side_files(sfx_dir, stem):
    """<stem>.json and every <stem>_<exporter>.json in the sfx folder (sorted): each feature exporter (footsteps, ambient, aivox)
    owns its file, so one exporter rewriting its blocks never drops another's."""
    return [p for p in [sfx_dir / f"{stem}.json", *sorted(sfx_dir.glob(f"{stem}_*.json"))] if p.exists()]


def load_play_tags(path):
    """(exclude, resident) tag sets from play_tags.json; a missing file means neither (the old behaviour)."""
    if not path.exists():
        return set(), set()
    data = json.loads(path.read_text(encoding="utf-8"))
    ex = data.get("exclude", [])
    exclude = {int(t) for v in ex.values() for t in v} if isinstance(ex, dict) else {int(t) for t in ex}
    return exclude, {int(t) for t in data.get("resident", [])}


def share_tags(play, name, entries, bsps):
    """A tag lives in ONE block (add_block). Two exporters can name the same looping sound (an ambient scenery emitter and a vehicle's engine loop: c40 tag 717
    in ambl9 and vehl2), so a tag of this block that an earlier block already holds is dropped from this one and the earlier block's areas grow to the union of
    both (bsps None = every area stays None), which loads the sound wherever either exporter needs it. -> the entries left (maybe none)."""
    keep = []
    for e in entries:
        holder = next((blk for blk in play.blocks if any(x["tag"] == e["tag"] for x in play.entries[blk["first"]:blk["first"] + blk["count"]])), None)
        if holder is None:
            keep.append(e)
        elif holder["bsps"] is not None:
            holder["bsps"] = None if bsps is None else sorted(set(holder["bsps"]) | set(bsps))
    return keep


def load_play_blocks(path, base, by_tag, sfx_bin, play):
    """Add the blocks of play_blocks.json to `play`. Entry forms (see the module docstring): {"tag", "max_perms"?} takes the
    tag's entries from the sfx pak, {"tag", "file", "offset", "size", "rate", "channels", "samples", "loop"?} reads raw data
    from `file` (relative to `base`, the map's assets_build folder)."""
    for b in json.loads(path.read_text(encoding="utf-8")).get("blocks", []):
        out = []
        for e in b["entries"]:
            if "file" in e:
                src = (base / e["file"]).resolve()
                if base.resolve() not in src.parents:
                    raise ValueError(f"block {b['name']}: {e['file']} is outside the map folder")
                data = src.read_bytes()[e.get("offset", 0):e.get("offset", 0) + e["size"]]
                if len(data) != e["size"]:
                    raise ValueError(f"block {b['name']}: {e['file']} is shorter than offset+size")
                out.append(dict(tag=e["tag"], data=data, rate=e["rate"], channels=e["channels"], samples=e["samples"],
                                loop=e.get("loop", False)))
            else:
                src_rows = by_tag.get(e["tag"], [])
                if not src_rows:
                    raise ValueError(f"block {b['name']}: tag {e['tag']} has no sound in the sfx pak")
                for r in src_rows[:e.get("max_perms") or len(src_rows)]:
                    out.append(dict(tag=e["tag"], data=sfx_bin[r["offset"]:r["offset"] + r["size"]], rate=r["rate"],
                                    channels=r["channels"], samples=r["samples"], sound=r.get("sound"), perm=r.get("perm", 0),
                                    gain=r.get("gain", 1.0), cls=r.get("cls", 0), loop=e.get("loop", False), meta=r))
        out = share_tags(play, b["name"], out, b.get("bsps"))
        if out:
            play.add_block(b["name"], out, b.get("bsps"))


def split_tags(glob, script, per_bsp, exclude=frozenset()):
    """(common, script, area) tag sets with every tag in exactly one group. A tag two or more areas need is promoted to
    common (it used to be stored in each of those area groups, which the index cannot address); `exclude` tags (play-block
    tags) are in none of them."""
    counts = {}
    for tags in per_bsp.values():
        for t in tags - exclude:
            counts[t] = counts.get(t, 0) + 1
    common = (set(glob) | {t for t, c in counts.items() if c >= 2}) - exclude
    script = set(script) - exclude - common
    return common, script, {k: v - exclude - common - script for k, v in per_bsp.items()}


# Her ruling 2026-10-30 (AICA RAM: regain quality steps on the tight maps without losing a sound): on these maps a sound of these classes keeps its first PERM_KEEP permutations
# (the manifest's order, OpenCE's own permutation order) and drops the rest; every distinct sound stays. OpenCE plays a random permutation of all of them
# (sound_definitions.c sound_definition_next_permutation): the dropped ones are variants of the same sound. Never dialogue, music, HUD, device or ambience sounds. Hardware
# limit (AICA RAM), so every PLAY_MODE. The cuts are written to sfx/perm_cuts.json and listed in docs/AUDIO_PERM_CUTS.md (tools/assets/sfx_areas.py --perm-cuts-doc).
PERM_CUT_MAPS = {"a30": 3, "b40": 3, "c40": 3}     # map -> permutations kept (c10 tried 2026-10-30: 13 -> 12 steps, so not cut there)
PERM_CUT_CLASSES = {0: "projectile impact", 1: "projectile detonation", 4: "weapon fire", 13: "object impacts", 14: "particle impacts", 15: "slow particle impacts"}


def cut_permutations(name, by_tag):
    """Drop the permutations past PERM_CUT_MAPS[name] of the PERM_CUT_CLASSES sounds from by_tag (in place). -> [{tag, sound, class, kept, dropped, bytes}]."""
    keep = PERM_CUT_MAPS.get(name)
    cuts = []
    if not keep:
        return cuts
    for tag, rows in by_tag.items():
        cls = rows[0].get("cls") if rows else None
        if cls not in PERM_CUT_CLASSES or len(rows) <= keep:
            continue
        rows.sort(key=lambda r: r["perm"])
        dropped = rows[keep:]
        del rows[keep:]
        cuts.append(dict(tag=tag, sound=rows[0].get("sound", ""), cls=PERM_CUT_CLASSES[cls], kept=keep, dropped=len(dropped), bytes=sum(r["size"] for r in dropped)))
    return sorted(cuts, key=lambda c: -c["bytes"])


def runtime_report(groups, areas, play, resident_tags, budget, size_of=None, metas=None, perm_caps=None, area_tags=None):
    """Per area: bytes the runtime keeps resident = the play blocks of the area + the `resident` tags (common, script and the
    area's own group). {area: {"play", "pinned", "total"}}; the caller fails the build for an area above `budget`.
    size_of(entry, manifest row or None) -> bytes replaces the entry's size (a quality rung's estimate, rung_sizer); metas {(tag, perm): manifest row}."""
    size_of = size_of or (lambda e, meta: e["size"])
    metas = metas or {}
    out = {}
    for a in areas:
        in_play = sum(size_of(e, m) for b in play.blocks if b.get("bsps") is None or a in b["bsps"] for e, m in play.block_entries(b))
        tagset = resident_tags | (area_tags or {}).get(a, frozenset())   # area_tags {area: set}: the machine sounds of the machines placed in that BSP (device_sound_tags_by_area)
        seen = {}   # perm_caps {tag: n}: only the first n playable permutations of a capped tag are pinned (src/level.c DEVICE_SOUND_PERMS, preload_sound_n)
        pinned = 0
        for g in ("common", "script", a):
            for e in groups[g]["entries"]:
                if e["tag"] not in tagset or entry_flags(e) & FLAG_UNPLAYABLE:
                    continue
                cap = (perm_caps or {}).get(e["tag"])
                if cap is not None:
                    seen[e["tag"]] = seen.get(e["tag"], 0) + 1
                    if seen[e["tag"]] > cap:
                        continue
                pinned += size_of(e, metas.get((e["tag"], e["perm"])))
        out[a] = dict(play=int(round(in_play)), pinned=int(round(pinned)), total=int(round(in_play + pinned)))
    return out


def resident_sound_tags(base, manifest):
    """The tags the engine pins at level load although no exporter says so (src/level.c: every weapon's fire / empty / reload / melee sounds, the AI
    triggers, every projectile's detonation / started / super sounds and material responses, the grenades, the vehicle guns; src/hud_sound.c: the five
    HUD warning sounds): weapons.json's sound keys (weapon_sound_tags), the HUD names (export_map_info.HUD_SOUNDS) and the machines' and controls' effect
    sounds are per BSP (device_sound_tags_by_area). NOT counted, the margin_kb of tools/audio/sfx_tiers.json covers them: the scripted dialogue lines that are sound effects, the
    materials' melee hit sounds."""
    from export_map_info import HUD_SOUNDS
    hud = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] in HUD_SOUNDS}
    return weapon_sound_tags(base / "weapons.json") | hud


def scenario_bsp_names(name):
    """The scenario's structure BSP names in index order (the bit of a devfx.bin 'DBSP' mask); [] when the map cannot be read here."""
    try:
        import halotags as ht
        scn = ht.load_map(name).find("scnr")[0].node
        return [b["structure bsp"].path.split(chr(92))[-1] for b in scn["structure bsps"]]
    except Exception:
        return []


def device_sound_tags(path):
    """The snd! tags of the machines' and controls' effects in campaign/devfx.bin ('DCDX', src/devices.c device_fx_load: rows of u32 id, 10 x u32 tag (0xFFFFFFFF none),
    u32 machine): level.c preloads every one of them at level load (device_fx_tags), so the planner counts them as pinned instead of leaving them to the margin (b40's doors
    and HUD sounds were silent when the AICA budget was spent before those preloads, docs/b10block.md)."""
    import struct
    try:
        blob = Path(path).read_bytes()
    except OSError:
        return set()
    if len(blob) < 8 or blob[:4] != b"DCDX":
        return set()
    count, = struct.unpack_from("<I", blob, 4)
    row = 4 * 12
    tags = set()
    for i in range(min(count, (len(blob) - 8) // row)):
        for k in range(10):
            tag, = struct.unpack_from("<I", blob, 8 + i * row + 4 + 4 * k)
            if tag != 0xFFFFFFFF:
                tags.add(tag)
    return tags


def device_sound_tags_by_area(path, areas, bsp_names):
    """{area: set of device sound tags} for the machines placed in that BSP: devfx.bin's 'DBSP' section (rows {object name, mask}, a bit per scenario BSP index, bsp_names in that
    order) picks each row's tags; a device with no mask, a file without the section, or a BSP name the areas do not know (a script-created / unplaced machine) counts in every area:
    level.c preloads device_fx_tags_in(campaign.state.bsp), so the plan and the runtime agree."""
    import struct
    try:
        blob = Path(path).read_bytes()
    except OSError:
        return {a: frozenset() for a in areas}
    if len(blob) < 8 or blob[:4] != b"DCDX":
        return {a: frozenset() for a in areas}
    count, = struct.unpack_from("<I", blob, 4)
    row = 4 * 12
    at = 8 + count * row
    masks = {}
    while at + 8 <= len(blob):
        tag, n = blob[at:at + 4], struct.unpack_from("<I", blob, at + 4)[0]
        if tag == b"DDST":
            at += 8 + n * 12
        elif tag == b"DBSP":
            for i in range(n):
                name, mask = struct.unpack_from("<II", blob, at + 8 + i * 8)
                masks[name] = mask
            at += 8 + n * 8
        else:
            break
    out = {a: set() for a in areas}
    for i in range(count):
        r = struct.unpack_from("<" + "I" * 12, blob, 8 + i * row)
        tags = {t for t in r[1:11] if t != 0xFFFFFFFF}
        mask = masks.get(r[0], 0xFFFFFFFF)
        for a in areas:
            idx = bsp_names.index(a) if a in bsp_names else None
            if idx is None or idx >= 32 or mask >> idx & 1:
                out[a] |= tags
    return {a: frozenset(v) for a, v in out.items()}


def rates_sizer(tiers, class_rates, base_rate):
    """size_of for runtime_report at given class rates ({class name: Hz}, sfx_quality.step_rates): a clip taken from the sfx pak is scaled by its rate
    under those class rates over the rate it has now (ADPCM is 4 bits a sample, so bytes follow the rate); a clip baked elsewhere, or from a manifest
    without sound classes, keeps its size."""
    def size_of(entry, meta):
        if not meta or "cls" not in meta:
            return entry["size"]
        rate = sfxq.clip_rate(tiers, meta["cls"], meta["src_rate"], meta["src_samples"], meta["channels"], class_rates, base_rate)
        return entry["size"] * rate / meta["rate"]
    return size_of


def next_penalty(penalty, encoded, planned, worst_exact, line):
    """The penalty after this run: it grows only when the audio already has the planned class rates (so the plan was meant to fit, its estimate is exact
    there) and the exact total is still over the line. Audio converted at other rates (the first pass at every step, or a record that changed) says
    nothing about the estimate: its overflow is what the plan is about to remove."""
    if encoded is not None and encoded == planned and worst_exact > line:
        return penalty + worst_exact - line + 1024
    return penalty


def quality_status(plan, encoded, encoded_digest, digest):
    """over: not even the flat rates fit; ok: the audio already has the planned class rates (or is a manifest from before the tiers: nothing to
    compare); re-encode: convert_audio must run again (it reads sfx_quality.json)."""
    if plan["over"]:
        return "over"
    if encoded is None:
        return "ok"
    return "ok" if encoded == plan["rates"] and encoded_digest == digest else "re-encode"



def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    budget = int(argv[argv.index("--budget") + 1]) * 1024 if "--budget" in argv else runtime_budget_bytes(name in CAMPAIGN_MAPS)
    root = ht.ROOT / "assets_build"
    sfx_dir = Path(argv[argv.index("--out") + 1]) if "--out" in argv else root / name / "sfx"
    audio = ht.audio_dir(name)
    manifest = json.loads((audio / "audio_manifest.json").read_text())
    sfx_bin = (audio / "sfx.bin").read_bytes()
    index = json.loads((root / name / "bsp" / "bsp_index.json").read_text())
    by_tag = {}
    source = ht.load_map(name)   # the snd! tags: OpenCE sound_manager.c :2332-2392 plays a permutation at permutation gain x the definition's gain modifier
    def gain_modifier(tag):
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            return 1.0
        value = source.tags[tag].node["random gain modifier"]   # halotags' name of sound_definition.gain_modifier
        return float(value[0] if isinstance(value, (tuple, list)) else value)
    for e in manifest["entries"]:
        if e["pak"] == "sfx":
            row = dict(e)
            row["gain"] = float(e.get("gain", 1.0)) * gain_modifier(e["tag"])
            by_tag.setdefault(e["tag"], []).append(row)
    perm_cuts = cut_permutations(name, by_tag)   # her ruling 2026-10-30: the rarely heard extra permutations of impact / weapon / detonation sounds on the tight maps

    m = ht.load_map(name)
    reach = Reach(m)
    scn = m.find("scnr")[0].node
    # Every weapon tag of the map is a root of the common group: a weapon reaches the player through a squad's starting
    # location override, a pickup outside every chunk box or a script, none of which the per-BSP walk below sees (the a30 /
    # b30 needler, the c10 / d20 rocket launcher and the d20 shotgun were packed in no group and played nothing). OpenCE
    # plays every weapon, projectile and impact sound it reaches (weapons.c weapon_trigger_fire, projectiles.c
    # projectile_effect_new); residency stays the runtime's explicit preload list, so this costs disc, not sound RAM.
    glob = reach.sounds(m.find("matg") + m.find("weap"))

    # scenario outside the object palettes
    rest = []
    for k, (off, sz, f) in scn.f.items():
        if k in PALETTES or f["type"] not in ("TagReflexive", "TagDependency"):
            continue
        v = scn[k]
        if f["type"] == "TagDependency":
            if v:
                rest.append(v.tag)
        else:
            for ch in v:
                rest.extend(node_deps(m, ch))
    script = reach.sounds(rest)

    palette = {}
    for pk in PALETTES:
        palette[pk] = [(node_deps(m, e) or [None])[0] for e in scn[pk]]

    per_bsp = {}
    for bi, entry in enumerate(scn["structure bsps"]):
        short = entry["structure bsp"].path.split("\\")[-1]
        info = index.get(short)
        if not info:
            if not bsp_node_surfaces(entry):   # an empty BSP (d40_space) is not converted: no area of its own
                continue
            sys.exit(f"{short} missing in bsp_index.json (run convert_bsp.py without --bsp)")
        lo, hi = chunk_boxes(root / name / "bsp" / f"{short}.dcb")
        tags = []
        for obj, pk in OBJECTS:
            for p in scn[obj]:
                x, y, z = p["position"]
                t = p["type"]
                if 0 <= t < len(palette[pk]) and palette[pk][t] and bool(((lo - 0.5 <= (x, y, z)) & ((x, y, z) <= hi + 0.5)).all(1).any()):
                    tags.append(palette[pk][t])
        for enc in scn["encounters"]:
            b = enc["manual bsp index"] if enc["manual bsp index"] >= 0 else enc["precomputed bsp index"]
            if b != bi:
                continue
            for sq in enc["squads"]:
                t = sq["actor type"]
                if 0 <= t < len(palette["actor palette"]) and palette["actor palette"][t]:
                    tags.append(palette["actor palette"][t])
        bn = cb.bsp_node(m, entry)
        for pk in ("background sound palette", "sound environment palette"):
            for e in bn[pk]:
                tags.extend(node_deps(m, e))
        per_bsp[short] = reach.sounds(tags)

    # Feature exporters (footsteps, ambient loops, vocals) hand over their blocks through side files in the sfx folder; the
    # tags they carry leave the common/script/area groups so each tag is stored once.
    exclude, resident_tags = set(), set()
    for tags_file in play_side_files(sfx_dir, "play_tags"):
        ex, res = load_play_tags(tags_file)
        exclude |= ex
        resident_tags |= res
    play = PlayGroup()
    for blocks_file in play_side_files(sfx_dir, "play_blocks"):
        load_play_blocks(blocks_file, root / name, by_tag, sfx_bin, play)
    exclude |= play.tags
    lost = sorted(t for t in exclude - play.tags if t in by_tag)
    if lost:
        sys.exit(f"play_tags.json excludes tags no play block carries (their sounds would vanish): {lost[:12]}")
    common, script, area = split_tags(glob, script, per_bsp, exclude)

    sfx_dir.mkdir(parents=True, exist_ok=True)

    def pack(tags, fname):
        pak, rows = bytearray(), []
        for t in sorted(tags):
            for e in by_tag.get(t, []):
                while len(pak) % 32:
                    pak.append(0)
                rows.append(dict(tag=t, sound=e["sound"], perm=e["perm"], offset=len(pak), size=e["size"], rate=e["rate"],
                                 channels=e["channels"], samples=e["samples"], gain=e["gain"], cls=e.get("cls", 0)))
                pak += sfx_bin[e["offset"]:e["offset"] + e["size"]]
        (sfx_dir / fname).write_bytes(pak)
        return rows, len(pak)

    groups, sizes = {}, {}
    for gname, tags in [("common", common), ("script", script)] + sorted(area.items()):
        rows, size = pack(tags, f"sfx_{gname}.bin")
        groups[gname] = dict(file=f"sfx_{gname}.bin", bytes=size, sounds=len({r["tag"] for r in rows}), entries=rows)
        sizes[gname] = size
    assigned = set(common) | set(script) | play.tags
    for v in area.values():
        assigned |= v
    unassigned = sorted({e["sound"] for t, es in by_tag.items() if t not in assigned for e in es})
    lost_weapon = sorted(t for t in weapon_sound_tags(root / name / "weapons.json") if t in by_tag and t not in assigned)
    if lost_weapon:
        sys.exit(f"weapons.json sounds packed in no group (the game would play nothing): {lost_weapon[:12]}")
    report = {"budget_bytes": budget, "sfx_total_bytes": len(sfx_bin), "unassigned_sounds": len(unassigned),
              "resident": {k: sizes["common"] + sizes["script"] + sizes[k] for k in area}}
    report["over_budget"] = [k for k, v in report["resident"].items() if v > budget]
    # The static split cannot fit (the player, weapons and shared AI use ~5 MB), so every area gets a preload list: the
    # smallest sounds first until PRELOAD_SHARE of the budget is used; everything else is loaded from the CD on first use
    # into the remaining LRU cache (the engine finds it through the same group/entry ids).
    preload = {}
    for k in area:
        cand = [(g, i, e["size"]) for g in ("common", "script", k) for i, e in enumerate(groups[g]["entries"])]
        used, chosen = 0, []
        for g, i, size in sorted(cand, key=lambda c: c[2]):
            if used + size > budget * PRELOAD_SHARE:
                break
            used += size
            chosen.append([g, i])
        preload[k] = dict(bytes=used, entries=chosen, on_demand_bytes=sum(c[2] for c in cand) - used,
                          cache_bytes=budget - used)
    report["preload_share"] = PRELOAD_SHARE
    if play.entries:
        groups[PlayGroup.NAME] = play.group()
        (sfx_dir / groups[PlayGroup.NAME]["file"]).write_bytes(play.pak)
    else:
        (sfx_dir / "sfx_play.bin").unlink(missing_ok=True)   # a stale pak would be staged although no index names it
    # What the engine really keeps resident per BSP (the `resident` tags it pins, plus the BSP's play blocks) against the
    # runtime budget; the pak totals above are not residency. A BSP over budget fails the build (after the report is written).
    areas = sorted(area)
    tiers = sfxq.load_tiers()
    encoding = manifest.get("encoding", {})
    base_rate = encoding.get("sfx_rate", tiers["rates"]["B"])
    metas = {(e["tag"], e["perm"]): e for es in by_tag.values() for e in es}
    resident_tags |= resident_sound_tags(root / name, manifest)
    report["runtime_budget_bytes"] = budget
    devfx_path = root / name / "campaign" / "devfx.bin"
    perm_caps = {t: DEVICE_SOUND_PERMS for t in device_sound_tags(devfx_path)}
    area_tags = device_sound_tags_by_area(devfx_path, areas, scenario_bsp_names(name))
    report["runtime"] = runtime_report(groups, areas, play, resident_tags, budget, perm_caps=perm_caps, area_tags=area_tags)
    report["runtime_over_budget"] = [k for k, v in report["runtime"].items() if v["total"] > budget]
    # Sound effect quality (docs/archive/audio/AUDIO.md): the steps of tools/audio/sfx_tiers.json that fit every BSP under the budget minus the margin. The size estimate at
    # the class rates the audio already has is exact, at other rates it is scaled; when audio converted at the planned rates still exceeds the line (the scaling
    # missed) the overflow is recorded as a penalty and the next plan keeps that much further away (next_penalty).
    line = budget - tiers["margin_kb"] * 1024
    old = sfxq.read_record(sfx_dir, tiers) or {}
    penalty = old.get("penalty_bytes", 0)
    worst_exact = max((v["total"] for v in report["runtime"].values()), default=0)
    encoded = encoding.get("sfx_classes")

    def plan_with(extra):
        return sfxq.plan_quality(tiers, lambda rates: {k: v["total"] for k, v in runtime_report(groups, areas, play, resident_tags, budget,
                                                                                                rates_sizer(tiers, rates, base_rate), metas, perm_caps, area_tags).items()},
                                 line - extra - ESTIMATE_SLACK)
    plan = plan_with(penalty)
    grown = next_penalty(penalty, encoded, plan["rates"], worst_exact, line)
    if grown != penalty:
        penalty, plan = grown, plan_with(grown)
    status = quality_status(plan, encoded, encoding.get("sfx_tiers"), tiers["digest"])
    quality = dict(tiers_digest=tiers["digest"], status=status, class_rates=plan["rates"], encoded_classes=encoded, penalty_bytes=penalty,
                   line_bytes=line, margin_kb=tiers["margin_kb"], budget_bytes=budget, worst_bytes=plan["worst"], flat_worst_bytes=plan["flat_worst"],
                   applied=plan["applied"], skipped=plan["skipped"], sfx_pak_bytes=len(sfx_bin), pinned_tags=len(resident_tags))
    report["sfx_quality"] = quality
    (sfx_dir / sfxq.QUALITY_FILE).write_text(json.dumps(quality, indent=1), encoding="utf-8")
    (sfx_dir / "perm_cuts.json").write_text(json.dumps({"map": name, "kept": PERM_CUT_MAPS.get(name), "steps": len(plan["applied"]), "cuts": perm_cuts}, indent=1), encoding="utf-8")   # PC only (docs/AUDIO_PERM_CUTS.md)
    report["play_blocks"] = [dict(b, bytes=play.block_bytes(b)) for b in play.blocks]
    write_index(sfx_dir / "sfx_index.bin", groups, preload, areas, play.blocks)
    (sfx_dir / "sfx_areas.json").write_text(json.dumps({"report": report, "groups": groups, "preload": preload, "unassigned": unassigned}, indent=1))
    print(f"sfx total {len(sfx_bin) / 1024:.0f} KB; never referenced from tags/placements: {len(unassigned)} sounds")
    for g in groups:
        print(f"  {g:10} {groups[g]['bytes'] / 1024:8.0f} KB  {groups[g]['sounds']:4} sounds")
    for k, v in report["resident"].items():
        p = preload[k]
        print(f"  {k:10} needs {v / 1024:6.0f} KB: preload {p['bytes'] / 1024:5.0f} KB ({len(p['entries'])} samples), "
              f"on demand {p['on_demand_bytes'] / 1024:6.0f} KB, LRU cache {p['cache_bytes'] / 1024:5.0f} KB")
    for b in report["play_blocks"]:
        print(f"  play block {b['name']:16} {b['bytes'] / 1024:7.0f} KB, {b['count']:3} entries, "
              f"{'all areas' if b['bsps'] is None else ','.join(b['bsps'])}{', loop' if b['loop'] else ''}")
    print(f"runtime budget {budget / 1024:.0f} KB per BSP (pool - driver - dialogue streams - margin):")
    for k, v in report["runtime"].items():
        flag = "  OVER BUDGET" if k in report["runtime_over_budget"] else "  over the margin line" if v["total"] > line else ""
        print(f"  {k:10} play {v['play'] / 1024:6.0f} KB + pinned tags {v['pinned'] / 1024:6.0f} KB = {v['total'] / 1024:6.0f} KB{flag}")
    print(f"sfx quality {status}: {len(plan['applied'])} of {len(tiers['steps'])} steps fit (worst BSP {plan['worst'] / 1024:.0f} KB, flat {plan['flat_worst'] / 1024:.0f} KB, "
          f"line {(line - penalty) // 1024} KB = budget - {tiers['margin_kb']} KB margin{f' - {penalty // 1024} KB penalty' if penalty else ''}); audio class rates "
          f"{'not recorded (a manifest from before the tiers)' if encoded is None else 'match' if status == 'ok' else 'differ'}")
    for row in plan["applied"]:
        print(f"  + {row['class']:24} {row['tier']} {row['rate']:5} Hz  +{row['cost_bytes'] / 1024:6.1f} KB -> worst BSP {row['worst_bytes'] / 1024:6.0f} KB")
    for row in plan["skipped"]:
        print(f"  - {row['class']:24} {row['tier']} {row['rate']:5} Hz  +{row['cost_bytes'] / 1024:6.1f} KB would make the worst BSP {row['worst_bytes'] / 1024:.0f} KB: skipped")
    if report["runtime_over_budget"] and status == "re-encode":
        # the audio was converted at rates of an older plan (c40 2026-10-30: built before its dialogue streams took 64 KB of the pool): the plan at the new class rates
        # fits, so ask for the re-encode first (build_map.py runs the audio steps again on exit 2); the over-budget test runs on the second pass
        print(f"sfx runtime residency exceeds {budget // 1024} KB at the converted rates in: {', '.join(report['runtime_over_budget'])}; the planned rates fit "
              f"(worst BSP {plan['worst'] / 1024:.0f} KB): re-encode", file=sys.stderr)
        sys.exit(2)
    if report["runtime_over_budget"]:
        sys.exit(f"sfx runtime residency exceeds {budget // 1024} KB in: {', '.join(report['runtime_over_budget'])}")
    if status == "over":
        sys.exit(f"sfx residency (weapons + HUD + play blocks) exceeds {line // 1024} KB (budget {budget // 1024} KB - {tiers['margin_kb']} KB margin) at the flat "
                 f"{base_rate} Hz in: {', '.join(k for k, v in report['runtime'].items() if v['total'] > line)}")
    if status == "re-encode":
        print(f"sfx quality: the audio must be converted again with the planned class rates: python tools/audio/convert_audio.py --map {name} "
              f"(it reads {sfx_dir / sfxq.QUALITY_FILE}), then the steps after it up to this one", file=sys.stderr)
        sys.exit(2)


if __name__ == "__main__":
    main(sys.argv[1:])
