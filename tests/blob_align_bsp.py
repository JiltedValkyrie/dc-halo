"""BSP-side baked files, one family (#491 alignment checker). READ-ONLY checker, no fixes.

Formats covered (loader = the C reader that decides what is read through a typed pointer):
  .dcb  DCBS (level.c load_assets 4065-4180, 4110-4176, texanim 1137-1150)
  .dcv  DCPV + DCLF (level.c 4337-4365)   fread only
  .dco  DCO2 / DCOW (level.c 4366-4387)   fread only
  .dcn  DCNC (level.c 4388-4403)          fread only
  .dcw  DCWT (water.h water_parse 46-61, level.c water_load 474)  typed pointers
  .dcf  DCPF (planarfog.h planarfog_parse 65-80, level.c pfog_load 449)  typed pointers (not in the brief, included: BSP-side)
  .dlu  DCLU (lmlayer.h lmlayer_header, level.c lm_layer_load 6182-6200)  fread only
  .pl   DCPL (level.c load_models 12244-12432, keep_build_set 44076)  byte / memcpy reads only
  .att  DCAT (fx.c fx_emitters_parse 497-530, level.c att_load 24222)  typed pointers
  .h2bm DCBM (level.c h2_arena_textures_prepare 3981-4006)  fread only

  .dcc  DCCB collision (collision.c coll_load 122-165; DCC_SHEET 80 B, planes 16 aligned)
  .dcm  DCMF bipmove tables (bipmove.c init_tables 235-306, vgather 273-279, phys rows actor_mover.c 244-260)
  .dyl  DCDL dynamic lights (dynlight.c 46-170; only lit_shaders is a typed u32 read)
  .dcl  DCOL object light grid (objlight.c 47-100; byte accessors, align 1)
  .vis  DCVS chunk visibility (chunkvis.c 16-56; column u32, band float[2], bits u32)
Root-level .dcm files (DCM1 / DCM2 magic, not DCMF) are not this family: no checker here matches them.

Table.align = bytes the element type needs on SH-4 when the loader casts a file-buffer pointer to it (max member alignment).
Sizes and alignments of the structs are compile-checked with sh-elf-gcc (types_*.h, t_types*.c in this folder).
fread() into a malloc / stack buffer is NOT a typed cast of the file bytes: those rows get align 1 and a note.
"""
import struct

from blob_align_lib import Table

U32 = lambda d, o: struct.unpack_from("<I", d, o)[0]


def _dcb_counts(ctx):
    """counts[7] of the same-stem .dcb (the loader checks the side files against it). None when that file is not there."""
    p = ctx.path.with_suffix(".dcb")
    if not p.is_file():
        return None
    d = p.read_bytes()
    if len(d) < 36 or d[:4] != b"DCBS":
        return None
    return struct.unpack_from("<7I", d, 8)


def _row(rows, name, off, align, loader, count=0, note="", read=True, stride=0):
    if not read:
        align, stride, note = 1, 0, (note + "; " if note else "") + "not read (loader rule)"
    rows.append(Table(name=name, offset=off, align=align, loader=loader, count=count, note=note, stride=stride))


def _odd_pred(secs, n=None):
    """secs: dicts with start, length, align, name, read. For each 32-bit section that follows an odd-length section (its end not a
    multiple of 4), note the gap in that section's row. Returns the number of such pairs (all of them with the actual offsets)."""
    if n is not None:
        for s in secs:
            if s["read"] and s["length"] > 0 and s["start"] + s["length"] > n:
                end_at = s["start"] + s["length"]
                s["note"] = (s.get("note", "") + "; " if s.get("note") else "") + f"PAST EOF: ends {end_at} > file {n}"
    real = sorted((s for s in secs if s["read"] and s["length"] > 0), key=lambda s: s["start"])
    pairs = 0
    for prev, nxt in zip(real, real[1:]):
        end = prev["start"] + prev["length"]
        if end % 4 and nxt["align"] >= 4:
            pairs += 1
            nxt["note"] = (nxt.get("note", "") + "; " if nxt.get("note") else "") + \
                f"preceded by odd-length {prev['name']} (ends {end}, mod 4 = {end % 4}), gap {nxt['start'] - end} B"
    return pairs


def _emit(rows, secs):
    for s in secs:
        _row(rows, s["name"], s["start"], s["align"], s["loader"], s.get("count", 0), s.get("note", ""), s["read"], s.get("stride", 0))


