"""Model / animation / tag family alignment checker (Junior, #491). Run via lib.run([fam_models]).

Each CHECKS entry: (regex on the path relative to the disc root, func(ctx) -> [Table]).
Table.offset = offset inside the buffer the loader reads (base 0 = memalign / malloc'd, so 4 and 32 aligned at run time)
unless a row says otherwise. Rows with align 1 are byte / memcpy reads, listed so the report shows they were looked at.

Offsets for the HUD tag structs come from an sh-elf-gcc offsetof probe (probe.c next to this file, output P: list), not hand counted.
Every loader cite is src/<file>:<line> as read on 2026-12-01.
"""
import struct
from collections import Counter

from blob_align_lib import Table

STATS = Counter()        # family-level counters for the report (refusals, fallbacks, classes)
NOTES = []               # free text rows for REPORT.md (not findings)


def u16(d, o):
    return struct.unpack_from("<H", d, o)[0]


def u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def i32(d, o):
    return struct.unpack_from("<i", d, o)[0]


# ---------------------------------------------------------------- DCMD model blob (models.pak / DCMT side paks / spartan_f.bin)
# Header 96 B: 'DCMD', 8 x u16 (h[0..7]: nodes, markers, regions, perms, shaders, geoms, parts, version), vcount u32 @20, icount u32 @24,
# uscale @28, vscale @32, off[9] u32 @36..71 (nodes 0, regions 1, perms 2, markers 3, shaders 4, geoms 5, parts 6, vertices 7, indices 8),
# detail @72/76, env @80/84, tier @88/92, texanim @96 (offset) / @100 (count) (level.c 8848-8849, convert_models.py 1516-1525).
# Loader guard: level.c:9146-9147 refuses the whole blob when any off[k] (k 0..8) is not 4 aligned ("MODEL REFUSED").
DCMD_SECTIONS = [
    # k, name, elem bytes, align the loader needs, loader cite
    (0, "nodes", 44, 1, "src/anim.c:565 memcpy (anim_orient_bind), src/level.c:7634 memcpy"),
    (1, "regions", 40, 1, "src/level.c:9772 memcpy, 18798 strcmp (bytes)"),
    (2, "perms", 48, 1, "src/level.c:9777 memcpy, 18865 strcasecmp (bytes)"),
    (3, "markers", 68, 1, "src/level.c:11325 byte, 11339 strncasecmp (bytes)"),
    (4, "shaders", 16, 1, "src/level.c:9166-9169 memcpy"),
    (5, "geoms", 8, 1, "src/level.c:9743-9744 memcpy"),
    (6, "parts", 40, 1, "src/level.c:9243 memcpy, 9748 memcpy"),
    (7, "vertices", 24, 4, "src/level.c:9236 (const float *), 14413 float, 14701 int16 (+16): TYPED"),
    (8, "indices", 2, 2, "src/level.c:15293 (const uint16_t *) + first_index: TYPED"),
]


