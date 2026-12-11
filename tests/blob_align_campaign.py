"""Build-time alignment checker, family CAMPAIGN (#491). Junior, scratch only, READ-ONLY on the repo.

Each check mirrors the C loader named in its Table.loader: the header is parsed the way the loader parses it, a typed table
(pointer / struct cast into the file buffer) gets its element alignment, a byte-copy table (fread into a buffer, memcpy, rd16/rd32
accessors, rows copied into a struct) gets align 1 so the report shows it was looked at.

Table.note classes used below:
  GUARD      the loader tests the alignment itself and refuses the table/part (a hit = that file or part falls back, no crash)
  real       no guard in the loader, a hit here is an SH-4 address error (silent hard lock on hardware)
"""
import struct

from blob_align_lib import Table

CHECK_NOTE_SIZES = "sizes: checked once with sh-elf-gcc _Static_assert (Junior, #491)"


def u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def u16(d, o):
    return struct.unpack_from("<H", d, o)[0]


def i16(d, o):
    return struct.unpack_from("<h", d, o)[0]


def need(d, n, what):
    if len(d) < n:
        raise ValueError(f"{what}: file {len(d)} B < {n}")


def copy_row(name, off, count, loader, note="fread/memcpy copy, align 1", stride=0):
    return Table(name=name, offset=off, align=1, loader=loader, count=count, note=note, stride=stride)


# ---------------------------------------------------------------- campaign.dccp (src/campaign.c campaign_load, 683-724)
def campaign_dccp(ctx):
    d = ctx.data
    need(d, 64, "dccp")
    if d[:4] != b"DCAM":
        raise ValueError("not DCAM")
    count = [u32(d, 16 + 4 * i) for i in range(9)]
    groups, waypoints = u32(d, 56), u32(d, 60)
    names = ["volumes", "switches", "points", "spawns", "doors", "tracks", "instructions", "predicates", "globals"]
    sizes = [92, 12, 56, 60, 128, 44, 20, 12, 4]
    lines = [713, 714, 715, 716, 717, 718, 719, 720, 721]
    rows, cur = [], 64
    for i in range(9):
        rows.append(Table(names[i], cur, 4, f"src/campaign.c:{lines[i]}", count[i], f"{sizes[i]} B rows, struct align 4; {CHECK_NOTE_SIZES}", stride=sizes[i]))
        cur += count[i] * sizes[i]
    rows.append(Table("groups", cur, 4, "src/campaign.c:723", groups, "40 B rows, align 4", stride=40))
    cur += groups * 40
    rows.append(Table("waypoints float[3]", cur, 4, "src/campaign.c:724", waypoints, "12 B rows, align 4", stride=12))
    cur += waypoints * 12
    if cur != u32(d, 8):
        raise ValueError(f"table walk ends {cur}, header bytes {u32(d, 8)}")
    if len(d) not in (cur, cur + 4):   # the layout trailer (campaign.c:704-707) is optional
        raise ValueError(f"file {len(d)} B, expected body {cur} (+4 B trailer)")
    if len(d) == cur + 4:
        rows.append(copy_row("layout trailer u32", cur, 1, "src/campaign.c:704-707", "fread 4 B into a u32 local: copy"))
    return rows


# ---------------------------------------------------------------- ai.bin (src/ai.c ai_load, 64-112) -- the #491 file
AI_SIZES = [16, 16, 12, 32, 44, 8, 16, 2]
AI_NAMES = ["lists", "atoms", "points", "encounters", "squads", "platoons", "positions", "spawn_lists"]


def _ai_walk(d):
    if d[:4] != b"DCAI":
        raise ValueError("not DCAI")
    h = [u32(d, 4 * i) for i in range(12)]
    if not (1 <= h[1] <= 4):
        raise ValueError(f"ai version {h[1]}")
    at, spans = 48, []
    for k in range(8):
        spans.append((AI_NAMES[k], at, h[2 + k], AI_SIZES[k]))
        at += h[2 + k] * AI_SIZES[k]
    conv_off = at
    part_off = conv_off + h[10] * 8
    gate_off = part_off + h[11] * 8
    gate_bytes = h[10] * 12 if h[1] >= 2 else 0
    tail = 12 if h[1] == 4 else 8 if h[1] == 3 else 0
    if gate_off + gate_bytes + tail != len(d):
        raise ValueError(f"ai walk ends {gate_off + gate_bytes + tail}, file {len(d)}")
    return h, spans, conv_off, part_off, gate_off, gate_bytes, tail


def ai_bin_current(ctx):
    d = ctx.data
    h, spans, conv_off, part_off, gate_off, gate_bytes, tail = _ai_walk(d)
    rows = []
    for name, off, n, size in spans:
        align = 2 if name == "spawn_lists" else 4
        rows.append(Table(name, off, align, "src/ai.c:93-94", n,
                          f"typed pointer into file buffer, element {size} B, file offset {off}", stride=size))
    # ai.c:103-106 (#491): conversations, participants and gates sit at their FILE offsets (2 mod 4 behind an odd spawn list count); the loader memcpys the three into one malloc block
    # and types them from that. The rows keep the file offsets and pass only while the source still does that copy (the pins): remove the copy and they fail.
    pins = (("src/ai.c", "memcpy(copy, tables[8], copy_bytes);"),
            ("src/ai.c", "d->conversations = (const ai_conversation_t *)copy; d->participants = (const ai_participant_t *)(copy + conv_bytes);"),
            ("src/ai.c", "d->gates = (const ai_gate_t *)(copy + conv_bytes + part_bytes);"))
    rows.append(Table("conversations", conv_off, 4, "src/ai.c:103-105", h[10], f"file offset {conv_off} mod 4 = {conv_off % 4}; typed from the aligned copy", stride=8, pins=pins))
    rows.append(Table("participants", part_off, 4, "src/ai.c:103-105", h[11], f"file offset {part_off} mod 4 = {part_off % 4}; typed from the aligned copy", stride=8, pins=pins))
    if gate_bytes:
        rows.append(Table("gates", gate_off, 4, "src/ai.c:103-106", h[10], f"file offset {gate_off} mod 4 = {gate_off % 4}; typed from the aligned copy", stride=12, pins=pins))
    rows.append(copy_row("bombard tag / range / super ballistic", len(d) - tail, 1, "src/ai.c:95-96", "memcpy"))
    return rows


