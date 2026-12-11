"""Alignment checker, family AUDIO / TEXT / MENU (Junior, #491). READ-ONLY on the corpus.

Rule (SH-4): 2 B access on 2, 4 B on 4, 8 B on 8, SIMD / store queue / DMA on 32. A table the C loader reads through a typed pointer or
struct cast from a file buffer + offset needs offset % align == 0 (the buffer base is taken as malloc / memalign, i.e. aligned).
Byte, memcpy, rd16 / rd32 and fread-into-RAM reads are align 1 and are listed so the report shows they were looked at.

Loader line refs are the C source of the family (src/*.c), read for this checker. Rows flagged GUARDED: the loader refuses the file
(or the block / row) before the typed read, so a hit is a silent feature loss, not a fault.

Run through blob_align_lib.run([blob_align_audio]); only the first HEAD_LIMIT bytes of a file are read."""
import re
import struct
import sys
from pathlib import Path

import blob_align_lib as lib
from blob_align_lib import Table

HEAD_LIMIT = 4 << 20   # bytes read per file (the rest is never parsed by this family: see the per-format notes)




def u8(d, o): return d[o]
def u16(d, o): return struct.unpack_from("<H", d, o)[0]
def u32(d, o): return struct.unpack_from("<I", d, o)[0]
def i16(d, o): return struct.unpack_from("<h", d, o)[0]


def row(name, off, align, loader, count=0, note="", base=0, stride=0):
    return Table(name=name, offset=off, align=align, loader=loader, count=count, note=note, base=base, stride=stride)


# ---------------------------------------------------------------- sfx index (DCSX) : src/sfx.c sfx_init 226-335
SFX_IDX = "src/sfx.c"


def parse_index(ctx):
    d = ctx.data
    if len(d) < 28 or d[:4] != b"DCSX":
        return None
    h = struct.unpack_from("<7I", d, 0)
    ver, ng, ne, na, nt, npl = h[1], h[2], h[3], h[4], h[5], h[6]
    info = dict(ver=ver, groups=ng, entries=ne, areas=na, tags=nt, preload=npl, ok=True)
    off = 28
    info["names_off"] = off; off += ng * 24
    info["entries_off"] = off; off += ne * 24
    info["tags_off"] = off; off += nt * 12
    info["areas_off"] = off; off += na * 24
    info["preload_off"] = off; off += npl * 4
    info["gain_off"] = info["pitch_off"] = None
    info["blocks_off"] = None
    info["blocks"] = []
    info["entries"] = [struct.unpack_from("<IIIIHBBHH", d, info["entries_off"] + 24 * i) for i in range(ne)] if off <= ctx.size else []
    info["groupnames"] = [d[info["names_off"] + 24 * g: info["names_off"] + 24 * g + 24].split(b"\0")[0].decode("latin1") for g in range(ng)]
    if ver >= 2:
        info["bcount_off"] = off
        nb = u32(d, off) if off + 4 <= len(d) else 0
        off += 4
        info["blocks_off"] = off
        for b in range(nb):
            r = d[off + 32 * b: off + 32 * b + 32]
            nm = r[:16].split(b"\0")[0].decode("latin1")
            first, cnt, amask, flags = struct.unpack_from("<IIII", r, 16)
            info["blocks"].append((nm, first, cnt, amask, flags))
        off += 32 * nb
    if ver >= 3:
        info["gcount_off"] = off
        ng2 = u32(d, off) if off + 4 <= len(d) else 0
        off += 4
        info["gain_off"] = off
        off += 8 * ng2
    if ver >= 4:
        info["pcount_off"] = off
        np_ = u32(d, off) if off + 4 <= len(d) else 0
        off += 4
        info["pitch_off"] = off
        off += 12 * np_
    info["end"] = off
    info["size"] = ctx.size
    return info