def dcmd_tables(d, base, label):
    """d = the blob bytes (memalign'd in RAM, so base 0). base = where d starts inside the list (only for a buffer with a prefix)."""
    rows = []
    if len(d) < 96 or d[:4] != b"DCMD":
        STATS["dcmd_bad_magic"] += 1
        return [Table(f"{label}: not DCMD (magic {d[:4]!r})", base, 1, "src/level.c:9133")]
    h = struct.unpack_from("<8H", d, 4)
    nodes_n, markers_n, regions_n, perms_n, shaders_n, geoms_n, parts_n, version = h
    vcount, icount = u32(d, 20), u32(d, 24)
    off = [u32(d, 36 + 4 * k) for k in range(9)]
    counts = [nodes_n, regions_n, perms_n, markers_n, shaders_n, geoms_n, parts_n, vcount, icount]
    refused = [k for k in range(9) if off[k] & 3]
    if refused:
        STATS["dcmd_refused_by_guard_9147"] += 1
        NOTES.append(f"DCMD REFUSED by level.c:9147 (off not 4 aligned): {label} sections {refused} at {[off[k] for k in refused]}")
    STATS["dcmd_blobs"] += 1
    for k, name, stride, need, cite in DCMD_SECTIONS:
        n = counts[k]
        if n and off[k] + n * stride > len(d):
            STATS["dcmd_section_overrun"] += 1
        guard = " [guard: level.c:9147 refuses blob if misaligned]" if need > 1 else ""
        rows.append(Table(f"{label}: {name} x{n} stride {stride}", base + off[k], need, cite + guard, count=n,
                          note=f"align {need} typed" if need > 1 else "byte/memcpy", stride=stride if need > 1 else 0))
    # tail tables: memcpy readers only (detail 72, env 80, tier 88, texanim 96 / lod table 104)
    tails = [(72, "detail", 20, "src/level.c:8706-8724 memcpy"), (80, "env", 56, "src/level.c:8763-8787 memcpy"),
             (88, "tier", 0, "src/model_tier.h:45-60 memcpy")]
    for o, name, stride, cite in tails:
        t_off = u32(d, o)
        if t_off:
            rows.append(Table(f"{label}: {name} @{o} -> {t_off}", base + t_off, 1, cite, note="memcpy"))
    if version >= 3 and len(d) >= 104:
        tx = u32(d, 96)
        if tx:
            rows.append(Table(f"{label}: texanim @96 -> {tx}", base + tx, 1, "src/level.c:8848-8852 memcpy", note="memcpy"))
    return rows


# ---------------------------------------------------------------- DCN2 graph (anims.pak entries, ffbody.bin, custom clips)
# 0 'DCN2', node_count u16 @4, anim_count u16 @6, slots int16[28] @8, parents int16[node_count] @64 (padded),
# table: anim_count x 48 B entry_t @ 64 + ((nc*2+3)&~3); entry_t.offset u32 @+40 (src/anim.c:12).
def dcn2_tables(d, base, label):
    rows = []
    if len(d) < 64 or d[:4] != b"DCN2":
        STATS["dcn2_bad_magic"] += 1
        return [Table(f"{label}: not DCN2", base, 1, "src/anim.c:17")]
    nc, ac = u16(d, 4), u16(d, 6)
    STATS["dcn2_graphs"] += 1
    rows.append(Table(f"{label}: slots int16[28] @8", base + 8, 2, "src/anim.c:25 (const int16_t *)", count=28, stride=2))
    rows.append(Table(f"{label}: parent int16[{nc}] @64", base + 64, 2, "src/anim.c:26 (const int16_t *)", count=nc, stride=2))
    table = 64 + ((nc * 2 + 3) & ~3)
    rows.append(Table(f"{label}: clip table entry_t x{ac} (48 B)", base + table, 4, "src/anim.c:76 (const entry_t *)", count=ac,
                      note="align 4 typed (struct has u32 offset)", stride=48))
    for i in range(ac):
        e = table + 48 * i
        if e + 48 > len(d):
            STATS["dcn2_table_overrun"] += 1
            break
        clip_off, frames = u32(d, e + 40), u16(d, e + 32)
        if clip_off % 4:
            STATS["dcn2_clip_memcpy_fallback"] += 1   # anim.c:363 aligned=0: memcpy path, not a hit
        else:
            STATS["dcn2_clip_typed_path"] += 1
        if clip_off + nc > len(d):
            STATS["dcn2_clip_overrun"] += 1
            continue
        # anim.c:345-430: per clip, flags (bytes), defaults (20 B a node, typed), frames (d.stride B a frame, typed). d.aligned (anim.c:363) is the
        # runtime guard: a clip off 4 takes the memcpy path, so the typed rows carry that guard as their pin.
        pins = (("src/anim.c", "d.aligned = !((uintptr_t)d.flags & 3);"),)
        flags = d[clip_off:clip_off + nc]
        rows.append(Table(f"{label}: clip {i} flags x{nc} (bytes)", base + clip_off, 1, "src/anim.c:360-366 d.flags[n] bytes", note="byte reads"))
        stride = sum((8 if f & 1 else 0) + (12 if f & 2 else 0) for f in flags)
        dflt = clip_off + ((nc + 3) & ~3)
        rows.append(Table(f"{label}: clip {i} defaults x{nc} (20 B)", base + dflt, 4,
                          "src/anim.c:370-379 read_default_rot/pos: load_q16 / load_f3 typed iff d.aligned", count=nc, stride=20, pins=pins))
        if frames and stride:
            frames_off = dflt + nc * 20
            if frames_off + frames * stride > len(d):
                STATS["dcn2_frames_overrun"] += 1
            rows.append(Table(f"{label}: clip {i} frames x{frames} ({stride} B a frame)", base + frames_off, 4,
                              "src/anim.c:395-430 load_q16 / load_f3 typed iff d.aligned", count=frames, stride=stride, pins=pins))
    return rows


