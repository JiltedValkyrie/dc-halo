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
(resident_sound_tags). Sound effect quality (docs/AUDIO.md): the steps of tools/audio/sfx_tiers.json (class -> A 16538 / S 22050 Hz) that keep every BSP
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
import sfx_quality as sfxq  # noqa: E402  (the per-class rates and the step plan, docs/AUDIO.md "Sound effect quality")

PRELOAD_SHARE = 0.6   # of the AICA budget kept resident per area; the rest is the on-demand cache
INDEX_VERSION = 4   # 3: + u32 gain_count, then gain_count x {entry u32, gain x1000 u16, pad u16} ascending by entry (an entry not listed plays at 1.0)
                    # 4: + u32 pitch_count, then pitch_count x {tag u32, lo x1000 u16, hi x1000 u16, flags u16, pad u16} ascending by tag (a tag not listed plays as baked)
PITCH_ONE_PERM = 1   # src/sfx.h SFX_PITCH_ONE_PERM: the row applies only while one permutation of the sound is resident
# DEPARTURE (2026-10-31, docs/archive/audio/AUDIO_TIERS.md): OpenCE varies an impact by its permutations (sound_definition_next_permutation);
# AICA RAM keeps 1 permutation of most of them resident, so an impact sound of more than one permutation and no pitch range of its own varies its
# pitch by +-4 % while a single permutation is resident (OpenCE plays these at the baked pitch; only 4 of a30's 1465 snd! tags have a range).
PITCH_DEPARTURE = (960, 1040)
PITCH_DEPARTURE_CLASSES = frozenset((0, 1, 13, 14, 15))   # projectile impact / detonation, object / particle / slow particle impacts (sound_classes.c)
GROUP_CAP = 24                  # src/sfx.h SFX_MAX_GROUPS
FLAG_UNPLAYABLE, FLAG_LOOP = 1, 2   # src/sfx.h SFX_ENTRY_UNPLAYABLE / SFX_ENTRY_LOOP
AICA_RECLAIM_BASE = 0x21100     # src/sfx.h SFX_AICA_RECLAIM_BASE (R2): the KOS driver uses 0x0-0x21003; its reserve up to 0x30000 is reclaimed at boot
AICA_POOL = 2048 * 1024 - AICA_RECLAIM_BASE   # src/sfx.h SFX_AICA_POOL_RECLAIMED_BYTES: 1915.75 KB (b17 boot: 'AICA pool 1915 KB ... reserve reclaimed')
MARGIN = 64 * 1024              # allocator safety margin
MP_WEAPON_PERMS = 2             # permutations of a weapon / projectile / grenade sound kept resident in a MULTIPLAYER match (src/level.c MP_WEAPON_PERMS, F15.aica DEPARTURE)
DEVICE_SOUND_PERMS = 2            # permutations of a machine's effect sound kept resident (src/level.c DEVICE_SOUND_PERMS); c10 / c40 lifts have 8 or 9 of 21-31 KB
ESTIMATE_SLACK = 4 * 1024         # sfx quality plan: bytes kept clear of the line for the rounding of the rate-scaled size estimates
DIALOGUE_STREAMS = 64 * 1024    # dialogue_aica_reserved_bytes(): two KOS streams of 2 x 16 KB, started by campaign maps only
CAMPAIGN_MAPS = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}  # the maps with dialogue (docs/MAPS.md, src/map.c map_has_dialogue): they reserve the two KOS streams; every Alpha map reserves nothing
ALL_AREAS = 0xFFFFFFFF
BLOCK_NAME = re.compile(r"^[a-z0-9_]{1,15}$")
BLOCK_DETAIL_PREFIX = "ambd"     # tools/assets/ambient_bank.py BLOCK_DETAIL
BLOCK_EMITTER_PREFIX = "ambs"    # h2_ambience.py EMITTER_BLOCK: loaded last, 64 KB kept free
CHATTER_SUFFIX = "_c"            # tools/assets/aivox.py CHATTER_SUFFIX
FOOTSTEP_BLOCK = "footsteps"     # tools/assets/footsteps.py: the one footstep play block
GAMEPLAY_FOOT_PERMS = 1          # src/level.c GAMEPLAY_FOOT_PERMS: a campaign gameplay load pins one permutation of every footstep sound
# src/level.c pickup_sounds_find: the three powerup pickups and the matg water plunge / surface one-shots, pinned by name at every campaign load
# F142 (b25 boots: the load pinned 288-322 KB this model did not see, so the plan spent the beds' room on A steps): the maps that keep the plan without those tags. a10 is booted and approved.
UNSEEN_PINS_OLD_PLAN = {"a10"}
PICKUP_SOUNDS = ("sound\\sfx\\ui\\pickup_health", "sound\\sfx\\ui\\pickup_dbl_shield", "sound\\sfx\\ui\\pickup_invis",
                 "sound\\sfx\\impulse\\coolant\\enter_water", "sound\\sfx\\impulse\\coolant\\exit_water",
                 "sound\\sfx\\ui\\grunt_birthday_party")   # F-GRUNT-BIRTHDAY: the skull fanfare (fanfare_audio.py adds the tag)
MP_PICKUP_SOUNDS = PICKUP_SOUNDS[-1:]   # #450 (Lead's ruling 2026-11-19): a match pins only the fanfare (14.2 KB: the achievement toast); the health / shield pickups were never in a non-native match and wait for room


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


def h2_templated():
    """#530: the Halo CE kinds a Halo 2 gun stands on (mp_h2_guns.GUNS template): their ammo items refill that Halo 2 gun, so an ammo path of the CE kind does not reach the CE kind"""
    import mp_h2_guns
    import mp_h2_weapons
    return {g["template"] for g in mp_h2_guns.GUNS if g.get("template") is not None} if mp_h2_weapons.enabled() else set()


