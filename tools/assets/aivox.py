#!/usr/bin/env python3
"""Enemy and ally vocals (pain, death, scream, sighted, idle) as resident AICA clips: the data half of src/aivox.c.

  python tools/assets/aivox.py [--map a10] [--plan FILE] [--no-split]
  python tools/assets/aivox.py --split-only [--map a10]       only move class 19 out of dialog.bin
  python tools/assets/aivox.py --audit [--map a10]            report scripted-dialogue uses of class 19 sounds, change nothing

Needs the converted audio (tools/audio/convert_audio.py) and, for the BSP residency, the BSP index (convert_bsp.py).
Output (assets_build/<map>/):
  aivox/clips.dat                 the chosen clips back to back (PC only, read by sfx_areas.py through play_blocks_aivox.json)
  sfx/play_blocks_aivox.json      one block per voice for sfx_areas.py (PC only); the blocks live in the 'play' sfx group
  sfx/aivox.bin                   DCAV, the runtime table (staged with the other sfx/*.bin files)
Sound class 19 ("unit dialog": every OpenCE unit vocalization) used to be converted into dialog.bin, the CD stream pak, where no
code ever played it (about 30 MB on a10). convert_audio.py now puts class 19 into its own 'aivox' pak (PC only) and this tool
copies the few clips the port can raise into the play group. A dialog.bin converted before that change still holds them:
split_dialog() moves them out (after proving no script, conversation or cutscene line uses a class 19 sound) and rebuilds
dialogue_index.bin.

OpenCE source this follows (<OpenCE checkout>/source/):
  units/unit_dialogue.c       unit_find_dialogue_variant :1120, unit_dialogue_setup :1190  unit -> udlg
  units/dialogue_definitions.c dialogue_vocalization_lookup :830  fallback chain, resolved here so the runtime never loops
  ai/actors.c / actor.json     actor definition 'noncombat/combat idle speech time' -> idle chatter bounds
docs/AUDIO.md, "Vocals", lists every departure.

DCAV (little endian):
  header   'DCAV' | version=1 | voices | slots | variants                                  5 x u32
  voices   voices x {block char[16], first_slot u16, slot_count u16, pool u8, flags u8, pad u16}           24 B
           block = the sfx play block holding the voice's clips; pool > 0: marine style, a unit picks one resident voice of the pool;
           flags bit0 = a human ally (ALLY_DIALOG): its blocks load after the variety and the ambient details (src/aivox.c aivox_prepare_allies, tier T4a)
  slots    slots x {snd_tag u32, sound_ticks u16, vocalization u8, flags u8}                               8 B
           the requested vocalization already resolved through the fallback table; sound_ticks = longest_permutation_length * 30 / 1000
           (unit_speak :351); flags bit0 = the udlg itself has this slot (unit_scream needs it, no fallback)
  variants variants x {actv u32, voice u8, pool u8, idle_noncombat lo/hi u8, idle_combat lo/hi u8 (0.1 s), pad u16}   12 B
           actor variant tag -> voice (pool 0) or pool; idle bounds of its actor definition (0/0: it never speaks idle)"""
import argparse
import json
import os
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROOT = HERE.parents[1]
DEFAULT_PLAN = HERE / "aivox_plan.json"
MAGIC = b"DCAV"
VERSION = 1
UNIT_DIALOG = "unit dialog"          # snd! sound class 19
NONE = -1
MAX_VARIANT_NUMBER = 100             # unit_dialogue_determine_variant :402: variants >= 100 are scripted only
SOURCE_RATE_MAX = 11025              # convert_audio.py --aivox-rate (dialogue itself is 22050 since 2026-10-22; the vocals keep 11025: AICA RAM); the exporter takes what the manifest holds
MAX_SAMPLES = 65534                  # sfx_areas.entry_flags: over this the engine cannot play the clip
NAME_OK = re.compile(r"^[a-z0-9_]{1,15}$")

# OpenCE units/dialogue_definitions.c dialogue_vocalization_lookup[209] (NONE = -1)
LOOKUP = (
      1,  -1,  -1,  -1,  -1,  -1,  -1,   6,   6,   6,  -1,  10,
     -1,  12,  15,  -1,  14,  15,  14,  15,  -1,  -1,  21,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  29,  -1,  -1,  -1,  32,
     32,  32,  32,  32,  32,  32,  32,  32,  32,  32,  -1,  -1,
     -1,  -1,  -1,  49,  -1,  -1,  -1,  53,  54,  53,  54,  53,
     54,  53,  54,  53,  54,  53,  53,  53,  53,  53,  53,  53,
     53,  53,  53,  53,  -1,  -1,  -1,  -1,  -1,  80,  80,  80,
     80,  80,  80,  80,  80,  80,  80,  80,  80,  93,  94,  95,
     -1,  96,  96,  98,  96, 100, 100, 100, 100,  -1,  -1,  -1,
    108, 109, 108,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  53, 112, 154, 191,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
     -1,  -1,  -1,  -1,   0,
)
VOCALIZATIONS = 209
assert len(LOOKUP) == VOCALIZATIONS