# ---------------------------------------------------------------- tags.pak (DCTG 16 B rows) and class payloads
HUD_CLASSES = {"ihpw", "ihrg", "ihnu", "gduh"}
HUD_ROOT_SIZE = {"ihpw": 380, "ihrg": 504, "ihnu": 1388, "gduh": 1104}   # probe: sizeof hud_wphi_t, hud_grhi_t, hud_unhi_t, hud_globals_t
# (class, path, block offset in the root (probe), element bytes, element name, cite)  element alignment: probe, all 4
HUD_ROOT_BLOCKS = [
    ("ihpw", "statics", 96, 180, "hud_wstatic_t", "src/hud_layout.c:651"),
    ("ihpw", "meters", 108, 180, "hud_wmeter_t", "src/hud_layout.c:657"),
    ("ihpw", "numbers", 120, 160, "hud_wnumber_t", "src/hud_layout.c:664"),
    ("ihpw", "overlays", 144, 104, "hud_woverlays_t", "src/hud_layout.c:682"),
    ("ihpw", "crosshairs", 132, 104, "hud_wcrosshairs_t", "src/hud_layout.c:488"),
    ("ihrg", "overlays.items", 348, 136, "hud_overlay_item_t", "src/hud_layout.c:404 via :713"),
    ("ihnu", "aux_meters", 972, 324, "hud_aux_meter_t", "src/hud_layout.c:813"),
    ("gduh", "messaging.button_icons", 196, 16, "hud_icon_t", "src/hud_game.c:793"),
    ("gduh", "waypoint.arrows", 352, 104, "hud_waypoint_arrow_t", "src/hud_layout.c:925"),
]
# nested block inside one element of a root block: (class, parent path) -> (offset in element, element bytes, element name, cite)
HUD_NESTED = {
    ("ihpw", "overlays"): (52, 136, "hud_overlay_item_t", "src/hud_layout.c:404 (&e->overlays)"),
    ("ihpw", "crosshairs"): (52, 108, "hud_xh_item_t", "src/hud_layout.c:494 (&el->crosshairs.items)"),
}


def hud_rows(cls, blob, label):
    rows = []
    size = len(blob)
    if size < HUD_ROOT_SIZE[cls]:
        STATS[f"hud_{cls}_short"] += 1
        return rows
    rows.append(Table(f"{label}: {cls} root cast", 0, 4, "src/hud_game.c:126 / hud_layout.c:427 typed root", note="typed root at base 0"))
    for c, path, boff, esz, ename, cite in HUD_ROOT_BLOCKS:
        if c != cls:
            continue
        cnt, tbl = i32(blob, boff), u32(blob, boff + 4)
        if cnt <= 0 or tbl == 0:
            continue
        STATS[f"hud_{cls}_{path}_blocks"] += 1
        if tbl + cnt * esz > size:
            STATS["hud_block_overrun"] += 1
        rows.append(Table(f"{label}: {path} x{cnt} ({ename} {esz} B)", tbl, 4, cite + " hud_block_at: blob + offset", count=cnt,
                          note="element struct align 4 (probe)", stride=esz))
        nested = HUD_NESTED.get((cls, path))
        if nested:
            n_off, n_sz, n_name, n_cite = nested
            for i in range(cnt):
                ebase = tbl + i * esz
                if ebase + esz > size:
                    STATS["hud_block_overrun"] += 1
                    break
                ncnt, ntbl = i32(blob, ebase + n_off), u32(blob, ebase + n_off + 4)
                if ncnt <= 0 or ntbl == 0:
                    continue
                if ntbl + ncnt * n_sz > size:
                    STATS["hud_block_overrun"] += 1
                rows.append(Table(f"{label}: {path}[{i}].items x{ncnt} ({n_name} {n_sz} B)", ntbl, 4, n_cite, count=ncnt,
                                  note="element struct align 4 (probe)", stride=n_sz))
    return rows