def sfx_index(ctx):
    info = parse_index(ctx)
    if info is None:
        return [row("NOT DCSX", 0, 1, SFX_IDX, note="magic mismatch")]
    rows = [
        row("group_names[]", info["names_off"], 1, "src/sfx.c:283 (char[24] cast)", info["groups"], "char array: align 1"),
        row("entries[] sfx_entry 24 B", info["entries_off"], 4, "src/sfx.c:284", len(info["entries"]),
            "struct with u32 members: align 4", stride=24),
        row("tags[] tag_row 12 B", info["tags_off"], 4, "src/sfx.c:285", info["tags"], "u32 members: align 4", stride=12),
        row("areas[] area_row 24 B", info["areas_off"], 4, "src/sfx.c:286", info["areas"], "u32 members: align 4", stride=24),
        row("preload u32[] (skipped, no access)", info["preload_off"], 1, "src/sfx.c:287", info["preload"], "not read as a table"),
    ]
    if info["blocks_off"] is not None:
        rows.append(row("block count (memcpy)", info["bcount_off"], 1, "src/sfx.c:293 memcpy", 1, "memcpy: align 1"))
        rows.append(row("blocks[] block_row 32 B", info["blocks_off"], 4, "src/sfx.c:297", len(info["blocks"]),
                        "GUARDED: src/sfx.c:300 refuses the index when a block is outside the entries", stride=32))
    if info["gain_off"] is not None:
        rows.append(row("gain rows 8 B (memcpy)", info["gain_off"], 1, "src/sfx.c:312 + memcpy :678", 0, "memcpy: align 1"))
    if info["pitch_off"] is not None:
        rows.append(row("pitch rows 12 B (memcpy)", info["pitch_off"], 1, "src/sfx.c:322 + memcpy :735", 0, "memcpy: align 1"))
    return rows


# ---------------------------------------------------------------- sfx group files sfx_<group>.bin : block clips must be 32 aligned
def sfx_group(ctx):
    idx_path = ctx.path.parent / "sfx_index.bin"
    if not idx_path.exists():
        return [row("no sfx_index.bin beside this group", 0, 1, "src/sfx.c:356", 0, "no index: nothing to check")]
    ictx = lib.Ctx(idx_path, idx_path.parents[2], HEAD_LIMIT)   # root = disc / disc_mp (sfx -> map -> root)
    info = parse_index(ictx)
    if info is None:
        return [row("sfx_index.bin not DCSX", 0, 1, "src/sfx.c:226", 0, "index refused")]
    name = ctx.path.name[len("sfx_"):-len(".bin")]
    gid = None
    for g, gn in enumerate(info["groupnames"]):
        if gn == name:
            gid = g
            break
    rows = []
    if gid is None:
        rows.append(row("group %r not named by the index" % name, 0, 1, "src/sfx.c:356 group_stream", 0,
                        "no index group: the file is never opened"))
        return rows
    rows.append(row("group file header (none, raw clips)", 0, 1, "src/sfx.c:356", 0, "raw ADPCM, no header"))
    if info["blocks_off"] is None:
        return rows
    n_block_clips = 0
    for (bn, first, cnt, _am, _fl) in info["blocks"]:
        for i in range(first, first + cnt):
            if i >= len(info["entries"]):
                continue
            tag, off_, size, samples, rate, ch, grp, perm, flags = info["entries"][i]
            if grp != gid:
                continue
            n_block_clips += 1
            rows.append(row("block %s clip entry %d (size %d)" % (bn, i, size), off_, 32, "src/sfx.c:542 (sfx_preload_block)",
                            size, "GUARDED: block refused (logged NOT loaded) when offset & 31; clip copy sfx.c:603 needs 32 B buffer"))
    rows.append(row("ensure_loaded clips (not in a block)", 0, 1, "src/sfx.c:411-421", 0,
                    "memalign(32) buffer, read at file offset: align 1 (no typed access)"))
    rows.append(row("block clips counted", 0, 1, "src/sfx.c:542", n_block_clips, "rows above"))
    return rows


# ---------------------------------------------------------------- ambient.bin (DCAB) : src/ambient.c ambient_init 500-545
def ambient(ctx):
    d = ctx.data
    if len(d) < 84 or d[:4] != b"DCAB":
        return [row("NOT DCAB", 0, 1, "src/ambient.c:500", 0, "magic mismatch")]
    hdr = struct.unpack_from("<20I", d, 4)
    cnt = hdr[1:10]
    off = hdr[10:20]
    rows = []
    G = "src/ambient.c:512 guard (off & 3 -> refused)"
    specs = [   # name, offset, align, count, loader, stride (the file row size of the array)
        ("loops amb_loop_t 16 B", off[0], 4, cnt[0], G + "; typed :513", 16),
        ("lsnds amb_lsnd_t 32 B", off[1], 4, cnt[1], G + "; typed :514", 32),
        ("tracks amb_track_t 24 B", off[2], 4, cnt[2], G + "; typed :515", 24),
        ("details amb_detail_t 32 B", off[3], 4, cnt[3], G + "; typed :516", 32),
        ("bsps amb_bsp_t 40 B", off[4], 4, cnt[4], G + "; typed :519 (all rows read by name)", 40),
        ("palette uint16[]", off[5], 2, cnt[5], G + "; typed :528 (+palette_first * 2)", 2),
        ("ssce amb_ssce_t 16 B", off[6], 4, cnt[6], G + "; typed :529", 16),
        ("block names char[16]", off[7], 1, cnt[7], "src/ambient.c:545 char cast", 0),
        ("bsp_blocks uint16[]", off[8], 2, cnt[8], G + "; typed :530", 2),
        ("pas bytes (off[9])", off[9], 1, 0, "src/ambient.c:~537 byte pointer", 0),
    ]
    for name, o, al, c, loader, st in specs:
        rows.append(row(name, o, al, loader, c, "" if al > 1 else "byte/char: align 1", stride=st))
    return rows