# The vocalizations src/aivox.c can raise (docs/AUDIO.md, Vocals): name per index, only these are ever exported.
SLOT_NAMES = {0: "idle noncombat", 1: "idle combat", 6: "pain body minor", 7: "pain body major", 8: "pain shield",
              10: "scream fear", 11: "scream pain", 14: "death quiet", 15: "death violent", 18: "death instant",
              19: "death flying", 39: "hurt enemy grenade", 96: "friend died", 101: "friend killed by player", 108: "new combat alone", 109: "new enemy recent combat",
              110: "old enemy sighted"}
IDLE_NONCOMBAT, IDLE_COMBAT = 0, 1
# AICA tiers (her ruling 2026-10-31): a voice's own block holds the pain, scream and death clips (tier 2, loaded before the ambience); the rest (idle, sighted, friend died:
# random chatter, tier 4, after it) goes to <block>_c (src/aivox.c aivox_prepare_chatter). A sound one of these slots uses stays in the own block. OpenCE units/unit_dialogue.c :754-846
# (every death type, pain_falling, pain_body_major are involuntary; pain_body / pain_shield are pain speech) and unit_scream :897-929 (fear, pain, maimed limb / head, the stuck
# grenade's hurt_enemy_grenade 39): 6 7 8 9 pain, 10 11 scream, 12 13 maimed, 14-19 death, 39 (scholar's check 2026-10-31).
INVOLUNTARY = frozenset((6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 39))
CHATTER_SUFFIX = "_c"


def resolve_slot(slots, voc):
    """unit_test_speech's lookup walk (unit_dialogue.c :133-155) with allow_recursive_lookup: the sound of `voc`, else of the
    first vocalization the fallback table reaches that the udlg has. A self reference (93, 94, 95, 108, 109) would loop forever in
    OpenCE when the slot is empty; here it ends the walk. Returns (vocalization reached, exact) or None."""
    seen, cur = set(), voc
    while 0 <= cur < VOCALIZATIONS and cur not in seen:
        seen.add(cur)
        if cur in slots:
            return cur, cur == voc
        cur = LOOKUP[cur]
    return None


# The lead's ruling 2026-10-31 (docs/archive/audio/AUDIO_TIERS.md T4a): the human allies' voices yield; the folder under sound\dialog\ names them
ALLY_DIALOG = frozenset(("marines", "sargeant", "sarge2", "crewman", "captain"))
VOICE_ALLY = 1


def is_ally(path):
    """A udlg path of a human ally (sound\\dialog\\marines\\aussie\\conditional\\aussie, ...\\captain\\captain)."""
    parts = path.lower().split("\\")
    return len(parts) > 2 and parts[0] == "sound" and parts[1] == "dialog" and parts[2] in ALLY_DIALOG


def block_name(stub, used):
    """[a-z0-9_]{1,15} (sfx_areas.BLOCK_NAME), unique."""
    room = 15 - len(CHATTER_SUFFIX)   # the chatter block's name adds the suffix
    base = ("v_" + re.sub(r"[^a-z0-9]+", "_", stub.lower()).strip("_"))[:room].rstrip("_") or "v"
    name, n = base, 1
    while name in used:
        n += 1
        tail = str(n)
        name = base[:room - len(tail)] + tail
    used.add(name)
    assert NAME_OK.match(name)
    return name


def voice_stub(path):
    """A udlg tag path ends with the character: sound/dialog/grunt/grunt -> grunt."""
    return [p for p in path.replace("/", "\\").split("\\") if p][-1]