def start_kinds(arena):
    """#530: the spawn loadout's kinds of a Halo 2 arena, read from the table in src/mp_loadout.h
    (mp_kit_table: arena id, primary, secondary, grenades; WPN_* names in src/weapon.h order,
    MP_START_NONE for no secondary); an arena not in the table spawns with the Halo CE kit, the assault rifle and the pistol"""
    import re
    src = Path(__file__).resolve().parents[2] / "src"
    header = (src / "weapon.h").read_text(encoding="utf-8")
    ce = re.search(r"enum \{ (WPN_PISTOL[^}]*)WPN_CE_TYPES \}", header).group(1)
    h2 = re.search(r"enum \{ WPN_H2_BATTLE_RIFLE = WPN_CE_TYPES,([^}]*)\}", header).group(1)
    names = [n.strip() for n in ce.split(",") if n.strip()] + ["WPN_H2_BATTLE_RIFLE"] + [n.strip() for n in h2.split(",") if n.strip()]
    text = (src / "mp_loadout.h").read_text(encoding="utf-8")
    row = r'\{\s*"(\w+)",\s*(WPN_\w+),\s*(WPN_\w+|MP_START_NONE),\s*MP_GRENADES_\w+\s*\}'
    for a, p, s in re.findall(row, text):
        if a == arena:
            return {names.index(k) for k in (p, s) if k != "MP_START_NONE"}
    return {names.index("WPN_RIFLE"), names.index("WPN_PISTOL")}


def arena_skipped_tags(name, root, areas):
    """#530 (src/level.c mp_sound_kinds_skipped): {area: weapon sound tags a Halo 2 arena leaves out}. Each Halo 2 arena the map hosts
    (mpgame_<area>.bin) keep the Halo CE kinds a netgame path gives (the gun or its ammo) and the spawn loadout's; the other kinds' sounds (weapons.json: fire, empty,
    first person slots, zoom, charge) stay out unless a kept kind names the same tag. Grenades, pickups and the projectiles' detonation sounds are not per kind. Empty for a Halo CE map."""
    import export_netgame
    wpath = root / name / "weapons.json"
    if not wpath.exists():
        return {}
    weapons = json.loads(wpath.read_text())["weapons"]
    folders = [w["path"].split("\\")[1] for w in weapons]

    def tags_of(w):
        tmp = {"weapons": [w]}
        out = set()
        keys = {"fire", "misfire", "empty", "charge_sound", "charging_sound", "zoom_in_sound", "zoom_out_sound"}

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
        walk(tmp)
        out.discard(NONE_TAG)
        return out
    per_kind = [tags_of(w) for w in weapons]
    import struct
    import sfx_use
    bin_path = root / name / "weapons.bin"
    if bin_path.exists():   # the Halo CE kinds' melee swing and damage sounds (the melee block of weapons.bin; weapons.json does not carry them): a skipped kind's go too
        data = bin_path.read_bytes()
        melee_off = struct.unpack_from("<I", data, 76)[0]
        for k in range(min(len(per_kind), sfx_use.MELEE_KINDS)):
            per_kind[k] |= {t for t in struct.unpack_from("<2I", data, melee_off + k * sfx_use.MELEE_SIZE) if t != sfx_use.NONE}
    out = {}
    for a in areas:
        f = root / name / f"mpgame_{a}.bin"
        if a == name or not f.exists():
            continue
        paths = export_netgame.unpack(f.read_bytes())[-1]
        reach = set(start_kinds(a))
        for p in paths:
            for k, w in enumerate(weapons):
                if p == w["path"] or (p.startswith("powerups\\") and folders[k] + " ammo" in p and k not in h2_templated()):
                    reach.add(k)
        kept = set().union(*(per_kind[k] for k in reach if k < len(per_kind))) if reach else set()   # weapons.json lists the Halo CE kinds; a Halo 2 kind's sounds are its own play block, placed by arena
        out[a] = set().union(*(per_kind[k] for k in range(len(weapons)) if k not in reach)) - kept
    return out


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


def pitch_rows(by_tag, bounds_of):
    """{tag: (lo x1000, hi x1000, flags)} for the version 4 pitch table. bounds_of(tag) -> (lower, upper, zero_modifier) of the snd! or None.
    OpenCE sound_manager.c :2512-2517 sound_scale_random_value: an impulse plays at random(random_pitch_bounds) x the zero pitch modifier
    (impulse scale 0; a modifier of 0 reads as 1, as a 0..0 range does). by_tag: the manifest rows per tag BEFORE the permutation cuts."""
    out = {}
    for tag, rows in by_tag.items():
        if not rows or any(r.get("loop") for r in rows):
            continue
        b = bounds_of(tag)
        if b:
            lo, hi, zero = b
            if (lo, hi) == (0.0, 0.0):
                lo = hi = 1.0
            zero = zero or 1.0
            q = (int(round(lo * zero * 1000)), int(round(hi * zero * 1000)))
            if q != (1000, 1000) and 0 < q[0] <= q[1] <= 65535:
                out[tag] = (q[0], q[1], 0)
                continue
        if rows[0].get("cls") in PITCH_DEPARTURE_CLASSES and len(rows) > 1:
            out[tag] = (PITCH_DEPARTURE[0], PITCH_DEPARTURE[1], PITCH_ONE_PERM)
    return out


def write_index(path, groups, preload, areas, blocks=(), pitches=None):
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
    packed = {r[0] for r in rows}
    prow = sorted((t, p) for t, p in (pitches or {}).items() if t in packed)
    out += struct.pack("<I", len(prow))
    for t, (lo, hi, flags) in prow:
        out += struct.pack("<IHHHH", t, lo, hi, flags, 0)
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

    def add_block(self, name, entries, bsps=None, ally=False):
        """entries: dicts with tag, data (AICA ADPCM bytes), rate, channels, samples, optional loop/sound/perm/gain, optional meta (the manifest row
        of a clip taken from the sfx pak: sizes at other quality rungs are estimated from it, block_entries).
        bsps: area (BSP) names the block loads for, None = every area. ally: a human ally's voice block (aivox.py ALLY_DIALOG, tier T4a: yields). Returns the block dict."""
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
        if ally:
            block["ally"] = True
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


def hosted_areas(block, bsps, host):
    """F15.n: the areas of a play block as the exporters wrote them, plus the Halo 2 maps `host` carries (mp_maps.MP_H2_HOSTED) when the block is the host BSP's: the match death voices and the
    vehicle blocks of hangemhigh load on Midship, Lockout and Cyclotron too. The host's own ambient beds (ambl<n> / ambd<n>) stay its own: the arena has beds of its own (h2_ambience.py)."""
    if bsps is None or host not in bsps or re.match(r"amb[ld]\d+$", block):
        return bsps
    import mp_maps
    return sorted(set(bsps) | {arena for arena, h in mp_maps.MP_H2_HOSTED.items() if h == host})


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
        bsps = hosted_areas(b["name"], b.get("bsps"), base.name)
        out = share_tags(play, b["name"], out, bsps)
        if out:
            play.add_block(b["name"], out, bsps, bool(b.get("ally")))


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