# ---------------------------------------------------------------- the checks
def check_models_pak(ctx):
    d = ctx.data
    magic = d[:4]
    rows = []
    if magic == b"DCMP":
        stride, tagged = 12, False
    elif magic == b"DCMT":
        stride = 16
    else:
        return [Table(f"models pak: bad magic {magic!r}", 0, 1, "src/assets.c:32")]
    n = u32(d, 4)
    STATS[f"pak_{magic.decode()}"] += 1
    for i in range(n):
        e = 8 + i * stride
        tag, off, size = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        payload = d[off:off + size]
        label = f"{ctx.rel} tag {tag:#x}"
        if payload[:4] == b"DCMD":
            rows += dcmd_tables(payload, 0, label)
        elif payload[:4] == b"DCXC":
            rows += dxc_tables(payload, label)
        else:
            rows.append(Table(f"{label}: magic {payload[:4]!r}", 0, 1, "src/level.c:9133"))
    return rows


def check_spartan(ctx):
    return dcmd_tables(ctx.data, 0, ctx.rel)


def dxc_tables(d, label):
    """DCXC cross-quad / xfar blob: 64 B header, texels at tex_offset (level.c:9645-9655)."""
    rows = []
    if len(d) < 64 or d[:4] != b"DCXC":
        return [Table(f"{label}: not DCXC", 0, 1, "src/level.c:9640")]
    rows.append(Table(f"{label}: DCXC header (memcpy)", 4, 1, "src/level.c:9647 memcpy h16/fl/tex_offset", note="memcpy"))
    tex_off = u32(d, 44)
    STATS["dxc_blobs"] += 1
    rows.append(Table(f"{label}: DCXC texels @{tex_off} (pvr_txr_load sq)", tex_off, 32,
                      "src/level.c:9647 refuses (tex_offset & 31); 9655 pvr_txr_load (sq_cpy)", note="guard refuses"))
    return rows


def check_cross_quads(ctx):
    d = ctx.data
    if d[:4] != b"DCXP":
        return [Table(f"{ctx.rel}: bad magic", 0, 1, "src/level.c:9622")]
    n = u32(d, 4)
    rows = [Table(f"{ctx.rel}: DCXP rows x{n} (file table)", 8, 4, "src/level.c:9622-9630 malloc(rows) + loading_read(8), rows[k*3] u32", count=n, stride=12)]
    for i in range(n):
        e = 8 + i * 12
        tag, off, size = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        rows += dxc_tables(d[off:off + size], f"{ctx.rel} tag {tag:#x}")
    return rows


def check_anims_pak(ctx):
    d = ctx.data
    if d[:4] != b"DCAP":
        return [Table(f"{ctx.rel}: not DCAP", 0, 1, "src/level.c:8462")]
    n = u32(d, 4)
    rows = [Table(f"{ctx.rel}: DCAP table x{n} (file table)", 8, 4, "src/level.c:8463-8476 malloc + loading_read(8), anim_table[i*3] u32", count=n, stride=12)]
    for i in range(n):
        e = 8 + i * 12
        key, off, size = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        blob = d[off:off + size]
        label = f"{ctx.rel} key {key:#010x}"
        if blob[:4] == b"DCN2":
            rows += dcn2_tables(blob, 0, label)   # read into memalign(32) at level.c:8546 / malloc at 8498: base 0
        else:
            STATS[f"anim_{blob[:4].decode('latin1')}"] += 1
            rows.append(Table(f"{label}: {blob[:4]!r} record (byte / memcpy readers)", 0, 1,
                              "src/anim.c:130,573,586 (memcmp/memcpy only); level.c:8636-8680 local buffers", note="memcpy"))
    return rows