# ---- reading the map -------------------------------------------------------------------------------------------------
def snd_info(m, ti, cache):
    """What the export needs of a snd! tag: class, longest_permutation_length (ms), channels and the version heads (permutation
    names; each follows its next-permutation chain, only single-chunk chains are playable here)."""
    if ti in cache:
        return cache[ti]
    node = m.tags[ti].node
    versions, chunked = [], 0
    for pr in node["pitch ranges"]:
        perms = pr["permutations"]
        for head in range(pr["actual permutation count"]):
            chain, i, seen = [], head, set()
            while 0 <= i < len(perms) and i not in seen:
                seen.add(i)
                chain.append(perms[i]["name"])
                i = perms[i]["next permutation index"]
            if len(chain) == 1:
                versions.append(perms[head]["name"])
            else:
                chunked += 1
    cache[ti] = dict(cls=node["sound class"], ms=int(node["longest permutation length"]), channels=1 if node["channel count"] == "mono" else 2,
                     versions=versions, chunked=chunked, path=m.tags[ti].path)
    return cache[ti]


def squad_rows(normal, insane, locations, encounter, squad, script_squads):
    """Actors a squad can place: OpenCE encounters.c:2205 places its counts, so a 0/0 squad places none, unless a script fills it (ai_attach, ai_migrate destination, ai_spawn_actor, module SPAWNER_SQUADS): one per location, as convert_campaign."""
    return max(normal, insane) or (locations if encounter in script_squads or f"{encounter}/{squad}" in script_squads else 0)


def script_filled_squads(calls):
    """{encounter or encounter/squad} from [(function, [argument text])]: what a script puts actors into. ai_migrate alone is no source: only its destination counts; ai_attach_free names an actor variant, no squad."""
    out = set()
    for name, args in calls:
        if name in ("ai_attach", "ai_migrate", "ai_migrate_and_speak", "ai_migrate_by_unit") and len(args) > 1:
            out.add(args[1])
        elif name == "ai_spawn_actor" and args:
            out.add(args[0])
    return out


def script_squads_of(map_name, map_dir):
    """Squads of the map the scripts fill: campaign/scripts.json + inventory.json (convert_campaign's step, before this one), module SPAWNER_SQUADS."""
    import importlib
    import inspect_campaign as ic
    module = importlib.import_module(f"campaign_maps.{map_name}")
    out = {f"{e}/{s}" for e, s in getattr(module, "SPAWNER_SQUADS", ())}
    scripts_path, inventory_path = map_dir / "campaign" / "scripts.json", map_dir / "campaign" / "inventory.json"
    if not scripts_path.exists() or not inventory_path.exists():
        raise ExportError(f"{scripts_path.name} or {inventory_path.name} missing: bake the campaign step first")
    scripts = json.loads(scripts_path.read_text(encoding="utf-8"))
    inventory = json.loads(inventory_path.read_text(encoding="utf-8"))
    records = {r["datum"]: r for r in scripts["nodes"]}
    calls = []
    for expr in scripts["expressions"]:
        for call in expr["calls"]:
            if call["name"].startswith(("ai_attach", "ai_migrate", "ai_spawn_actor")):
                calls.append((call["name"], [ic.expression_text(a, records, inventory) for a in call["arguments"]]))
    return out | script_filled_squads(calls)