# 2026-10-30 (AICA RAM: regain quality steps on the tight maps without losing a sound): on these maps a sound of these classes keeps its first PERM_KEEP permutations
# (the manifest's order, OpenCE's own permutation order) and drops the rest; every distinct sound stays. OpenCE plays a random permutation of all of them
# (sound_definitions.c sound_definition_next_permutation): the dropped ones are variants of the same sound. Never dialogue, music, HUD, device or ambience sounds. Hardware
# limit (AICA RAM), so every PLAY_MODE. The cuts are written to sfx/perm_cuts.json and listed in docs/AUDIO_PERM_CUTS.md (tools/assets/sfx_areas.py --perm-cuts-doc).
PERM_CUT_MAPS = {"a30": 3, "b40": 3, "c40": 3}     # map -> permutations kept (c10 tried 2026-10-30: 13 -> 12 steps, so not cut there)
PERM_CUT_CLASSES = {0: "projectile impact", 1: "projectile detonation", 4: "weapon fire", 13: "object impacts", 14: "particle impacts", 15: "slow particle impacts"}


# R4 (scholar's AICA plan, lead's go 2026-10-31, docs/archive/audio/AUDIO_TIERS.md): on every campaign map a weapon fire or projectile detonation sound (the
# grenade and rocket explosions) of at least HEAVY_CUT_BYTES keeps its HEAVY_CUT_KEEP SMALLEST permutations (the others are variants of the same shot; the
# ruling's heavy tags at 2 permutations). Hardware limit (AICA RAM), every PLAY_MODE; listed in perm_cuts.json with the map cut.
HEAVY_CUT_CLASSES = {1: "projectile detonation", 4: "weapon fire"}
HEAVY_CUT_BYTES = 20 * 1024
HEAVY_CUT_KEEP = 2


def cut_permutations(name, by_tag):
    """Drop the permutations past PERM_CUT_MAPS[name] of the PERM_CUT_CLASSES sounds from by_tag (in place), then (R4, campaign maps) all but the
    HEAVY_CUT_KEEP smallest of a HEAVY_CUT_CLASSES sound of HEAVY_CUT_BYTES or more. -> [{tag, sound, class, kept, dropped, bytes}]."""
    keep = PERM_CUT_MAPS.get(name)
    cuts = {}
    for tag, rows in by_tag.items():
        cls = rows[0].get("cls") if rows else None
        if not keep or cls not in PERM_CUT_CLASSES or len(rows) <= keep:
            continue
        rows.sort(key=lambda r: r["perm"])
        dropped = rows[keep:]
        del rows[keep:]
        cuts[tag] = dict(tag=tag, sound=rows[0].get("sound", ""), cls=PERM_CUT_CLASSES[cls], kept=keep, dropped=len(dropped), bytes=sum(r["size"] for r in dropped))
    if name in CAMPAIGN_MAPS:
        for tag, rows in by_tag.items():
            cls = rows[0].get("cls") if rows else None
            if cls not in HEAVY_CUT_CLASSES or len(rows) <= HEAVY_CUT_KEEP or sum(r["size"] for r in rows) < HEAVY_CUT_BYTES:
                continue
            kept = sorted(sorted(rows, key=lambda r: (r["size"], r["perm"]))[:HEAVY_CUT_KEEP], key=lambda r: r["perm"])
            dropped = [r for r in rows if r not in kept]
            rows[:] = kept
            c = cuts.setdefault(tag, dict(tag=tag, sound=rows[0].get("sound", ""), cls=HEAVY_CUT_CLASSES[cls], kept=HEAVY_CUT_KEEP, dropped=0, bytes=0))
            c.update(kept=HEAVY_CUT_KEEP, dropped=c["dropped"] + len(dropped), bytes=c["bytes"] + sum(r["size"] for r in dropped))
    return sorted(cuts.values(), key=lambda c: -c["bytes"])


def yield_block(block):
    """A play block of a yielding tier (docs/archive/audio/AUDIO_TIERS.md, src/level.c load order): the ambient details (ambd<n>, after the variety), the
    sound scenery emitters (ambs<...>, last of a match load), the
    human allies' voices (T4a, ally: the lead's ruling 2026-10-31, a marine dying silently is the first thing to give) and the units' chatter (<voice>_c,
    last). The runtime loads them only into what the floor leaves; they never fail a build."""
    name = block["name"]
    if name.startswith(BLOCK_EMITTER_PREFIX):
        return True
    return name.startswith(BLOCK_DETAIL_PREFIX) or name.endswith(CHATTER_SUFFIX) or bool(block.get("ally"))