def check_ffbody(ctx):
    d = ctx.data
    if d[:4] != b"DCFB":
        return [Table(f"{ctx.rel}: not DCFB", 0, 1, "src/level.c:9966")]
    # level.c:9962-9966: x = malloc(size) (base 0); DCN2 at x + 8 (anim_set_init(&e, x + 8, size - 8))
    return dcn2_tables(d[8:], 8, ctx.rel)


def check_tags_pak(ctx):
    d = ctx.data
    if d[:4] != b"DCTG":
        return [Table(f"{ctx.rel}: not DCTG", 0, 1, "src/assets.c:31")]
    n = u32(d, 4)
    rows = []
    for i in range(n):
        e = 8 + i * 16
        tag, cls, off, size = u32(d, e), d[e + 4:e + 8].decode("latin1"), u32(d, e + 8), u32(d, e + 12)
        STATS[f"tags_class_{cls}"] += 1
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        blob = d[off:off + size]     # asset_pak_load: aligned_alloc(32) -> base 0
        label = f"{ctx.rel} {cls} tag {tag:#x}"
        if cls in HUD_CLASSES:
            rows += hud_rows(cls, blob, label)
        else:
            # consumers of other classes read with memcpy / rd_u / fseek+fread (aim.c:19-21, level.c:52530, 56117-56129, rumble.c:122)
            rows.append(Table(f"{label}: byte/memcpy class", 0, 1, "src/aim.c:19-21, src/level.c:52530, src/rumble.c:122", note="memcpy"))
    return rows


def check_bitmaps_pak(ctx):
    d = ctx.data
    if d[:4] != b"DCBM":
        return [Table(f"{ctx.rel}: not DCBM", 0, 1, "src/level.c:4189")]
    n = u32(d, 4)
    rows = [Table(f"{ctx.rel}: pak_texture rows x{n} (file table)", 8, 4, "src/level.c:4193-4196 malloc + loading_read(8), pak_texture typed", count=n, stride=32)]
    for i in range(n):
        e = 8 + i * 32
        tag, off, size = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        fmt = d[e + 18]
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        STATS["tex_entries"] += 1
        # level.c:2483-2510 upload_texture: memalign(32) tmp, read at e->offset, pvr_txr_load (sq_cpy) of tmp
        rows.append(Table(f"{ctx.rel} tex {i} tag {tag:#x} fmt {fmt}", 0, 32, "src/level.c:2484 memalign(32) tmp; 2509 pvr_txr_load", note="store-queue source"))
        if fmt == 4:   # PAL8: palette 1024 B then texels (level.c:2505)
            rows.append(Table(f"{ctx.rel} tex {i} PAL8 palette", 0, 4, "src/level.c:2503 ((const uint32_t *)tmp)[i]", note="palette u32 at tmp",
                              count=256, stride=4))
            rows.append(Table(f"{ctx.rel} tex {i} PAL8 texels", 1024, 32, "src/level.c:2505 pvr_txr_load(tmp + TEX_PAL8_HEAD)", note="1024 keeps 32"))
    return rows


def check_shadow_proxy(ctx):
    d = ctx.data
    if d[:4] != b"DCSP":
        return [Table(f"{ctx.rel}: not DCSP", 0, 1, "src/level.c:7576")]
    n = u32(d, 8)
    rows = []
    for i in range(n):
        e = 12 + i * 12
        tag, off, size = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        if off + size > len(d):
            STATS["pak_entry_overrun"] += 1
            continue
        row = d[off:off + size]
        nv, nt = u16(row, 0), u16(row, 2)
        STATS["shadow_rows"] += 1
        rows.append(Table(f"{ctx.rel} row {tag:#x} header", 0, 1, "src/shadow_proxy.h:27-35 memcpy", note="memcpy"))
        rows.append(Table(f"{ctx.rel} row {tag:#x} verts x{nv} @4 (16 B)", 4, 1, "src/shadow_proxy.h:37-42 memcpy", note="memcpy"))
        rows.append(Table(f"{ctx.rel} row {tag:#x} tris x{nt} @{4 + 16 * nv} (8 B)", 4 + 16 * nv, 1, "src/shadow_proxy.h:44-47 memcpy", note="memcpy"))
    return rows