def ai_bin_pre491_HEAD(ctx):
    """VALIDATION ONLY: the HEAD loader (git show HEAD:src/ai.c 94-96) typed conversations/participants straight from the file
    buffer. The checker must flag this on any ai.bin with an odd spawn_list_count, else the checker is blind."""
    d = ctx.data
    h, spans, conv_off, part_off, gate_off, gate_bytes, tail = _ai_walk(d)
    rows = []
    for name, off, n, size in spans:
        rows.append(Table(name, off, 2 if name == "spawn_lists" else 4, "HEAD src/ai.c:94", n, "VALIDATION model of HEAD", stride=size))
    rows.append(Table("conversations (HEAD typed)", conv_off, 4, "HEAD src/ai.c:96", h[10], "VALIDATION model of HEAD", stride=8))
    rows.append(Table("participants (HEAD typed)", part_off, 4, "HEAD src/ai.c:96", h[11], "VALIDATION model of HEAD", stride=8))
    return rows


# ---------------------------------------------------------------- objects.bin / blips / cameras / profiles / customanim / targets / cinematics
def objects_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCOB":
        raise ValueError("not DCOB")
    n = u32(d, 4)
    need(d, 8 + 28 * n, "objects")
    return [copy_row("header", 0, 1, "src/level.c:10715"),
            copy_row("object rows (28 B)", 8, n, "src/level.c:10715-10718", "fread into malloc'd scripted_object_t; align 1 at file", stride=28)]


def blips_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCBL":
        raise ValueError("not DCBL")
    n = u32(d, 4)
    need(d, 8 + 8 * n, "blips")
    return [copy_row("header", 0, 1, "src/level.c:636-650"),
            copy_row("blip rows (8 B)", 8, n, "src/level.c:636-650", "fread row[2] (local u32 array): copy", stride=8)]


def cameras_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCCM":
        raise ValueError("not DCCM")
    n = u32(d, 4)
    need(d, 8 + 56 * n, "cameras")
    return [copy_row("header", 0, 1, "src/level.c:7048-7060"),
            copy_row("camera points (56 B: name[32] + 6 f)", 8, n, "src/level.c:7048-7060", "fread into malloc'd camera_point_t: copy", stride=56)]


def profiles_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCPF":
        raise ValueError("not DCPF")
    n = u32(d, 4)
    need(d, 8 + 20 * n, "profiles")
    return [copy_row("header", 0, 1, "src/level.c:43544"),
            copy_row("start profiles (20 B)", 8, n, "src/level.c:43544-43546", "fread into static array: copy", stride=20)]


def customanim_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCCN":
        raise ValueError("not DCCN")
    n = u32(d, 4)
    need(d, 8 + 32 * n, "customanim")
    return [copy_row("header", 0, 1, "src/level.c:35907"),
            copy_row("clip/permutation names (32 B)", 8, n, "src/level.c:35907-35909", "fread into custom_names: copy", stride=32)]


def targets_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCDT":
        raise ValueError("not DCDT")
    n = u32(d, 8)
    need(d, 12 + 32 * n, "targets")
    return [copy_row("header", 0, 1, "src/dmgtarget.c:20"),
            copy_row("damage target rows (32 B)", 12, n, "src/dmgtarget.c:20-30", "fread row[32] then memcpy fields: copy", stride=32)]


def cinematics_bin(ctx):
    d = ctx.data
    need(d, 24, "cinematics")
    if d[:4] != b"DCCI":
        raise ValueError("not DCCI")
    S, E = u32(d, 8), u32(d, 12)
    if u32(d, 4) != 1 or u32(d, 16) != 48 or u32(d, 20) != 0:
        raise ValueError("cinematics header")
    need(d, 24 + 16 * S + 48 * E, "cinematics body")
    return [copy_row("header", 0, 1, "src/cinematic.c:654-660"),
            copy_row("scene table (16 B)", 24, S, "src/cinematic.c:664-672 (fread scenes[])", "fread: copy", stride=16),
            copy_row("event table (48 B)", 24 + 16 * S, E, "src/cinematic.c:664-672 (fread events)", "fread into malloc: copy", stride=48)]


def cinematic_paths_bin(ctx):
    d = ctx.data
    need(d, 12, "paths")
    if d[:4] != b"DCRP":
        raise ValueError("not DCRP")
    ver, P = u32(d, 4), u32(d, 8)
    if ver not in (1, 2) or P > 64:
        raise ValueError("paths header")
    rows, cur = [copy_row("header", 0, 1, "src/cinematic.c:539-541")], 12
    for p in range(P):
        samples, clips = u32(d, cur), u32(d, cur + 4)
        rows.append(copy_row(f"path {p} names+records", cur, samples, "src/cinematic.c:545-555", "fread names[48] and 8 B records: copy"))
        cur += 8 + clips * 48 + samples * 8
    if ver == 2:
        T = u32(d, cur)
        cur += 4
        for t in range(T):
            s = u32(d, cur)
            rows.append(copy_row(f"floor track {t}", cur, s, "src/cinematic.c:560-568", "fread i16 pairs: copy"))
            cur += 4 + 2 * ((s + 1) & ~1)
    if cur != len(d):
        raise ValueError(f"paths walk ends {cur}, file {len(d)}")
    return rows


def cinematic_vpaths_bin(ctx):
    d = ctx.data
    need(d, 12, "vpaths")
    if d[:4] != b"DCCV" or u32(d, 4) != 1:
        raise ValueError("vpaths header")
    P = u32(d, 8)
    rows, cur = [copy_row("header", 0, 1, "src/cinematic.c:583-585")], 12
    for p in range(P):
        size = u32(d, cur)
        rows.append(copy_row(f"path {p} DCVP blob ({size} B)", cur + 4, size, "src/cinematic.c:586-606", "fread into malloc blob, memcpy fields: copy"))
        cur += 4 + size + ((4 - (size & 3)) & 3)
    if cur != len(d):
        raise ValueError(f"vpaths walk ends {cur}, file {len(d)}")
    return rows