def runtime_report(groups, areas, play, resident_tags, budget, size_of=None, metas=None, perm_caps=None, area_tags=None, floor_perms=None, play_caps=None, area_skip=None):
    """Per area: bytes the runtime keeps resident = the play blocks of the area + the `resident` tags (common, script and the
    area's own group). {area: {"play", "pinned", "total", "floor", "yield"}}; the caller fails the build for an area whose FLOOR is above `budget`.
    floor (R1, AUDIO_TIERS.md): what the level load pins before the yielding tiers (T1, the voices, the ambient beds); yield: the response variety
    (permutations past floor_perms {tag: n}: the material responses at 1, the footsteps at 1), the ambient details and the chatter (yield_block).
    total = floor + yield. blocks: the part of yield that is whole yielding play blocks (chatter, allies, ambient details; #53 Lead 2026-11-07: the quality plan's
    A steps count them, the 16.5 kHz upgrades yield to the voices). play_caps {tag: n}: play block permutations past n are never loaded in gameplay (the footsteps: src/level.c GAMEPLAY_FOOT_PERMS 1;
    the cutscene loads keep their own budget) and count nowhere. size_of(entry, manifest row or None) -> bytes replaces the entry's size (a quality rung's estimate, rung_sizer);
    metas {(tag, perm): manifest row}."""
    size_of = size_of or (lambda e, meta: e["size"])
    metas = metas or {}
    floor_perms = floor_perms or {}
    out = {}
    for a in areas:
        in_play = yielded = blocks = 0
        for b in play.blocks:
            if b.get("bsps") is not None and a not in b["bsps"]:
                continue
            whole = yield_block(b)
            nth = {}
            for e, m in play.block_entries(b):
                nth[e["tag"]] = nth.get(e["tag"], 0) + 1
                if nth[e["tag"]] > (play_caps or {}).get(e["tag"], 1 << 30):
                    continue
                size = size_of(e, m)
                in_play += size
                if whole or nth[e["tag"]] > floor_perms.get(e["tag"], 1 << 30):
                    yielded += size
                if whole:
                    blocks += size
        tagset = (resident_tags | (area_tags or {}).get(a, frozenset())) - (area_skip or {}).get(a, frozenset())   # area_skip {area: set}: #530, the weapon sounds a Halo 2 arena leaves out (arena_skipped_tags); area_tags {area: set}: the machine sounds of the machines placed in that BSP (device_sound_tags_by_area)
        seen = {}   # perm_caps {tag: n}: only the first n playable permutations of a capped tag are pinned (src/level.c DEVICE_SOUND_PERMS, preload_sound_n)
        pinned = 0
        for g in ("common", "script", a):
            for e in groups[g]["entries"]:
                if e["tag"] not in tagset or entry_flags(e) & FLAG_UNPLAYABLE:
                    continue
                seen[e["tag"]] = seen.get(e["tag"], 0) + 1
                cap = (perm_caps or {}).get(e["tag"])
                if cap is not None and seen[e["tag"]] > cap:
                    continue
                size = size_of(e, metas.get((e["tag"], e["perm"])))
                pinned += size
                if seen[e["tag"]] > floor_perms.get(e["tag"], 1 << 30):
                    yielded += size
        total = in_play + pinned
        out[a] = dict(play=int(round(in_play)), pinned=int(round(pinned)), total=int(round(total)), floor=int(round(total - yielded)), yield_=int(round(yielded)),
                      blocks=int(round(blocks)))
        out[a]["yield"] = out[a].pop("yield_")
    return out


def response_melee_tags(name, root):
    """(response sound tags, melee hit sound tags) the campaign level load pins (src/level.c PRELOAD_RESPONSE over the projectiles' material
    responses; the materials' melee hit sounds), minus what sfx/sfxuse.bin skips (tools/assets/sfx_use.py analyse: the same lists). weapons.json
    does not carry the responses (weapons.bin does). Empty sets without a weapons.bin."""
    import sfx_use
    base = root / name
    if not (base / "weapons.bin").exists():
        return set(), set()
    try:
        resp_skip, melee_skip, _ = sfx_use.analyse(name, root.parent)
    except (OSError, ValueError, KeyError):
        resp_skip, melee_skip = [], []
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    projectiles, responses, melee = sfx_use.read_weapons(base / "weapons.bin", exact_tail=is_pc)
    resp = {s for row in projectiles for m in range(sfx_use.RESPONSES) if row[m] < len(responses) for s in responses[row[m]] if s != NONE_TAG}
    return resp - set(resp_skip), {s for s in melee if s != NONE_TAG} - set(melee_skip)


def script_sound_tags(path):
    """The sound tags of the scripts' sound_impulse_start calls (campaign/events.json; convert_campaign.py compiles them to CAMP_DIALOGUE events):
    level.c pins the ones that are sound effects (no dialogue line) at load. The tag datum's low 16 bits are the tag index."""
    try:
        rows = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return set()
    out = set()
    for e in rows:
        if e.get("name") == "sound_impulse_start":
            m = re.match(r"\(sound_impulse_start <type=\d+,raw=0x([0-9a-f]+)>", e.get("review_expression", ""))
            if m and int(m.group(1), 16) != NONE_TAG:
                out.add(int(m.group(1), 16) & 0xFFFF)
    return out


FLOOR_CALIBRATION = Path(__file__).resolve().parents[1] / "audio" / "sfx_floor_calibration.json"


def floor_calibration(name, path=None):
    """Bytes a boot showed the planned floor short by on `name` (sfx_floor_calibration.json maps {map: KB}); 0 without an entry or a file."""
    try:
        return int(json.loads(Path(path or FLOOR_CALIBRATION).read_text(encoding="utf-8")).get("maps", {}).get(name, 0)) * 1024
    except (OSError, ValueError):
        return 0


def resident_sound_tags(base, manifest):
    """The tags the engine pins at level load although no exporter says so (src/level.c: every weapon's fire / empty / reload / melee sounds, the AI
    triggers, every projectile's detonation / started / super sounds and material responses, the grenades, the vehicle guns; src/hud_sound.c: the five
    HUD warning sounds): weapons.json's sound keys (weapon_sound_tags), the HUD names (export_map_info.HUD_SOUNDS) and the machines' and controls' effect
    sounds are per BSP (device_sound_tags_by_area). NOT counted, the margin_kb of tools/audio/sfx_tiers.json covers them: the scripted dialogue lines that are sound effects, the
    materials' melee hit sounds."""
    from export_map_info import HUD_SOUNDS
    hud = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] in HUD_SOUNDS}
    return weapon_sound_tags(base / "weapons.json") | hud


MP_MAP_NAMES = frozenset(("beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest"))   # tools/assets/mp_maps.MP_MAPS (a test pins the two equal)
SCENARIO_MULTIPLAYER = 1   # scenario `type` (export_weapons.SCENARIO_MULTIPLAYER: singleplayer 0, multiplayer 1)
MP_RESPAWN_SOUNDS = (29, 31, 27)   # matg multiplayer_information[0].sounds: countdown_for_respawn, player_respawn, teleporter_activate (OpenCE game/game_engine_multiplayer_sounds.c enum)
MP_MODE_SOUNDS = {   # the announcer set src/level.c mp_level_sounds_load makes resident per type (the MUST lines, Lead call 11-04): matg rows, 0-based; docs/archive/multiplayer/MP_MODE_*.md
    "slayer": (1, 14, 15, 16, 17, 18, 21, 35),   # game_over, double_kill..killing_spree, slayer, team_slayer
    "king": (1, 2, 3, 30, 32, 36, 39, 40, 42),   # + team_king_of_the_hill, hill_move, countdown_timer_end (#206: the kill streaks load late outside Slayer, level.c mp_level_sounds_late)
    "ctf": (1, 8, 9, 10, 11, 12, 13, 22, 28, 37, 38),   # blue / red has_the_flag, flag_returned, score, capture_the_flag, flag_failure; blue / red team ctf (single flag, #542)
    "oddball": (0, 1, 2, 3, 19, 30, 33, 42),   # play_ball, oddball, team_oddball; #206: one minute / 30 seconds (free for all, oddball.c :453-476)
    "race": (1, 20, 26, 34, 42),   # race, team_race, countdown_timer
}
MP_PINNED_SOUNDS = tuple(sorted(set(MP_RESPAWN_SOUNDS).union(*MP_MODE_SOUNDS.values())))   # every row a match of any type makes resident: the plan counts them, a missing one fails the bake (mp_missing_pins)