def check_scripted_impostors(ctx):
    d = ctx.data
    if d[:4] != b"DCSP":
        return [Table(f"{ctx.rel}: not DCSP", 0, 1, "src/level.c:21789")]
    n = u32(d, 4)
    rows = [Table(f"{ctx.rel}: row table x{n} (file table)", 8, 4, "src/level.c:21790-21796 malloc + loading_read(8), uint32 table", count=n, stride=12)]
    STATS["scripted_rows"] += n
    rows.append(Table(f"{ctx.rel}: payload format not parsed (cinema card, level.c:21800+)", 0, 1, "not modelled"))
    return rows


def check_bodymesh(ctx):
    d = ctx.data
    if d[:4] != b"DCBK":
        return [Table(f"{ctx.rel}: not DCBK", 0, 1, "src/body_mesh.c:55")]
    count = u16(d, 6)
    rows = [Table(f"{ctx.rel}: body offset table x{count} (u32 array)", 8, 4, "src/body_mesh.c:57-58 rd32 (memcpy), 38 off & 3 refuses", count=count, stride=4,
                  note="memcpy read of a u32 array: align 4 kept as the body start rule")]
    for i in range(count):
        off = u32(d, 8 + 4 * i)
        if not off:
            continue
        rows.append(Table(f"{ctx.rel} body[{i}] offset", off, 4, "src/body_mesh.c:38 refuses (off & 3): whole set refused", note="guard",
                          stride=0))
        if off + 16 > len(d):
            STATS["body_overrun"] += 1
            continue
        pc, rc = u16(d, off + 12), d[off + 14]
        tables = 16 + rc * 12 + pc * 20
        rows.append(Table(f"{ctx.rel} body[{i}] vertices int16 (pieces {pc}, regions {rc})", off + tables, 2,
                          "src/body_mesh.c:35 (const int16_t *), tables multiple of 4", count=0, stride=6))
        STATS["bodies"] += 1
    return rows


def check_weapons(ctx):
    # weapon.c:246-478: every block copied with memcpy into the table; no typed read. Pointer `weapons` (weapon.c:311) is formed, never dereferenced.
    return [Table(f"{ctx.rel}: all blocks memcpy (weapon.c:318-478)", 0, 1, "src/weapon.c:311-478", note="memcpy; formed ptr at 311 not read")]


def check_shield(ctx):
    return [Table(f"{ctx.rel}: DCPS blob memcpy", 0, 1, "src/plasma_shield.h:74-95 (blob[] on stack, memcpy parse)", note="memcpy")]


def check_map(ctx):
    return [Table(f"{ctx.rel}: DCMI blob memcpy", 0, 1, "src/map.c:96-133 (blob[] on stack, memcpy parse)", note="memcpy")]


def check_tagindex(ctx):
    """tagindex.bin 'DCTI' | tag_total u32 | rows of 12 B {class[4], name offset u32, u32} | names (assets.c:135-180). Every read is memcpy or a char read."""
    d = ctx.data
    if d[:4] != b"DCTI" or len(d) < 8:
        return [Table(f"{ctx.rel}: not DCTI", 0, 1, "src/assets.c:153")]
    n = u32(d, 4)
    if 8 + 12 * n > len(d):
        STATS["tagindex_overrun"] += 1
    rows = [Table(f"{ctx.rel}: tag rows x{n} (class, name offset)", 8, 1, "src/assets.c:170-180 memcpy(&off, tag_index+8+i*12+4), 107/174; 178 char class",
                  count=n, stride=12, note="memcpy / char reads")]
    for i in range(n):
        off = u32(d, 8 + 12 * i + 4) if 8 + 12 * i + 8 <= len(d) else len(d)
        if off >= len(d):
            STATS["tagindex_name_past_end"] += 1
    STATS["tagindex_files"] += 1
    rows.append(Table(f"{ctx.rel}: name strings (NUL terminated, byte reads)", 8 + 12 * n, 1, "src/assets.c:114-115 strnlen, 175 char"))
    return rows