# ---------------------------------------------------------------- cinematic_anims.pak (level.c open_scene_animations 46567-46600, preload 46603-46630)
def cinematic_anims_pak(ctx):
    d = ctx.data
    need(d, 8, "anims")
    if d[:4] != b"DCAP":
        raise ValueError("not DCAP")
    n = u32(d, 4)
    need(d, 8 + 12 * n, "anims table")
    rows = [copy_row("table", 8, n, "src/level.c:46571-46578", "read_at into malloc table: copy", stride=12)]
    scenes = {}
    for j in range(n):
        key, off, size = u32(d, 8 + 12 * j), u32(d, 8 + 12 * j + 4), u32(d, 8 + 12 * j + 8)
        scenes.setdefault(key >> 16, []).append((key, off, size))
    for s, lst in sorted(scenes.items()):
        first = min(o for _, o, _ in lst)
        for key, off, size in lst:
            # level.c:46590-46615: one memalign(32) block holds the scene's blobs from `first`; a clip's blob is data + (off - first)
            # anim.c:14-27 (anim_set_init) reads int16 slots/parent at blob+8 / +64 and the entry_t table at blob+64+roundup4(2*nodes);
            # anim.c:76 returns entry_t (uint32 offset: align 4) as a typed pointer into it.
            if off + size > len(d):
                raise ValueError("anim blob past file")
            rows.append(Table(f"scene {s} clip key {key:#010x} blob", off - first, 4, "src/level.c:46615 -> anim.c:14-27,76",
                              size, f"blob start = memalign32 + (off-first); anim_set_init typed (slots/parent/entry_t), scene {s} base {first}"))
            if size >= 64 and d[off:off + 4] == b"DCN2":   # anim.c:14-27: int16 slots at +8, int16 parent at +64, entry_t table at 64 + roundup4(2 * nodes)
                nodes, anims = u16(d, off + 4), u16(d, off + 6)
                tab = 64 + ((2 * nodes + 3) & ~3)
                if tab + 48 * anims > size:
                    raise ValueError("anim entry table past blob")
                rows.append(Table(f"scene {s} clip {key:#010x} slots", off - first + 8, 2, "src/anim.c:25", 0, "int16 slot table (count not modeled)", stride=2))
                rows.append(Table(f"scene {s} clip {key:#010x} parent", off - first + 64, 2, "src/anim.c:26", nodes, "int16 per node", stride=2))
                rows.append(Table(f"scene {s} clip {key:#010x} entry_t table", off - first + tab, 4, "src/anim.c:27,76", anims,
                                  "entry_t 48 B (uint32 offset), returned as a typed pointer", stride=48))
    return rows


# ---------------------------------------------------------------- doorcoll.pak (level.c door_collision_load 10282-10300)
def _doorcoll_parts(d):
    count = u32(d, 4)
    if count > 64 or 8 + 12 * count > len(d):
        raise ValueError("doorcoll count")
    parts = 0
    for i in range(count):
        parts = max(parts, u32(d, 8 + 12 * i + 4) + u32(d, 8 + 12 * i + 8))
    if 8 + 12 * count + 88 * parts > len(d):
        raise ValueError("doorcoll parts past file")
    return count, parts


def doorcoll_pak(ctx):
    d = ctx.data
    need(d, 8, "doorcoll")
    if d[:4] != b"DCD2":
        raise ValueError("not DCD2")
    count, parts = _doorcoll_parts(d)
    rows = [Table("entries (12 B)", 8, 4, "src/level.c:10293", count, "typed door_coll_entry_t (align 4)", stride=12),
            Table("parts (88 B)", 8 + 12 * count, 4, "src/level.c:10298", parts, "typed door_coll_part_t (88 B, align 4)", stride=88)]
    for i in range(parts):
        off = u32(d, 8 + 12 * count + 88 * i + 48)
        rows.append(Table(f"part {i} DCCB blob", off, 16, "src/level.c:10299-10300 -> collision.c:167",
                          1, "GUARD: coll_model_parse refuses (16 B) -> door falls back"))
    return rows


# ---------------------------------------------------------------- objcoll.pak (objcoll.c objcoll_load 127-175)
OBJCOLL_NO_ALT = 0xFFFFFFFF


def _objcoll_parse(d):
    if d[:4] != b"DCOC":
        raise ValueError("not DCOC")
    v, M, S = u32(d, 4), u32(d, 8), u32(d, 12)
    if v not in (2, 3):
        raise ValueError(f"objcoll version {v}")
    row = 40 if v == 3 else 36
    models = []
    for i in range(M):
        o = 16 + row * i
        tag, first, cnt = u32(d, o), u32(d, o + 4), u32(d, o + 8)
        alt = u32(d, o + 36) if v == 3 else OBJCOLL_NO_ALT
        models.append((first, cnt, alt))
    scripts_at = 16 + row * M
    parts_at = scripts_at + 16 * S
    count = 0
    for first, cnt, alt in models:
        count = max(count, first + cnt)
        if alt != OBJCOLL_NO_ALT:
            count = max(count, alt + cnt)
    if parts_at + 56 * count > len(d):
        raise ValueError("objcoll parts past file")
    return v, M, S, row, scripts_at, parts_at, count


def objcoll_pak(ctx):
    d = ctx.data
    v, M, S, row, scripts_at, parts_at, count = _objcoll_parse(d)
    rows = []
    if v == 3:
        rows.append(Table("models (40 B)", 16, 4, "src/objcoll.c:147", M, "typed objcoll_model_t (align 4)", stride=40))
    else:
        rows.append(copy_row("models v2 (36 B, widened copy)", 16, M, "src/objcoll.c:139-146", "memcpy into widened[]: copy", stride=36))
    rows.append(Table("scripts (16 B)", scripts_at, 4, "src/objcoll.c:171", S, "typed objcoll_script_t (align 4)", stride=16))
    rows.append(Table("parts (56 B)", parts_at, 4, "src/objcoll.c:165", count, "typed objcoll_part_t (align 4)", stride=56))
    for i in range(count):
        off = u32(d, parts_at + 56 * i + 48)
        rows.append(Table(f"part {i} DCCB blob", off, 16, "src/objcoll.c:167-168 -> collision.c:167",
                          1, "GUARD: coll_model_parse refuses (16 B) -> whole objcoll.pak refused"))
    return rows


# ---------------------------------------------------------------- DCM feature blobs (objfeat / doorfeat / vehfeat, DCOF)
# bipmove.c init_tables: header = 31 u32 words at dcm start; enum H_* order below (bipmove.c:208-210).
H_OFF = {"axis": 12, "vert": 13, "vsurf": 14, "sdir": 15, "sbits": 16, "ldir": 18, "lbits": 19,
         "breakable": 21, "climb": 23, "phys": 25, "neigh": 27}