def mp_hud_sound_tags(m):
    """MULTIPLAYER (F15 S6 HUD): the sounds src/level.c mp_level_sounds_load pins at a match load, the matg multiplayer_information[0].sounds rows
    MP_PINNED_SOUNDS (the respawn countdown and the respawn; OpenCE plays them from those rows, game_engine.c:9557-9572), resolved from the map, no path
    written here. A solo scenario (type 0) pins nothing: its plan stays byte for byte. Returns {row: tag index}."""
    scn = m.by_id[m.scenario_id].node
    kind = scn["type"]   # halotags decodes an enum to its option string (export_weapons.enum)
    if not isinstance(kind, int):
        kind = ht.schema().defs[scn.f["type"][2]["type"]]["options"].index(kind)
    if kind != SCENARIO_MULTIPLAYER:
        return {}
    info = m.find("matg")[0].node["multiplayer information"]
    if not len(info):
        return {}
    sounds = info[0]["sounds"]
    out = {}
    for row in MP_PINNED_SOUNDS:
        ref = sounds[row]["sound"] if row < len(sounds) else None
        if ref and ref.cls == "snd!":
            out[row] = ref.tag.index
    return out


def mp_heaviest_set(weight):
    """The type whose announcer set is the largest resident (ties: the first name): what the AICA plan counts of the sets, since a match loads one."""
    return max(sorted(weight), key=lambda k: weight[k])


def mp_missing_pins(pins):
    """The MP_PINNED_SOUNDS rows a multiplayer map did not resolve (no matg row): a MUST announcer line without a clip plays silent, so the bake stops (Parity b6 boots: ODDBALL / KING / RACE
    sets had 3 / 6 / 2 lines NOT resident). Empty for a solo scenario (it pins nothing)."""
    return [] if not pins else [row for row in MP_PINNED_SOUNDS if row not in pins]


def vehicle_shot_tags(path):
    """The suspension and crash one-shots of sfx/vehsfx.bin: src/vehsound.c vs_preload_shots pins them at a level load, every vehicle type of the file. Empty without a file."""
    import vehicle_audio
    try:
        shots = vehicle_audio.unpack(Path(path).read_bytes()).get("shots") or []
    except OSError:
        return set()
    return {s["tag"] for s in shots} - {NONE_TAG}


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



