#!/usr/bin/env python3
r"""MULTIPLAYER death voices (F15.y, her order 2026-11-03): the "aivox" step of a multiplayer map. aivox.py and h2snd.py stay untouched.

  python tools/assets/mp_deathvox.py --map bloodgulch    (build_map.steps: the MP maps' "aivox" step)

A match has no actor palette and no campaign audit, so aivox.py writes no table for an MP map ("the map spawns no actors yet"). This step writes the same
three files aivox.py writes (sfx/aivox.bin DCAV, sfx/play_blocks_aivox.json, aivox/clips.dat), holding two voices with only the death slots:
  v_mp_male    the match's player unit's own dialogue (matg multiplayer information unit, OpenCE game/players.c:1442-1448; characters\cyborg_mp\cyborg_mp
               -> sound\dialog\chief\chief): every permutation of its death sounds (her order: the FULL set), at the aivox pak rate (convert_audio.py
               --aivox-rate, 11025 Hz). The udlg fills 5 of its vocalization slots, all deaths: 14 quiet (deathquiet, 7 permutations), 15 violent, 16
               falling, 18 instant, 19 flying (deathviolent, 16 permutations).
  v_mp_female  Halo: DCE DEPARTURE (her ask; Halo CE has one Spartan voice): the Halo 2 marine_tough bank's wordless cries (sound\dialog\combat\
               marine_tough\20_cry, 01b_spacestation.map, read with h2snd.py's OUTPOST reader from the user's own disc), at FEMALE_RATE (22050 Hz,
               her ask: better than 11 kHz). Scholar's pick, slot for slot with the male udlg: FEMALE_SET.
The DCAV holds no actor variant row: no actor binds a voice through aivox.c (the bots' voice_event path stays silent), only level.c's match code plays these
slots (src/mp_deathvox.h; unit_dialogue.c:733 unit_make_damage_sound's death branch, local on every machine: unit_dialogue.c:1040).
The blocks list every BSP of the map (bsps), so sfx_areas.py counts them in every area's AICA residency and its tier plan steps the sound-effect rates down
before anything fails (docs/archive/audio/AUDIO.md, Sound effect quality). No Halo 2 map: the male voice only (the female body speaks with it, the h2map rule)."""
import json
import struct
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[1] / "tools" / "audio"))
import aivox  # noqa: E402

MALE_BLOCK, FEMALE_BLOCK = "v_mp_male", "v_mp_female"   # src/mp_deathvox.h MP_DV_BLOCK_MALE / _FEMALE
MALE_PATH, FEMALE_PATH = "mp\\male", "mp\\female"         # DCAV voices carry no path; these are only is_ally() inputs (never an ally)
DEATH_VOCS = (14, 15, 16, 18, 19)                          # dialogue_definitions.c: death quiet, violent, falling, instant, flying
FEMALE_RATE = 22050
FEMALE_BANK, FEMALE_MAP = "marine_tough", "01b_spacestation.map"
FEMALE_TAG_BASE = 0x4D440000   # synthetic sfx tags of the female clips: above every real snd! index and apart from h2snd.TAG_BASE 0x4F560000
# Scholar 2026-11-03: (group, its vocalizations, [(leaf, permutation labels)]). quiet dth_slnt x3; violent + instant + flying dth x3 + dth_mjr x1;
# falling dth_fall x1. Labels: the leaf's own numbered permutations (the bank also lists other leaves' clips under it: dthhd*, dthslnt*, pn*).
FEMALE_SET = (
    ("quiet",   (14,),        ((r"20_cry\dth_slnt", ("1", "2", "3")),)),
    ("violent", (15, 18, 19), ((r"20_cry\dth", ("1", "2", "3")), (r"20_cry\dth_mjr", ("1",)))),
    ("falling", (16,),        ((r"20_cry\dth_fall", ("3",)),)),
)


class DeathVoxError(ValueError):
    pass