def _dcm_rows(d, row0, row1, loader_tag):
    rows = []
    if row1 < 4 + 4 * 31:
        raise ValueError("dcm header short")
    if row0 + row1 > len(d):
        raise ValueError("dcm blob past file")
    if d[row0:row0 + 4] != b"DCMF":   # bipmove.c:241 memcmp(f, "DCMF", 4); the 31 header words start at f + 4 (bipmove.c:244 rd32(f + 4 + 4 * i))
        raise ValueError("dcm magic")
    hw = [u32(d, row0 + 4 + 4 * i) for i in range(31)]
    if hw[0] != 2 or hw[6] != row1:   # bipmove.c:247 H_VERSION 2, H_FILE_SIZE == dcm_size
        raise ValueError(f"dcm version {hw[0]} / file size {hw[6]} vs row1 {row1}")
    vmode, nv, bits = hw[7], hw[5], hw[11]
    bx, by, bz = bits & 255, (bits >> 8) & 255, (bits >> 16) & 255
    sblocks, lblocks = (hw[4] + 7) // 8, (hw[3] + 7) // 8     # bipmove.c:288-292
    ssup, lsup = (sblocks + 31) // 32, (lblocks + 31) // 32

    def add(name, off, align, loader, count, note, stride=0):
        if off == 0:   # absent table (a header word of 0): no pointer is set
            return
        rows.append(Table(f"{loader_tag} dcm {name} (+{off})", row0 + off, align, loader, count, note, stride=stride))

    add("axis", hw[12], 4, "src/bipmove.c:256-262", hw[8] + hw[9] + hw[10],
        "GUARD (vmode 0 only): (axis|vert) & 3 refused (bipmove.c:256-262); float x,y,z axis rows", stride=4)
    add("vert", hw[13], 4, "src/bipmove.c:266-278", 12 * nv if vmode == 1 else (nv * (bx + by + bz) + 7) // 8,
        "GUARD: vert &3 tested in both vmode branches (bipmove.c:257, 278); vmode 1 float3 rows; vmode 0 bit-packed, stride n/a",
        stride=12 if vmode == 1 else 0)
    # bipmove.c:283 vsurf: one u16 per vertex. The loader also refuses a 2 mod 4 table (&3, bipmove.c:281-282): stricter than the SH-4 need
    add("vsurf", hw[14], 2, "src/bipmove.c:281-283", nv, "u16 per vertex (SH-4 need 2; loader guard &3 stricter)", stride=2)
    if hw[15]:   # bipmove.c:290: super rows {bit offset, top} u32 x 2 per superblock; rel rows u16 {offset, top} per block after them
        add("sdir super", hw[15], 4, "src/bipmove.c:287-290", ssup, "GUARD (&3 test bipmove.c:287-290): u32 pairs per superblock", stride=8)
        add("sdir rel", hw[15] + 8 * ssup, 2, "src/bipmove.c:290", sblocks, "u16 {offset, top} per block, at super + 8 * ssup", stride=4)
    if hw[18]:   # bipmove.c:291
        add("ldir super", hw[18], 4, "src/bipmove.c:287-291", lsup, "GUARD (&3 test bipmove.c:287-291): u32 pairs per superblock", stride=8)
        add("ldir rel", hw[18] + 8 * lsup, 2, "src/bipmove.c:291", lblocks, "u16 {offset, top} per block, at super + 8 * lsup", stride=4)
    add("sbits", hw[16], 4, "src/bipmove.c:287-290", (hw[17] + 7) // 8,
        "GUARD: sbits &3 also refused (bipmove.c:287-290); bytes read at bipmove.c:417", stride=0)
    add("lbits", hw[19], 4, "src/bipmove.c:287-290", (hw[20] + 7) // 8,
        "GUARD: lbits &3 also refused (bipmove.c:287-290); bytes read at bipmove.c:483", stride=0)
    add("breakable", hw[21], 1, "src/bipmove.c:612", hw[22], "byte rows, memcpy u16 (bipmove.c:612)", stride=4)
    add("climb", hw[23], 1, "src/bipmove.c:1988-1995", hw[24] + 1 if hw[24] else 0, "byte rows, memcpy (bipmove.c:1988-1995)", stride=4)
    add("neigh", hw[27], 1, "src/bipmove.c:1761-1775", hw[28] + 1 if hw[28] else 0, "byte rows, memcpy (bipmove.c:1761-1775)", stride=4)
    add("phys", hw[25], 1, "src/bipmove.c:1663-1672", hw[26], "rd32 accessor and memcpy (bipmove.c:1663-1697)", stride=0)
    return rows


def _dof_pak(ctx, tag, parts_of_sibling, loader_pak):
    d = ctx.data
    need(d, 16, tag)
    if d[:4] != b"DCOF" or u32(d, 4) != 1:
        raise ValueError(f"{tag} header")
    parts = u32(d, 8)
    sib = parts_of_sibling(ctx)
    if parts != sib:
        raise ValueError(f"{tag}: header parts {parts} != sibling {sib}")
    if 16 + 8 * parts > len(d):
        raise ValueError(f"{tag} rows past file")
    rows = [copy_row(f"{tag} header+rows (8 B each)", 16, parts, f"{loader_pak} rows memcpy", "memcpy(row, buf+16+8*done, 8): copy", stride=8)]
    for i in range(parts):
        row0, row1 = u32(d, 16 + 8 * i), u32(d, 16 + 8 * i + 4)
        rows.append(Table(f"{tag} part {i} dcm blob", row0, 4, f"{loader_pak} guard row[0]%4",
                          1, "GUARD: row[0] % 4 test, else the part refuses"))
        if row0 % 4 == 0 and row0 < len(d):
            rows += _dcm_rows(d, row0, row1, f"{tag} part {i}")
    return rows


def _sib_objcoll(ctx):
    p = ctx.path.parent / "objcoll.pak"
    return _objcoll_parse(p.read_bytes())[6]


def _sib_doorcoll(ctx):
    p = ctx.path.parent / "doorcoll.pak"
    return _doorcoll_parts(p.read_bytes())[1]


def _sib_vehcoll(ctx):
    p = ctx.path.parent / "vehcoll.pak"
    return _vehcoll_parse(p.read_bytes())[1]


def objfeat_pak(ctx):
    return _dof_pak(ctx, "objfeat", _sib_objcoll, "src/objcoll.c:98-101")


def doorfeat_pak(ctx):
    return _dof_pak(ctx, "doorfeat", _sib_doorcoll, "src/level.c:10262-10264")


def vehfeat_pak(ctx):
    return _dof_pak(ctx, "vehfeat", _sib_vehcoll, "src/vehcoll.c:45-47")


# ---------------------------------------------------------------- vehcoll.pak (vehcoll.c vehcoll_init 22-48)
def _vehcoll_parse(d):
    if d[:4] != b"DCVC" or u32(d, 4) != 1:
        raise ValueError("vehcoll header")
    T = u32(d, 8)
    if 16 + 8 * T > len(d):
        raise ValueError("vehcoll types past file")
    parts = 0
    for t in range(T):
        first, cnt = u32(d, 16 + 8 * t), u32(d, 16 + 8 * t + 4)
        parts = max(parts, first + cnt)
    return T, parts, 16 + 8 * T


def vehcoll_pak(ctx):
    d = ctx.data
    T, parts, table = _vehcoll_parse(d)
    if table + 88 * parts > len(d):
        raise ValueError("vehcoll parts past file")
    rows = [Table("types (8 B)", 16, 4, "src/vehcoll.c:28", T, "typed vehcoll_type_t (align 4)", stride=8),
            Table("parts (88 B)", table, 4, "src/vehcoll.c:36", parts, "typed vehcoll_part_t (88 B, align 4)", stride=88)]
    for i in range(parts):
        off = u32(d, table + 88 * i + 48)
        rows.append(Table(f"part {i} DCCB blob", off, 16, "src/vehcoll.c:37 -> collision.c:167", 1,
                          "GUARD: offset % 16 test, else the whole vehcoll refuses"))
    return rows