def pc_weapons_pins(wbin_path, skip_kinds=0):
    """Exact sound tags pinned by src/level.c from a PC MP map's weapons.bin (base + PCW1 trailer,
    skipping player weapon kinds in skip_kinds): returns (wpn_2p, full_perms, resp_1p)."""
    import export_weapons as ew
    import pc_weapons as pcw
    raw = Path(wbin_path).read_bytes()
    if raw[:4] != b"DCWP":
        return set(), set(), set()
    _, wc, tc, gc, vc, _ = struct.unpack_from("<6H", raw, 4)
    w_off, t_off, g_off, v_off, _ = struct.unpack_from("<5I", raw, 16)
    pc, _ = struct.unpack_from("<2H", raw, 36)
    p_off, _ = struct.unpack_from("<2I", raw, 40)
    melee_off = struct.unpack_from("<I", raw, 76)[0]
    vwc = struct.unpack_from("<H", raw, 80)[0]
    sound_off = struct.unpack_from("<I", raw, 92)[0]
    w_sz, m_sz = struct.calcsize(ew.WEAPON), struct.calcsize(ew.MELEE)
    t_hdr, e_sz = struct.calcsize(ew.TRIGGER), struct.calcsize(ew.EFFECT)
    t_sz = t_hdr + 2 * e_sz
    p_sz, r_sz = struct.calcsize(ew.PROJECTILE), struct.calcsize(ew.RESPONSE)
    v_sz, g_sz = struct.calcsize(ew.VARIANT), struct.calcsize(ew.GRENADE)
    player_kinds = wc - vwc
    wpn_2p, full_perms, resp_1p = set(), set(), set()

    def add_trig_effects(base_off, t_idx, both=True):
        o = base_off + t_idx * t_sz + t_hdr
        for ei in range(2 if both else 1):
            eff = struct.unpack_from(ew.EFFECT, raw, o + ei * e_sz)
            if eff[3] != NONE_TAG:
                wpn_2p.add(eff[3])   # fire_sound
            if both and eff[5] != NONE_TAG:
                wpn_2p.add(eff[5])   # empty_sound

    for k in range(player_kinds):
        if k < 32 and (skip_kinds >> k) & 1:
            continue
        w = struct.unpack_from(ew.WEAPON, raw, w_off + k * w_sz)
        if w[0] == NONE_TAG:
            continue
        for ti in range(w[5]):
            add_trig_effects(t_off, w[6] + ti, both=True)
        for s in range(ew.FP_COUNT):
            if s not in (4, 5) and w[46 + s] != NONE_TAG:
                wpn_2p.add(w[46 + s])
        if w[60]:
            if w[65] != NONE_TAG:
                wpn_2p.add(w[65])
            if w[66] != NONE_TAG:
                wpn_2p.add(w[66])
        if w[64] != NONE_TAG:
            wpn_2p.add(w[64])
        if melee_off:
            mel = struct.unpack_from(ew.MELEE, raw, melee_off + k * m_sz)
            if mel[10] != 0:
                if mel[0] != NONE_TAG:
                    full_perms.add(mel[0])
                if mel[1] != NONE_TAG:
                    full_perms.add(mel[1])
    for k in range(player_kinds, wc):
        w = struct.unpack_from(ew.WEAPON, raw, w_off + k * w_sz)
        for ti in range(w[5]):
            add_trig_effects(t_off, w[6] + ti, both=False)
        if w[46] != NONE_TAG:
            wpn_2p.add(w[46])   # vehicle weapon chamber reload (Rocket Warthog)
    for vi in range(vc):
        v = struct.unpack_from(ew.VARIANT, raw, v_off + vi * v_sz)
        if v[22] != 0xFFFF and v[22] < tc:
            add_trig_effects(t_off, v[22], both=True)
    for i in range(pc):
        p = struct.unpack_from(ew.PROJECTILE, raw, p_off + i * p_sz)
        if p[38] != NONE_TAG:
            wpn_2p.add(p[38])
        if p[39] != NONE_TAG:
            wpn_2p.add(p[39])
    if sound_off and pc:
        wpn_2p |= set(struct.unpack_from(f"<{pc}I", raw, sound_off + tc * 4)) - {NONE_TAG}
    for i in range(gc):
        g = struct.unpack_from(ew.GRENADE, raw, g_off + i * g_sz)
        wpn_2p |= {g[17], g[20], g[21]} - {NONE_TAG}
    idx = raw.rfind(b"PCW1")
    if idx >= 0 and idx + pcw.PCW_HEADER.size <= len(raw):
        _, total, nw, nt, np_, nr, _, _, _, _ = pcw.PCW_HEADER.unpack_from(raw, idx)
        if idx + total == len(raw):
            pw_off = idx + pcw.PCW_HEADER.size
            pm_off = pw_off + nw * w_sz
            pt_off = pm_off + nw * m_sz
            pp_off = pt_off + nt * t_sz + nt * 4
            ps_off = pp_off + np_ * p_sz
            pr_off = ps_off + np_ * 4 + np_ * struct.calcsize(ew.PROJDMG)
            for i in range(nw):
                w = struct.unpack_from(ew.WEAPON, raw, pw_off + i * w_sz)
                if w[0] == NONE_TAG:
                    continue
                if w[28] != NONE_TAG:
                    wpn_2p.add(w[28])
                for s in range(ew.FP_COUNT):
                    if s not in (4, 5) and w[46 + s] != NONE_TAG:
                        wpn_2p.add(w[46 + s])
                if w[60]:
                    if w[65] != NONE_TAG:
                        wpn_2p.add(w[65])
                    if w[66] != NONE_TAG:
                        wpn_2p.add(w[66])
                if w[64] != NONE_TAG:
                    wpn_2p.add(w[64])
                mel = struct.unpack_from(ew.MELEE, raw, pm_off + i * m_sz)
                if mel[1] != NONE_TAG:
                    wpn_2p.add(mel[1])
                if mel[10] != 0:
                    if mel[0] != NONE_TAG:
                        full_perms.add(mel[0])
                    if mel[1] != NONE_TAG:
                        full_perms.add(mel[1])
            for i in range(nt):
                add_trig_effects(pt_off, i, both=True)
            for i in range(np_):
                p = struct.unpack_from(ew.PROJECTILE, raw, pp_off + i * p_sz)
                if p[38] != NONE_TAG:
                    wpn_2p.add(p[38])
                if p[39] != NONE_TAG:
                    wpn_2p.add(p[39])
            if np_:
                wpn_2p |= set(struct.unpack_from(f"<{np_}I", raw, ps_off)) - {NONE_TAG}
            for i in range(nr):
                r = struct.unpack_from(ew.RESPONSE, raw, pr_off + i * r_sz)
                resp_1p |= set(r[-3:]) - {NONE_TAG}
    return wpn_2p, full_perms, resp_1p


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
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
    def pitch_bounds(tag):
        if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
            return None
        node = source.tags[tag].node
        b, z = node["random pitch bounds"], node["zero pitch modifier"]
        return float(b[0]), float(b[1]), float(z[0] if isinstance(z, (tuple, list)) else z)
    pitches = pitch_rows(by_tag, pitch_bounds)   # before the cuts: the departure needs the permutation count OpenCE has
    perm_cuts = cut_permutations(name, by_tag)   # 2026-10-30: the rarely heard extra permutations of impact / weapon / detonation sounds on the tight maps

    m = ht.load_map(name)
    reach = Reach(m)
    scn = m.find("scnr")[0].node
    # Every weapon tag of the map is a root of the common group: a weapon reaches the player through a squad's starting
    # location override, a pickup outside every chunk box or a script, none of which the per-BSP walk below sees (the a30 /
    # b30 needler, the c10 / d20 rocket launcher and the d20 shotgun were packed in no group and played nothing). OpenCE
    # plays every weapon, projectile and impact sound it reaches (weapons.c weapon_trigger_fire, projectiles.c
    # projectile_effect_new); residency stays the runtime's explicit preload list, so this costs disc, not sound RAM.
    glob = reach.sounds(m.find("matg") + m.find("weap"))
    if name in CAMPAIGN_MAPS or name in MP_MAP_NAMES or is_pc:   # F-GRUNT-BIRTHDAY: a pinned sound no retail tag reaches (the skull fanfare) is stored in common, or no group holds it and the load pin finds no index row
        glob = set(glob) | {t for t, es in by_tag.items() if any(e["sound"] in (PICKUP_SOUNDS if name in CAMPAIGN_MAPS else MP_PICKUP_SOUNDS) for e in es)}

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
    # F15.n: the Halo 2 maps this folder hosts (mp_maps.MP_H2_HOSTED: Midship, Lockout, Cyclotron in hangemhigh) are areas of their own, with the host BSP's sounds (their weapons, projectiles and
    # units are the host's tags). sfx_enter_area(<arena>) failed without this and every play block restricted to the host's BSP (the match death voices, the vehicle loops) was skipped there.
    import mp_maps
    for arena, host in mp_maps.MP_H2_HOSTED.items():
        if host == name and name in per_bsp and arena not in per_bsp:
            per_bsp[arena] = set(per_bsp[name])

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
    # R1 (docs/archive/audio/AUDIO_TIERS.md): the rest of what src/level.c pins at a campaign load, which the model left to the margin before (b15 a50:
    # 103 KB of HUD, door and pickup sounds refused): the material responses (1 permutation in the floor, the others yield as the variety), the melee
    # hit sounds, the scripts' sound effects and the pickup / water one-shots; the footsteps keep 1 permutation in the floor
    response_tags, melee_tags = response_melee_tags(name, root) if (name in CAMPAIGN_MAPS or is_pc) else (set(), set())
    script_sfx = script_sound_tags(root / name / "campaign" / "events.json") & set(by_tag) if name in CAMPAIGN_MAPS else set()
    pickups = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] in (PICKUP_SOUNDS if (name in CAMPAIGN_MAPS or is_pc) else MP_PICKUP_SOUNDS)} if (name in CAMPAIGN_MAPS or name in MP_MAP_NAMES or is_pc) else set()
    full_perms = set()
    mp_caps, mp_shots = {}, set()
    pc_horn_bytes = 0
    if name in MP_MAP_NAMES and (root / name / "weapons.bin").exists():   # F15.aica: what a match pins (src/level.c) and the plan did not count: the projectile / grenade sounds, at MP_WEAPON_PERMS permutations; the vehicles' one-shots come last (yield)
        import sfx_use
        full, grenade_tags = sfx_use.pinned_sounds(root / name / "weapons.bin", sfx_use.kind_skip_mask(name, root.parent)[0])
        mp_shots = vehicle_shot_tags(sfx_dir / "vehsfx.bin")
        mp_caps = {t: MP_WEAPON_PERMS for t in full | grenade_tags | weapon_sound_tags(root / name / "weapons.json")}
        resident_tags |= full | grenade_tags | mp_shots
    if is_pc and (root / name / "weapons.bin").exists():   # Halo CE Retail PC MP maps: exact level.c residency accounting (incl. PCW1, Flamethrower light/loops, RWH reload, pickups, horn)
        import sfx_use
        from export_map_info import HUD_SOUNDS
        hud_tags = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] in HUD_SOUNDS}
        pc_extra_full = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] == "sound\\sfx\\weapons\\assault rifle\\flashlight"}
        pc_extra_2p = {e["tag"] for e in manifest["entries"] if e["pak"] == "sfx" and e["sound"] == "sound\\sfx\\weapons\\flamethrower\\light"}
        wpn_2p, full_mel, pcw_resp = pc_weapons_pins(root / name / "weapons.bin", sfx_use.kind_skip_mask(name, root.parent)[0])
        wpn_2p |= pc_extra_2p
        response_tags |= pcw_resp
        mp_shots = vehicle_shot_tags(sfx_dir / "vehsfx.bin")
        full_perms = hud_tags | full_mel | melee_tags | pickups | pc_extra_full
        mp_caps = {t: MP_WEAPON_PERMS for t in (wpn_2p - full_perms)}
        resident_tags = (resident_tags - weapon_sound_tags(root / name / "weapons.json")) | full_perms | wpn_2p | mp_shots
        pc_horn_bytes = sum(play.block_bytes(b) for b in play.blocks if b["name"] in ("vehh0", "vehh1"))
    if name in CAMPAIGN_MAPS and name not in UNSEEN_PINS_OLD_PLAN and (root / name / "weapons.bin").exists():   # F142: what src/level.c and src/vehsound.c pin that weapons.json does not name
        import sfx_use
        full_perms, grenade_tags = sfx_use.pinned_sounds(root / name / "weapons.bin", sfx_use.kind_skip_mask(name, root.parent)[0])
        resident_tags |= full_perms | grenade_tags | vehicle_shot_tags(sfx_dir / "vehsfx.bin")
        full_perms |= weapon_sound_tags(root / name / "weapons.json") | melee_tags | script_sfx | pickups   # src/level.c preloads these whole; a response tag among them has no variety to yield
    resident_tags |= response_tags | melee_tags | script_sfx | pickups   # an MP map: pickups is the fanfare alone
    mp_pins = mp_hud_sound_tags(m)   # MULTIPLAYER: the match's countdown + respawn sounds (src/level.c mp_level_sounds_load); a solo map: none
    if mp_missing_pins(mp_pins):
        sys.exit(f"MP announcer rows with no matg sound reference: {mp_missing_pins(mp_pins)} (the match would play them silent)")
    for row, tag in sorted(mp_pins.items()):
        rows = by_tag.get(tag, [])
        size = sum(e["size"] for e in rows)
        ms = max((1000.0 * e["samples"] / e["rate"] for e in rows if e.get("rate")), default=0.0)
        packed = tag in assigned
        print(f"MP HUD sound row {row}: tag {tag}, {len(rows)} permutation(s), {size / 1024:.1f} KB, {ms:.0f} ms, {'packed' if packed else 'NOT packed (no group: it would play nothing)'}")
        if not rows or not packed:
            sys.exit(f"MP HUD sound row {row} (tag {tag}) is in no sfx group: the match would play it silent (tools/assets/mp_audio.py puts the announcer in the sfx pak)")
        if any(entry_flags(e) & FLAG_UNPLAYABLE for e in rows):
            sys.exit(f"MP HUD sound row {row} (tag {tag}) is unplayable (stereo or over the AICA counter): the match would play it silent (mp_audio.py encodes it mono)")
        if row in MP_RESPAWN_SOUNDS:
            resident_tags.add(tag)
            if is_pc:
                full_perms.add(tag)
    if mp_pins:   # one type's set is resident per match (level.c): the plan counts the heaviest, the others are alternatives
        weight = {k: sum(e["size"] for row in v for e in by_tag.get(mp_pins[row], [])) for k, v in MP_MODE_SOUNDS.items()}
        heaviest = mp_heaviest_set(weight)
        resident_tags.update(mp_pins[row] for row in MP_MODE_SOUNDS[heaviest])
        if is_pc:
            full_perms.update(mp_pins[row] for row in MP_MODE_SOUNDS[heaviest])
            for t in full_perms:
                mp_caps.pop(t, None)
        print(f"MP announcer sets (KB): {', '.join(f'{k} {v / 1024:.1f}' for k, v in sorted(weight.items()))}; planned resident: {heaviest}")
    floor_perms = {t: 1 for t in response_tags - (full_perms | set(mp_caps))} if is_pc else {t: 1 for t in response_tags - full_perms}
    floor_perms.update({t: 0 for t in mp_shots - (full_perms | set(mp_caps) | response_tags)} if is_pc else {t: 0 for t in mp_shots - set(mp_caps)})   # the vehicles' suspension / crash one-shots load after everything else (vehsound_defer_shots): all of them yield
    play_caps = {e["tag"]: GAMEPLAY_FOOT_PERMS for b in play.blocks if b["name"] == FOOTSTEP_BLOCK for e, _ in play.block_entries(b)} if (name in CAMPAIGN_MAPS or name in MP_MAP_NAMES or is_pc) else {}   # a match keeps one footstep permutation too
    if mp_caps:
        report["mp_weapon_perms"] = MP_WEAPON_PERMS   # F15.aica: planned with the match pins and caps (tests/test_mp_announcer_audio.py reads it)
    report["tier_inputs"] = dict(responses=len(response_tags), melee=len(melee_tags), script_sfx=len(script_sfx), pickups=len(pickups))
    report["runtime_budget_bytes"] = budget
    devfx_path = root / name / "campaign" / "devfx.bin"
    perm_caps = {**mp_caps, **{t: DEVICE_SOUND_PERMS for t in device_sound_tags(devfx_path)}}
    area_tags = device_sound_tags_by_area(devfx_path, areas, scenario_bsp_names(name))
    area_skip = arena_skipped_tags(name, root, areas) if name in MP_MAP_NAMES else {}   # #530: per Halo 2 arena, as src/level.c mp_sound_kinds_skipped
    report["arena_skipped_tags"] = {a: len(t) for a, t in area_skip.items()}
    report["runtime"] = runtime_report(groups, areas, play, resident_tags, budget, perm_caps=perm_caps, area_tags=area_tags, floor_perms=floor_perms, play_caps=play_caps, area_skip=area_skip)
    report["runtime_over_budget"] = [k for k, v in report["runtime"].items() if v["floor"] > budget]
    # Sound effect quality (docs/AUDIO.md): the steps of tools/audio/sfx_tiers.json that fit every BSP under the budget minus the margin. The size estimate at
    # the class rates the audio already has is exact, at other rates it is scaled; when audio converted at the planned rates still exceeds the line (the scaling
    # missed) the overflow is recorded as a penalty and the next plan keeps that much further away (next_penalty).
    line = budget - tiers["margin_kb"] * 1024
    calibration = floor_calibration(name)   # R1 gate: KB a boot showed the model short by on this map (tools/audio/sfx_floor_calibration.json)
    line -= calibration
    if is_pc:
        line -= pc_horn_bytes
    old = sfxq.read_record(sfx_dir, tiers) or {}
    penalty = old.get("penalty_bytes", 0)
    worst_exact = max((v["floor"] for v in report["runtime"].values()), default=0)
    encoded = encoding.get("sfx_classes")
    caps = sfxq.load_caps(name)   # #111: per-sound rate caps of this map (tools/audio/sfx_caps.json), kept in the recorded class rates
    for key in caps:
        if not any(sfxq.cap_key(m["cls"], m["src_rate"], m["src_samples"]) == key for m in manifest["entries"] if m.get("pak") == "sfx" and "cls" in m):
            print(f"sfx_caps.json: {key} matches no sfx permutation of {name}", file=sys.stderr)

    def plan_with(extra):   # R1: an S step must fit the floor plus the yielding tiers (S yields); an A step the floor plus the whole yielding blocks (#53: chatter, allies and
        # ambient details before any 16.5 kHz upgrade; the response variety still yields to A); "floor" alone decides whether the map is over at the flat rates
        def measure(v, tier):
            if is_pc:
                return v["floor"] if tier == "floor" else v["floor"] + v["blocks"]
            return v["total"] if tier == "S" else v["floor"] if tier == "floor" else v["floor"] + v["blocks"]
        return sfxq.plan_quality(tiers, lambda rates, tier="A": {k: measure(v, tier) for k, v in runtime_report(
                                     groups, areas, play, resident_tags, budget, rates_sizer(tiers, {**rates, **caps}, base_rate), metas, perm_caps, area_tags, floor_perms, play_caps, area_skip).items()},
                                 line - extra - ESTIMATE_SLACK, steps=sfxq.pc_steps(tiers) if is_pc else None)
    plan = plan_with(penalty)
    plan["rates"] = {**plan["rates"], **caps}
    grown = next_penalty(penalty, encoded, plan["rates"], worst_exact, line)
    if grown != penalty:
        penalty, plan = grown, plan_with(grown)
        plan["rates"] = {**plan["rates"], **caps}
    status = quality_status(plan, encoded, encoding.get("sfx_tiers"), tiers["digest"])
    quality = dict(tiers_digest=tiers["digest"], status=status, class_rates=plan["rates"], encoded_classes=encoded, penalty_bytes=penalty,
                   line_bytes=line, margin_kb=tiers["margin_kb"], calibration_bytes=calibration, budget_bytes=budget, worst_bytes=plan["worst"], flat_worst_bytes=plan["flat_worst"],
                   applied=plan["applied"], skipped=plan["skipped"], sfx_pak_bytes=len(sfx_bin), pinned_tags=len(resident_tags))
    report["sfx_quality"] = quality
    (sfx_dir / sfxq.QUALITY_FILE).write_text(json.dumps(quality, indent=1), encoding="utf-8")
    (sfx_dir / "perm_cuts.json").write_text(json.dumps({"map": name, "kept": PERM_CUT_MAPS.get(name), "steps": len(plan["applied"]), "cuts": perm_cuts}, indent=1), encoding="utf-8")   # PC only (docs/AUDIO_PERM_CUTS.md)
    report["play_blocks"] = [dict(b, bytes=play.block_bytes(b)) for b in play.blocks]
    report["pitch_rows"] = dict(own=sum(1 for p in pitches.values() if not p[2]), departure=sum(1 for p in pitches.values() if p[2]))
    write_index(sfx_dir / "sfx_index.bin", groups, preload, areas, play.blocks, pitches)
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
        flag = "  OVER BUDGET" if k in report["runtime_over_budget"] else "  over the margin line" if v["floor"] > line else ""
        print(f"  {k:10} play {v['play'] / 1024:6.0f} KB + pinned tags {v['pinned'] / 1024:6.0f} KB = {v['total'] / 1024:6.0f} KB: floor {v['floor'] / 1024:6.0f} KB, "
              f"yields {v['yield'] / 1024:5.0f} KB{flag}")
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
                 f"{base_rate} Hz in: {', '.join(k for k, v in report['runtime'].items() if v['floor'] > line)}")
    if status == "re-encode":
        print(f"sfx quality: the audio must be converted again with the planned class rates: python tools/audio/convert_audio.py --map {name} "
              f"(it reads {sfx_dir / sfxq.QUALITY_FILE}), then the steps after it up to this one", file=sys.stderr)
        sys.exit(2)


if __name__ == "__main__":
    main(sys.argv[1:])
