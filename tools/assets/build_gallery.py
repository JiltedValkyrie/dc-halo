#!/usr/bin/env python3
"""Build gallery.pak, the DREAMCAST MAGIC model viewer's own pak (docs/plans/DREAMCAST_MAGIC.md, src/gallery.h, level.c level_gallery).

  python tools/assets/build_gallery.py [--only LABEL[,LABEL...] | --all] [--out DIR] [--assets DIR] [--raw-budget KB] [--list]

DEPARTURE, not OpenCE: OpenCE has no model viewer. requested for the best the port can draw (2026-10-22): Halo's own SUPER HIGH geometry from the
Xbox tags, every map at its authored size, the models' reflection, detail and change colour records, in a pak per disc that holds every entry (the
viewer never asks for a disc swap).

What it does, per catalog entry (the table in src/gallery.h):
  ISO entries   the model tag of the first map that has it: convert_models.convert with convert_models.GALLERY on (the super high slot whole, no hand cut,
                no budget, no vehicle policy) and every bitmap its shaders name through convert_bitmaps.convert_tag with the gallery limits (authored side
                up to the PVR's 1024; the Chief's armour tint and the env sphere maps as the game bakes them). Each base map is stored as uncompressed
                twiddled 16 bit with its full mip chain when the entry's maps stay within --raw-budget KB (resident VRAM, default 0 = all VQ), else VQ at the
                same authored size, never below.
  Package entries   (Cortana: the Halo 2 package, apply_preferred_models.py) the model blob and bitmaps already built into assets_build/<map>, the largest
                entry of each tag (the 512 px twin included).
  Animations    the model's rig row and graph from assets_build/<map>/anims.pak (the viewer's clip list is that graph).
  Halo 2 entry (the Master Chief of the maintainer's Halo 2 disc, her easter egg: H2_SOURCES) built by h2_chief.build_items from export/h2/maps (a missing
                single_player_shared.map / mainmenu.map stops the build naming the extract commands): its row (row flags, the rig and its own graph of
                three one-frame pose clips from the item's stats) and its HIDDEN rows (catalog 0xFFFF: his lower levels, the first-person arms and
                body, the SMG's lower levels, on the disc for later mods and referenced by nothing).
Every tag id the blob names is renumbered into the entry's own id space (LOCAL_BASE + n, fits the env record's 24 bit mask tag field), so entries built
from different maps share one pak without colliding with the ids of the map the viewer opens for its backdrops.

gallery.pak: 'DCGP' | version u32 (1) | count u32 | 32 bytes padding | count x row (ROW, 64 B) | sections, 32 B aligned.
  row: catalog index u16, flags u16 (bit 0 has animations, bit 1 start on the first clip when the graph has no stand idle, bit 2 hidden: a row the viewer never lists or loads, catalog 0xFFFF, bit 3 has a bump map; ROW_* below), model_tag u32 (local id), model_off u32, model_size u32, tex_off u32 (the 32 byte pak_texture rows
       of level.c, offsets absolute in this file), tex_count u32, anim_off u32 (DCAP table: count, then {key, offset, size} x count; offsets absolute),
       anim_count u32, source map u8, pad.
  texture row data index (TEX, last u8 but one): 0 the picture, 0xB0 the hero 512 twin, 0xB1 a package entry's FACE ORIGINAL map (FACE_ORIGINAL_DATA_INDEX:
       Cortana's 512 px body map without the face feather, under the base map's local id; the viewer's FACE toggle binds it), 0xC0-0xEF the tinted colour copies, 0xF0 the sheen mask,
       0xF4 the BUMP texels of a ROW_BUMP entry's base map (FMT_BUMP, PVR S/R angles, twiddled, no mips: BUMP_DATA_INDEX; the H2 Chief's and his SMG's).
Output: <out>/disc1/gallery.pak and <out>/disc2/gallery.pak (the same file: the whole gallery on both discs) and <out>/gallery.json (the per-entry report:
geometry, each map, encoding, bytes). gallery_shadow_proxy.pak beside each gallery.pak holds approved shadow rows keyed by catalog index.
Default out: assets_build/gallery. Both paks are staged by build_map.py --map a10 (DISC_GALLERY=assets_build/gallery/disc1|disc2)."""
import json
import os
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import halotags as ht  # noqa: E402
import convert_models as cm  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import env_reflect as er  # noqa: E402
import ring_sheen as rs  # noqa: E402
import shadow_proxy as sproxy  # noqa: E402
import texanim as ta  # noqa: E402
import h2_cortana_anims as h2ca  # noqa: E402

ROOT = ht.ROOT
LOCAL_BASE = 0x00800000          # entry-local tag ids: above every map's ids, below 2^24 (the env record keeps a mask tag in 24 bits)
ROW_ID_SPAN = 0x1000             # each row of gallery.pak its own id space of this size (B1a 2026-10-26: a holder and its held weapon must not share ids)
ROW_ID_ROWS = (0xC00000 - LOCAL_BASE) // ROW_ID_SPAN   # 1024 rows below the outpost body base (0xC00000)


def row_id_base(ordinal):
    """The first local tag id of gallery.pak row `ordinal` (its place in the build order): ids never repeat across rows."""
    if not 0 <= ordinal < ROW_ID_ROWS:
        raise ValueError(f"gallery.pak row {ordinal} is outside its id space ({ROW_ID_ROWS} rows)")
    return LOCAL_BASE + ordinal * ROW_ID_SPAN
MAPS = ["a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"]
HERO512_DATA_INDEX = 0xB0
FACE_ORIGINAL_DATA_INDEX = 0xB1  # a package's actor.json "gallery" "face_original" texture (h2_cortana.GALLERY_ORIGINAL) under its material's base map id
ENV_LEVEL_FULL = 3   # src/env_levels.h: the Chief armour record (min level FULL) may name the multipurpose RED as its cutscene mask (convert_models env record ext, level.c env table); every other FULL record has no mask (ext >> 8 is 0)
MASK_LEVELS = (rs.ENV_LEVEL_RING, rs.ENV_LEVEL_SKY_RING, ENV_LEVEL_FULL)   # the env records whose ext bits 8..31 name a mask bitmap (src/env_levels.h)
MASK_DATA_INDEX = 0xF0   # the grey mask entry of a bitmap (convert_bitmaps SHEEN_MASKS, level.c ENV_MASK_DATA_INDEX)
GRAPH_KEY = 0x80000000
RAW_BUDGET_DEFAULT = 0           # KB of one entry's maps resident in VRAM at most when its base maps are 16 bit. 0 = every gallery map is VQ (2026-10-25: the 1100 KB raw rule was a mistake, Keyes' 972 KB raw maps failed to upload and the viewer crawled)
ROW = struct.Struct("<HHIIIIIIIIBB4B22x")   # 64 B: ... anim_count, var_off, map, var_count, primary r g b + 1 (primary_colour; 0 0 0 0 none)
assert ROW.size == 64
VAR = struct.Struct("<24s12B12x")   # 48 B colour variant: name, the four change colours rgb888 (white = none)
assert VAR.size == 48
MAX_VARIANTS = 8
BUMP_DATA_INDEX = 0xF4           # a base map's bump texels (FMT_BUMP) under the same local id (level.c reads them for a ROW_BUMP entry)
H2_SOURCES = {"characters\\masterchief_h2\\masterchief_h2"}   # catalog tags built by h2_chief.py from the maintainer's Halo 2 maps (no Halo CE map holds them)
ROW_ANIMS, ROW_START_FIRST, ROW_HIDDEN, ROW_BUMP, ROW_DETAIL = 1, 2, 4, 8, 16
# Borrowed animations (2026-10-25): the viewer's Halo CE Chief plays his gameplay graph (a10, the map he is built from, points his model at the x30
# cutscene graph, which has no clip: b30's model row has the gameplay one, 95 clips with the rifle run); the Halo 2 Chief's viewer row is his play body on that
# graph (h2_chief.alt_item, the Halo 1 skeleton: "he has the same skeleton as Halo 1 Chief"); the OUTPOST female marines and Spartans (the Chief's rig; Cortana's
# graph is her own, smaller, scale and would squash them) play the Chief's gameplay graph. The pilot plays his OWN cutscene graph (OWN_GRAPH): the same 21 nodes as his
# model, so nothing is borrowed (his first rows borrowed Cortana's graph and drew him at her proportions). gallery.h gallery_entry_clip names the clip each starts on.
CYBORG = "characters\\cyborg\\cyborg"
CHIEF_ANIM_MAP = "b30"
# model tag -> (map, its own antr tag path, the clips baked into the viewer's graph): a10 bakes this graph for the cutscene only (death_pose and the talk overlay), so the
# viewer bakes the clips of the tag itself (convert_anims.bake_graph keep)
OWN_GRAPH = {"characters\\pilot\\pilot": ("a10", "cinematics\\animations\\pilot\\x30\\x30", ("idle", "aye_aye_sir", "heads_up", "hell_if_I_know"))}
BODY_VIEWS = {"outpost\\bodies\\marine_f_3": 3, "outpost\\bodies\\marine_f_4": 4, "outpost\\bodies\\marine_f_5": 5,
              "outpost\\bodies\\spartan_f_6": 6, "outpost\\bodies\\mark_vi_f_7": 7}   # catalog tag -> outpost_bodies body id (the female marines, then the female Spartans)