# ---------------------------------------------------------------- scripted_impostors.pak (DCSP, level.c 21786-21830) and cutscene_cards.pak (DCIP, level.c 21679-21745)
def _blob_motion(d, base, size, rows, tag, loader):
    if d[base:base + 4] != b"DCIA":
        rows.append(copy_row(f"{tag} blob not DCIA", base, 1, loader))
        return
    atlas = u32(d, base + 12)
    tex_off = u32(d, base + atlas + 40) if atlas + 44 <= size else 0
    rows.append(Table(f"{tag} atlas (DCIM at +{atlas})", atlas, 32, "src/impostor.c:95", 1,
                      "GUARD (atlas & 31) impostor.c:95; blob is memalign(32) (level.c:21806)"))
    rows.append(Table(f"{tag} texture (atlas+tex_offset)", atlas + tex_off, 32,
                      "src/impostor.c:29 + :95 -> pvr_txr_load source", 1,
                      "GUARD (tex_offset & 31) impostor.c:29; texture is DMA-read by pvr_txr_load"))


def scripted_impostors_pak(ctx):
    d = ctx.data
    need(d, 8, "dcsp")
    if d[:4] != b"DCSP":
        raise ValueError("not DCSP")
    n = u32(d, 4)
    need(d, 8 + 12 * n, "dcsp table")
    rows = [copy_row("table (12 B)", 8, n, "src/level.c:21789-21800", "read_at into malloc table: copy", stride=12)]
    for j in range(n):
        key, off, size = u32(d, 8 + 12 * j), u32(d, 8 + 12 * j + 4), u32(d, 8 + 12 * j + 8)
        if off + size > len(d):
            raise ValueError("dcsp row past file")
        # level.c:21816-21847: blob = memalign(32, size); loading_read copies it there, so the blob base is 32 aligned
        _blob_motion(d, off, size, rows, f"clip key {key:#010x}", "src/level.c:21816-21847 (blob memalign32)")
    return rows


def cutscene_cards_pak(ctx):
    d = ctx.data
    need(d, 8, "dcip")
    if d[:4] != b"DCIP":
        raise ValueError("not DCIP")
    n = u32(d, 4)
    need(d, 8 + 12 * n, "dcip table")
    rows = [copy_row("table (12 B)", 8, n, "src/level.c:21679-21705", "read into malloc table: copy", stride=12)]
    for j in range(n):
        key, off, size = u32(d, 8 + 12 * j), u32(d, 8 + 12 * j + 4), u32(d, 8 + 12 * j + 8)
        if off + size > len(d):
            raise ValueError("dcip row past file")
        # impostor.c:44-46 (impostor_parse) refuses tex_offset & 31 (blob relative); the texture is copied into tex = memalign(32) (level.c:21741)
        tex_off = u32(d, off + 40)
        rows.append(copy_row(f"atlas {key:#010x} header/cels", off, 1, "src/level.c:21727 -> impostor.c:14-30", "memcpy fields: copy"))
        rows.append(Table(f"atlas {key:#010x} texture (blob-relative)", tex_off, 32, "src/impostor.c:29",
                          1, "GUARD (logical, blob-relative): parse refuses; tex copied to memalign32 level.c:21741"))
    return rows


# ---------------------------------------------------------------- scene.bin (root, scene.c 255-300)
def scene_bin(ctx):
    d = ctx.data
    need(d, 16, "scene")
    if d[:4] != b"DCS1":
        raise ValueError("not DCS1")
    T, P, S = u32(d, 4), u32(d, 8), u32(d, 12)
    rows = [copy_row("header (4 u32)", 0, 1, "src/scene.c:258-262", "read_exact: copy"),
            copy_row("current[7] float", 16, 1, "src/scene.c:266-267", "read_exact: copy"),
            copy_row("steps (36 B)", 44, S, "src/scene.c:263-264", "read_exact: copy", stride=36),
            copy_row("textures / parts / indices: not modeled past the steps", 44 + 36 * S, 0, "src/scene.c:265-300",
                     "all read_exact fread copies; sizes need texel format (scene.c:77-80) and vertex counts")]
    return rows


# ---------------------------------------------------------------- shield.bin (map root, plasma_shield.h 52-70) and objshield.bin (absent)
def shield_bin(ctx):
    d = ctx.data
    if d[:4] != b"DCPS":
        raise ValueError("not DCPS")
    return [copy_row("whole blob (memcpy fields)", 0, 1, "src/plasma_shield.h:52-70 (fread blob[] + memcpy)")]


# ---------------------------------------------------------------- vehicles.bin (DCVH, vehicle.c vehicles_load 94-143; vehicle.h 41-150)
# the loader refuses any table offset that is not 4 aligned (vehicle.c:110): GUARD rows, and the element structs hold floats / u32 (align 4)
VEH_TABLES = [  # (name, header index in the loader's off[] order, struct size, loader line, count rule)
    ("types", 0, 244, "src/vehicle.c:131"),
    ("physics", 1, 152, "src/vehicle.c:132"),
    ("points", 2, 60, "src/vehicle.c:133"),
    ("powered", 3, 28, "src/vehicle.c:134"),
    ("suspension", 4, 12, "src/vehicle.c:135"),
    ("seats", 5, 152, "src/vehicle.c:136"),
    ("placements", 6, 44, "src/vehicle.c:137"),
    ("camera_tracks", 8, 108, "src/vehicle.c:138"),
    ("materials", 9, 20, "src/vehicle.c:139"),
    ("spheres", 10, 16, "src/vehicle.c:140"),
    ("drivers", 11, 24, "src/vehicle.c:142"),
    ("aims", 12, 24, "src/vehicle.c:143"),
]


def _region_count(offs, i, size, length, name):
    # the loader checks the offsets are in index order (vehicle.c:111), so a table ends where the next index starts (an empty table may share its offset)
    end = offs[i + 1] if i + 1 < len(offs) else length
    n, rem = divmod(end - offs[i], size)
    if rem:
        raise ValueError(f"DCVH {name}: region {end - offs[i]} B is not a whole number of {size} B rows")
    return n