# ---- the pure half (tests/test_mp_deathvox.py) --------------------------------------------------------------------------------------------
def male_voice(udlg_slots, sounds, entries_by_tag):
    """udlg_slots {vocalization: snd tag} of the player unit's udlg, sounds {tag: aivox.snd_info}, entries_by_tag {tag: manifest entries}.
    -> the voice row (aivox._build shape) with every death slot the udlg reaches (aivox.resolve_slot) and ALL playable permutations of their sounds;
    None when none is playable (the audio was converted without the aivox category)."""
    slots, tags = [], {}
    for voc in DEATH_VOCS:
        hit = aivox.resolve_slot(udlg_slots, voc)
        if hit is None:
            continue
        reached, exact = hit
        tag = udlg_slots[reached]
        info = sounds.get(tag)
        if info is None or info["cls"] != aivox.UNIT_DIALOG or info["channels"] != 1:
            continue
        if tag not in tags:
            chosen = aivox.pick_versions(entries_by_tag.get(tag, []), 1 << 16)   # the full set: every mono single-chunk permutation
            if not chosen:
                continue
            tags[tag] = chosen
        slots.append(dict(voc=voc, tag=tag, ticks=min(0xFFFF, info["ms"] * 30 // 1000), exact=exact))
    if not slots:
        return None
    return dict(name=MALE_BLOCK, udlg=-1, path=MALE_PATH, pool=0, slots=slots, tags=tags,
                bytes=sum(e["size"] for es in tags.values() for e in es))


def female_pick(perms_by_leaf):
    """perms_by_leaf {leaf: [(label, payload)]} of the bank -> {group: [(leaf, label, payload)]} in FEMALE_SET order. A missing leaf or label raises."""
    out = {}
    for group, _vocs, rows in FEMALE_SET:
        got = []
        for leaf, labels in rows:
            have = dict(perms_by_leaf.get(leaf, ()))
            for label in labels:
                if label not in have:
                    raise DeathVoxError(f"{FEMALE_BANK} {leaf}: no permutation '{label}' (has {sorted(have)})")
                got.append((leaf, label, have[label]))
        out[group] = got
    return out


def female_voice(clips):
    """clips {group: [(data, samples, rate)]} converted -> the voice row; slot ticks = the group's longest clip (unit_speak :351)."""
    slots, tags = [], {}
    for gi, (group, vocs, _rows) in enumerate(FEMALE_SET):
        rows = clips.get(group) or []
        if not rows:
            continue
        tag = FEMALE_TAG_BASE + gi
        tags[tag] = [dict(perm=f"{group}{k}", size=len(d), rate=r, channels=1, samples=n, data=d) for k, (d, n, r) in enumerate(rows)]
        ticks = min(0xFFFF, max(n * 30 // r for _d, n, r in rows))
        slots += [dict(voc=v, tag=tag, ticks=ticks, exact=True) for v in vocs]
    if not slots:
        return None
    slots.sort(key=lambda s: s["voc"])
    return dict(name=FEMALE_BLOCK, udlg=-2, path=FEMALE_PATH, pool=0, slots=slots, tags=tags,
                bytes=sum(e["size"] for es in tags.values() for e in es))


def model_of(voices, bsps):
    """The aivox model of the voices (male first): no actor variant rows; every voice in every BSP."""
    voices = [v for v in voices if v]
    for v in voices:
        v["bsps"] = sorted(bsps)
    aligned = lambda n: (n + 31) // 32 * 32   # sfx_areas.PlayGroup pads every entry to 32 bytes
    per_bsp = sum(aligned(e["size"]) for v in voices for es in v["tags"].values() for e in es)
    return dict(voices=voices, variants=[], bsp_bytes={b: per_bsp for b in bsps}, pools=0, dropped=[])


def report_of(model):
    rows = []
    for v in model["voices"]:
        clips = [e for es in v["tags"].values() for e in es]
        rows.append(dict(voice=v["name"], clips=len(clips), bytes=v["bytes"], rates=sorted({e["rate"] for e in clips}),
                         seconds=round(sum(e["samples"] / e["rate"] for e in clips), 2), slots=[s["voc"] for s in v["slots"]]))
    return dict(voices=rows, aica_bytes_per_bsp=next(iter(model["bsp_bytes"].values()), 0))


# ---- reading the map and the disc ------------------------------------------------------------------------------------------------------------
def player_udlg(m):
    """{vocalization: snd tag} of the match's player unit's variant-0 udlg (aivox.collect's field walk), and the unit path; ({}, None) without one."""
    matg = m.find("matg")
    info = matg[0].node["multiplayer information"] if matg else []
    unit = info[0]["unit"].tag if len(info) and info[0]["unit"] else None
    if unit is None:
        return {}, None
    rows = sorted(((d["variant number"], d["dialogue"].tag) for d in unit.node["dialogue variants"] if d["dialogue"]), key=lambda r: r[0])
    rows = [t for vn, t in rows if vn < aivox.MAX_VARIANT_NUMBER]
    if not rows:
        return {}, unit.path
    n, slots = rows[0].node, {}
    for key, (off, _, field) in n.f.items():
        value = n[key]
        if field["type"] == "TagDependency" and value and value.tag.cls == "snd!":
            slots[(off - 16) // 16] = value.tag.index
    return slots, unit.path


def female_clips(tmp):
    """Converted female clips {group: [(data, samples, rate)]}, or None when the Halo 2 map is missing (h2map rule: silent, nothing else changes)."""
    import h2map
    import h2snd
    path = h2map.find_map(FEMALE_MAP)
    if path is None:
        print(f"mp_deathvox: {FEMALE_MAP} missing, the female body uses the male voice. " + h2map.extract_command(FEMALE_MAP))
        return None
    mp = h2map.H2Map(path)
    leaves = h2snd.bank_leaves(mp, FEMALE_BANK)
    perms = {}
    for _g, _v, rows in FEMALE_SET:
        for leaf, _labels in rows:
            if leaf not in leaves:
                raise DeathVoxError(f"{FEMALE_BANK}: no leaf {leaf}")
            rate, enc, comp, got = h2snd.read_leaf(mp, leaves[leaf])
            if enc != 0 or comp != h2snd.XBOX_ADPCM or rate is None:
                raise DeathVoxError(f"{leaves[leaf]}: expected mono Xbox ADPCM, got encoding {enc} compression {comp} rate {rate}")
            perms[leaf] = [(label, (rate, data)) for label, data in got]
    out = {}
    for group, rows in female_pick(perms).items():
        conv = []
        for k, (leaf, label, (rate, data)) in enumerate(rows):
            d, n = h2snd.convert_clip(f"f{group}{k}", data, rate, FEMALE_RATE, tmp)
            conv.append((d, n, FEMALE_RATE))
        out[group] = conv
    return out


def export(name, quiet=False):
    import halotags as ht
    map_dir = ht.ROOT / "assets_build" / name
    audio = ht.audio_dir(name)
    sfx_dir = map_dir / "sfx"
    stale = [sfx_dir / "aivox.bin", sfx_dir / "play_blocks_aivox.json", map_dir / "aivox" / "clips.dat", map_dir / "aivox" / "mp_deathvox.json"]
    m = ht.load_map(name)
    slots, unit = player_udlg(m)
    manifest_path = audio / "audio_manifest.json"
    entries = defaultdict(list)
    paks = {}
    if manifest_path.exists() and slots:
        manifest = aivox.load_manifest(audio)
        want = set(slots.values())
        for e in manifest["entries"]:
            if e["tag"] in want and e["pak"] in ("aivox", "dialog"):
                entries[e["tag"]].append(e)
        for p in {e["pak"] for es in entries.values() for e in es}:
            paks[p] = (audio / f"{p}.bin").read_bytes()
        for es in entries.values():
            for e in es:
                e["data"] = paks[e["pak"]][e["offset"]:e["offset"] + e["size"]]
    sounds = {}
    for t in slots.values():
        aivox.snd_info(m, t, sounds)
    male = male_voice(slots, sounds, entries)
    if male is None:
        print(f"mp_deathvox {name}: no male death clips (unit {unit}; convert the audio with --categories sfx,aivox)")
    with tempfile.TemporaryDirectory() as t:
        fclips = female_clips(Path(t))
    female = female_voice(fclips) if fclips else None
    if not male and not female:
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"mp_deathvox {name}: no death voice")
        return None
    scn = m.find("scnr")[0].node
    bsps = [b["structure bsp"].path.split("\\")[-1] for b in scn["structure bsps"]]
    model = model_of([male, female], bsps)
    blocks, clips = aivox.play_blocks_json(model, "aivox/clips.dat")
    (map_dir / "aivox").mkdir(parents=True, exist_ok=True)
    sfx_dir.mkdir(parents=True, exist_ok=True)
    (map_dir / "aivox" / "clips.dat").write_bytes(clips)
    (sfx_dir / "play_blocks_aivox.json").write_text(json.dumps(blocks, indent=1), encoding="utf-8")
    (sfx_dir / "aivox.bin").write_bytes(aivox.pack_dcav(model))
    rep = report_of(model)
    (map_dir / "aivox" / "mp_deathvox.json").write_text(json.dumps(dict(map=name, unit=unit, **rep), indent=1), encoding="utf-8")
    if not quiet:
        for r in rep["voices"]:
            print(f"mp_deathvox {name}: {r['voice']:12} {r['clips']:2} clips {r['seconds']:5.2f} s {r['bytes'] / 1024:6.1f} KB at {r['rates']} Hz, slots {r['slots']}")
        print(f"mp_deathvox {name}: {rep['aica_bytes_per_bsp'] / 1024:.1f} KB of AICA in every BSP ({', '.join(bsps)})")
    return model


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    name = argv[argv.index("--map") + 1]
    try:
        export(name)
    except DeathVoxError as e:
        sys.exit(f"mp_deathvox {name}: {e}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