ROW_BODY = 64  # a hidden OUTPOST / FIREFIGHT bot body (outpost_bodies.py; catalog 0xFE00 | body id): level.c loads it in FIREFIGHT only, beside the Chief
ROW_ARMS = 256   # the hidden Halo 2 first-person arms (h2_arms.gallery_item): level.c alt_arms_prepare loads them in place of the Halo CE hands when SETTINGS > MASTER CHIEF = HALO 2
ROW_BAKED = 128   # the real campaign Chief (PACKAGES "MASTER CHIEF"): the viewer draws him as a baked scene, no per-vertex armour pass, the per pixel mask pass (level.c GALLERY_ROW_BAKED)
ROW_ALT = 32   # a hidden row the campaign may load in place of a map's model row (level.c ALT BODY); the viewer never lists it   # pak row flags (level.c GALLERY_ROW_*); ROW_BUMP: the model has a bump map (66's H2 Chief), else HELP says none exists on the Xbox; ROW_DETAIL: its DCMD tier table holds a MEDIUM and a HIGH geometry (MORE > DETAIL)
CC_COPY_DATA_INDEX = cbm.CC_COPY_DATA_INDEX
TEX = struct.Struct("<IIIHHHBBBBH8x")   # pak_texture, 32 B (level.c)
# catalog entries built from a package already in assets_build (the Halo 2 Cortana is not on the ISO): label -> (map, model tag path)
PACKAGES = {"CORTANA": ("a10", "characters\\cortana\\cortana"), "MASTER CHIEF": ("a10", "characters\\cyborg\\cyborg")}   # MASTER CHIEF (2026-10-30, "the gallery uses the real cutscene Chief"): the map's built blob (the hand cut tiers), its baked colour map, the 512 twin and the mask entry
ISO_BUDGET_MB = 40               # the 58 catalog entries (the ISO ones) may take this much of each disc (lead's ruling 2026-10-22) ...
TOTAL_CAP_MB = 42                # ... and the whole pak, with the Halo 2 Chief group (about 1.5 MB, 66's) added on top, stays within this
# who keeps the 16 bit maps when the pak is over budget: the tabs lose them in this order (props first); HEROES never
DOWNGRADE_ORDER = {"PROPS": 0, "VEHICLES": 1, "WEAPONS": 2, "ENEMY": 3, "HUMANS": 4}
READY = {"MASTER CHIEF", "CORTANA"}   # G1a
READY_TABS = {"HEROES", "HUMANS", "ENEMY", "VEHICLES", "WEAPONS", "PROPS"}   # G1b the characters, G1c the vehicles, G1d weapons, props and the ring: the whole catalog
DEFERRED = set()
_MAP = [None, None]


def get_map(name):
    """The tag cache of a map (about 175 MB decompressed): only the last one stays in memory, so the entries are built map by map."""
    if _MAP[0] != name:
        _MAP[:] = [None, None]
        import gc
        gc.collect()
        _MAP[1] = ht.load_map(name)
        _MAP[0] = name
    return _MAP[1]


def catalog():
    src = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
    rows = re.findall(r'\{ GALLERY_TAB_(\w+), (\d), "([^"]+)", "([^"]+)", (NULL|"[^"]+"), 0x([0-9a-f]+)u, 0x([0-9a-f]+)u \}', src)
    return [dict(index=i, tab=t, sub=int(s), label=lab, tag=tag.replace("\\\\", "\\"), alt=None if alt == "NULL" else alt.strip('"').replace("\\\\", "\\"),
                 maps=int(mk, 16)) for i, (t, s, lab, tag, alt, mk, am) in enumerate(rows)]