def vehicles_bin(ctx):
    d = ctx.data
    need(d, 56, "vehicles")
    if d[:4] != b"DCVH":
        raise ValueError("not DCVH")
    ver = u16(d, 4)
    if not (2 <= ver <= 4):
        raise ValueError(f"DCVH version {ver}")
    header = {2: 56, 3: 60, 4: 64}[ver]
    ntype, nplace, mat = u16(d, 8), u16(d, 10), u16(d, 6)
    offs = [u32(d, 12 + 4 * i) for i in range(11)]            # off_types .. off_spheres (dcvh_header_t)
    if ver >= 3:
        offs.append(u32(d, 56))                              # off_driver (dcvh_header_v3_t)
    if ver >= 4:
        offs.append(u32(d, 60))                              # off_aim (dcvh_header_v4_t)
    L = len(d)
    for i, o in enumerate(offs):
        if o % 4 or o < header or o > L or (i and o < offs[i - 1]):
            raise ValueError(f"DCVH table {i} offset {o}: loader refuses (vehicle.c:110-111)")
    rows = []
    counts = {"types": ntype, "physics": ntype, "placements": nplace, "materials": mat, "drivers": ntype, "aims": ntype}
    for name, i, size, loader in VEH_TABLES:
        if i >= len(offs):
            continue
        n = counts[name] if name in counts else _region_count(offs, i, size, L, name)
        rows.append(Table(f"vehicles {name} ({size} B)", offs[i], 4, loader, n,
                          f"GUARD: loader refuses offset % 4 (vehicle.c:110); typed struct align 4", stride=size))
    # strings: a byte table (vehicle.c:139-ish, read through char pointers): align 1
    sn = _region_count(offs, 7, 1, L, "strings")
    rows.append(Table("vehicles strings (bytes)", offs[7], 1, "src/vehicle.c:106-110", sn, "byte table, char reads"))
    return rows


# ---------------------------------------------------------------- vehpaths.bin (DCVQ rows, DCVP blobs; vehicle.c vehicle_paths_load 2479-2523)
def vehpaths_bin(ctx):
    d = ctx.data
    need(d, 8, "vehpaths")
    if d[:4] != b"DCVQ" or u16(d, 4) != 1:
        raise ValueError("not DCVQ v1")
    n = u16(d, 6)
    need(d, 8 + 12 * n, "vehpaths rows")
    rows = [Table("rows (12 B)", 8, 4, "src/vehicle.c:2490", n, "typed dcvq_row_t (u32 offset / size)", stride=12)]
    for i in range(n):
        o = 8 + 12 * i
        off, size = u32(d, o + 4), u32(d, o + 8)
        rows.append(Table(f"row {i} blob", off, 4, "src/vehicle.c:2494", 1, "GUARD: (r->offset & 3) refused (vehicle.c:2494)"))
        if size < 32 or off + size > len(d):
            raise ValueError(f"DCVQ row {i}: blob {off}+{size} outside the file")
        if d[off:off + 4] != b"DCVP":
            raise ValueError(f"DCVQ row {i}: no DCVP at {off}")
        keys = u32(d, off + 12)
        rows.append(Table(f"row {i} DCVP header (32 B)", off, 4, "src/vehicle.c:2495", 1, "typed dcvp_header_t (floats, align 4)"))
        rows.append(Table(f"row {i} DCVP keys (14 B)", off + 32, 2, "src/vehicle.c:2523", keys,
                          "typed dcvp_key_t (int16 x 7)", stride=14))
    return rows


# ---------------------------------------------------------------- decals.pak (DCDL, level.c placed_decals_load 24897-24930, placed_decal_upload 24851)
def decals_pak(ctx):
    d = ctx.data
    need(d, 64, "decals")
    if d[:4] != b"DCDL":
        raise ValueError("not DCDL")
    ver, ntex, count, rows_off = u16(d, 4), u16(d, 6), u32(d, 8), u32(d, 12)
    if ver != 1 or rows_off != 64 + 32 * ntex:
        raise ValueError("decals head (placed_decals.h:39-47)")
    need(d, rows_off + 20 * count, "decals rows")
    rows = [copy_row("head 64 B", 0, 1, "src/placed_decals.h:39-47 (level.c:24905)")]
    rows.append(copy_row("texture rows (32 B)", 64, ntex, "src/level.c:24909-24911 read_at + memcpy", stride=32))
    rows.append(copy_row("decal rows (20 B)", rows_off, count, "src/level.c:24909 read_at", stride=20))
    for t in range(ntex):
        o = 64 + 32 * t
        toff, tbytes = u32(d, o), u32(d, o + 4)
        if toff + tbytes > len(d):
            raise ValueError(f"decal texel {t} outside the file")
        rows.append(copy_row(f"texel block {t} ({tbytes} B)", toff, tbytes, "src/level.c:24851-24858 read_at into memalign32"))
    return rows


# ---------------------------------------------------------------- arenas.bin (DFAR, firefight_arena_file.h ffaf_load 147-170, ffaf_read_nav 176-186)
def arenas_bin(ctx):
    d = ctx.data
    need(d, 8, "arenas")
    if d[:4] != b"DFAR":
        raise ValueError("not DFAR")
    ver, count = u16(d, 4), u16(d, 6)
    if ver not in (1, 2) or not (1 <= count <= 32):
        raise ValueError(f"DFAR version {ver} count {count}")
    entry = 12 if ver == 1 else 20
    need(d, 8 + entry * count, "arenas index")
    rows = [copy_row("head 8 B", 0, 1, "src/firefight_arena_file.h:149-152"),
            copy_row("index rows", 8, count, "src/firefight_arena_file.h:152 fread(index, entry)", stride=entry)]
    for i in range(count):
        e = 8 + entry * i
        contract, o, l = d[e], u32(d, e + 4), u32(d, e + 8)
        if o + l > len(d):
            raise ValueError(f"arena {contract} record outside the file")
        rows.append(copy_row(f"contract {contract} record ({l} B)", o, l, "src/firefight_arena_file.h:170 fread(rec)"))
        if entry == 20:
            no, nl = u32(d, e + 12), u32(d, e + 16)
            if nl:
                rows.append(Table(f"contract {contract} nav graph in file", no, 4, "src/firefight_arena_file.h:163", 1,
                                  "GUARD: (no & 3u) refused (firefight_arena_file.h:163)"))
                if no + nl > len(d):
                    raise ValueError("arena nav outside the file")
                if d[no:no + 4] != b"MPN1":
                    raise ValueError("arena nav is not MPN1")
                nodes, links = u16(d, no + 6), u16(d, no + 8)
                if nl != 12 + 16 * nodes + 8 * links:
                    raise ValueError("arena nav size != header counts")
                # ffaf_read_nav copies the graph to the caller's 4-aligned block; the rows are typed there: offsets are block relative
                rows.append(Table(f"contract {contract} nav nodes (16 B, block)", 12, 4, "src/mp_nav.h:193 (copy: firefight_arena_file.h:176-186)",
                                  nodes, "copied to the caller's 4-aligned block; block-relative offset", stride=16))
                rows.append(Table(f"contract {contract} nav links (8 B, block)", 12 + 16 * nodes, 4, "src/mp_nav.h:194",
                                  links, "copied to the caller's 4-aligned block; block-relative offset", stride=8))
    return rows