def check_hud_sprites(ctx):
    """hud_sprites.pak 'DCHS' | sheets, seqs, sprites counts (u32 at 4/8/12) | 16 B head, tables, meter count u32, meter rows, pip rows (hud_layout.c:78-100)."""
    d = ctx.data
    if d[:4] != b"DCHS" or len(d) < 20:
        return [Table(f"{ctx.rel}: not DCHS", 0, 1, "src/hud_layout.c:78-80")]
    h0, h1, h2 = u32(d, 4), u32(d, 8), u32(d, 12)
    o = 16 + 12 * h0 + 8 * h1 + 28 * h2
    if o + 4 > len(d):
        STATS["hud_sprites_refused"] += 1
        return [Table(f"{ctx.rel}: tables past the file (parse refuses, hud_layout.c:82-84)", 0, 1, "src/hud_layout.c:82-84")]
    meters = u32(d, o)
    pips_at = o + 4 + 12 * meters
    if pips_at > len(d) or (len(d) - pips_at) % 28:
        STATS["hud_sprites_refused"] += 1
        return [Table(f"{ctx.rel}: meter/pip tables do not fill the file (parse refuses, hud_layout.c:87-88)", 0, 1, "src/hud_layout.c:86-88")]
    STATS["hud_sprites_files"] += 1
    pips = (len(d) - pips_at) // 28
    loader = "src/hud_layout.c:89-100 hud_sprites_parse (data & 3 guard at :81; typed pointers)"
    return [
        Table(f"{ctx.rel}: sheets x{h0} (12 B: tag, first, count)", 16, 4, loader, count=h0, stride=12),
        Table(f"{ctx.rel}: seqs x{h1} (8 B: first, count)", 16 + 12 * h0, 4, loader, count=h1, stride=8),
        Table(f"{ctx.rel}: sprites x{h2} (28 B)", 16 + 12 * h0 + 8 * h1, 4, loader + " sprite 28 B (SZ_ASSERT hud_layout.c:37)", count=h2, stride=28),
        Table(f"{ctx.rel}: meter rows x{meters} (12 B)", o + 4, 4, loader + " meters u32 rows", count=meters, stride=12),
        Table(f"{ctx.rel}: pip rows x{pips} (28 B, pip table)", pips_at, 4, loader + " pips (SZ_ASSERT hud_layout.c:39)", count=pips, stride=28),
    ]


def check_customanim(ctx):
    """campaign/customanim.bin 'DCCN' | count u32 | count x 32 B clip names (level.c:35896-35912: fread, byte names)."""
    d = ctx.data
    if d[:4] != b"DCCN" or len(d) < 8:
        return [Table(f"{ctx.rel}: not DCCN", 0, 1, "src/level.c:35897")]
    n = u32(d, 4)
    if 8 + 32 * n > len(d):
        STATS["customanim_overrun"] += 1
    STATS["customanim_files"] += 1
    return [Table(f"{ctx.rel}: clip names x{n} (32 B, byte reads)", 8, 1, "src/level.c:35896-35910 custom_anim_load: fread(custom_names, 32, n), [31] = 0", count=n, stride=32,
                  note="byte reads")]


def check_spin(ctx):
    """spin_<arena>.bin 'DCSP' | count u32 | count x 8 B {model tag u32, axis u8, direction s8, ticks per turn u16} (level.c prop_spin_load: read_at into stack, memcpy)."""
    d = ctx.data
    if d[:4] != b"DCSP" or len(d) < 8:
        return [Table(f"{ctx.rel}: not DCSP", 0, 1, "src/level.c prop_spin_load")]
    n = u32(d, 4)
    return [Table(f"{ctx.rel}: head (magic, count)", 0, 1, "src/level.c prop_spin_load read_at(f, 0, head, 8): fread into uint32_t head[2]", note="copied"),
            Table(f"{ctx.rel}: spin rows x{n} (8 B)", 8, 1, "src/level.c prop_spin_load read_at(f, 8 + 8 * k, row, 8), memcpy tag / period", count=n, stride=8,
                  note="byte / memcpy reads")]