def bytes_16(w, h):
    total = 0
    while True:
        total += w * h * 2
        if w == 1 and h == 1:
            break
        w, h = max(1, w // 2), max(1, h // 2)
    return total


class Ids:
    """The entry's own id space: source tag index -> LOCAL_BASE + n."""
    def __init__(self, first, limit=None):
        self.next, self.map, self.limit = first, {}, limit

    def __call__(self, src):
        if src in (0xFFFFFFFF, 0):
            return src
        if src not in self.map:
            if self.limit is not None and self.next >= self.limit:
                raise SystemExit(f"gallery row has more tag ids than its span ({ROW_ID_SPAN:#x})")
            self.map[src] = self.next
            self.next += 1
        return self.map[src]


def layers(blob):
    """(offset, count) of a DCMD v3 blob's extra layer table (texanim.py extend_layers), (0, 0) without one."""
    if len(blob) < 112 or struct.unpack_from("<H", blob, 18)[0] < 3:
        return 0, 0
    return struct.unpack_from("<II", blob, 104)


def sections(blob):
    """(shader off, count, detail off, count, env off, count) of a DCMD blob."""
    h = struct.unpack_from("<8H", blob, 4)
    off = struct.unpack_from("<9I", blob, 36)
    detail_off, detail_count = struct.unpack_from("<II", blob, 72)
    env_off, env_count = struct.unpack_from("<II", blob, 80) if len(blob) >= 96 else (0, 0)
    return off[4], h[4], detail_off, detail_count, env_off, env_count


def bitmap_ids(blob):
    """Every bitmap tag id the blob names (shader base maps, detail maps, env sphere maps and masks)."""
    sh, n, do, dn, eo, en = sections(blob)
    ids = set()
    for i in range(n):
        base = struct.unpack_from("<I", blob, sh + i * 16 + 8)[0]
        if base != 0xFFFFFFFF:
            ids.add(base)
    for i in range(dn):
        tag = struct.unpack_from("<I", blob, do + i * 20)[0]
        if tag != 0xFFFFFFFF:
            ids.add(tag)
    lo, ln = layers(blob)
    for i in range(ln):   # the extra layers' bitmaps (the viewer's CE layers)
        tag = struct.unpack_from("<I", blob, lo + i * ta.LAYER_SIZE)[0]
        if tag != ta.NO_LAYER_TAG:   # #145: a gain-only row (the holo control) names no bitmap
            ids.add(tag)
    for i in range(en):
        tag = struct.unpack_from("<I", blob, eo + i * er.ENV_ENTRY.size)[0]
        if tag != 0xFFFFFFFF:
            ids.add(tag)
        ext = struct.unpack_from("<I", blob, eo + i * er.ENV_ENTRY.size + 52)[0]
        if ext >> 8 and (ext & 255) in MASK_LEVELS:
            ids.add(ext >> 8)
    return ids


def renumber(blob, ids):
    """The blob with every tag id (shader tags and bitmaps) in the entry's own id space."""
    out = bytearray(blob)
    sh, n, do, dn, eo, en = sections(blob)
    for i in range(n):
        o = sh + i * 16
        for rel in (0, 8):
            v = struct.unpack_from("<I", out, o + rel)[0]
            struct.pack_into("<I", out, o + rel, ids(v))
    for i in range(dn):
        o = do + i * 20
        struct.pack_into("<I", out, o, ids(struct.unpack_from("<I", out, o)[0]))
    for i in range(en):
        o = eo + i * er.ENV_ENTRY.size
        struct.pack_into("<I", out, o, ids(struct.unpack_from("<I", out, o)[0]))
        ext = struct.unpack_from("<I", out, o + 52)[0]
        if ext >> 8 and (ext & 255) in MASK_LEVELS:
            struct.pack_into("<I", out, o + 52, (ext & 255) | (ids(ext >> 8) << 8))
    lo, ln = layers(blob)
    for i in range(ln):
        o = lo + i * ta.LAYER_SIZE
        struct.pack_into("<I", out, o, ids(struct.unpack_from("<I", out, o)[0]))
    return bytes(out)


# ---------------------------------------------------------------- ISO entries
def setup_bitmaps(m, name):
    cbm.MAP_ID, cbm.USE_IMPORT = name, False
    cbm.LIMIT["default"] = 1024
    cbm.HIRES_TEXTURE_LIMIT = 1024
    cbm.TINT.clear(); cbm.TINT.update(cbm.tint_table(m))
    cbm.ENV_VQ = False   # the viewer keeps its raw sphere maps and every cube map (convert_bitmaps.py ENV_VQ)
    cbm.ENV_CUBES.clear(); cbm.ENV_CUBES.update(er.env_cube_tags(m))
    cbm.ALPHA_FROM_BUMP.clear(); cbm.ALPHA_FROM_BUMP.update(cbm.bump_alpha_table(m))
    cbm.VEHICLE.clear()
    cbm.GALLERY_RAW.clear()


def encode_maps(m, tag_ids, raw_budget_kb, means=None):
    """-> {source tag id: (row fields..., blob)} for bitmap 0 of each tag, the base maps raw 16 bit while the total stays within the budget.
    means: if given, {source tag id: mean (r, g, b) 0..1 of bitmap 0's picture} (primary_colour)."""
    first = {}
    for t in sorted(tag_ids):
        info, ents = cbm.convert_tag(m, m.tags[t])
        if means is not None and ents and ents[0] is not None and len(ents[0]) > 9 and ents[0][9] is not None:
            from PIL import ImageStat
            means[t] = tuple(c / 255.0 for c in ImageStat.Stat(ents[0][9].convert("RGB")).mean[:3])
        if ents and ents[0] is not None:
            first[t] = ents[0][:9] + (None,)   # the decoded picture is not kept: 58 entries of them would fill the memory
    total = sum(len(e[8]) for e in first.values())
    raw_tags = set()
    # upgrade the largest picture first (the base maps): a raw map replaces its VQ bytes in the running total
    for t, e in sorted(first.items(), key=lambda kv: -(kv[1][3] * (kv[1][4] or kv[1][3]))):
        side, height, flags = e[3], e[4], e[6]
        if not (flags & cbm.F_VQ):
            continue
        raw = bytes_16(side, height or side) if flags & cbm.F_MIPS else side * (height or side) * 2
        if (total - len(e[8]) + raw) / 1024.0 <= raw_budget_kb:
            raw_tags.add(t)
            total += raw - len(e[8])
    upgrades = {}
    if raw_tags:
        cbm.GALLERY_RAW.clear(); cbm.GALLERY_RAW.update(raw_tags)
        for t in raw_tags:
            info, ents = cbm.convert_tag(m, m.tags[t])
            upgrades[t] = ents[0][:9] + (None,)
        cbm.GALLERY_RAW.clear()
    return first, upgrades


def cc_means(m, tag, variants, means):
    """means with each change-colour base map replaced by the mean of its copy tinted by the model's DEFAULT change colour (the first actor variant's,
    cc_variants) through its multipurpose mask (convert_bitmaps' cc copy, as cc_copies bakes it): an Elite is judged by its blue armour, not its grey base
    map. Any model with a change-colour soso counts (not only CC_BITMAP_MODELS); no variants (no actor uses the model): means unchanged."""
    if not variants:
        return means
    from PIL import ImageStat
    out = dict(means)
    cols = variants[0][1]
    for sh in tag.node["shaders"]:
        src = cm.cc_vertex_source(sh["shader"], tag.path, (tag.path,))
        if src is None or cols[src] == (255, 255, 255):
            continue
        n = sh["shader"].tag.node
        base, mask = n["base map"].tag, n["multipurpose map"].tag
        if base is None or base.index not in means:
            continue
        _, ents = cbm.convert_tag(m, base, ([c / 255.0 for c in cols[src]], mask))
        if ents and ents[0] is not None and len(ents[0]) > 9 and ents[0][9] is not None:
            out[base.index] = tuple(c / 255.0 for c in ImageStat.Stat(ents[0][9].convert("RGB")).mean[:3])
    return out


def primary_colour(blob, means):
    """The entry's primary colour for its default backdrop (2026-10-27; level.c gallery_contrast_back): the mean colour of each part's base map
    weighted by the part's index count (its share of the surface, roughly), the opaque parts (shader kind 0) only when there are any; (r, g, b) 0..255,
    None when no part has a base map with a picture. Deterministic: the converter's blob and the bitmaps' own pixels."""
    sh, n, _, _, _, _ = sections(blob)
    h = struct.unpack_from("<8H", blob, 4)
    parts_off = struct.unpack_from("<9I", blob, 36)[6]
    sums = {True: [0.0, 0.0, 0.0, 0.0], False: [0.0, 0.0, 0.0, 0.0]}
    for k in range(h[6]):
        shader, _, _, _, _, ni = struct.unpack_from("<hHIIII", blob, parts_off + k * 40)
        if shader < 0 or shader >= n:
            continue
        kind, base = struct.unpack_from("<H", blob, sh + shader * 16 + 6)[0], struct.unpack_from("<I", blob, sh + shader * 16 + 8)[0]
        rgb = means.get(base)
        if rgb is None or not ni:
            continue
        acc = sums[kind == 0]
        for c in range(3):
            acc[c] += rgb[c] * ni
        acc[3] += ni
    acc = sums[True] if sums[True][3] else sums[False]
    if not acc[3]:
        return None
    return tuple(int(round(255.0 * acc[c] / acc[3])) for c in range(3))


def build_iso_entry(entry, assets, raw_budget_kb, variants=None):
    mapname = next(MAPS[i] for i in range(len(MAPS)) if entry["maps"] >> i & 1)
    m = get_map(mapname)
    cands = [t for t in m.tags if t.path == entry["tag"] and t.cls in ("mode", "mod2")]
    if not cands:
        raise ValueError(f"{entry['label']}: {entry['tag']} not in {mapname}")
    tag = cands[0]
    cm.GALLERY = True
    try:
        blob, stats, _ = cm.convert(m, tag)
    finally:
        cm.GALLERY = False
    setup_bitmaps(m, mapname)
    src_ids = bitmap_ids(blob)
    means = {}
    maps, upgrades = encode_maps(m, src_ids, raw_budget_kb, means)
    variants = [(n, [tuple(c) for c in cols]) for n, cols in variants] if variants else cc_variants(m, tag, single=True)   # every map's actors (collect_variants), else this map's
    primary = primary_colour(blob, cc_means(m, tag, variants, means))   # the change-colour armour judged by its default colour (2026-10-27)
    stats = dict(stats, variants=variants, copies=cc_copies(m, tag, variants), primary=primary)
    if entry["tag"] == CYBORG:
        stats["anims"] = chief_anims(assets)
    elif entry["tag"] in OWN_GRAPH:
        stats["anims"] = own_anims(assets, tag, *OWN_GRAPH[entry["tag"]])
    return mapname, tag.index, blob, stats, maps, upgrades


def anim_pak_path(assets, mapname):
    """A FIREFIGHT host's anims_ff.pak (the whole AI graphs; its anims.pak is trimmed to what the campaign plays, convert_anims.py actor_keep) when built, else anims.pak."""
    whole = Path(assets) / mapname / "anims_ff.pak"
    return whole if whole.is_file() else Path(assets) / mapname / "anims.pak"


def map_anim_table(assets, mapname):
    d = anim_pak_path(Path(assets), mapname).read_bytes()
    return {k: d[o:o + s] for k, o, s in (struct.unpack_from("<III", d, 8 + i * 12) for i in range(struct.unpack_from("<I", d, 4)[0]))}


def chief_anims(assets):
    """[("rig", DCAR), ("graph", DCN2)]: the Halo CE Chief's model row and gameplay graph of CHIEF_ANIM_MAP (the same cyborg node table on every map)."""
    info = json.loads((Path(assets) / CHIEF_ANIM_MAP / "anims.json").read_text(encoding="utf-8"))[CYBORG]
    table = map_anim_table(assets, CHIEF_ANIM_MAP)
    rig = table[info["model_tag"]]
    graph = table[GRAPH_KEY | struct.unpack_from("<I", rig, 4)[0]]
    return [("rig", rig), ("graph", graph)]


def own_anims(assets, model, mapname, antr_path, clips):
    """[("rig", DCAR), ("graph", DCN2)] of the model's own animation graph, only the named clips baked (the cutscene graph of a10 is baked for the scene's clips alone).
    The rig maps the model's nodes onto the graph's by name; every one must be found, a missing node is an error here, not a pose left at the bind."""
    import convert_anims as ca
    antr = next(t for t in get_map(mapname).tags if t.cls == "antr" and t.path == antr_path)
    raw = ca.read_pak(Path(assets) / mapname)[antr.index][1]
    nodes, loaded = ca.al.load_antr(raw, decode_compressed=True)   # a cutscene clip is stored compressed
    keep = {i for i, a in enumerate(loaded) if a.name in clips and a.data is not None}
    if len(keep) != len(clips):
        raise ValueError(f"{antr_path}: clips {sorted(set(clips) - {loaded[i].name for i in keep})} have no data in the graph")
    graph, _count, names = ca.bake_values(nodes, loaded, ca.slots_of(raw), keep=keep)
    rig, missing = ca.bake_map(antr.index, names, model.node["nodes"])
    if missing:
        raise ValueError(f"{antr_path}: {missing} nodes of {model.path} have no graph node")
    return [("rig", rig), ("graph", graph)]


# ---------------------------------------------------------------- colour variants (47's change colours)
RANKS = ("minor", "major", "ultra", "zealot", "general", "commander", "leader", "special", "stealth", "honor", "captain", "sergeant", "lieutenant", "wounded", "specops", "suicidal")


def variant_name(actv_path, model_path):
    """The picker name of a variant: the model's name and the rank word its actv name carries ("elite minor plasma rifle" -> ELITE MINOR), else the actv name."""
    leaf = actv_path.rsplit("\\", 1)[-1].replace("_", " ")
    ranks = [w for w in leaf.split() if w in RANKS]
    base = model_path.rsplit("\\", 1)[-1].replace("_", " ")
    return ((base + " " + " ".join(ranks[:1])) if ranks else leaf).strip().upper()[:23]


def cc_variants(m, tag, single=False):
    """[(name, [(r, g, b) x 4])]: the change colours of every actor variant (actv) of the map whose unit uses this model, as the game picks them
    (export_weapons.Palette: the actv's own colour, else the unit's heaviest permutation; the HSV midpoint of its bounds). Same colours once; none when
    the model has fewer than two."""
    import export_weapons as ew
    pal = ew.Palette()
    seen, out = set(), []
    for t in m.tags:
        if t.cls != "actv":
            continue
        a = t.node
        unit = a["unit"].tag.node if a["unit"] and a["unit"].tag else None
        if unit is None or not unit["model"] or not unit["model"].tag or unit["model"].tag.path != tag.path:
            continue
        _, pick = pal.pick(a, unit)
        cols = []
        for c in range(ew.CHANGE_COLORS):
            first, count = pick[2 * c], pick[2 * c + 1]
            if first == 0xFF or not count:
                cols.append((255, 255, 255))
                continue
            rows = [struct.unpack(ew.PALETTE, pal.records[r]) for r in range(first, first + count)]
            weight, *b = max(rows, key=lambda r: r[0])
            cols.append(tuple(int(round(v * 255)) for v in cbm.hsv_midpoint(b[:3], b[3:])))
        if all(c == (255, 255, 255) for c in cols) or tuple(cols) in seen:
            continue
        seen.add(tuple(cols))
        out.append((variant_name(t.path, tag.path), cols))
        if len(out) == MAX_VARIANTS:
            break
    return out if len(out) > (0 if single else 1) else []


def collect_variants(entries):
    """{label: [(name, [rgb x 4])]}: the colour variants of every entry over ALL the maps its mask names (the ranks of a model are spread over the maps: the
    grunt's special ops on c40, the marines' olive on c10, the armoured marine's on a30), the same colours once, the first map's names first, at most
    MAX_VARIANTS. One map in memory at a time. A model with one colour set gets it as its only variant: the game draws it tinted, the viewer too (no
    COLOUR row for one)."""
    out = {}
    for mi, mp in enumerate(MAPS):
        todo = [e for e in entries if e["label"] not in PACKAGES and e["maps"] >> mi & 1 and e["tab"] in ("HEROES", "HUMANS", "ENEMY")]
        if not todo:
            continue
        m = get_map(mp)
        for e in todo:
            cands = [t for t in m.tags if t.path == e["tag"] and t.cls in ("mode", "mod2")]
            if not cands:
                continue
            have = out.setdefault(e["label"], [])
            for name, cols in cc_variants(m, cands[0], single=True):
                if len(have) < MAX_VARIANTS and all(max(abs(a - b) for x, y in zip(cols, c) for a, b in zip(x, y)) > 8 for _, c in have):   # the same colours (a rank repeated on another map differs by a few levels) once
                    have.append((name, cols))
    return {k: v for k, v in out.items() if v}


def cc_copies(m, tag, variants):
    """{(source base map tag, variant): the tinted copy of the base map (step 2: the elites and the grunt tint their armour by a baked copy)}."""
    out = {}
    if not variants or tag.path not in cm.CC_BITMAP_MODELS:
        return out
    for sh in tag.node["shaders"]:
        src = cm.cc_vertex_source(sh["shader"], tag.path, cm.CC_BITMAP_MODELS)
        if src is None:
            continue
        n = sh["shader"].tag.node
        base, mask = n["base map"].tag, n["multipurpose map"].tag
        for v, (_, cols) in enumerate(variants):
            if (base.index, v) in out or cols[src] == (255, 255, 255) or v >= 0x30:
                continue
            _, ents = cbm.convert_tag(m, base, ([c / 255.0 for c in cols[src]], mask))
            if ents and ents[0] is not None:
                out[(base.index, v)] = ents[0][:9] + (None,)
    return out


# ---------------------------------------------------------------- package entries
def read_pak_rows(path):
    d = path.read_bytes()
    n = struct.unpack_from("<I", d, 4)[0]
    rows = [TEX.unpack_from(d, 8 + i * 32) for i in range(n)]
    return d, rows


def package_mask_rows(blob, rows, bd, maps):
    """[(mask tag, MASK_DATA_INDEX, map entry)]: the grey mask entry (data index 0xF0) of every bitmap an env record names as its mask, under the mask's own id (level.c finds it with find_entry(tag, ENV_MASK_DATA_INDEX))."""
    sh, n, do, dn, eo, en = sections(blob)
    out = []
    for i in range(en):
        ext = struct.unpack_from("<I", blob, eo + i * er.ENV_ENTRY.size + 52)[0]
        tag = ext >> 8
        if not tag or (ext & 255) not in MASK_LEVELS or tag not in maps or any(o[0] == tag for o in out):
            continue
        cands = [r for r in rows if r[0] == tag and r[9] == MASK_DATA_INDEX]   # (tag, off, size, w, h, side, fmt, flags, mips, di, height)
        if cands:
            r = cands[0]
            out.append((tag, MASK_DATA_INDEX, (tag, r[3], r[4], r[5], r[10], r[6], r[7], r[8], bd[r[1]:r[1] + r[2]], None)))
    return out


def build_package_entry(entry, assets):
    mapname, path = PACKAGES[entry["label"]]
    base = assets / mapname
    ti = (base / "tagindex.bin").read_bytes()
    md = (base / "models.pak").read_bytes()

    def tag_name(t):
        off = struct.unpack_from("<I", ti, 8 + t * 12 + 4)[0]
        return ti[off:ti.index(b"\0", off)].decode()
    model_tag = blob = None
    for k in range(struct.unpack_from("<I", md, 4)[0]):
        tg, off, size = struct.unpack_from("<III", md, 8 + k * 12)
        if tag_name(tg) == path:
            model_tag, blob = tg, md[off:off + size]
    if blob is None:
        raise ValueError(f"{path} not in {base / 'models.pak'}")
    bd, rows = read_pak_rows(base / "bitmaps.pak")
    maps = {}
    for t in bitmap_ids(blob):
        cands = [r for r in rows if r[0] == t and r[9] in (0, HERO512_DATA_INDEX)]   # (tag, off, size, w, h, side, fmt, flags, mips, di, height)
        if not cands:
            continue
        r = max(cands, key=lambda r: (r[5] * (r[10] or r[5]), r[8]))   # the largest picture of the tag, the longer chain on a tie
        maps[t] = (t, r[3], r[4], r[5], r[10], r[6], r[7], r[8], bd[r[1]:r[1] + r[2]], None)
    stats = {"name": path, "package": True}
    if path == CYBORG:   # the Chief: his gameplay graph as the ISO entry has it (a10's own rig points at the cutscene graph, which has no clip), the baked-scene flag, and the mask entries
        stats["anims"] = chief_anims(assets)
        stats["row_flags"] = ROW_ANIMS | ROW_BAKED
        stats["extra_rows"] = package_mask_rows(blob, rows, bd, maps)
    if path == h2ca.H1_MODEL:   # her viewer graph: her gameplay graph + her x20 clips + her Halo 2 clips (h2_cortana_anims.py, 2026-10-27)
        anims = h2ca.gallery_anims(assets, get_map)
        if anims:
            stats["anims"] = anims
            for r in h2ca.REPORT:
                print(f"    {r['name']:<22} {r.get('source', '')}: {r.get('frames', '')} f {r.get('status', '')} {r.get('bytes', r.get('added_bytes', ''))} B", flush=True)
    return mapname, model_tag, blob, stats, maps, {}


# ---------------------------------------------------------------- animations
def anim_rows(assets, mapname, model_tag, ids):
    """[(key, blob)] for the model: its rig row (the graph's tag renumbered) and the graph; [] when the map has none."""
    p = anim_pak_path(assets, mapname)
    if not p.is_file():
        return []
    d = p.read_bytes()
    table = {}
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        k, o, s = struct.unpack_from("<III", d, 8 + i * 12)
        table[k] = d[o:o + s]
    rig = table.get(model_tag)
    if not rig or rig[:4] != b"DCAR":
        return []
    antr = struct.unpack_from("<I", rig, 4)[0]
    graph = table.get(GRAPH_KEY | antr)
    if graph is None:
        return []
    local_antr = ids(antr | 0x10000000) & 0xFFFFFF   # a separate id from every bitmap and shader id of the entry
    new = bytearray(rig)
    struct.pack_into("<I", new, 4, local_antr)
    return [(ids.model, bytes(new)), (GRAPH_KEY | local_antr, graph)]


def item_anim_rows(stats, assets, mapname, model_tag, ids):
    """An item's own rig + graph (stats["anims"]: the H2 entry's, its graph's id given the entry's local id as anim_rows does), else the map's."""
    if "anims" not in stats:
        return anim_rows(assets, mapname, model_tag, ids)
    own = dict(stats["anims"])
    if not own:
        return []
    rig = bytearray(own["rig"])
    local_antr = ids(struct.unpack_from("<I", rig, 4)[0] | 0x10000000) & 0xFFFFFF
    struct.pack_into("<I", rig, 4, local_antr)
    montage = [(h2ca.MONTAGE_KEY | local_antr, own["montage"])] if "montage" in own else []   # Cortana's 'DCMT' (h2_cortana_anims.montage_blob)
    return [(ids.model, bytes(rig)), (GRAPH_KEY | local_antr, own["graph"])] + montage


def h2_items(entry, assets=None):
    """The H2 Chief's items: its catalog row first (the entry's index), then its hidden rows (catalog 0xFFFF), the OUTPOST bodies and the female marines' viewer rows.
    The viewer's Halo 2 Chief is his play body (the ALT row's mesh on the Halo 1 skeleton) on the Chief's gameplay graph; his own 33 node row with the poses
    stays on the disc, hidden."""
    import h2_chief
    assets = Path(assets) if assets else ROOT / "assets_build"
    items = h2_chief.build_items()
    first = items[0]
    import outpost_bodies   # the bot bodies ride with the Halo 2 group (the female marine is from her Halo 2 disc; each row keeps its maps)
    bodies = outpost_bodies.build_items()
    anims_json = assets / "a10" / "anims.json"   # no built a10 (the host test's empty assets dir): no cyborg proxy, as before
    cyborg_proxy = item_shadow_proxy({}, assets, "a10", json.loads(anims_json.read_text(encoding="utf-8"))[CYBORG]["model_tag"]) if anims_json.is_file() else None
    alt = next((it for it in items if it[4].get("row_flags", 0) & ROW_ALT), None)
    if alt is not None:   # the PLAY row is capped (no detail, no 512 twin: 2026-10-25); the viewer's row keeps both
        try:
            alt = h2_chief.alt_item(h2_chief.open_maps(), h2_chief.load_poses(), cyborg=h2_chief.cyborg_blob(assets), viewer=True)
        except (OSError, h2_chief.H2ChiefError):
            pass
    if alt is None:   # no built a10 models.pak: his own row as before
        out = [(dict(first[0], index=entry["index"], label=entry["label"]),) + tuple(first[1:])]
    else:
        posed = (dict(first[0], index=0xFFFF, hidden=True),) + tuple(first[1:4]) + (dict(first[4], row_flags=first[4]["row_flags"] | ROW_HIDDEN),) + tuple(first[5:])
        # his OWN look on the play body's mesh (the same Halo 2 UV atlas): his diffuse and its bump texels (the gallery's one raw map is his bump),
        # not the ALT row's Mark VI armour map, its 512 twin or the player's swatch copies (FIREFIGHT's). The SMG's bump stays on the posed row: no SMG here.
        view_maps = {k: v for k, v in alt[5].items() if k not in alt[4].get("hero512_of", {})}
        for k in (h2_chief.ID_DIFFUSE, h2_chief.ID_BUMP):
            if k in first[5]:
                view_maps[k] = first[5][k]
        bump = {h2_chief.ID_BUMP: h2_chief.ID_DIFFUSE} if h2_chief.ID_BUMP in view_maps else {}
        view_stats = {k: v for k, v in alt[4].items() if k not in ("hero512_of", "copies")}
        view_stats.update(row_flags=ROW_ANIMS | (ROW_BUMP if bump else 0), anims=chief_anims(assets), name=entry["tag"], bump_of=bump)
        if cyborg_proxy:
            view_stats["shadow_proxy"] = cyborg_proxy
        out = [(dict(alt[0], index=entry["index"], label=entry["label"], tag=entry["tag"], hidden=False), alt[1], alt[2] + 1, alt[3], view_stats, view_maps, {}), posed]
    cat = {e["tag"]: e for e in catalog()}
    views = []
    for tag, body in BODY_VIEWS.items():
        it = next((b for b in bodies if b[4].get("body") == body), None)
        if it is None or tag not in cat:
            continue
        st = {k: v for k, v in it[4].items() if k != "copies"}   # the viewer shows the body's own colour: the Spartans' tinted copies (FIREFIGHT's armour colours) stay on the hidden body rows
        st.update(row_flags=ROW_ANIMS, anims=chief_anims(assets), name=tag)   # the Chief's rig: his gameplay graph (Cortana's is her own, much smaller, scale: it squashes this body to half height)
        if cyborg_proxy:
            st["shadow_proxy"] = cyborg_proxy
        views.append((dict(it[0], index=cat[tag]["index"], tab=cat[tag]["tab"], label=cat[tag]["label"], tag=tag, hidden=False), it[1], it[2], it[3], st, it[5], {}))
    import h2_arms
    arms = [h2_arms.gallery_item()]
    return out + items[1:] + bodies + views + arms


def item_shadow_proxy(stats, assets, mapname, model_tag):
    """An item's own proxy (H2), else its map's approved shell on the same skeleton."""
    if "shadow_proxy" in stats:
        return stats["shadow_proxy"]
    path = assets / mapname / sproxy.PAK_NAME
    return dict(sproxy.read_pak(path.read_bytes())).get(model_tag) if path.is_file() else None


# ---------------------------------------------------------------- the budget
def estimate(items, chosen, assets):
    """Bytes of the pak the items would make with the chosen maps: models, maps, rigs, each distinct graph once."""
    import hashlib
    total, graphs = 0, set()
    for (entry, mapname, model_tag, blob, stats, _maps, _up), maps in zip(items, chosen):
        total += len(blob) + sum(len(e[8]) + 32 for e in maps.values()) + 256 + sum(len(e[8]) + 32 for e in stats.get("copies", {}).values())
        total += sum(len(e[8]) + 32 for _, _, e in stats.get("extra_rows", ()))
        dummy = Ids(LOCAL_BASE)
        dummy.model = dummy(model_tag | 0x08000000) & 0xFFFFFF
        for key, ablob in item_anim_rows(stats, assets, mapname, model_tag, dummy):
            if key & GRAPH_KEY:
                digest = hashlib.sha1(ablob).hexdigest()
                if digest not in graphs:
                    graphs.add(digest)
                    total += len(ablob)
            else:
                total += len(ablob) + 32
    return total


def spend_budget(items, budget_mb, assets):
    """items carry the VQ (or authored) pictures and, per map, the uncompressed 16 bit upgrade the per entry rule allows. Every upgrade starts on; over the pak
    budget they are taken back, props first, the biggest saving first, HEROES never, until the pak fits. -> the items with their final maps."""
    limit = budget_mb * 1048576
    chosen = []
    for it in items:
        maps = dict(it[5])
        maps.update(it[6])
        chosen.append(maps)
    total = estimate(items, chosen, assets)
    start, undone = total, 0
    if total > limit:
        cands = []
        for ri, it in enumerate(items):
            rank = DOWNGRADE_ORDER.get(it[0]["tab"])
            if rank is None:
                continue
            for t in it[6]:
                cands.append((rank, -(len(it[6][t][8]) - len(it[5][t][8])), ri, t))
        cands.sort()
        for rank, neg, ri, t in cands:
            if total <= limit:
                break
            saving = len(chosen[ri][t][8]) - len(items[ri][5][t][8])
            chosen[ri][t] = items[ri][5][t]
            total -= saving
            undone += 1
    print(f"  pak {start / 1048576:.1f} MB with every 16 bit upgrade; budget {budget_mb:g} MB: {undone} maps taken back to VQ -> {total / 1048576:.1f} MB"
          + ("" if total <= limit else "  OVER BUDGET: the heroes alone"))
    return [(it[0], it[1], it[2], it[3], it[4], chosen[i], it[6]) for i, it in enumerate(items)]


# ---------------------------------------------------------------- the pak
def pad32(b):
    while len(b) % 32:
        b.append(0)


def package_gallery_rows(assets, mapname, path, maps):
    """[(source tag, data index, map entry)]: the package's viewer-only textures (actor.json "gallery"; h2_cortana.py "face_original", the FACE
    toggle's map without the face feather), encoded as the 512 twin is (convert_bitmaps.encode_hero512) under the base map of their material."""
    import io
    import custom_models as cmod
    from PIL import Image
    package = ROOT / "import" / "prefer" / (path.replace("\\", "/") + ".dcactor")
    if not package.is_file():
        return []
    pkg = cmod.read_package(package)
    names = cmod.read_tagindex((Path(assets) / mapname / "tagindex.bin").read_bytes())
    out = []
    for key, index in (("face_original", FACE_ORIGINAL_DATA_INDEX),):
        spec = (pkg["meta"].get("gallery") or {}).get(key)
        if not spec:
            continue
        base = next((t for t in maps if t < len(names) and names[t][1] == "\\".join(("preferred", path, cmod.clean(spec["material"])))), None)
        if base is None:
            raise ValueError(f"{package.name}: gallery {key} names material {spec['material']!r}, which has no base map in the built model")
        e = cbm.encode_hero512(Image.open(io.BytesIO(pkg["files"][spec["texture"]])).convert("RGBA"))
        if e is None:   # under 16 px: no map
            continue
        out.append((base, index, (base, e["ow"], e["oh"], e["side"], e.get("height", 0), e["fmt"], e["flags"], e["mips"], e["blob"], None)))
    return out


def build_item(entry, assets, raw_budget, variants=None):
    if entry["label"] in PACKAGES:
        item = build_package_entry(entry, assets)
        item[3]["extra_rows"] = list(item[3].get("extra_rows", ())) + package_gallery_rows(assets, item[0], PACKAGES[entry["label"]][1], item[4])   # the Chief's mask rows, then FACE_ORIGINAL_DATA_INDEX
        return (entry,) + item
    return (entry,) + build_iso_entry(entry, assets, raw_budget, (variants or {}).get(entry["label"]))


def main(argv):
    import pickle
    if "--worker" in argv:   # one map's entries in a process of their own: the tag cache of a map is not given back (about 230 MB of 10 maps' worth otherwise)
        spool = Path(argv[argv.index("--spool") + 1])
        labels = argv[argv.index("--labels") + 1].split(";")
        assets = Path(argv[argv.index("--assets") + 1])
        raw_budget = float(argv[argv.index("--raw-budget") + 1])
        variants = json.loads(Path(argv[argv.index("--variants") + 1]).read_text()) if "--variants" in argv else {}
        for entry in catalog():
            if entry["label"] in labels:
                item = build_item(entry, assets, raw_budget, variants)
                (spool / f"{entry['index']}.pkl").write_bytes(pickle.dumps(item))
        return
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
    out = Path(argv[argv.index("--out") + 1]) if "--out" in argv else ROOT / "assets_build" / "gallery"
    assets = Path(argv[argv.index("--assets") + 1]) if "--assets" in argv else ROOT / "assets_build"
    raw_budget = float(argv[argv.index("--raw-budget") + 1]) if "--raw-budget" in argv else RAW_BUDGET_DEFAULT
    cat = catalog()
    if "--list" in argv:
        for e in cat:
            print(e["index"], e["tab"], e["label"], e["tag"])
        return
    # the input record (tools/verify_build_inputs.py GALLERY_RECORD): a whole-catalog build keeps the hashes of what it was made from, taken
    # BEFORE anything is read, so build-game.ps1 rebuilds the pak only when an input changed and make disc refuses a stale one
    tools = str(HERE.parent)
    if tools not in sys.path:
        sys.path.append(tools)   # appended: tools/ never shadows a tools/assets module
    import verify_build_inputs as vbi
    inputs = vbi.gallery_input_hashes(ROOT, assets) if not only else None
    if not only and "--all" not in argv:   # until the later steps land (G1c vehicles, G1d weapons / props / the ring), only the finished entries are built
        picked = [e for e in cat if (e["label"] in READY or e["tab"] in READY_TABS) and e["label"] not in DEFERRED]
    else:
        picked = [e for e in cat if not only or any(o.lower() == e["label"].lower() for o in only)]
    h2_picked = [e for e in picked if e["tag"] in H2_SOURCES]
    picked = [e for e in picked if e["tag"] not in H2_SOURCES and e["tag"] not in BODY_VIEWS]   # the female marines' rows ride with the Halo 2 group (h2_items)
    picked.sort(key=lambda e: 0 if e["label"] in PACKAGES else next((i for i in range(len(MAPS)) if e["maps"] >> i & 1), 0))   # map by map: one tag cache in memory
    body, rows, report = bytearray(), [], []
    proxy_rows = []   # catalog indices: entry-local model ids repeat between gallery rows
    graph_pool = {}   # sha1 of a graph blob -> its offset in body: entries that share a graph (the marines, the elites) store it once
    import hashlib
    import subprocess
    import tempfile
    groups = {}
    for entry in picked:
        key = "a10" if entry["label"] in PACKAGES else next(MAPS[i] for i in range(len(MAPS)) if entry["maps"] >> i & 1)
        groups.setdefault(key, []).append(entry["label"])
    items = []
    with tempfile.TemporaryDirectory() as spool:
        print("  colour variants over all maps", flush=True)
        variants = {} if "--variants-first-map" in argv else collect_variants(picked)   # the flag: the test builds fast, one map per entry
        (Path(spool) / "variants.json").write_text(json.dumps(variants))
        from concurrent.futures import ThreadPoolExecutor

        def run_group(mapname, labels):   # one worker process per map group; the groups are independent (each writes its own entries' pickles), so they run side by side
            print(f"  {mapname}: {len(labels)} entries", flush=True)
            subprocess.run([sys.executable, "-W", "ignore", str(Path(__file__).resolve()), "--worker", "--spool", spool, "--labels", ";".join(labels),
                            "--assets", str(assets), "--raw-budget", str(raw_budget), "--variants", str(Path(spool) / "variants.json")], check=True)

        import bake_limits
        jobs = bake_limits.plan(max(1, min(len(groups), int(os.environ.get("GALLERY_JOBS", "6")))))[0]   # worker processes together stay inside the bake budget
        bake_limits.apply(width=jobs)   # the workers inherit the share and BelowNormal
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            for job in [pool.submit(run_group, mapname, labels) for mapname, labels in groups.items()]:
                job.result()
        for entry in picked:
            items.append(pickle.loads((Path(spool) / f"{entry['index']}.pkl").read_bytes()))
    h2_built = []
    for entry in h2_picked:
        print(f"  h2: {entry['label']}", flush=True)
        h2_built.extend(h2_items(entry, assets))
    items.extend(h2_built)
    pak_budget = float(argv[argv.index("--pak-budget") + 1]) if "--pak-budget" in argv else ISO_BUDGET_MB
    n_iso = len(items) - len(h2_built)
    items = spend_budget(items[:n_iso], pak_budget, assets) + [(e, mp, mt, b, st, dict(m), up) for e, mp, mt, b, st, m, up in items[n_iso:]]   # the H2 group keeps its maps
    used = estimate(items[:n_iso], [it[5] for it in items[:n_iso]], assets) / 1048576
    h2_used = estimate(items[n_iso:], [it[5] for it in items[n_iso:]], assets) / 1048576
    print(f"  budget: catalog {used:.2f} of {pak_budget:g} MB, Halo 2 group {h2_used:.2f} MB, total {used + h2_used:.2f} of {TOTAL_CAP_MB:g} MB cap")
    if used + h2_used > TOTAL_CAP_MB:
        raise SystemExit(f"gallery.pak would be {used + h2_used:.2f} MB, over the {TOTAL_CAP_MB} MB cap")
    for row_no, (entry, mapname, model_tag, blob, stats, maps, _upgrades) in enumerate(items):
        proxy = None if entry.get("hidden") else item_shadow_proxy(stats, assets, mapname, model_tag)
        if proxy:
            proxy_rows.append((entry["index"], proxy))
        base = stats.get("id_base", row_id_base(row_no))   # every row its own id space (row_id_base): a holder and its held weapon never share ids (B1a)
        ids = Ids(base, base + ROW_ID_SPAN)
        ids.model = ids(model_tag | 0x08000000) & 0xFFFFFF
        local_blob = renumber(blob, ids)
        # the pak_texture rows: the maps under their local ids
        tex_rows, tex_blobs, details = [], bytearray(), []
        for src, e in sorted(maps.items()):
            if src in stats.get("bump_of", {}) or src in stats.get("hero512_of", {}):
                continue   # a bump map or a 512 twin: below, under its base map's id
            _, ow, oh, side, height, fmt, flags, mips, data = e[:9]
            details.append(dict(tag=src, w=ow, h=oh, side=side, height=height, fmt=fmt, vq=bool(flags & cbm.F_VQ), mips=mips, bytes=len(data)))
            tex_rows.append((ids(src), ow, oh, side, height, fmt, flags, mips, len(tex_blobs), len(data), 0))
            tex_blobs += data
            pad32(tex_blobs)
        for src, base in sorted(stats.get("bump_of", {}).items()):   # a ROW_BUMP entry: the bump texels under their base map's id at BUMP_DATA_INDEX
            _, ow, oh, side, height, fmt, flags, mips, data = maps[src][:9]
            details.append(dict(tag=src, bump_of=base, w=ow, h=oh, side=side, height=height, fmt=fmt, vq=False, mips=mips, bytes=len(data)))
            tex_rows.append((ids(base), ow, oh, side, height, fmt, flags, mips, len(tex_blobs), len(data), BUMP_DATA_INDEX))
            tex_blobs += data
            pad32(tex_blobs)
        for src, base in sorted(stats.get("hero512_of", {}).items()):   # a map's 512 twin under its base map's id at HERO512_DATA_INDEX (level.c hero512_pick)
            _, ow, oh, side, height, fmt, flags, mips, data = maps[src][:9]
            details.append(dict(tag=src, hero512_of=base, w=ow, h=oh, side=side, height=height, fmt=fmt, vq=bool(flags & cbm.F_VQ), mips=mips, bytes=len(data)))
            tex_rows.append((ids(base), ow, oh, side, height, fmt, flags, mips, len(tex_blobs), len(data), HERO512_DATA_INDEX))
            tex_blobs += data
            pad32(tex_blobs)
        for (src, v), e in sorted(stats.get("copies", {}).items()):   # the tinted copies of a base map: the same tag at data index 0xC0 + the variant
            _, ow, oh, side, height, fmt, flags, mips, data = e[:9]
            tex_rows.append((ids(src), ow, oh, side, height, fmt, flags, mips, len(tex_blobs), len(data), CC_COPY_DATA_INDEX + v))
            tex_blobs += data
            pad32(tex_blobs)
        for src, di, e in stats.get("extra_rows", ()):   # a package's viewer-only maps (FACE_ORIGINAL_DATA_INDEX) under their base map's id
            _, ow, oh, side, height, fmt, flags, mips, data = e[:9]
            details.append(dict(tag=src, data_index=di, w=ow, h=oh, side=side, height=height, fmt=fmt, vq=bool(flags & cbm.F_VQ), mips=mips, bytes=len(data)))
            tex_rows.append((ids(src), ow, oh, side, height, fmt, flags, mips, len(tex_blobs), len(data), di))
            tex_blobs += data
            pad32(tex_blobs)
        arows = item_anim_rows(stats, assets, mapname, model_tag, ids)
        # layout: model blob, texture table, texture data, animation table, animation data
        pad32(body)
        model_off = len(body)
        body += local_blob
        pad32(body)
        tex_off = len(body)
        tex_table_size = (len(tex_rows) * 32 + 31) & ~31
        tex_data_off = tex_off + tex_table_size
        tex_table = bytearray()
        for ltag, ow, oh, side, height, fmt, flags, mips, off, size, di in tex_rows:
            tex_table += TEX.pack(ltag, tex_data_off + off, size, ow, oh, side, fmt, flags, mips, di, height)
        tex_table += b"\0" * (tex_table_size - len(tex_table))
        body += tex_table
        body += tex_blobs
        pad32(body)
        shared = {}
        for key, ablob in arows:   # the graphs go to the shared pool first (before this entry's table)
            if key & GRAPH_KEY:
                digest = hashlib.sha1(ablob).hexdigest()
                if digest not in graph_pool:
                    pad32(body)
                    graph_pool[digest] = len(body)
                    body += ablob
                shared[key] = graph_pool[digest]
        pad32(body)
        anim_off = len(body)
        anim_table_size = (8 + len(arows) * 12 + 31) & ~31
        anim_data_off = anim_off + anim_table_size
        table = bytearray(b"DCAP" + struct.pack("<I", len(arows)))
        adata = bytearray()
        for key, ablob in arows:
            if key in shared:
                table += struct.pack("<III", key, shared[key], len(ablob))
                continue
            table += struct.pack("<III", key, anim_data_off + len(adata), len(ablob))
            adata += ablob
            pad32(adata)
        table += b"\0" * (anim_table_size - len(table))
        body += table
        body += adata
        pad32(body)
        variants = stats.get("variants", [])
        var_off = len(body) if variants else 0
        for name, cols in variants:
            body += VAR.pack(name.encode("ascii", "replace"), *[v for c in cols for v in c])
        rows.append(dict(catalog=entry["index"], flags=stats.get("row_flags", 1 if arows else 0), model_tag=ids.model, model_off=model_off, model_size=len(local_blob),
                         tex_off=tex_off, tex_count=len(tex_rows), anim_off=anim_off, anim_count=len(arows), map=MAPS.index(mapname),
                         var_off=var_off, var_count=len(variants), primary=stats.get("primary")))
        report.append(dict(label=entry["label"], map=mapname, triangles=stats.get("triangles"), vertices=stats.get("vertices"), model_bytes=len(local_blob),
                           maps=details, map_bytes=sum(d["bytes"] for d in details), animations=len(arows) > 0, anim_bytes=sum(len(b) for _, b in arows),
                           variants=[n for n, _ in variants], shadow_proxy_bytes=len(proxy) if proxy else 0,
                           shadow_proxy_report=stats.get("shadow_proxy_report")))
        print(f"  {entry['label']:<20} {mapname}: {stats.get('triangles')} tris, model {len(local_blob) // 1024} KB, {len(details)} maps "
              f"{sum(d['bytes'] for d in details) // 1024} KB ({sum(1 for d in details if not d['vq'])} raw 16 bit), anims {sum(len(b) for _, b in arows) // 1024} KB")
    hdr_size = (64 + ROW.size * len(rows) + 31) & ~31
    head = bytearray(b"DCGP" + struct.pack("<III", 1, len(rows), 0) + b"\0" * 48)
    for r in rows:
        pc = r.get("primary")
        head += ROW.pack(r["catalog"], r["flags"], r["model_tag"], hdr_size + r["model_off"], r["model_size"], hdr_size + r["tex_off"], r["tex_count"],
                         hdr_size + r["anim_off"], r["anim_count"], hdr_size + r["var_off"] if r["var_off"] else 0, r["map"], r["var_count"],
                         *(tuple(pc) + (1,) if pc else (0, 0, 0, 0)))
    head += b"\0" * (hdr_size - len(head))
    # the sections hold absolute offsets already computed relative to the body: shift the texture and animation rows by the header size
    blob = bytearray(body)
    for r in rows:
        for table_off, count, stride, fields in ((r["tex_off"], r["tex_count"], 32, (4,)), (r["anim_off"] + 8, r["anim_count"], 12, (4,))):
            for i in range(count):
                o = table_off + i * stride + fields[0]
                struct.pack_into("<I", blob, o, struct.unpack_from("<I", blob, o)[0] + hdr_size)
    pak = bytes(head) + bytes(blob)
    for disc in ("disc1", "disc2"):   # the whole gallery on both discs (2026-10-22): the same file, staged by DISC_GALLERY
        (out / disc).mkdir(parents=True, exist_ok=True)
        (out / disc / "gallery.pak").write_bytes(pak)
        (out / disc / "gallery_shadow_proxy.pak").write_bytes(sproxy.write_pak(proxy_rows))
    (out / "gallery.json").write_text(json.dumps(report, indent=1))
    record = out / vbi.GALLERY_RECORD
    if inputs is not None:
        vbi.write_gallery_record(out, inputs)
    elif record.is_file():   # a partial build (--only) into a folder with a record: the record no longer describes this pak
        record.replace(out / (vbi.GALLERY_RECORD + ".partial"))
    print(f"gallery.pak: {len(rows)} entries, {len(pak) / 1048576:.2f} MB on each disc -> {out}/disc1, {out}/disc2")


if __name__ == "__main__":
    main(sys.argv[1:])