# ---------------------------------------------------------------- mpnav.bin / mpnav_<map>.bin (MPN1, mp_nav.h mp_nav_parse 186-200)
def mpnav_bin(ctx):
    d = ctx.data
    need(d, 12, "mpnav")
    if d[:4] != b"MPN1" or u16(d, 4) != 1:
        raise ValueError("not MPN1 v1")
    nodes, links = u16(d, 6), u16(d, 8)
    if len(d) != 12 + 16 * nodes + 8 * links:
        raise ValueError("mpnav size != header counts (mp_nav.h:197)")
    return [copy_row("header 12 B", 0, 1, "src/mp_nav.h:197 (memcpy)"),
            Table("nodes (16 B)", 12, 4, "src/mp_nav.h:193", nodes, "typed mp_nav_node_t, buffer 4-aligned (mp_nav.h:189)", stride=16),
            Table("links (8 B)", 12 + 16 * nodes, 4, "src/mp_nav.h:194", links, "typed mp_nav_link_t (float cost), stride 8", stride=8)]


# ---------------------------------------------------------------- mpgame.bin / mpgame_<map>.bin (MPG1, mp_netgame.h 35-50)
def mpgame_bin(ctx):
    d = ctx.data
    need(d, 20, "mpgame")
    if d[:4] != b"MPG1" or u16(d, 4) not in (1, 2):
        raise ValueError("not MPG1 v1 / v2")
    S, F, I, C, P, PA, L = (u16(d, 6 + 2 * k) for k in range(7))
    o = 20 if u16(d, 4) == 1 else 24
    K = 0 if o == 20 else u16(d, 20)
    if len(d) != o + 28 * S + 20 * F + 32 * I + 8 * C + 8 * P + 64 * PA + 112 * L + 60 * K:
        raise ValueError("mpgame size != header counts (mp_netgame.h mp_netgame_parse)")
    rows = [copy_row(f"header {o} B", 0, 1, "src/mp_netgame.h mp_netgame_parse")]
    rows.append(Table("starts (28 B)", o, 4, "src/mp_netgame.h:45", S, "typed mp_netgame_start_t (float)", stride=28)); o += 28 * S
    rows.append(Table("flags (20 B)", o, 4, "src/mp_netgame.h:46", F, "typed mp_netgame_flag_t (float)", stride=20)); o += 20 * F
    rows.append(Table("items (32 B)", o, 4, "src/mp_netgame.h:47", I, "typed mp_netgame_item_t (float)", stride=32)); o += 32 * I
    rows.append(Table("collections (8 B)", o, 2, "src/mp_netgame.h:48", C, "typed mp_netgame_coll_t (u16 / int16)", stride=8)); o += 8 * C
    rows.append(Table("perms (8 B)", o, 4, "src/mp_netgame.h:49", P, "typed mp_netgame_perm_t (float weight)", stride=8)); o += 8 * P
    rows.append(copy_row("paths (64 B, NUL terminated)", o, PA, "src/mp_netgame.h:50 + :58-59",
                         "char rows: align 1", stride=64))
    o += 64 * PA
    rows.append(Table("lifts (112 B)", o, 4, "src/mp_lift.h mp_lift_t", L,
                      "typed mp_lift_t (float)", stride=112))
    o += 112 * L
    rows.append(Table("kill boxes (60 B)", o, 4, "src/mp_kill.h mp_kill_box_t", K,
                      "typed mp_kill_box_t (float)", stride=60))
    return rows


# ---------------------------------------------------------------- mpcamo.bin (DCMC, mp_camo.h 76-95; level.c mp_level_camo_load 52431)
def mpcamo_bin(ctx):
    d = ctx.data
    need(d, 8, "mpcamo")
    if d[:4] != b"DCMC":
        raise ValueError("not DCMC")
    n = u32(d, 4)
    need(d, 8 + 12 * n, "mpcamo rows")
    return [copy_row("header 8 B", 0, 1, "src/mp_camo.h:76-82"),
            copy_row("rows (u32 tag, f32 ding, f32 rate)", 8, n, "src/mp_camo.h:85-95 memcpy", stride=12)]


# ---------------------------------------------------------------- opence_content.bin (OCCT, net/opence_content.c open 280-300, rows 230-262)
def opence_content_bin(ctx):
    d = ctx.data
    need(d, 128, "opence_content")
    if d[:4] != b"OCCT" or u16(d, 4) != 1 or u16(d, 6) != 128 or u32(d, 28) != 0:
        raise ValueError("OCCT head (opence_content.c:285-287)")
    T, D, P, nbytes = u32(d, 8), u32(d, 12), u32(d, 16), u32(d, 24)
    if nbytes != len(d) or T == 0 or 128 + 12 * T + 8 * D + 24 * P != len(d):
        raise ValueError("OCCT table sizes != file (opence_content.c:291-292)")
    t0 = 128
    d0 = t0 + 12 * T
    p0 = d0 + 8 * D
    return [copy_row("head 128 B", 0, 1, "src/net/opence_content.c:284-292"),
            copy_row("tags (12 B)", t0, T, "src/net/opence_content.c:240-241 read + le32", stride=12),
            copy_row("damage records (8 B)", d0, D, "src/net/opence_content.c:249 read", stride=8),
            copy_row("projectile records (24 B)", p0, P, "src/net/opence_content.c:260 read", stride=24)]


# ---------------------------------------------------------------- opence_source.bin (OCID, net/opence_content_kos.c 127-133)
def opence_source_bin(ctx):
    d = ctx.data
    if len(d) != 48 or d[:4] != b"OCID" or u16(d, 4) != 1 or u16(d, 6) != 48 or not (u32(d, 8) or u32(d, 12)):
        raise ValueError("OCID head (opence_content_kos.c:131-133)")
    return [copy_row("OCID head 48 B (source SHA-256 at 16)", 0, 1, "src/net/opence_content_kos.c:127-133 (net_get16/32)")]


# ---------------------------------------------------------------- pvp_manifest.bin (DPM1, net_manifest.h 44-47, net_manifest_io.h 47-61)
def pvp_manifest_bin(ctx):
    d = ctx.data
    need(d, 16, "pvp_manifest")
    if d[:4] != b"DPM1" or u16(d, 4) != 1:
        raise ValueError("not DPM1 v1")
    n = u16(d, 6)
    if not (1 <= n <= 4096) or len(d) != 16 + 136 * n:
        raise ValueError("DPM1 size != 16 + 136 * count")
    return [copy_row("head 16 B", 0, 1, "src/net_manifest.h:44-47 (net_manifest_io.h:49)"),
            copy_row("records (136 B)", 16, n, "src/net_manifest_io.h:53 fread", stride=136)]