# ---------------------------------------------------------------- .dcb  (DCBS, render BSP)
def check_dcb(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 8 or d[:4] != b"DCBS":
        return [Table("magic DCBS", 0, 1, "src/level.c:4110", note=f"magic {d[:4]!r}: loader refuses")]
    ver = U32(d, 4)
    rows.append(Table("header version u32", 4, 4, "src/level.c:4110,4123", count=1))
    rows.append(Table("header counts[7] (memcpy)", 8, 1, "src/level.c:4125", count=7))
    rows.append(Table("header offsets[7] (memcpy)", 64, 1, "src/level.c:4126", count=7))
    rows.append(Table("header start_pos[4] (memcpy)", 92, 1, "src/level.c:4127", count=4))
    counts = struct.unpack_from("<7I", d, 8)
    offs = struct.unpack_from("<7I", d, 64)
    refused = []
    if not (2 <= ver <= 8):
        refused.append(f"version {ver} refused (level.c:4110)")
    if ver == 8 and n < 160:
        refused.append("v8 under 160 B")
    secs = []
    names = ["materials", "clusters", "chunks", "vertices", "indices", "portals", "portal_verts"]
    esz = [16, 32, 48, 32, 2, 28, 4]
    align = [4, 4, 4, 4, 2, 4, 4]
    lline = [4130, 4131, 4132, 4133, 4146, 4147, 4148]
    if ver == 8:  # packed vertices: bsp_vpack_t 20 B (u32 argb: align 4), read through bsp_unpack (level.c 4142)
        esz[3], lline[3], names[3] = 20, 4142, "vertices (vpack 20 B)"
    for k in range(7):
        if offs[k] & 3:
            refused.append(f"section {k} at {offs[k]} not 4 aligned (level.c:4128-4129 guard, refused)")
        secs.append(dict(name=names[k], start=offs[k], length=counts[k] * esz[k], align=align[k], count=counts[k],
                         loader=f"src/level.c:{lline[k]}", read=True, stride=esz[k],
                         note="" if not (offs[k] & 3) else "GUARD: loader refuses"))
    # optional blobs, with the loader's own acceptance rules
    det_off, det_n = U32(d, 108), U32(d, 112)
    det_ok = ver >= 5 and det_off and not (det_off & 3) and det_n == counts[0] and det_off <= n and n - det_off >= det_n * 40
    secs.append(dict(name="detail_layers (2 x 20 B per material)", start=det_off, length=det_n * 40, align=4, count=det_n,
                     loader="src/level.c:4165", read=bool(det_ok), note="guard level.c:4163", stride=40))
    env_off, env_n = U32(d, 116), U32(d, 120)
    env_ok = ver >= 6 and env_off and not (env_off & 3) and env_n == counts[0] and env_off <= n and n - env_off >= env_n * 40
    secs.append(dict(name="world_env (40 B per material)", start=env_off, length=env_n * 40, align=4, count=env_n,
                     loader="src/level.c:4175", read=bool(env_ok), note="guard level.c:4173", stride=40))
    tx_off, tx_n = U32(d, 128), U32(d, 132)
    tx_ok = ver >= 7 and n >= 136 and tx_n and tx_n < 0xFF and tx_off >= 160 and not (tx_off & 3) and tx_off <= n and (n - tx_off) // 80 >= tx_n
    secs.append(dict(name="texanim records (80 B, memcpy)", start=tx_off, length=tx_n * 80, align=1, count=tx_n,
                     loader="src/level.c:1150", read=bool(tx_ok), note="texanim_read is memcpy (texanim.h:113); guard level.c:1141"))
    if ver == 8:
        row_off, row_n, vbytes = U32(d, 136), U32(d, 140), U32(d, 144)
        rows.append(Table("vpack header @136/140/144 (memcpy)", 136, 1, "src/level.c:4137", count=3))
        cp_ok = vbytes == 20 and row_n == counts[2] and not (row_off & 3) and row_off <= n and (n - row_off) // 16 >= row_n
        secs.append(dict(name="cpack chunk rows (16 B)", start=row_off, length=row_n * 16, align=4, count=row_n,
                         loader="src/level.c:4143", read=bool(cp_ok), note="guard level.c:4138 (row_off & 3)", stride=16))
    _odd_pred(secs, n)
    _emit(rows, secs)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/level.c:4110-4129", note=r))
    return rows


# ---------------------------------------------------------------- .dcv  (DCPV + DCLF, PVS)
def check_dcv(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if d[:4] != b"DCPV" or n < 12:
        return [Table("magic DCPV", 0, 1, "src/level.c:4342", note="not DCPV: no PVS")]
    cnt, words = U32(d, 4), U32(d, 8)
    rows.append(Table("header DCPV count, words (fread)", 0, 1, "src/level.c:4341-4342", count=3))
    cnts = _dcb_counts(ctx)
    ok = cnts is not None and cnt == cnts[1] and cnt <= 256 and words == (cnt + 31) // 32
    if cnts is None:
        rows.append(Table("same-stem .dcb missing: counts unknown", 0, 1, "src/level.c:4342", note="cannot apply cluster-count rule"))
    secs = [dict(name="pvs words (fread)", start=12, length=cnt * words * 4, align=1, count=cnt * words,
                 loader="src/level.c:4343", read=ok)]
    dclf = 12 + cnt * words * 4
    secs.append(dict(name="DCLF header (fread into stack u32[2])", start=dclf, length=8, align=1, count=2,
                     loader="src/level.c:4347", read=ok and dclf + 8 <= n))
    lcount = U32(d, dclf + 4) if dclf + 8 <= n else 0
    secs.append(dict(name="leaf clusters u16 (fread into malloc)", start=dclf + 8, length=lcount * 2, align=1, count=lcount,
                     loader="src/level.c:4350", read=ok and 0 < lcount <= 65536 and dclf + 8 <= n and d[dclf:dclf + 4] == b"DCLF"))
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .dco  (DCO2 / DCOW owners)
def check_dco(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 8 or d[:4] not in (b"DCO2", b"DCOW"):
        return [Table("magic DCO2/DCOW", 0, 1, "src/level.c:4370-4375", note="neither magic: no owners")]
    cnt = U32(d, 4)
    rows.append(Table("header count (fread)", 4, 1, "src/level.c:4370-4374", count=1))
    cnts = _dcb_counts(ctx)
    base_ok = cnts is not None and cnt == cnts[2]
    if cnts is None:
        rows.append(Table("same-stem .dcb missing: counts unknown", 0, 1, "src/level.c:4374", note="cannot apply chunk-count rule"))
    if d[:4] == b"DCO2":
        secs = [dict(name="owner records DCO2 (32 B, fread)", start=8, length=cnt * 32, align=1, count=cnt,
                     loader="src/level.c:4375", read=base_ok)]
    else:
        secs = [dict(name="owner records DCOW (8 B, fread)", start=8, length=cnt * 8, align=1, count=cnt,
                     loader="src/level.c:4378", read=base_ok and cnts is not None and cnts[1] <= 64)]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .dcn  (DCNC cones)
def check_dcn(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 8 or d[:4] != b"DCNC":
        return [Table("magic DCNC", 0, 1, "src/level.c:4397", note="not DCNC: no cones")]
    cnt = U32(d, 4)
    rows.append(Table("header count (fread)", 4, 1, "src/level.c:4397", count=1))
    cnts = _dcb_counts(ctx)
    ok = cnts is not None and cnt == cnts[2] and 0 < cnt <= 0xFFFF
    if cnts is None:
        rows.append(Table("same-stem .dcb missing: counts unknown", 0, 1, "src/level.c:4397", note="cannot apply chunk-count rule"))
    secs = [dict(name="cone records float[10] (40 B, fread)", start=8, length=cnt * 40, align=1, count=cnt,
                 loader="src/level.c:4398", read=ok)]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .dcw  (DCWT water fog planes)
def check_dcw(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 16 or d[:4] != b"DCWT":
        return [Table("magic DCWT", 0, 1, "src/water.h:48", note="not DCWT: loader refuses")]
    ver, h1, h2 = U32(d, 4), U32(d, 8), U32(d, 12)
    rows.append(Table("header version, plane count, region count (memcpy)", 4, 1, "src/water.h:48-50", count=3))
    ok = ver == 2 and h1 <= 4096 and h2 <= 4096 and 16 + 24 * h1 + 8 * h2 <= n
    secs = [
        dict(name="planes water_plane_t (24 B)", start=16, length=24 * h1, align=4, count=h1,
             loader="src/water.h:55", read=ok, stride=24),
        dict(name="regions water_region_t (8 B)", start=16 + 24 * h1, length=8 * h2, align=4, count=h2,
             loader="src/water.h:56", read=ok, stride=8),
    ]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .dcf  (DCPF planar fog)
def check_dcf(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 32 or d[:4] != b"DCPF":
        return [Table("magic DCPF", 0, 1, "src/planarfog.h:66", note="not DCPF: loader refuses")]
    ver, h1, h2, h3 = U32(d, 4), U32(d, 8), U32(d, 12), U32(d, 16)
    rows.append(Table("header version, plane, region, fog count (memcpy)", 4, 1, "src/planarfog.h:66-69", count=4))
    need = 32 + 20 * h1 + 4 * h2 + 32 * h3
    ok = ver == 1 and h1 <= 4096 and h2 <= 4096 and h3 <= 4096 and need <= n
    reg = 32 + 20 * h1
    secs = [
        dict(name="planes planarfog_plane_t (20 B)", start=32, length=20 * h1, align=4, count=h1,
             loader="src/planarfog.h:73", read=ok, stride=20),
        dict(name="region_fog u32 (4 B)", start=reg, length=4 * h2, align=4, count=h2,
             loader="src/planarfog.h:74", read=ok, stride=4),
        dict(name="fogs planarfog_fog_t (32 B)", start=reg + 4 * h2, length=32 * h3, align=4, count=h3,
             loader="src/planarfog.h:75", read=ok, stride=32),
    ]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .dlu  (DCLU lightmap uv)
def check_dlu(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 16 or d[:4] != b"DCLU":
        return [Table("magic DCLU", 0, 1, "src/lmlayer.h:29", note="not DCLU: no lightmap layer")]
    ver, cnt = U32(d, 4), U32(d, 8)
    gain = struct.unpack_from("<f", d, 12)[0]
    rows.append(Table("header version, count, gain (memcpy)", 4, 1, "src/lmlayer.h:31-33", count=3))
    cnts = _dcb_counts(ctx)
    ok = cnts is not None and ver == 1 and cnt == cnts[3] and n - 16 >= cnt * 4 and (0.0 < gain <= 1.0)
    if cnts is None:
        rows.append(Table("same-stem .dcb missing: counts unknown", 0, 1, "src/level.c:6191", note="cannot apply vertex-count rule"))
    secs = [dict(name="lightmap uv pairs u16 x2 per vertex (4 B, fread)", start=16, length=cnt * 4, align=1, count=cnt,
                 loader="src/level.c:6192", read=ok)]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .pl  (DCPL placements, 48 B rows)
def check_pl(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 8 or d[:4] != b"DCPL":
        return [Table("magic DCPL", 0, 1, "src/level.c:12247", note="not DCPL: no placements")]
    cnt = U32(d, 4)
    rows.append(Table("header count (read_at into u32[2])", 4, 1, "src/level.c:12247", count=1))
    ok = cnt <= 4096 and n == 8 + 48 * cnt
    if not ok:
        rows.append(Table("size rule", 0, 1, "src/level.c:12248,12427", note=f"size {n} != 8 + 48*{cnt}: rejected"))
    secs = [dict(name="placement rows 48 B (byte / memcpy reads)", start=8, length=48 * cnt, align=1, count=cnt,
                 loader="src/level.c:12252,12432", read=ok)]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


# ---------------------------------------------------------------- .att  (DCAT attachment emitters)
ATT_NAMES = ["sprites", "seqs", "keys", "tstates", "gens", "events", "effects", "insts", "locs", "points", "funcs", "parts"]
ATT_SIZE = [24, 4, 84, 56, 192, 28, 20, 52, 4, 48, 64, 12]
ATT_ALIGN = [4, 2, 4, 4, 4, 4, 4, 4, 2, 4, 1, 4]   # max member alignment (funcs is a byte array: objfunc records)


def check_att(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 104 or d[:4] != b"DCAT":
        return [Table("magic DCAT", 0, 1, "src/fx.c:508", note="not DCAT: no emitters")]
    ver = U32(d, 4)
    rows.append(Table("header magic/version/section table (memcpy)", 0, 1, "src/fx.c:510", count=12))
    ver_ok = ver == 2
    if not ver_ok:
        rows.append(Table("version", 4, 1, "src/fx.c:512-513", note=f"version {ver} refused"))
    refuse, table = [], []
    for s in range(12):
        off, cnt = U32(d, 8 + 8 * s), U32(d, 12 + 8 * s)
        table.append((off, cnt))
        if off & 3:
            refuse.append(f"{ATT_NAMES[s]} at {off} not 4 aligned (fx.c:518 guard, -4)")
        if off + cnt * ATT_SIZE[s] > n or cnt > 0xFFFF:
            refuse.append(f"{ATT_NAMES[s]} past EOF or count > 65535 (fx.c:518)")
    secs = []
    for s, (off, cnt) in enumerate(table):
        secs.append(dict(name=f"att {ATT_NAMES[s]} ({ATT_SIZE[s]} B)", start=off, length=cnt * ATT_SIZE[s], align=ATT_ALIGN[s],
                         count=cnt, loader="src/fx.c:523-525", read=ver_ok and not refuse,
                         note="guard src/fx.c:518", stride=ATT_SIZE[s]))
    _odd_pred(secs, n)
    _emit(rows, secs)
    for r in refuse:
        rows.append(Table("REFUSED by loader", 0, 1, "src/fx.c:518", note=r))
    return rows


# ---------------------------------------------------------------- .h2bm  (DCBM Halo 2 arena textures)
def check_h2bm(ctx):
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 8 or d[:4] != b"DCBM":
        return [Table("magic DCBM", 0, 1, "src/level.c:3993", note="not DCBM: untextured")]
    cnt = U32(d, 4)
    rows.append(Table("header magic/count (read_at into u32[2])", 0, 1, "src/level.c:3991-3993", count=2))
    ok = 1 <= cnt <= 256 and n >= 8 + 32 * cnt
    secs = [dict(name="pak_texture entries 32 B (fread into malloc)", start=8, length=32 * cnt, align=1, count=cnt,
                 loader="src/level.c:3999", read=ok)]
    _odd_pred(secs, n)
    _emit(rows, secs)
    return rows


def _same(ctx, ext):
    """bytes of the same-stem file (bsp/<name><ext>), None when it is not there"""
    p = ctx.path.with_suffix(ext)
    return p.read_bytes() if p.is_file() else None


def _rng(off, length, n):
    """the loader's range_ok: off and off + length inside the file"""
    return off <= n and length <= n - off


# ---------------------------------------------------------------- .dcc  (DCCB collision: nodes, planes, sheets)
DCC_SHEET_BYTES = 80   # collision.c sheet_t: a[3] u[3] v[3] (36) + plane_t (16) + lo[3] hi[3] (24) + pad (4)


def check_dcc(ctx):
    """coll_load (collision.c:122-165): DCCB | version 2..4 | node count | plane count | nodes (12 B, at 16) | planes (16 B, at 16 + node bytes
    rounded to 16) | v3/v4: u32 sheet count, sheets (80 B) | v4: plane_material u8[plane count] padded to 4."""
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 16 or d[:4] != b"DCCB":
        return [Table("magic DCCB", 0, 1, "src/collision.c:122-132", note="not DCCB: coll_load refuses")]
    ver, nn, npl = U32(d, 4), U32(d, 8), U32(d, 12)
    rows.append(Table("header version, node count, plane count (u32 typed reads)", 4, 4, "src/collision.c:132-136", count=3))
    refused = []
    if ver not in (2, 3, 4):
        refused.append(f"version {ver} refused (collision.c:132)")
    if not nn or not npl:
        refused.append("zero node or plane count (collision.c:137 refuses)")
    planes_off = 16 + ((nn * 12 + 15) & ~15)
    base = planes_off + npl * 16
    if base > n:
        refused.append(f"nodes + planes end {base} past the file {n} (collision.c:137)")
    ok = not refused
    secs = [
        dict(name="nodes node_t {plane, back, front} (12 B)", start=16, length=12 * nn, align=4, count=nn,
             loader="src/collision.c:158", read=ok, stride=12),
        dict(name="planes plane_t (16 B, 16 aligned for FIPR)", start=planes_off, length=16 * npl, align=16, count=npl,
             loader="src/collision.c:159", read=ok, stride=16),
    ]
    if ver == 2 and base != n:
        refused.append(f"v2 file: base {base} != size {n} (collision.c:150-151)")
    if ver >= 3 and ok and base + 16 <= n:
        cnt = U32(d, base)   # memcpy at collision.c:145
        tail = ((npl + 3) & ~3) if ver == 4 else 0
        rest = n - base - 16 - tail
        sheets_ok = rest >= 0 and rest == cnt * DCC_SHEET_BYTES and cnt <= rest // DCC_SHEET_BYTES
        if not sheets_ok:
            refused.append(f"sheet count {cnt} does not fit the file: {rest} B after base (collision.c:145-146)")
        rows.append(Table("sheet count u32 (memcpy)", base, 1, "src/collision.c:145", count=1))
        secs.append(dict(name="sheets sheet_t (80 B)", start=base + 16, length=cnt * DCC_SHEET_BYTES, align=4, count=cnt,
                         loader="src/collision.c:148", read=sheets_ok, stride=DCC_SHEET_BYTES))
        if ver == 4:
            secs.append(dict(name="plane_material u8 per plane (byte)", start=base + 16 + cnt * DCC_SHEET_BYTES, length=npl, align=1,
                             count=npl, loader="src/collision.c:151", read=sheets_ok))
    elif ver >= 3 and ok:
        refused.append("v3/v4 file ends before its sheet count (collision.c:139-140)")
    _odd_pred(secs, n)
    _emit(rows, secs)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/collision.c:122-165", note=r))
    return rows


# ---------------------------------------------------------------- .dcm  (DCMF bipmove tables, OpenCE mover)
DCM_FIELDS = ["VERSION", "DCC_NODES", "DCC_PLANES", "LEAVES", "SURFACES", "VERTICES", "FILE_SIZE", "VMODE", "NX", "NY", "NZ", "BITS",
              "OFF_AXIS", "OFF_VERT", "OFF_VSURF", "OFF_SDIR", "OFF_SBITS", "SBIT_COUNT", "OFF_LDIR", "OFF_LBITS", "LBIT_COUNT",
              "OFF_BREAKABLE", "BREAKABLE_COUNT", "OFF_CLIMB", "CLIMB_COUNT", "OFF_PHYS", "PHYS_BYTES", "OFF_NEIGH", "NEIGH_COUNT"]   # bipmove.c:208-210 enum
H = {k: i for i, k in enumerate(DCM_FIELDS)}
DCM_HEADER_WORDS = 31   # bipmove.c:207
PHYS_HEAD = 16          # bipmove.c:211
PHYS_PLAYER_BYTES = 72  # actor_mover.c:47: 17 player floats + global gravity (= 4 * PHYS_PLAYER_FLOATS of bipmove.c:212, 18 words)


def check_dcm(ctx):
    """bipmove_init_tables (bipmove.c:235-306) and amove_load's phys rows (actor_mover.c:244-260). Header: DCMF, then 31 u32 words at 4."""
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 4 + 4 * DCM_HEADER_WORDS or d[:4] != b"DCMF":
        return [Table("magic DCMF", 0, 1, "src/bipmove.c:238-241", note="not DCMF: bipmove refuses")]
    h = [U32(d, 4 + 4 * i) for i in range(DCM_HEADER_WORDS)]
    rows.append(Table("header h[0..30] (rd32 / memcpy)", 4, 1, "src/bipmove.c:243-245", count=DCM_HEADER_WORDS))
    refused = []
    if h[H["VERSION"]] != 2:
        refused.append(f"version {h[H['VERSION']]} != 2 (bipmove.c:246)")
    if h[H["FILE_SIZE"]] != n:
        refused.append(f"FILE_SIZE {h[H['FILE_SIZE']]} != file {n} (bipmove.c:246)")
    dcc = _same(ctx, ".dcc")
    if dcc is None or dcc[:4] != b"DCCB":
        rows.append(Table("same-stem .dcc missing: node / plane counts unknown", 0, 1, "src/bipmove.c:246", note="cannot apply the DCC count rule"))
    elif h[H["DCC_NODES"]] != U32(dcc, 8) or h[H["DCC_PLANES"]] != U32(dcc, 12):
        refused.append("DCC node / plane counts differ from the same-stem .dcc (bipmove.c:246)")
    if h[H["VMODE"]] > 1:
        refused.append("vmode > 1 (bipmove.c:249-250)")
    bx, by, bz = h[H["BITS"]] & 255, (h[H["BITS"]] >> 8) & 255, (h[H["BITS"]] >> 16) & 255
    if bx > 16 or by > 16 or bz > 16:
        refused.append("bit widths > 16 (bipmove.c:250)")
    nv, nxs, nys, nzs = h[H["VERTICES"]], h[H["NX"]], h[H["NY"]], h[H["NZ"]]
    if h[H["VERTICES"]] > 0x8000 or h[H["SURFACES"]] > 0xFFFF:
        refused.append("vertex / surface counts over the loader limits (bipmove.c:246-247)")
    vmode = h[H["VMODE"]]
    if vmode == 0:
        axis_n = nxs + nys + nzs
        ax_ok = _rng(h[H["OFF_AXIS"]], 4 * axis_n, n) and not ((h[H["OFF_AXIS"]] | h[H["OFF_VERT"]]) & 3) and \
            _rng(h[H["OFF_VERT"]], (nv * (bx + by + bz) + 7) // 8, n)
        if not ax_ok:
            refused.append("axis / vert range or 4 byte alignment (bipmove.c:259-261)")
        _row(rows, "axis_x / axis_y / axis_z float table", h[H["OFF_AXIS"]], 4, "src/bipmove.c:262", count=axis_n, stride=4, read=ax_ok)
        w = bx + by + bz
        vg = 0
        if h[H["OFF_VERT"]] % 4 == 0 and bx >= 1 and by >= 1 and bz >= 1 and 3 <= w <= 48 and \
                _rng(h[H["OFF_VERT"]], 4 * ((nv * w + 31) // 32), n):   # bipmove.c:273-277
            vg = 1 if w <= 31 else 2
        if vg:
            _row(rows, f"vert_bits vmode 0 bit-packed rows, gather vgather {vg} (32-bit words)", h[H["OFF_VERT"]], 4, "src/bipmove.c:759-761",
                 count=nv, stride=0, read=ax_ok, note=f"w = {w} bits per vertex; the gather reads 4 byte words at the aligned base (guard bipmove.c:275)")
        else:
            _row(rows, "vert_bits vmode 0 bit-packed rows, byte reader", h[H["OFF_VERT"]], 1, "src/bipmove.c:377", count=nv, stride=0,
                 read=ax_ok, note=f"no gather: w = {w}")
    else:
        v_ok = _rng(h[H["OFF_VERT"]], 12 * nv, n) and not (h[H["OFF_VERT"]] & 3)   # bipmove.c:263-264
        if not v_ok:
            refused.append("vmode 1 float table range or 4 byte alignment (bipmove.c:263-264)")
        _row(rows, "vert_bits vmode 1 float x,y,z (12 B), gather3", h[H["OFF_VERT"]], 4, "src/bipmove.c:763", count=nv, stride=12, read=v_ok,
             note="vgather 3 (guard bipmove.c:278)")
    vs_ok = _rng(h[H["OFF_VSURF"]], 2 * nv, n) and not (h[H["OFF_VSURF"]] & 3)   # bipmove.c:281
    if not vs_ok:
        refused.append("vsurf range or alignment (bipmove.c:281-282)")
    _row(rows, "vsurf u16 surface per vertex", h[H["OFF_VSURF"]], 2, "src/bipmove.c:283", count=nv, stride=2, read=vs_ok)
    sblocks, lblocks = (h[H["SURFACES"]] + 7) // 8, (h[H["LEAVES"]] + 7) // 8
    ssup, lsup = (sblocks + 31) // 32, (lblocks + 31) // 32
    sd_ok = _rng(h[H["OFF_SDIR"]], 8 * ssup + 4 * sblocks, n) and _rng(h[H["OFF_LDIR"]], 8 * lsup + 4 * lblocks, n) and \
        not ((h[H["OFF_SDIR"]] | h[H["OFF_LDIR"]] | h[H["OFF_SBITS"]] | h[H["OFF_LBITS"]]) & 3) and \
        _rng(h[H["OFF_SBITS"]], (h[H["SBIT_COUNT"]] + 7) // 8, n) and _rng(h[H["OFF_LBITS"]], (h[H["LBIT_COUNT"]] + 7) // 8, n)   # bipmove.c:286-289
    if not sd_ok:
        refused.append("sdir / ldir / bit range or alignment (bipmove.c:286-289)")
    _row(rows, "sdir_super u32 {bit offset, top} per superblock", h[H["OFF_SDIR"]], 4, "src/bipmove.c:290", count=ssup, stride=8, read=sd_ok)
    _row(rows, "sdir_rel u16 {offset, top} per block", h[H["OFF_SDIR"]] + 8 * ssup, 2, "src/bipmove.c:290,415-416", count=sblocks, stride=4, read=sd_ok)
    _row(rows, "ldir_super u32 {bit offset, top} per superblock", h[H["OFF_LDIR"]], 4, "src/bipmove.c:291", count=lsup, stride=8, read=sd_ok)
    _row(rows, "ldir_rel u16 {offset, top} per block", h[H["OFF_LDIR"]] + 8 * lsup, 2, "src/bipmove.c:291,481-482", count=lblocks, stride=4, read=sd_ok)
    _row(rows, "sbits bit stream (LSB first, byte reader)", h[H["OFF_SBITS"]], 1, "src/bipmove.c:184-195,417", count=(h[H["SBIT_COUNT"]] + 7) // 8, read=sd_ok)
    _row(rows, "lbits bit stream (LSB first, byte reader)", h[H["OFF_LBITS"]], 1, "src/bipmove.c:184-195,483", count=(h[H["LBIT_COUNT"]] + 7) // 8, read=sd_ok)
    bk_ok = _rng(h[H["OFF_BREAKABLE"]], 4 * h[H["BREAKABLE_COUNT"]], n) and \
        (not h[H["CLIMB_COUNT"]] or _rng(h[H["OFF_CLIMB"]], 4 * (h[H["CLIMB_COUNT"]] + 1), n)) and \
        (not h[H["NEIGH_COUNT"]] or _rng(h[H["OFF_NEIGH"]], 4 * (h[H["NEIGH_COUNT"]] + 1), n))   # bipmove.c:296-297
    if not bk_ok:
        refused.append("breakable / climb / neigh range (bipmove.c:296-297)")
    _row(rows, "breakable {u16 surface, u8 index, u8 pad} rows (memcpy / byte)", h[H["OFF_BREAKABLE"]], 1, "src/bipmove.c:612-613",
         count=h[H["BREAKABLE_COUNT"]], stride=4, read=bk_ok)
    _row(rows, "climb {u16 surface, u16 first} rows, then entries (memcpy)", h[H["OFF_CLIMB"]], 1, "src/bipmove.c:1988-1992",
         count=h[H["CLIMB_COUNT"]] + 1, stride=4, read=bk_ok and h[H["CLIMB_COUNT"]] > 0)
    _row(rows, "neigh {u16 neighbour, u8 ring edge, u8 reverse} rows (memcpy)", h[H["OFF_NEIGH"]], 1, "src/bipmove.c:1762-1766",
         count=h[H["NEIGH_COUNT"]] + 1, stride=4, read=bk_ok and h[H["NEIGH_COUNT"]] > 0)
    pb, off_phys = h[H["PHYS_BYTES"]], h[H["OFF_PHYS"]]
    if pb:
        ph_ok = _rng(off_phys, pb, n) and pb >= PHYS_HEAD + 4 * 18   # bipmove.c:300-301
        kinds = U32(d, off_phys) if ph_ok and pb >= 16 else 0
        row_size = U32(d, off_phys + 4) if ph_ok and pb >= 8 else 0
        variants = U32(d, off_phys + 12) if ph_ok and pb >= 16 else 0
        need = PHYS_HEAD + PHYS_PLAYER_BYTES + kinds * row_size + variants * 8
        if ph_ok and need != pb:
            rows.append(Table("phys size rule", 0, 1, "src/actor_mover.c:248-250", note=f"phys {pb} B != {need}: amove read_rows refuses (mover off)"))
        ph_ok = ph_ok and row_size >= 128 and need == pb   # bipmove.c:1671 row_size, actor_mover.c:250
        _row(rows, "phys header and player floats (rd32 / memcpy)", off_phys, 1, "src/bipmove.c:1663-1665; src/actor_mover.c:244-246", count=1, read=ph_ok)
        _row(rows, "phys kind rows (memcpy, stride row_size)", off_phys + PHYS_HEAD + PHYS_PLAYER_BYTES, 1, "src/bipmove.c:1665-1674",
             count=kinds, stride=row_size, read=ph_ok, note=f"row_size {row_size}")
        _row(rows, "phys variant table {u32 tag, u32 unit} (rd32)", off_phys + PHYS_HEAD + PHYS_PLAYER_BYTES + kinds * row_size, 1,
             "src/actor_mover.c:256-257", count=variants, stride=8, read=ph_ok)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/bipmove.c:235-306", note=r))
    return rows


# ---------------------------------------------------------------- .dyl  (DCDL dynamic lights)
DYN_OBJ_BYTES, DYN_CC_BYTES, DYN_LIGHT_BYTES, DYN_SI_BYTES, DYN_FLARE_BYTES = 48, 32, 128, 64, 64   # dynlight.h:50-56
DYN_GEL_BYTES = 6 * 16 * 16 * 3   # dynlight.h:53-54 (DYNLIGHT_GEL_SIDE 16)
OBJFUNC_RECORD = 64               # objfunc.h:23


def check_dyl(ctx):
    """dynlight_parse (dynlight.c:46-170): DCDL | version u32 | seven u16 counts | flare count u16 at 22 | 32 B header. Sections in this order;
    only lit_shaders is read through a u32 pointer (dynlight.c:139), the rest are memcpy / objfunc_def_read (byte reads)."""
    d, n, rows = ctx.data, len(ctx.data), []
    if n < 32 or d[:4] != b"DCDL":
        return [Table("magic DCDL", 0, 1, "src/dynlight.c:46-52", note="not DCDL: no dynamic lights")]
    ver = U32(d, 4)
    no, nl, nf, ng, ns, nc, nsi = struct.unpack_from("<7H", d, 8)
    nfl = struct.unpack_from("<H", d, 22)[0]
    rows.append(Table("header version (memcpy)", 4, 1, "src/dynlight.c:51", count=1))
    rows.append(Table("header counts c[7] and flare count (memcpy)", 8, 1, "src/dynlight.c:52-53", count=8))
    need = 32 + no * DYN_OBJ_BYTES + nf * OBJFUNC_RECORD + nc * DYN_CC_BYTES + nl * DYN_LIGHT_BYTES + ng * DYN_GEL_BYTES + ns * 4 + \
        nsi * DYN_SI_BYTES + nfl * DYN_FLARE_BYTES
    refused = []
    if ver != 1:
        refused.append(f"version {ver} != 1 (dynlight.c:57)")
    if need != n:
        refused.append(f"sections need {need} B, file {n} (dynlight.c:61)")
    ok = not refused
    p1 = 32
    p2 = p1 + no * DYN_OBJ_BYTES
    p3 = p2 + nf * OBJFUNC_RECORD
    p4 = p3 + nc * DYN_CC_BYTES
    p5 = p4 + nl * DYN_LIGHT_BYTES
    p6 = p5 + ng * DYN_GEL_BYTES
    p7 = p6 + ns * 4
    p8 = p7 + nsi * DYN_SI_BYTES
    secs = [
        dict(name="objects (48 B, memcpy)", start=p1, length=no * DYN_OBJ_BYTES, align=1, count=no, loader="src/dynlight.c:80-100", read=ok, stride=DYN_OBJ_BYTES),
        dict(name="object functions objfunc (64 B, objfunc_def_read memcpy)", start=p2, length=nf * OBJFUNC_RECORD, align=1, count=nf,
             loader="src/dynlight.c:101", read=ok, stride=OBJFUNC_RECORD),
        dict(name="colour curves cc (32 B, memcpy)", start=p3, length=nc * DYN_CC_BYTES, align=1, count=nc, loader="src/dynlight.c:102-108", read=ok,
             stride=DYN_CC_BYTES),
        dict(name="lights (128 B, memcpy)", start=p4, length=nl * DYN_LIGHT_BYTES, align=1, count=nl, loader="src/dynlight.c:109-136", read=ok,
             stride=DYN_LIGHT_BYTES),
        dict(name="gels (16 x 16 x 3 per face, byte pointer)", start=p5, length=ng * DYN_GEL_BYTES, align=1, count=ng, loader="src/dynlight.c:137",
             read=ok, stride=DYN_GEL_BYTES),
        dict(name="lit_shaders u32 (typed pointer)", start=p6, length=ns * 4, align=4, count=ns, loader="src/dynlight.c:139",
             read=ok, stride=4, note="read as element at dynlight.c:204 (memcpy of one u32)"),
        dict(name="self-illumination rows si (64 B, memcpy)", start=p7, length=nsi * DYN_SI_BYTES, align=1, count=nsi,
             loader="src/dynlight.c:141-156", read=ok, stride=DYN_SI_BYTES),
        dict(name="lens flares (64 B, memcpy)", start=p8, length=nfl * DYN_FLARE_BYTES, align=1, count=nfl, loader="src/dynlight.c:157-170",
             read=ok, stride=DYN_FLARE_BYTES),
    ]
    _odd_pred(secs, n)
    _emit(rows, secs)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/dynlight.c:46-170", note=r))
    return rows


# ---------------------------------------------------------------- .dcl  (DCOL object light grid)
OBJLIGHT_HEADER = 144   # objlight.h:25
OBJLIGHT_LAYER = 12     # objlight.h:26


def check_dcl(ctx):
    """objlight_parse (objlight.c:47-100): DCOL | version | flags | nx u16 | ny u16 | cell, x0, y0, z0 (f32) | layers | cells | 6 bounds, 19 default
    floats | row offsets (ny + 1 u32) | column offsets (cells u16) | layers (12 B). All reads are rd32 / rd16 / rdf byte accessors: align 1."""
    d, n, rows = ctx.data, len(ctx.data), []
    if n < OBJLIGHT_HEADER or d[:4] != b"DCOL":
        return [Table("magic DCOL", 0, 1, "src/objlight.c:47-50", note="not DCOL: no object light grid")]
    rows.append(Table("header 144 B (rd32 / rd16 / rdf byte reads)", 0, 1, "src/objlight.c:51-69", count=OBJLIGHT_HEADER))
    ver = U32(d, 4)
    nx, ny = struct.unpack_from("<H", d, 12)[0], struct.unpack_from("<H", d, 14)[0]
    layers, cells = U32(d, 32), U32(d, 36)
    want = OBJLIGHT_HEADER + (ny + 1) * 4 + cells * 2 + layers * OBJLIGHT_LAYER
    refused = []
    if ver != 1:
        refused.append(f"version {ver} != 1 (objlight.c:53)")
    if not nx or not ny or cells != nx * ny:
        refused.append("grid counts (objlight.c:57)")
    if want != n:
        refused.append(f"sections need {want} B, file {n} (objlight.c:60)")
    ok = not refused
    secs = [
        dict(name="row offsets u32 (ny + 1, rd32)", start=OBJLIGHT_HEADER, length=(ny + 1) * 4, align=1, count=ny + 1,
             loader="src/objlight.c:74,242", read=ok, stride=4),
        dict(name="column offsets u16 (cells, rd16)", start=OBJLIGHT_HEADER + (ny + 1) * 4, length=cells * 2, align=1, count=cells,
             loader="src/objlight.c:90,243-244", read=ok, stride=2),
        dict(name="layers 12 B (rd32 / rdf)", start=OBJLIGHT_HEADER + (ny + 1) * 4 + cells * 2, length=layers * OBJLIGHT_LAYER, align=1,
             count=layers, loader="src/objlight.c:90,246", read=ok, stride=OBJLIGHT_LAYER),
    ]
    _emit(rows, secs)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/objlight.c:47-100", note=r))
    return rows


# ---------------------------------------------------------------- .vis  (DCVS chunk visibility, outdoor BSPs)
CHUNKVIS_HEADER = 40   # chunkvis.h:18


def check_vis(ctx):
    """chunkvis_parse (chunkvis.c:16-56): DCVS | version | chunk count | cell | ox | oy | nx | ny | cells (40 B header, memcpy). Typed reads:
    column u32[nx * ny + 1] (chunkvis.c:38), band float[2] per cell (:40), bits u32[words] per cell (:42, words = (chunks + 31) / 32)."""
    d, n, rows = ctx.data, len(ctx.data), []
    if n < CHUNKVIS_HEADER or d[:4] != b"DCVS":
        return [Table("magic DCVS", 0, 1, "src/chunkvis.c:16-22", note="not DCVS: no chunk visibility")]
    rows.append(Table("header 40 B (memcpy)", 4, 1, "src/chunkvis.c:21-32", count=8))
    ver, nch, nx, ny, cells = U32(d, 4), U32(d, 8), U32(d, 24), U32(d, 28), U32(d, 32)
    counts = _dcb_counts(ctx)
    refused = []
    if ver != 1:
        refused.append(f"version {ver} != 1 (chunkvis.c:31)")
    if counts is None:
        rows.append(Table("same-stem .dcb missing: chunk count unknown", 0, 1, "src/chunkvis.c:33", note="cannot apply the chunk count rule"))
    elif nch != counts[2] or nch == 0:
        refused.append(f"chunk count {nch} != the BSP's {counts[2]} (chunkvis.c:33)")
    words = (nch + 31) // 32
    cols = nx * ny + 1
    need = CHUNKVIS_HEADER + cols * 4 + cells * 8 + cells * words * 4
    if need != n:
        refused.append(f"sections need {need} B, file {n} (chunkvis.c:36)")
    ok = not refused
    secs = [
        dict(name="column u32 (nx * ny + 1)", start=CHUNKVIS_HEADER, length=cols * 4, align=4, count=cols, loader="src/chunkvis.c:38",
             read=ok, stride=4),
        dict(name="band float[2] per cell", start=CHUNKVIS_HEADER + cols * 4, length=cells * 8, align=4, count=cells, loader="src/chunkvis.c:40",
             read=ok, stride=8),
        dict(name="bits u32 words per cell", start=CHUNKVIS_HEADER + cols * 4 + cells * 8, length=cells * words * 4, align=4, count=cells,
             loader="src/chunkvis.c:42", read=ok, stride=words * 4),
    ]
    _odd_pred(secs, n)
    _emit(rows, secs)
    for r in refused:
        rows.append(Table("REFUSED by loader", 0, 1, "src/chunkvis.c:16-56", note=r))
    return rows


CHECKS = [
    (r"/bsp/[^/]+\.dcb$", check_dcb),
    (r"/bsp/[^/]+\.dcv$", check_dcv),
    (r"/bsp/[^/]+\.dco$", check_dco),
    (r"/bsp/[^/]+\.dcn$", check_dcn),
    (r"/bsp/[^/]+\.dcw$", check_dcw),
    (r"/bsp/[^/]+\.dcf$", check_dcf),
    (r"/bsp/[^/]+\.dlu$", check_dlu),
    (r"/bsp/[^/]+\.pl$", check_pl),
    (r"/bsp/[^/]+\.att$", check_att),
    (r"/bsp/[^/]+\.h2bm$", check_h2bm),
    (r"/bsp/[^/]+\.dcc$", check_dcc),
    (r"/bsp/[^/]+\.dcm$", check_dcm),
    (r"/bsp/[^/]+\.dyl$", check_dyl),
    (r"/bsp/[^/]+\.dcl$", check_dcl),
    (r"/bsp/[^/]+\.vis$", check_vis),
]