# ---------------------------------------------------------------- aivox.bin (DCAV) : src/aivox.c aivox_parse 88-120 (harness-covered header)
def aivox(ctx):
    d = ctx.data
    if len(d) < 20 or d[:4] != b"DCAV":
        return [row("NOT DCAV", 0, 1, "src/aivox.c:89", 0, "magic mismatch")]
    nv, ns, nr = u32(d, 8), u32(d, 12), u32(d, 16)
    base = 20
    return [
        row("voices 24 B (memcpy :96-104)", base, 1, "src/aivox.c:96", nv, "memcpy / byte reads"),
        row("slots 8 B (memcpy :107)", base + 24 * nv, 1, "src/aivox.c:107", ns, "memcpy"),
        row("variants 12 B (memcpy :113)", base + 24 * nv + 8 * ns, 1, "src/aivox.c:113", nr, "memcpy"),
    ]


# ---------------------------------------------------------------- vehfx.bin (DCVD) : src/vehfx.c (byte accessors)
def vehfx(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCVD":
        return [row("NOT DCVD", 0, 1, "src/vehfx.c:29", 0, "magic mismatch")]
    nv, ne = u16(d, 6), u16(d, 8)
    return [
        row("vehicles 16 B (u32/u16/f32 via byte helpers)", 16, 1, "src/vehfx.c:18-20,:60", nv, "u32()/u16()/f32() on uint8_t: align 1"),
        row("effects 48 B (byte helpers)", 16 + 16 * nv, 1, "src/vehfx.c:85-92", ne, "byte helpers: align 1"),
    ]


# ---------------------------------------------------------------- vehsfx.bin (DCVF) : src/vehsound.c vehsound_load 560-600
def vehsfx(ctx):
    d = ctx.data
    if len(d) < 36 or d[:4] != b"DCVF":
        return [row("NOT DCVF", 0, 1, "src/vehsound.c:558", 0, "magic mismatch")]
    ver = u16(d, 4)
    tcount, acount, fcount, lcount, bcount = u16(d, 6), u16(d, 8), u16(d, 10), u16(d, 12), u16(d, 14)
    off_types, off_atts, off_fns, off_loops, off_blocks = u32(d, 16), u32(d, 20), u32(d, 24), u32(d, 28), u32(d, 32)
    G = "src/vehsound.c:501 vs_section_ok (off & 3 -> refused)"
    rows = [
        row("types vehsnd_type_t 20 B (u16 fields)", off_types, 2, G + "; typed :590", tcount, "struct align 2 (its u16 members); section guard is 4", stride=20),
        row("atts vehsnd_att_t 56 B (float)", off_atts, 4, G + "; typed :591", acount, "struct align 4", stride=56),
        row("fns vehsnd_fn_t 24 B (float)", off_fns, 4, G + "; typed :592", fcount, "struct align 4", stride=24),
        row("loops vehsnd_loop_t 8 B (u16)", off_loops, 2, G + "; typed :593", lcount, "struct align 2", stride=8),
        row("blocks char[16]", off_blocks, 1, "src/vehsound.c:624 char cast", bcount, "char: align 1"),
    ]
    if ver >= 2:
        off_shots = u32(d, 36)
        if off_shots:
            rows.append(row("shots vehsnd_shot_t 8 B (u32/float)", off_shots, 4, "src/vehsound.c:579 guard + :594 typed", 2 * tcount,
                            "struct align 4", stride=8))
    if ver >= 3:
        off_mach, mcount = u32(d, 40), u32(d, 44)
        if off_mach:
            rows.append(row("machs vehsnd_mach_t 8 B (u32)", off_mach, 4, "src/vehsound.c:583 guard + :595 typed", mcount, "struct align 4", stride=8))
    return rows


# ---------------------------------------------------------------- sfxuse.bin (DCSU) : src/sfx_use.h sfx_use_load (fread into RAM)
def sfxuse(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCSU":
        return [row("NOT DCSU", 0, 1, "src/sfx_use.h:27", 0, "magic mismatch")]
    ver, rc, mc = u32(d, 4), u32(d, 8), u32(d, 12)
    rows = [
        row("response u32[] (fread to RAM)", 16, 1, "src/sfx_use.h:33", rc, "fread into a uint32 array in RAM: align 1 (file side)"),
        row("melee u32[] (fread to RAM)", 16 + 4 * rc, 1, "src/sfx_use.h:33", mc, "fread: align 1"),
    ]
    if ver == 2:
        rows.append(row("kind_skip u32 (fread)", 16 + 4 * (rc + mc), 1, "src/sfx_use.h:35", 1, "fread: align 1"))
    return rows


# ---------------------------------------------------------------- dialogue_index.bin (DCDL) : src/dialogue.c dialogue_init 440-520
PAK_NAMES = ["music", "dialog", "cutscene"]


def dialogue_index(ctx):
    d = ctx.data
    if len(d) < 24 or d[:4] != b"DCDL":
        return [row("NOT DCDL", 0, 1, "src/dialogue.c:454", 0, "magic mismatch")]
    ver, ne, nl, esz, lsz = u32(d, 4), u32(d, 8), u32(d, 12), u32(d, 16), u32(d, 20)
    rows = []
    if ver != 4 or esz != 32 or lsz != 24:
        return [row("DCDL v%d entry %d loop %d: refused by dialogue.c:454-456" % (ver, esz, lsz), 24, 1, "src/dialogue.c:454", 0,
                    "GUARDED: index refused")]
    eo = 24
    rows.append(row("entries entry_t 32 B (typed)", eo, 4, "src/dialogue.c:470 entries = index_blob (file+24)", ne,
                    "struct align 4; index_blob = malloc, its offset 0 is file 24 (mod 8 ok)", stride=32))
    lo = eo + 32 * ne
    rows.append(row("loops loop_t 24 B (typed)", lo, 4, "src/dialogue.c:471", nl, "struct align 4", stride=24))
    ao = lo + 24 * nl
    rows.append(row("alts alt_t 8 B (typed)", ao, 4, "src/dialogue.c:472", nl, "struct align 4", stride=8))
    rows.append(row("mouth data bytes", ao + 8 * nl, 1, "src/dialogue.c:473", 0, "uint8_t: align 1"))
    for i in range(ne):
        base = eo + 32 * i
        tag, offset, size, samples = struct.unpack_from("<4I", d, base)
        rate = u16(d, base + 16)
        chan, pak = d[base + 18], d[base + 19]
        pname = PAK_NAMES[pak & 0x0f] if (pak & 0x0f) < 3 else "pak %d (refused)" % (pak & 0x0f)
        rows.append(row("entry %d tag %d -> %s.bin @offset" % (i, tag, pname), offset, 32,
                        "src/dialogue.c:480 (e->offset & 31 -> index refused)", size,
                        "GUARDED: whole dialogue index refused (DIALOGUE_INVALID) when misaligned; stream reads sread_open"))
    return rows


# ---------------------------------------------------------------- dcm (DCM1 / DCM2) : src/musicstream.c dcm_parse (byte reads)
def dcm(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] not in (b"DCM1", b"DCM2"):
        return [row("NOT DCM", 0, 1, "src/musicstream.c:9", 0, "magic mismatch")]
    rows = [row("header (le32 byte reads)", 0, 1, "src/musicstream.c:9-30 le32()", 0, "byte reads: align 1")]
    if d[:4] == b"DCM2":
        doff = u32(d, 16)
        rows.append(row("payload start (data_offset, sector rule)", doff, 2048,
                        "src/musicstream.c dcm_parse DCM_OFFSET guard (sector, not SH-4 align)", 0,
                        "GUARDED: refused when not a 2048 multiple; payload is streamed into RAM, not a typed read"))
    else:
        rows.append(row("payload start (DCM1 data at 16)", 16, 1, "src/musicstream.c dcm_parse", 0, "streamed into RAM: align 1"))
    return rows


# ---------------------------------------------------------------- subtitles_*.bin (DCSB) : src/subtitles.c subs_check (rd16/rd32 bytes)
def subtitles(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCSB":
        return [row("NOT DCSB", 0, 1, "src/subtitles.c:46", 0, "magic mismatch")]
    spk, cnt, pool = u16(d, 8), u16(d, 6), u32(d, 12)
    return [
        row("speaker offsets u16 (rd16 bytes)", 16, 1, "src/subtitles.c:20 rd16, :46-56", spk, "byte reads: align 1"),
        row("entries 8 B (rd16/rd32/bytes)", 16 + 2 * spk, 1, "src/subtitles.c:49-60", cnt, "byte reads: align 1"),
        row("pool char[]", 16 + 2 * spk + 8 * cnt, 1, "src/subtitles.c:56", pool, "char: align 1"),
    ]


# ---------------------------------------------------------------- lang_*.bin : DCLT (lang.c) or OST2 (outpost_story.h)
def lang(ctx):
    d = ctx.data
    if len(d) < 12:
        return [row("short file", 0, 1, "src/lang.c:147", 0, "short")]
    if d[:4] == b"OST2":
        ne, nl, pool = u16(d, 4), u16(d, 6), u32(d, 8)
        lines_off = 12 + 16 * ne
        return [
            row("OST2 entries 16 B (byte helpers)", 12, 1, "src/outpost_story.h:45-60 ost_open, ost_u16/ost_u32", ne, "byte reads: align 1"),
            row("OST2 lines 4 B (byte helpers)", lines_off, 1, "src/outpost_story.h:57 ost_open", nl, "byte reads: align 1"),
            row("OST2 pool char[]", pool, 1, "src/outpost_story.h ost_text", 0, "char: align 1"),
        ]
    if d[:4] != b"DCLT":
        return [row("NOT DCLT/OST2", 0, 1, "src/lang.c:149", 0, "magic mismatch")]
    count = u32(d, 4)
    return [
        row("header u32 w[0..2] (typed uint32 *w)", 0, 4, "src/lang.c:148 const uint32_t *w = table", 3,
            "typed u32; table is malloc'd (slot_read lang.c:243): base aligned"),
        row("keys lang_key_t 8 B (typed)", 12, 4, "src/lang.c:152 (w + 3)", count,
            "struct align 4 (u32 hash); table base malloc'd; sizeof 8 (u32, u16, u8 flags, u8 pad)", stride=8),
        row("blob char[]", 12 + 8 * count, 1, "src/lang.c:157", 0, "char: align 1"),
    ]


# ---------------------------------------------------------------- fonts.pak family (DCFT) : src/font.c parse_pak (rd16/rd32 bytes)
def font(ctx):
    d = ctx.data
    if len(d) < 8 or d[:4] != b"DCFT":
        return [row("NOT DCFT", 0, 1, "src/font.c:63", 0, "magic mismatch")]
    count = u32(d, 4)
    if ctx.path.name.startswith("subtitle_font_"):   # one-row subtitle pak (src/subtitles.c row_load :294-300)
        off, ln = u32(d, 12), u32(d, 16)
        return [
            row("one-row DCFT header (rd32 bytes)", 0, 1, "src/subtitles.c:296-298 rd32", 1, "byte reads: align 1"),
            row("row blob at off (rd16 + memcpy atlas)", off, 1, "src/subtitles.c:300-330 (rd16 bytes, memcpy atlas)", 1,
                "byte reads and memcpy: align 1 (pixels memalign(32) on the RAM side)"),
        ]
    rows = [row("font table DCFT entries 12 B (rd32 bytes)", 8, 1, "src/font.c:63-74 rd32", count, "byte reads: align 1")]
    for i in range(count):
        e = 8 + 12 * i
        if e + 12 > len(d):
            break
        fid, off, ln = u32(d, e), u32(d, e + 4), u32(d, e + 8)
        rows.append(row("font %d blob (rd16 bytes, glyphs, atlas)" % fid, off, 1, "src/font.c:33-61 parse_font", 0,
                        "byte reads: align 1; atlas via byte index (font.c:30-32, menu_sink_hud.c)"))
    return rows


# ---------------------------------------------------------------- gallery.pak (DCGP) : src/level.c gallery_pak_open 48258-48273
def gallery_pak(ctx):
    d = ctx.data
    if len(d) < 64 or d[:4] != b"DCGP":
        return [row("NOT DCGP", 0, 1, "src/level.c:48258", 0, "magic mismatch")]
    n = u32(d, 8)
    return [
        row("header DCGP v1 count (read_at to RAM)", 0, 1, "src/level.c:48258-48264 read_at to head[3]", 3, "fread into uint32 head[] in RAM: align 1"),
        row("gallery rows 64 B (read_at to malloc)", 64, 1, "src/level.c:48268 read_at(f,64,gallery_rows)", n,
            "fread into malloc'd gallery_row_t[]: align 1 (struct typed in RAM only)"),
        row("model / texture / anim blobs (read_at offsets)", 0, 1, "src/level.c:2488-2510 upload_texture (memalign tmp)", 0,
            "file offsets read into RAM tmp: align 1; pal8 typed uint32 reads tmp (memalign)"),
    ]


# ---------------------------------------------------------------- gallery_h2sky.bin (DCSK) : src/level.c gallery_h2sky_load 48540-48600 (fread to RAM)
def gallery_h2sky(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCSK":
        return [row("NOT DCSK", 0, 1, "src/level.c:48550", 0, "magic mismatch")]
    return [
        row("head u32[4] (fread to RAM)", 0, 1, "src/level.c:48550 fread", 4, "align 1 on file side"),
        row("texture dims 12 B (fread to RAM)", 16, 1, "src/level.c:48553 fread", u32(d, 8), "fread: align 1"),
        row("texels (fread to memalign px)", 16 + 12 * u32(d, 8), 1, "src/level.c:48556-48560 memalign(32) + fread", 0,
            "fread into memalign(32) buffer: align 1 on file side; pvr_txr_load src aligned"),
        row("part headers 16 B (fread to RAM)", 0, 1, "src/level.c:48578-48590 fread", u32(d, 12), "fread: align 1"),
    ]


# ---------------------------------------------------------------- gallery_shadow_proxy.pak (DCSP) : src/level.c shadow_proxy 7571-7600
def gallery_shadow_proxy(ctx):
    d = ctx.data
    if len(d) < 12 or d[:4] != b"DCSP":
        return [row("NOT DCSP", 0, 1, "src/level.c:7571", 0, "magic mismatch")]
    n = u32(d, 8)
    rows = [row("directory rows 12 B (fread to RAM)", 12, 1, "src/level.c:7578-7585 fread r[12]", n,
                "fread into local u32 array: align 1")]
    for i in range(n):
        e = 12 + 12 * i
        if e + 12 > len(d):
            break
        tag, off_, sz = struct.unpack_from("<3I", d, e)
        rows.append(row("row tag %d (fread to malloc, memcpy parse)" % tag, off_, 1, "src/level.c:7596 fread + shadow_proxy.h:27-40 memcpy", sz,
                        "memcpy parse (shadow_proxy.h:31-40): align 1; directory claims 32 B rows, not checked by the loader"))
    return rows


# ---------------------------------------------------------------- credits_art.pak (DCCA) / story_art.pak (DCSA) : row offset % 32 guard
def _art(ctx, magic, parser_line, reader):
    d = ctx.data
    if len(d) < 16 or d[:4] != magic:
        return [row("NOT %s" % magic.decode(), 0, 1, parser_line, 0, "magic mismatch")]
    count = u32(d, 8)
    start = u32(d, 12)
    rows = [row("header DCxx (rd32 bytes)", 0, 1, parser_line, count, "byte reads: align 1")]
    for i in range(count):
        r = 16 + 40 * i
        if r + 40 > len(d):
            break
        off_, ln = u32(d, r), u32(d, r + 4)
        rows.append(row("picture %d data (chunk memalign 32; pvr_txr_load dst memory+done)" % i, off_, 32,
                        parser_line + " guard row->offset % 32 (refused)", ln,
                        "GUARDED: loader refuses the whole pack when offset % 32; the read itself goes to RAM"))
    rows.append(row("rows 40 B (rd16/rd32 bytes)", 16, 1, parser_line, count, "byte reads: align 1"))
    return rows


def credits_art(ctx):
    return _art(ctx, b"DCCA", "src/credits_art.c:38 (refuse on offset%32)", None)


def story_art(ctx):
    return _art(ctx, b"DCSA", "src/outpost_story_art.c:34 (refuse on offset%32)", None)


# ---------------------------------------------------------------- scene.bin (DCS1) : src/scene.c scene_init 255-325 (fread to RAM only)
def scene(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCS1":
        return [row("NOT DCS1", 0, 1, "src/scene.c:255", 0, "magic mismatch")]
    return [
        row("header u32[4] (fread to RAM)", 0, 1, "src/scene.c:260 read_exact(header)", 4, "fread: align 1"),
        row("camera steps (fread to steps[] RAM)", 16, 1, "src/scene.c:271", 0, "fread into RAM: align 1"),
        row("textures (read_texture memalign 32)", 0, 1, "src/scene.c:73-82 memalign(32)", 0, "fread: align 1; pvr_txr_load src aligned"),
        row("parts vertex/index (fread to malloc)", 0, 1, "src/scene.c:300-307 malloc + fread", 0, "fread into malloc'd RAM: align 1"),
        row("tail DCFL/DCSH/DCGL (fread)", 0, 1, "src/scene.c:314-322", 0, "magic read by fread: align 1"),
    ]


# ---------------------------------------------------------------- logo.argb / logo_title.argb (DCLG) : src/scene.c load_logo 150-160
def logo(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"DCLG":
        return [row("NOT DCLG", 0, 1, "src/scene.c:150", 0, "magic mismatch")]
    return [
        row("header u16[6] (fread to RAM uint16 h[6])", 4, 1, "src/scene.c:156 read_exact(h)", 6, "fread into RAM array: align 1 on file side"),
        row("palette u16[] (fread to RAM pal[256])", 16, 1, "src/scene.c:157 read_exact(pal)", 0, "fread into RAM array: align 1 on file side"),
        row("texels (memalign 32 pixels)", 16, 1, "src/scene.c:161-165 memalign(32)", 0, "fread: align 1; pvr_txr_load src aligned"),
    ]


# ---------------------------------------------------------------- difficulty.argb (DIF1) : src/main.c difficulty_icons_load, src/menu_icons.h:30-40
def difficulty(ctx):
    d = ctx.data
    if len(d) < 12 or d[:4] != b"DIF1":
        return [row("NOT DIF1", 0, 1, "src/menu_icons.h:22", 0, "magic mismatch")]
    return [
        row("header bytes (blob[0..11])", 0, 1, "src/menu_icons.h:22-25 byte reads", 0, "byte reads: align 1"),
        row("icon texels ARGB4444 uint16 (out->pixels = blob + 12)", 12, 2,
            "src/menu_icons.h:38 typed uint16 (blob must be 2 B aligned: main.c:237 static uint16 blob[])", 4 * 32 * 35,
            "typed uint16: align 2 (the loader refuses an odd blob, menu_icons.h:32)", stride=2),
    ]


# ---------------------------------------------------------------- devmode.bin (RELS / DEVM), image.bin (DCEI)
def devmode(ctx):
    return [row("first 4 bytes (fopen read)", 0, 1, "src/level.c:3294 / src/main.c:539 / src/disc_prompt.c:158", 0, "byte compare: align 1")]


def image_marker(ctx):
    d = ctx.data
    if len(d) < 8 or d[:6] != b"DCEIMG":
        return [row("NOT DCEIMG", 0, 1, "src/disc_swap.c:42", 0, "magic mismatch")]
    return [row("marker bytes (disc_image_parse)", 0, 1, "src/disc_swap.c:42-52 byte reads", 0, "byte reads: align 1")]


# ---------------------------------------------------------------- outpost_voice.bin (DCOV) : src/outpost_voice.c ov_parse 42-65
def outpost_voice(ctx):
    d = ctx.data
    if len(d) < 20 or d[:4] != b"DCOV":
        return [row("NOT DCOV", 0, 1, "src/outpost_voice.c:42", 0, "magic mismatch")]
    n = u32(d, 8)
    return [
        row("header 20 B (rd32 memcpy)", 0, 1, "src/outpost_voice.c:24,42-46", 0, "memcpy: align 1"),
        row("voice records (memcpy + rd32 memcpy)", 20, 1, "src/outpost_voice.c:50-63", n, "memcpy: align 1"),
    ]


# ---------------------------------------------------------------- raw pak / pcm / streams with no header
def raw(ctx):
    return [row("raw bytes (no header, read by KOS or entry offset)", 0, 1, "src/audio.c:114 snd_sfx_load_ex / src/dialogue.c raw_view", 0,
                "no typed access in our code: align 1 (KOS snd_sfx_load_ex loads the file, not checked)")]


# ---------------------------------------------------------------- video <map>/video/*.vqv (DCVV) : src/video.c open_movie 43-62
def vqv(ctx):
    d = ctx.data
    if len(d) < 32 or d[:4] != b"DCVV":
        return [row("NOT DCVV", 0, 1, "src/video.c:52", 0, "magic mismatch")]
    frames, fps, side, fb = u32(d, 4), u32(d, 8), u32(d, 12), u32(d, 16)
    return [
        row("header u32[8] (fread to RAM head[])", 0, 1, "src/video.c:52 fread head", 8, "fread into RAM: align 1"),
        row("frames (fread to memalign(32) buffer)", 32, 1, "src/video.c:138 fread(buffer)", frames,
            "fseek 32 + f*frame_bytes; fread into memalign(32) buffer: align 1 on file side"),
    ]


# ---------------------------------------------------------------- outpost_lines.bin (OLN1) : src/outpost_chat.h oct_img_open 105-119 (byte helpers only)
def outpost_lines(ctx):
    d = ctx.data
    if len(d) < 12 or d[:4] != b"OLN1":
        return [row("NOT OLN1", 0, 1, "src/outpost_chat.h:105", 0, "magic mismatch")]
    count = u16(d, 4)
    pool = u32(d, 8)
    return [
        row("header 12 B (byte helpers: count u16 @4, pool u32 @8)", 0, 1, "src/outpost_chat.h:108-111 oct_img_open", 0, "byte reads: align 1"),
        row("records 8 B (oct_u24 / byte keys)", 12, 1, "src/outpost_chat.h:113-116 oct_rec", count,
            "byte reads: align 1 (key r[0..1], text offset u24 at r[5..7])", stride=8),
        row("pool char[] (oct_rec_text)", pool, 1, "src/outpost_chat.h:121 oct_rec_text", 0, "char: align 1"),
    ]


# ---------------------------------------------------------------- outpost_roster.bin (OPRS) : src/outpost_roster_data.h opr_parse 110-140 (byte helpers only)
def outpost_roster(ctx):
    d = ctx.data
    if len(d) < 16 or d[:4] != b"OPRS":
        return [row("NOT OPRS", 0, 1, "src/outpost_roster_data.h:115", 0, "magic mismatch")]
    rows_n, row_bytes = d[5], d[6]
    off, size = u32(d, 8), u32(d, 12)
    return [
        row("header 16 B (magic, version, count, row size, strings)", 0, 1, "src/outpost_roster_data.h:115-117 byte compares", 0, "byte reads: align 1"),
        row("rows 40 B (opr_get16 / opr_get32 byte helpers, copied to opr_row_t[] in RAM)", 16, 1,
            "src/outpost_roster_data.h:118-131 (p = d + 16 + i*40)", rows_n,
            "byte reads: align 1 (the struct is built in RAM, not cast)", stride=row_bytes),
        row("card string pool (NUL terminated, text_off u16 into it)", off, 1, "src/outpost_roster_data.h:132-139 (s = d + off + text_off)", 0,
            "char: align 1; size %d" % size),
    ]


# ---------------------------------------------------------------- not in the disc corpus: listed only
def skip_note(ctx):
    return [row("skipped by brief", 0, 1, "footstep.c / matfx.c (harness-covered)", 0, "footsteps.bin, matfx.bin: not checked")]


CHECKS = [
    (r"(^|/)sfx/sfx_index\.bin$", sfx_index),
    (r"(^|/)sfx/sfx_(?!index\.bin$)[^/]+\.bin$", sfx_group),
    (r"(^|/)sfx/ambient\.bin$", ambient),
    (r"(^|/)sfx/aivox\.bin$", aivox),
    (r"(^|/)sfx/sfxuse\.bin$", sfxuse),
    (r"(^|/)sfx/vehfx\.bin$", vehfx),
    (r"(^|/)sfx/vehsfx\.bin$", vehsfx),
    (r"(^|/)sfx/(footsteps|matfx)\.bin$", skip_note),
    (r"(^|/)sfx/outpost_voice\.bin$", outpost_voice),
    (r"(^|/)(audio|ffmusic)/dialogue_index\.bin$", dialogue_index),
    (r"(^|/)(audio|ffmusic)/(dialog|music|cutscene)\.bin$", raw),
    (r"(^|/)outpost_lines\.bin$", outpost_lines),
    (r"(^|/)outpost_roster\.bin$", outpost_roster),
    (r"(^|/)outpost_story\.bin$", lang),   # OST2 (outpost_story.h ost_open), the same branch as lang_*_story.bin
    (r"(^|/)(credits|dce_[^/]+|gallery_(ending|h2theme|long|night|opening))\.dcm$", dcm),
    (r"(^|/)music\.dat$", dcm),
    (r"(^|/)subtitles_[^/]+\.bin$", subtitles),
    (r"(^|/)lang_[^/]+\.bin$", lang),
    (r"(^|/)(fonts|dossier_fonts[^/]*|hud_fonts_[^/]+|subtitle_font_[^/]+|ja_[a-z]+)\.pak$", font),   # ja_<group>.pak: the Japanese pause page groups (lang.c lang_pause_pak), DCFT read by menu_hud_dossier_open
    (r"(^|/)gallery\.pak$", gallery_pak),
    (r"(^|/)gallery_h2sky\.bin$", gallery_h2sky),
    (r"(^|/)gallery_shadow_proxy\.pak$", gallery_shadow_proxy),
    (r"(^|/)credits_art\.pak$", credits_art),
    (r"(^|/)story_art\.pak$", story_art),
    (r"(^|/)scene\.bin$", scene),
    (r"(^|/)logo(_title)?\.argb$", logo),
    (r"(^|/)difficulty\.argb$", difficulty),
    (r"(^|/)devmode\.bin$", devmode),
    (r"(^|/)image\.bin$", image_marker),
    (r"(^|/)(back|cursor|forward)\.pcm$", raw),
    (r"(^|/)video/[^/]+\.vqv$", vqv),
]