# ---------------------------------------------------------------- sky_zanzibar.bin (ZSKY, level.c og_sky_patch 27020-27040, texels 2495-2498)
def sky_zanzibar_bin(ctx):
    d = ctx.data
    need(d, 16, "sky")
    if d[:4] != b"ZSKY":
        raise ValueError("not ZSKY")
    n = u32(d, 8)
    if not (1 <= n <= 8):
        raise ValueError(f"ZSKY count {n}")
    need(d, 16 + 16 * n, "sky rows")
    rows = [copy_row("head 16 B", 0, 1, "src/level.c:27028"),
            copy_row("rows (16 B)", 16, n, "src/level.c:27034 fread", stride=16)]
    for i in range(n):
        o = 16 + 16 * i
        off, size, lg = u32(d, o + 8), u32(d, o + 12), d[o + 7]
        if off + size > len(d):
            raise ValueError("ZSKY texels outside the file")
        rows.append(copy_row(f"texels {i} ({1 << lg} px, {size} B)", off, size, "src/level.c:2495-2498 read_at into tmp"))
    return rows


# ---------------------------------------------------------------- campaign/controls.bin (DCCT, devices.c device_controls_parse 586-600)
def controls_bin(ctx):
    d = ctx.data
    need(d, 8, "controls")
    if d[:4] != b"DCCT":
        raise ValueError("not DCCT")
    n = u32(d, 4)
    if len(d) != 8 + 40 * n:
        raise ValueError("DCCT size != 8 + 40 * count (devices.c:589)")
    return [copy_row("header 8 B", 0, 1, "src/devices.c:589-591"),
            copy_row("control rows (40 B)", 8, n, "src/devices.c:593-600 memcpy", stride=40)]


# ---------------------------------------------------------------- campaign/devfx.bin (DCDX + DDST / DBSP sections, devices.c device_fx_load 38-80)
def devfx_bin(ctx):
    d = ctx.data
    need(d, 8, "devfx")
    if d[:4] != b"DCDX":
        raise ValueError("not DCDX")
    n = u32(d, 4)
    rows_end = 8 + 48 * n                       # devices.c:43-45: rows of 4 * (2 + DEVICE_FX_KINDS) = 48 B
    need(d, rows_end, "devfx rows")
    rows = [copy_row("header 8 B", 0, 1, "src/devices.c:42-45"),
            copy_row("snd rows (48 B)", 8, n, "src/devices.c:38-60 memcpy", stride=48)]
    o = rows_end
    while o < len(d):
        tag = d[o:o + 4]
        cnt = u32(d, o + 4)
        if tag == b"DDST":
            size, loader = 12, "src/devices.c:58-61"
        elif tag == b"DBSP":
            size, loader = 8, "src/devices.c:63-66"
        else:
            raise ValueError(f"devfx section {tag!r} at {o}")
        if o + 8 + size * cnt > len(d):
            raise ValueError(f"devfx {tag!r} section outside the file")
        rows.append(copy_row(f"{tag.decode()} section ({cnt} rows, {size} B)", o + 8, cnt, loader, stride=size))
        o += 8 + size * cnt
    return rows


# ---------------------------------------------------------------- campaign/bodies.bin (DCBD, level.c placed_bodies_load 10737-10750)
def bodies_bin(ctx):
    d = ctx.data
    need(d, 8, "bodies")
    if d[:4] != b"DCBD":
        raise ValueError("not DCBD")
    n = u32(d, 4)
    if n > 256:
        raise ValueError("DCBD count")
    need(d, 8 + 60 * n, "bodies rows")
    return [copy_row("header 8 B", 0, 1, "src/level.c:10737-10742"),
            copy_row("placed body rows (60 B)", 8, n, "src/level.c:10743-10745 fread (placed_body_row_t 60 B, level.c:8251)", stride=60)]


CHECKS = [
    (r"^[^/]+/campaign/[^/]+\.dccp$", campaign_dccp),
    (r"^[^/]+/campaign/ai\.bin$", ai_bin_current),
    (r"^[^/]+/campaign/objects\.bin$", objects_bin),
    (r"^[^/]+/campaign/blips\.bin$", blips_bin),
    (r"^[^/]+/campaign/cameras\.bin$", cameras_bin),
    (r"^[^/]+/campaign/profiles\.bin$", profiles_bin),
    (r"^[^/]+/campaign/customanim\.bin$", customanim_bin),
    (r"^[^/]+/campaign/targets\.bin$", targets_bin),
    (r"^[^/]+/campaign/cinematics\.bin$", cinematics_bin),
    (r"^[^/]+/campaign/cinematic_paths\.bin$", cinematic_paths_bin),
    (r"^[^/]+/campaign/cinematic_vpaths\.bin$", cinematic_vpaths_bin),
    (r"^[^/]+/campaign/cinematic_anims\.pak$", cinematic_anims_pak),
    (r"^[^/]+/campaign/doorcoll\.pak$", doorcoll_pak),
    (r"^[^/]+/campaign/doorfeat\.pak$", doorfeat_pak),
    (r"^[^/]+/campaign/objcoll\.pak$", objcoll_pak),
    (r"^[^/]+/campaign/objfeat\.pak$", objfeat_pak),
    (r"^[^/]+/vehcoll\.pak$", vehcoll_pak),
    (r"^[^/]+/vehfeat\.pak$", vehfeat_pak),
    (r"^[^/]+/campaign/scripted_impostors\.pak$", scripted_impostors_pak),
    (r"^[^/]+/cutscene_cards\.pak$", cutscene_cards_pak),
    (r"^scene\.bin$", scene_bin),
    (r"^[^/]+/shield\.bin$", shield_bin),
    (r"^[^/]+/vehicles(_[a-z0-9_]+)?\.bin$", vehicles_bin),
    (r"^[^/]+/vehpaths\.bin$", vehpaths_bin),
    (r"^[^/]+/decals\.pak$", decals_pak),
    (r"^[^/]+/arenas\.bin$", arenas_bin),
    (r"^[^/]+/mpnav(_[a-z0-9_]+)?\.bin$", mpnav_bin),
    (r"^[^/]+/mpgame(_[a-z0-9_]+)?\.bin$", mpgame_bin),
    (r"^[^/]+/mpcamo\.bin$", mpcamo_bin),
    (r"^[^/]+/opence_content\.bin$", opence_content_bin),
    (r"^[^/]+/opence_source\.bin$", opence_source_bin),
    (r"^[^/]+/pvp_manifest\.bin$", pvp_manifest_bin),
    (r"^[^/]+/sky_zanzibar\.bin$", sky_zanzibar_bin),
    (r"^[^/]+/campaign/controls\.bin$", controls_bin),
    (r"^[^/]+/campaign/devfx\.bin$", devfx_bin),
    (r"^[^/]+/campaign/bodies\.bin$", bodies_bin),
]