def collect(m, script_squads=frozenset()):
    """Plain description of the map's vocal setup (no tag objects): see build().
      voices   {udlg tag: {"path", "slots": {vocalization: snd tag}}}
      units    {bipd path: [udlg tags with variant number < 100, variant-0 first]}
      variants {actv tag: {"unit": path, "idle": (nc_lo, nc_hi, c_lo, c_hi) seconds}}
      bsp_variants {bsp name: {actv tag: spawn count}}   the actors convert_campaign.py puts in the BSP (precomputed bsp index)
      script_squads: script_squads_of, the 0/0 squads that still get actors"""
    scn = m.find("scnr")[0].node
    palette = [a["reference"].tag if a["reference"] else None for a in scn["actor palette"]]
    voices, units, variants = {}, {}, {}
    for actv in palette:
        if actv is None or actv.index in variants:
            continue
        node = actv.node
        unit = node["unit"].tag
        actr = node["actor definition"].tag.node
        nc, c = actr["noncombat idle speech time"], actr["combat idle speech time"]
        variants[actv.index] = dict(unit=unit.path, idle=(float(nc[0]), float(nc[1]), float(c[0]), float(c[1])))
        if unit.path in units:
            continue
        rows = sorted(((d["variant number"], d["dialogue"].tag) for d in unit.node["dialogue variants"] if d["dialogue"]),
                      key=lambda r: r[0])
        keep = [(vn, t) for vn, t in rows if vn < MAX_VARIANT_NUMBER]
        units[unit.path] = [t.index for _, t in keep]
        for _, t in keep:
            if t.index in voices:
                continue
            n, slots = t.node, {}
            for key, (off, _, field) in n.f.items():
                value = n[key]
                if field["type"] == "TagDependency" and value and value.tag.cls == "snd!":
                    slots[(off - 16) // 16] = value.tag.index   # vocalization index = (field offset - 16) / 16
            voices[t.index] = dict(path=t.path, slots=slots)
    bsp_names = [b["structure bsp"].path.split("\\")[-1] for b in scn["structure bsps"]]
    import convert_campaign as cc   # squad_location_row: the location each package row takes
    bsp_variants = defaultdict(lambda: defaultdict(int))
    for enc in scn["encounters"]:
        bsp = enc["precomputed bsp index"]
        if not 0 <= bsp < len(bsp_names):
            continue
        for sq in enc["squads"]:
            locations = sq["starting locations"]
            count = squad_rows(sq["normal diff count"], sq["insane diff count"], len(locations), enc["name"], sq["name"], script_squads)   # convert_campaign.py: the spawned rows
            for loc in (cc.squad_location_row(sq, k) for k in range(count) if locations):   # the same location per row as the package (convert_campaign.squad_location_row)
                actor_type = loc["actor type"] if loc["actor type"] >= 0 else sq["actor type"]
                if 0 <= actor_type < len(palette) and palette[actor_type] is not None:
                    bsp_variants[bsp_names[bsp]][palette[actor_type].index] += 1
    return dict(voices=voices, units=units, variants=variants, bsp_variants={k: dict(v) for k, v in bsp_variants.items()})


def sound_table(m, src):
    """snd_info for every sound the voices name."""
    cache = {}
    for v in src["voices"].values():
        for ti in v["slots"].values():
            snd_info(m, ti, cache)
    return cache


# ---- the export ------------------------------------------------------------------------------------------------------
class ExportError(ValueError):
    pass


def load_plan(path=None, name=None):
    """The plan; `maps.<name>` overrides its top level keys for that map (a30: a larger per-BSP bank cap, the tested budget in docs/AUDIO.md Dialogue and music on a30)."""
    plan = json.loads(Path(path or DEFAULT_PLAN).read_text(encoding="utf-8"))
    plan.update(plan.get("maps", {}).get(name, {}))
    plan["slots"] = {int(k): int(v) for k, v in plan["slots"].items()}
    for k in plan.get("exclude_slots", []):   # per-map: vocalizations that cost sound-effect quality steps on this map (docs/AUDIO.md, Friend died)
        plan["slots"].pop(int(k), None)
    for k in plan["slots"]:
        if k not in SLOT_NAMES:
            raise ExportError(f"plan slot {k} is not a vocalization src/aivox.c raises")
    return plan


def pick_versions(entries, cap):
    """The `cap` smallest playable single-channel permutations (smallest first, name breaks ties)."""
    ok = [e for e in entries if e["channels"] == 1 and 0 < e["samples"] <= MAX_SAMPLES]
    return sorted(ok, key=lambda e: (e["size"], e["perm"]))[:cap]


def build(src, sounds, entries_by_tag, plan, bsp_filter=None):
    """_build under the bank cap: the plan's `optional_slots` (the vocalizations that only add variety: friend died 96, friend killed by player 101) are dropped, in that
    order, from the largest voice of a BSP that would go over the cap, one voice at a time, until the BSP fits (a voice is one block for every BSP that loads it, so a drop also holds in its other BSPs) (AICA RAM is a hardware limit, so this holds in every PLAY_MODE).
    A BSP still over the cap with none left raises ExportError. The dropped (voice, vocalization) pairs are in the model as `dropped`."""
    drop = set()
    optional = [int(v) for v in plan.get("optional_slots", [])]
    while True:
        model = _build(src, sounds, entries_by_tag, plan, bsp_filter, drop)
        cap = int(plan.get("bank_cap_kb", 416)) * 1024
        over = sorted(b for b, n in model["bsp_bytes"].items() if n > cap)
        if not over:
            model["dropped"] = sorted(drop)
            return model
        before = len(drop)
        for b in over:
            for voc in optional:
                members = [v for v in model["voices"] if b in v["bsps"] and any(x["voc"] == voc for x in v["slots"]) and (v["udlg"], voc) not in drop]
                if members:   # the largest voice first, one per step; a voice's clips are one block shared by every BSP that loads it, so the drop holds in all of them
                    drop.add((max(members, key=lambda v: v["bytes"])["udlg"], voc))
                    break
        if len(drop) == before:
            raise ExportError("vocal clips over the bank cap (%d KB) in: %s" % (cap // 1024, ", ".join(f"{b} {model['bsp_bytes'][b] // 1024} KB" for b in over)))


def _build(src, sounds, entries_by_tag, plan, bsp_filter, drop):
    """The whole decision, from plain data. entries_by_tag: {snd tag: manifest entries (dicts with perm, size, offset, rate,
    channels, samples, pak)}. Returns a dict:
      voices  [{name, udlg, path, pool, slots: [{voc, tag, ticks, exact}], tags: {snd tag: [entries]}, bsps: [...]}]
      variants [{actv, voice, pool, idle: (4 x 0.1 s)}]
      bsp_bytes {bsp: bytes of vocal clips resident}"""
    marine_keep = int(plan.get("marine_voices_per_bsp", 2))
    used_names, voice_rows = set(), {}
    # pools: units with several variant-0 style voices share one (the marines)
    pool_of, pools = {}, []
    for path, udlgs in sorted(src["units"].items()):
        if len(udlgs) > 1 and tuple(sorted(udlgs)) not in pool_of:
            pool_of[tuple(sorted(udlgs))] = len(pools) + 1
            pools.append(sorted(udlgs))
    unit_pool = {path: pool_of.get(tuple(sorted(u))) for path, u in src["units"].items()}
    # which voices and idle needs per BSP
    voice_bsps = defaultdict(set)
    idle_need = defaultdict(lambda: [False, False])
    for actv, info in src["variants"].items():
        udlgs = src["units"][info["unit"]]
        if not udlgs:
            continue
        lo_nc, hi_nc, lo_c, hi_c = info["idle"]
        for u in udlgs:
            idle_need[u][0] |= hi_nc > 0
            idle_need[u][1] |= hi_c > 0
    for bsp, counts in src["bsp_variants"].items():
        if bsp_filter is not None and bsp not in bsp_filter:
            continue
        for actv in counts:
            udlgs = src["units"][src["variants"][actv]["unit"]]
            if len(udlgs) == 1:
                voice_bsps[udlgs[0]].add(bsp)
    # marine style pools: marine_keep voices per BSP, rotating over the BSP order so every voice is heard somewhere
    pool_bsps = defaultdict(set)
    for bsp, counts in src["bsp_variants"].items():
        if bsp_filter is not None and bsp not in bsp_filter:
            continue
        for actv in counts:
            p = unit_pool[src["variants"][actv]["unit"]]
            if p:
                pool_bsps[p].add(bsp)
    for p, bsps in pool_bsps.items():
        members = pools[p - 1]
        order = sorted(src["bsp_variants"], key=lambda b: b)
        for bsp in sorted(bsps):
            start = order.index(bsp)
            for k in range(min(marine_keep, len(members))):
                voice_bsps[members[(start + k) % len(members)]].add(bsp)
    # the voices
    for udlg in sorted(voice_bsps, key=lambda u: src["voices"][u]["path"]):
        v = src["voices"][udlg]
        wanted = {s: cap for s, cap in plan["slots"].items() if s not in (IDLE_NONCOMBAT, IDLE_COMBAT) and (udlg, s) not in drop}
        if idle_need[udlg][0]:
            wanted[IDLE_NONCOMBAT] = plan["slots"].get(IDLE_NONCOMBAT, 1)
        if idle_need[udlg][1]:
            wanted[IDLE_COMBAT] = plan["slots"].get(IDLE_COMBAT, 1)
        slots, tag_cap = [], {}
        for voc in sorted(wanted):
            hit = resolve_slot(v["slots"], voc)
            if hit is None:
                continue
            reached, exact = hit
            tag = v["slots"][reached]
            info = sounds.get(tag)
            if info is None or info["cls"] != UNIT_DIALOG or info["channels"] != 1:
                continue
            tag_cap[tag] = max(tag_cap.get(tag, 0), wanted[voc])
            slots.append(dict(voc=voc, tag=tag, ticks=min(0xFFFF, info["ms"] * 30 // 1000), exact=exact))
        tags = {}
        for tag, cap in sorted(tag_cap.items()):
            chosen = pick_versions(entries_by_tag.get(tag, []), cap)
            if chosen:
                tags[tag] = chosen
        slots = [s for s in slots if s["tag"] in tags]
        if not tags:
            continue
        name = block_name(voice_stub(v["path"]), used_names)
        pool = next((i + 1 for i, members in enumerate(pools) if udlg in members), 0)
        voice_rows[udlg] = dict(name=name, udlg=udlg, path=v["path"], pool=pool, slots=slots, tags=tags,
                                bsps=sorted(voice_bsps[udlg]), bytes=sum(e["size"] for es in tags.values() for e in es))
    voices = sorted(voice_rows.values(), key=lambda r: r["name"])
    index_of = {v["udlg"]: i for i, v in enumerate(voices)}
    out_variants = []
    for actv, info in sorted(src["variants"].items()):
        udlgs = [u for u in src["units"][info["unit"]] if u in index_of]
        if not udlgs:
            continue
        pool = unit_pool[info["unit"]] if len(src["units"][info["unit"]]) > 1 else 0
        idle = tuple(min(255, int(round(t * 10))) for t in info["idle"])
        out_variants.append(dict(actv=actv, voice=index_of[udlgs[0]] if not pool else 255, pool=pool or 0, idle=idle))
    bsp_bytes = defaultdict(int)
    for v in voices:
        for b in v["bsps"]:
            bsp_bytes[b] += v["bytes"]
    return dict(voices=voices, variants=out_variants, bsp_bytes=dict(bsp_bytes), pools=len(pools))


def pack_dcav(model):
    voices, slots = [], []
    for v in model["voices"]:
        voices.append(struct.pack("<16sHHBBH", v["name"].encode(), len(slots), len(v["slots"]), v["pool"], VOICE_ALLY if is_ally(v["path"]) else 0, 0))
        for s in v["slots"]:
            slots.append(struct.pack("<IHBB", s["tag"], s["ticks"], s["voc"], 1 if s["exact"] else 0))
    variants = [struct.pack("<IBB4BH", r["actv"], r["voice"], r["pool"], *r["idle"], 0) for r in model["variants"]]
    return (MAGIC + struct.pack("<4I", VERSION, len(voices), len(slots), len(variants))
            + b"".join(voices) + b"".join(slots) + b"".join(variants))


def read_dcav(data):
    """Inverse of pack_dcav -> {"voices": [...], "slots": [...], "variants": [...]} (the host test and tests/test_aivox.py)."""
    if data[:4] != MAGIC:
        raise ValueError("bad DCAV magic")
    version, nv, ns, nr = struct.unpack_from("<4I", data, 4)
    if version != VERSION or len(data) != 20 + nv * 24 + ns * 8 + nr * 12:
        raise ValueError("bad DCAV size or version")
    at, voices, slots, variants = 20, [], [], []
    for _ in range(nv):
        name, first, count, pool, flags, _pad = struct.unpack_from("<16sHHBBH", data, at)
        voices.append(dict(name=name.split(b"\0")[0].decode(), first=first, count=count, pool=pool, ally=bool(flags & VOICE_ALLY)))
        at += 24
    for _ in range(ns):
        tag, ticks, voc, flags = struct.unpack_from("<IHBB", data, at)
        slots.append(dict(tag=tag, ticks=ticks, voc=voc, exact=bool(flags & 1)))
        at += 8
    for _ in range(nr):
        actv, voice, pool, a, b, c, d, _pad = struct.unpack_from("<IBB4BH", data, at)
        variants.append(dict(actv=actv, voice=voice, pool=pool, idle=(a, b, c, d)))
        at += 12
    return dict(voices=voices, slots=slots, variants=variants)


def play_blocks_json(model, clips_file):
    """sfx_areas.load_play_blocks input: per voice its own block (the involuntary clips) and, when it has chatter, <name>_c; raw entries from `clips_file`
    (relative to assets_build/<map>). A voice with no involuntary clip keeps everything in its own block (aivox_prepare's ready flag reads that block)."""
    blocks, data, at = [], bytearray(), 0
    for v in model["voices"]:
        own, chat = chatter_split(v)
        for name, tags in ((v["name"], own), (v["name"] + CHATTER_SUFFIX, chat)):
            if not tags:
                continue
            entries = []
            for tag in tags:
                for e in v["tags"][tag]:
                    entries.append(dict(tag=tag, file=clips_file, offset=at, size=e["size"], rate=e["rate"], channels=1,
                                        samples=e["samples"]))
                    data += e["data"]
                    at += e["size"]
            blocks.append(dict(name=name, bsps=v["bsps"], entries=entries, **({"ally": True} if is_ally(v["path"]) else {})))
    return {"blocks": blocks}, bytes(data)


def chatter_split(voice):
    """-> (own block tags, chatter block tags), each sorted: a tag any INVOLUNTARY slot uses is the voice's own; no involuntary tag at all: all of them own."""
    inv = {s["tag"] for s in voice["slots"] if s["voc"] in INVOLUNTARY}
    tags = sorted(voice["tags"])
    own = [t for t in tags if t in inv]
    if not own:
        return tags, []
    return own, [t for t in tags if t not in inv]


# ---- audio paks, scripted-dialogue proof, dialog.bin split -----------------------------------------------------------------
def audio_dir(name):
    return ROOT / "assets_build" / "audio" if name == "a10" else ROOT / "assets_build" / name / "audio"


def load_manifest(audio):
    return json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))


def scripted_sound_tags(map_dir):
    """Every sound a campaign script, conversation or cinematic plays through the stream/effect paths (what build_map.py's a10 staging
    audio_dependencies checks). None when the map has no campaign audit (nothing can be proven)."""
    audit = map_dir / "campaign" / "runtime_audit.json"
    if not audit.exists():
        return None
    data = json.loads(audit.read_text(encoding="utf-8"))
    tags = set(data.get("sound_tags", [])) | set(data.get("music_tags", []))
    cin = map_dir / "campaign" / "cinematics.bin"
    if cin.exists():
        import build_map as build_a10   # a10's checks (until 2026-10-27 build_a10.py)
        _, sounds, music, sfx = build_a10.cinematic_dependencies(cin)
        tags |= set(sounds) | set(music) | set(sfx)
    return tags


def class19_tags(m):
    return {t.index for t in m.tags if t.cls == "snd!" and t.node["sound class"] == UNIT_DIALOG}


def split_dialog(audio, class19, scripted):
    """Move the class 19 permutations from dialog.bin into aivox.bin (manifest pak 'aivox'), except sounds a script uses
    (`scripted` tags stay where they are). Rewrites dialog.bin, aivox.bin and audio_manifest.json, then dialogue_index.bin.
    Returns the number of moved permutations (0: nothing to do). scripted None: refused (cannot prove), returns 0."""
    manifest = load_manifest(audio)
    move = [e for e in manifest["entries"] if e["pak"] == "dialog" and e["tag"] in class19]
    if not move:
        return 0
    if scripted is None:
        print("aivox: no runtime_audit.json, class 19 sounds stay in dialog.bin (cannot prove no script plays them)")
        return 0
    clash = {e["tag"] for e in move} & scripted
    move = [e for e in move if e["tag"] not in scripted]
    if clash:
        print(f"aivox: {len(clash)} class 19 sounds are used by scripts and stay in dialog.bin: {sorted(clash)[:10]}")
    if not move:
        return 0
    dialog = (audio / "dialog.bin").read_bytes()
    aivox = bytearray((audio / "aivox.bin").read_bytes() if (audio / "aivox.bin").exists() else b"")
    gone = {id(e) for e in move}
    keep = sorted((e for e in manifest["entries"] if e["pak"] == "dialog" and id(e) not in gone), key=lambda e: e["offset"])
    new = bytearray()
    for e in keep:
        new += b"\0" * (-len(new) % 32)
        chunk = dialog[e["offset"]:e["offset"] + e["size"]]
        e["offset"] = len(new)
        new += chunk
    for e in move:
        aivox += b"\0" * (-len(aivox) % 32)
        chunk = dialog[e["offset"]:e["offset"] + e["size"]]
        e["offset"] = len(aivox)
        e["pak"] = "aivox"
        aivox += chunk
    for name, blob in (("dialog.bin", bytes(new)), ("aivox.bin", bytes(aivox))):
        tmp = audio / (name + ".tmp")
        tmp.write_bytes(blob)
        os.replace(tmp, audio / name)
    tmp = audio / "audio_manifest.json.tmp"
    tmp.write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    os.replace(tmp, audio / "audio_manifest.json")
    import build_dialogue
    build_dialogue.main(["--audio", str(audio)])
    print(f"aivox: moved {len(move)} class 19 permutations ({sum(e['size'] for e in move) / 1e6:.1f} MB) out of dialog.bin "
          f"({len(dialog) / 1e6:.1f} -> {len(new) / 1e6:.1f} MB)")
    return len(move)


# A compiled campaign map whose unit vocals are not exported yet: it spawns actors (its audit has `spawns`), but the AICA budget of its BSPs with
# voices is unmeasured. The units are silent. Empty since a30's vocals were built (F4, docs/AUDIO.md "Dialogue and music on a30"); a50 .. d40 are bring-up campaigns.
# c10 has its vocals since 2026-10-29 (her order: full audio for c10, the AICA budget checked by sfx_areas.py per BSP).
NO_VOCALS_YET = {}   # every campaign map has its unit vocals since 2026-10-30 (c10 .. d40 built with their dialogue)


# ---- driver ----------------------------------------------------------------------------------------------------------------
def export(name, plan_path=None, split=True, quiet=False):
    import halotags as ht
    map_dir = ht.ROOT / "assets_build" / name
    audio = ht.audio_dir(name)
    sfx_dir = map_dir / "sfx"
    plan = load_plan(plan_path, name)
    stale = [sfx_dir / "aivox.bin", sfx_dir / "play_blocks_aivox.json", map_dir / "aivox" / "clips.dat"]
    manifest_path = audio / "audio_manifest.json"
    if not manifest_path.exists():
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"aivox {name}: no converted audio, no vocals")
        return None
    # Only a map whose campaign spawns actors has anyone to speak (the Alpha maps have no AI yet; an old full conversion of one still
    # holds its class 19 sounds, which must stay untouched and out of the disc).
    if name in NO_VOCALS_YET:
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"aivox {name}: {NO_VOCALS_YET[name]}")
        return None
    audit = map_dir / "campaign" / "runtime_audit.json"
    if not audit.exists() or not json.loads(audit.read_text(encoding="utf-8")).get("spawns"):
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"aivox {name}: the map spawns no actors yet, no vocals")
        return None
    m = ht.load_map(name)
    c19 = class19_tags(m)
    if split:
        split_dialog(audio, c19, scripted_sound_tags(map_dir))
    manifest = load_manifest(audio)
    entries = defaultdict(list)
    for e in manifest["entries"]:
        if e["tag"] in c19 and e["pak"] in ("aivox", "dialog"):
            entries[e["tag"]].append(e)
    if not entries:
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"aivox {name}: the audio has no unit dialog sounds (convert with --categories sfx,dialog,aivox), no vocals")
        return None
    src = collect(m, script_squads_of(name, map_dir))
    sounds = sound_table(m, src)
    paks = {p: (audio / f"{p}.bin").read_bytes() for p in {e["pak"] for es in entries.values() for e in es}}
    index_path = map_dir / "bsp" / "bsp_index.json"
    areas = set(json.loads(index_path.read_text(encoding="utf-8"))) if index_path.exists() else None
    model = build(src, sounds, entries, plan, areas)
    for v in model["voices"]:
        for es in v["tags"].values():
            for e in es:
                e["data"] = paks[e["pak"]][e["offset"]:e["offset"] + e["size"]]
    blocks, clips = play_blocks_json(model, "aivox/clips.dat")
    (map_dir / "aivox").mkdir(parents=True, exist_ok=True)
    sfx_dir.mkdir(parents=True, exist_ok=True)
    (map_dir / "aivox" / "clips.dat").write_bytes(clips)
    (sfx_dir / "play_blocks_aivox.json").write_text(json.dumps(blocks, indent=1), encoding="utf-8")
    (sfx_dir / "aivox.bin").write_bytes(pack_dcav(model))
    if not quiet:
        print(f"aivox {name}: {len(model['voices'])} voices, {sum(len(v['slots']) for v in model['voices'])} slots, "
              f"{len(model['variants'])} actor variants, {len(clips) / 1024:.0f} KB of clips")
        for v in model["voices"]:
            print(f"  {v['name']:15} {v['bytes'] / 1024:6.1f} KB {len(v['slots']):2} slots {sum(len(x) for x in v['tags'].values()):2} clips "
                  f"{'pool %d ' % v['pool'] if v['pool'] else ''}{','.join(v['bsps'])}")
        for b, n in sorted(model["bsp_bytes"].items()):
            print(f"  BSP {b:12} {n / 1024:6.1f} KB resident vocals")
    return model


def audit(name):
    import halotags as ht
    m = ht.load_map(name)
    c19 = class19_tags(m)
    scripted = scripted_sound_tags(ht.ROOT / "assets_build" / name)
    print(f"{name}: {len(c19)} class 19 sounds; scripted/cinematic sound references: "
          f"{'unknown (no runtime_audit.json)' if scripted is None else len(scripted)}; "
          f"class 19 among them: {sorted(c19 & scripted) if scripted is not None else 'unknown'}")
    return c19, scripted


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--plan", help="vocal plan json (default tools/assets/aivox_plan.json)")
    ap.add_argument("--no-split", action="store_true", help="leave dialog.bin alone")
    ap.add_argument("--split-only", action="store_true")
    ap.add_argument("--audit", action="store_true")
    a = ap.parse_args(argv)
    if a.audit:
        audit(a.map)
        return 0
    if a.split_only:
        import halotags as ht
        m = ht.load_map(a.map)
        split_dialog(ht.audio_dir(a.map), class19_tags(m), scripted_sound_tags(ht.ROOT / "assets_build" / a.map))
        return 0
    try:
        export(a.map, a.plan, not a.no_split)
    except ExportError as e:
        sys.exit(f"aivox {a.map}: {e}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