def check_gate(ctx):
    """gate_<arena>.bin 'DCGT' (src/mp_gate.h) | 96 B head | parts x 32 B | parts x frames x 28 B (level.c mp_gate_load: head and part rows read_at into
    byte arrays and memcpy; the frames read_at into a malloc block, so their file offset is not the read offset)."""
    d = ctx.data
    if d[:4] != b"DCGT" or len(d) < 96:
        return [Table(f"{ctx.rel}: not DCGT", 0, 1, "src/level.c mp_gate_load")]
    parts, frames = u32(d, 8), u32(d, 12)
    return [Table(f"{ctx.rel}: head 96 B", 0, 1, "src/level.c mp_gate_load read_at(head), memcpy", note="memcpy"),
            Table(f"{ctx.rel}: part rows x{parts} (32 B)", 96, 1, "src/level.c mp_gate_load read_at(row), memcpy tag / flags / box", count=parts, stride=32,
                  note="memcpy"),
            Table(f"{ctx.rel}: frames x{parts * frames} (28 B, read into a malloc block)", 0, 4, "src/level.c mp_gate_load mp_gate.frame = malloc, typed float q / t",
                  count=parts * frames, stride=28, note="block offset: the read lands at the block's start")]



def check_coil(ctx):
    """coil_<arena>.bin 'DCCO' (src/mp_coil.h) | 32 B head | types x 32 B | coils x 48 B (level.c mp_coil_read: every row read_at into a byte
    array and memcpy into typed fields)."""
    d = ctx.data
    if d[:4] != b"DCCO" or len(d) < 32:
        return [Table(f"{ctx.rel}: not DCCO", 0, 1, "src/level.c mp_coil_read")]
    types, coils = u32(d, 8), u32(d, 12)
    return [Table(f"{ctx.rel}: head 32 B", 0, 1, "src/level.c mp_coil_read read_at(head), memcpy", note="memcpy"),
            Table(f"{ctx.rel}: type rows x{types} (32 B)", 32, 1, "src/level.c mp_coil_read read_at(row), memcpy", count=types, stride=32,
                  note="memcpy"),
            Table(f"{ctx.rel}: coil rows x{coils} (48 B)", 32 + 32 * types, 1, "src/level.c mp_coil_add memcpy tag / type / floats",
                  count=coils, stride=48, note="memcpy")]


CHECKS = [
    (r"(^|/)spin_[a-z0-9_]+\.bin$", check_spin),
    (r"(^|/)gate_[a-z0-9_]+\.bin$", check_gate),
    (r"(^|/)coil_[a-z0-9_]+\.bin$", check_coil),
    (r"(^|/)models(_[abfx])?\.pak$", check_models_pak),
    (r"(^|/)tagindex\.bin$", check_tagindex),
    (r"(^|/)hud_sprites\.pak$", check_hud_sprites),
    (r"(^|/)campaign/customanim\.bin$", check_customanim),
    (r"(^|/)spartan_(f|h2)\.bin$", check_spartan),   # spartan_h2.bin: the Halo 2 male body (tools/assets/mp_h2_body.py), one DCMD like spartan_f.bin
    (r"(^|/)cross_quads\.pak$", check_cross_quads),
    (r"(^|/)(anims|anims_ff|cinematic_anims)\.pak$", check_anims_pak),
    (r"(^|/)ffbody\.bin$", check_ffbody),
    (r"(^|/)tags\.pak$", check_tags_pak),
    (r"(^|/)bitmaps\.pak$", check_bitmaps_pak),
    (r"(^|/)(gallery_)?shadow_proxy\.pak$", check_shadow_proxy),
    (r"(^|/)scripted_impostors\.pak$", check_scripted_impostors),
    (r"(^|/)bodymesh\.bin$", check_bodymesh),
    (r"(^|/)weapons\.bin$", check_weapons),
    (r"(^|/)shield\.bin$", check_shield),
    (r"(^|/)map\.bin$", check_map),
]
