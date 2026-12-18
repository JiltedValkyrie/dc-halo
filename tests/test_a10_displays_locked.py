"""THE a10 DISPLAY LOCK (her order 2026-11-04, AGENTS.md "F78 and F82 FROZEN"): the two screens stay exactly as booted-approved; everything else in a10 is open again.
F78 = the bridge command display model (models.pak tag 1704: texanim section, NO band layer table, its 12 shaders, their base / detail bitmaps) and the code that drops its band layers.
F82 = the bridge NAV wall screens: the `monitors` senv (shader tag 3274, base bitmap 3275) with its self-illumination row, RED mask (bitmap 3277, data index 0xA0), its bump map 3276 (the detail row)
and reflection cube 143 (the world_env row), the material rows, the chunks that draw them in every a10 BSP (vertices incl. the baked light, indices, the .dlu lightmap uv of a10_space), the lightmap page
each screen material uses (F82: frame = base x (lightmap + glow), so a lighting rebake that moves a screen lightmap fails here), and the self-illumination pass in src/level.c (draw_self_illum, si_fill,
SI_* constants, the loader row, the offset colour, the 2ab header).
LIMITS: a source pin cannot cover what those functions call (chunk batching, texture upload / mips, fog, PVR list sort, the bump path); the proof for a change there is a byte compare of the displays'
output (tests/test_a10_bridge_isolation.py compares the display's texanim VALUES on the host, it does not render). Spans pinned by hash: draw_self_illum, si_fill, ta_layers_multiplied_drop, dynlight_self_illum,
dynlight_si_colour, the dyn_bind span from `static void dyn_bind(void) {` to `if (!dyn_set.object_count) return;` (any edit of the self-illumination loading inside it fails, lamps included, by design) and the detail-layer
header block from its pvr_poly_cxt_txr to pvr_poly_compile(&t->detail_mul2, &c). Not pinned (other objects): `monitor glow` 3295, `monitor glass` 3296 / 3297, every lamp.
Never re-pin to make it pass: prove the displays identical (same sha256), or the change is not allowed. The baked pieces are skipped when assets_build/a10 is absent; the source pins always run.
Pinned values: tests/a10_displays_locked_data.py (generated from the booted-approved bake; print them with `python tests/test_a10_displays_locked.py --print`)."""
import hashlib
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
A10 = ROOT / "assets_build" / "a10"
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
DYNLIGHT_C = (ROOT / "src" / "dynlight.c").read_text(encoding="utf-8")
CMD_DISPLAY_TAG = 1704
MONITORS_SHADER = 3274          # levels\a10\shaders\monitors (the nav wall screens' senv)
MONITORS_BITMAPS = (3275, 3277, 3276, 143)  # its base bitmap, `monitors glow` (self-illumination map; RED mask = data index 0xA0), `monitors bump` (detail row), `cube map pillar controls` (world_env row)
SI_ROW = struct.Struct("<IIfI3f3fb3xff12x")        # export_dynamic_lights.SELF_ILLUM
DYL_HEADER = struct.Struct("<4sI7HH8x")
DYL_OBJECT, DYL_CC, DYL_LIGHT, DYL_FUNCTION, DYL_GEL = 48, 32, 128, 64, 6 * 16 * 16 * 3


def sha(b):
    return hashlib.sha256(b).hexdigest()[:16]


# ---- baked pieces -------------------------------------------------------------------------------------------------------------------------------------------------------

def pak_rows(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    return data, [struct.unpack_from("<III", data, 8 + 12 * i) for i in range(count)]


def command_display_blob():
    data, rows = pak_rows(A10 / "models.pak")
    for tag, off, size in rows:
        if tag == CMD_DISPLAY_TAG:
            return data[off:off + size]
    return None


_PAK = {}


def pak():
    """(bytes, entries) of the staged a10 bitmaps.pak, read once."""
    if not _PAK:
        import texture_audit as ta
        data = (A10 / "bitmaps.pak").read_bytes()
        _PAK["v"] = (data, ta.pak_entries(data))
    return _PAK["v"]


def bitmap_entries(tags):
    """{tag: [(data index, size, side, sha of the entry's bytes), ...]}: every pak entry of those bitmap tags (the base map, its mips are inside the entry, the derived RED mask)."""
    data, entries = pak()
    out = {t: [] for t in tags}
    for (tag, idx), e in sorted(entries.items()):
        if tag in out:
            out[tag].append((idx, e["size"], e["side"], sha(data[e["off"]:e["off"] + e["size"]])))
    return out


def lightmap_entry(tag, index):
    """(size, side, sha) of one lightmap page, bitmaps.pak (lightmap tag, page)."""
    data, entries = pak()
    e = entries.get((tag, index))
    return None if e is None else (e["size"], e["side"], sha(data[e["off"]:e["off"] + e["size"]]))


def f78_facts():
    b = command_display_blob()
    if b is None:
        return None
    n_shaders = struct.unpack_from("<H", b, 12)[0]
    shader_off = struct.unpack_from("<9I", b, 36)[4]
    shaders = [struct.unpack_from("<IHHII", b, shader_off + 16 * i) for i in range(n_shaders)]     # shader tag, permutation, kind, base bitmap tag, flags
    detail_off, detail_n = struct.unpack_from("<II", b, 72)
    details = [struct.unpack_from("<I", b, detail_off + 20 * i)[0] for i in range(detail_n)]
    tags = sorted({s[3] for s in shaders if s[3] != 0xFFFFFFFF} | {d for d in details if d != 0xFFFFFFFF})
    return dict(size=len(b), version=struct.unpack_from("<H", b, 18)[0], texanim=struct.unpack_from("<II", b, 96), layers=struct.unpack_from("<II", b, 104),
                blob=sha(b), shaders=shaders, shader_table=sha(struct.pack("<%dI" % (4 * n_shaders), *[v for s in shaders for v in (s[0], s[1] | (s[2] << 16), s[3], s[4])])),
                details=details, bitmaps=bitmap_entries(tags))


def monitors_si_rows(dyl):
    y = dyl.read_bytes()
    _, _, n_obj, n_light, n_fn, n_gel, n_lit, n_cc, n_si, n_fl = DYL_HEADER.unpack_from(y, 0)
    at = DYL_HEADER.size + n_obj * DYL_OBJECT + n_fn * DYL_FUNCTION + n_cc * DYL_CC + n_light * DYL_LIGHT + n_gel * DYL_GEL + n_lit * 4
    rows = []
    for i in range(n_si):
        raw = y[at + i * SI_ROW.size:at + (i + 1) * SI_ROW.size]
        row = tuple(round(v, 6) if isinstance(v, float) else v for v in SI_ROW.unpack(raw))
        if row[0] == MONITORS_SHADER:
            rows.append(row + (sha(raw),))   # the raw row bytes too: the rounded values hide a last-bit float change
    return rows


def bsp_monitors(dcb, dyl):
    """The screens in one BSP: the senv's self-illumination row, the material rows (lightmap index left out), their detail / world_env side rows, the texanim records, the chunk geometry."""
    b = dcb.read_bytes()
    version = struct.unpack_from("<I", b, 4)[0]
    n_mat, _, n_chunk = struct.unpack_from("<III", b, 8)
    lightmap_tag = struct.unpack_from("<I", b, 60)[0]
    mat_off, _, chunk_off, vert_off, idx_off = struct.unpack_from("<5I", b, 64)
    dlu = dcb.with_suffix(".dlu").read_bytes() if dcb.with_suffix(".dlu").exists() else b""     # the per-vertex lightmap uv of a LIGHTMAP_LAYER BSP (a10_space)
    detail_off, world_off = struct.unpack_from("<I", b, 108)[0], struct.unpack_from("<I", b, 116)[0]
    mats, sides, lightmaps = [], [], []
    for i in range(n_mat):
        shader, lm, flags, base, kind, two = struct.unpack_from("<IhHIHH", b, mat_off + 16 * i)
        if shader == MONITORS_SHADER:
            mats.append((i, shader, lm, flags, base, kind, two))      # the lightmap page index is part of the row: a moved page is a changed screen
            lightmaps.append((lightmap_tag, lm, lightmap_entry(lightmap_tag, lm)))
            sides.append((sha(b[detail_off + 40 * i:detail_off + 40 * i + 40]) if detail_off else "", sha(b[world_off + 40 * i:world_off + 40 * i + 40]) if world_off else ""))
    index = {m[0] for m in mats}
    texanim = []
    if version >= 7:
        t_off, t_n = struct.unpack_from("<II", b, 128)
        texanim = [sha(b[t_off + 80 * r:t_off + 80 * r + 80]) for r in range(t_n) if struct.unpack_from("<H", b, t_off + 80 * r)[0] in index]
    chunks = []
    for k in range(n_chunk):
        cluster, material, first_index, index_count, first_vertex, vertex_count = struct.unpack_from("<HHIIII", b, chunk_off + 48 * k)
        if material in index:
            chunks.append((material, vertex_count, index_count, sha(b[vert_off + 32 * first_vertex:vert_off + 32 * (first_vertex + vertex_count)]),
                           sha(b[idx_off + 2 * first_index:idx_off + 2 * (first_index + index_count)]),
                           sha(dlu[16 + 4 * first_vertex:16 + 4 * (first_vertex + vertex_count)]) if dlu else ""))
    return dict(si=monitors_si_rows(dyl), materials=mats, sides=sides, lightmaps=lightmaps, texanim=texanim, chunks=chunks)


def f82_facts():
    bsp = {}
    for dcb in sorted((A10 / "bsp").glob("*.dcb")):
        if dcb.with_suffix(".dyl").exists():
            bsp[dcb.stem] = bsp_monitors(dcb, dcb.with_suffix(".dyl"))
    return dict(bsp=bsp, bitmaps=bitmap_entries(MONITORS_BITMAPS))


def facts():
    return dict(f78=f78_facts(), f82=f82_facts())


# ---- source ---------------------------------------------------------------------------------------------------------------------------------------------------------------

def code_only(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"\s+", " ", re.sub(r"//[^\n]*", "", text)).strip()


def span(src, start, end, include_end=True):
    """The text from `start` to `end` (end included); fails with the missing marker named, so a moved or reworded line reads as a lock failure."""
    assert start in src, f"locked source line gone: {start!r}"
    i = src.index(start)
    assert end in src[i:], f"locked source end gone: {end!r}"
    j = src.index(end, i)
    return src[i:j + (len(end) if include_end else 0)]


def header_block():
    """The detail-layer header code (the 2ab blend the self-illumination pass draws with), anchored on code: from the last pvr_poly_cxt_txr(... PVR_LIST_TR_POLY ...) before the detail_mul2 compile to that compile."""
    end_marker = "pvr_poly_compile(&t->detail_mul2, &c);"
    assert end_marker in LEVEL, f"locked source line gone: {end_marker!r}"
    end = LEVEL.index(end_marker) + len(end_marker)
    start = LEVEL.rfind("pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY", 0, end)
    assert start >= 0, "locked source line gone: the detail layer header's pvr_poly_cxt_txr"
    return LEVEL[start:end]


def source_facts():
    import texanim
    texanim_src = Path(texanim.__file__).read_text(encoding="utf-8")
    i = texanim_src.index("def multiplied_only(")
    return dict(
        draw_self_illum=sha(code_only(span(LEVEL, "static void draw_self_illum(", "\n}\n")).encode()),
        si_fill=sha(code_only(span(LEVEL, "static void si_fill(", "\n}\n")).encode()),
        si_loader=sha(code_only(span(LEVEL, "static void dyn_bind(void) {", "if (!dyn_set.object_count) return;")).encode()),
        si_header=sha(code_only(header_block()).encode()),
        dynlight_self_illum=sha(code_only(span(DYNLIGHT_C, "const dynlight_si_t *dynlight_self_illum(", "\n}\n")).encode()),
        dynlight_si_colour=sha(code_only(span(DYNLIGHT_C, "void dynlight_si_colour(", "\n}\n")).encode()),
        ta_layers_multiplied_drop=sha(code_only(span(LEVEL, "static void ta_layers_multiplied_drop(", "\n}\n")).encode()),
        multiplied_only=sha(code_only(texanim_src[i:texanim_src.index("\n\n\n", i)]).encode()),
        multiplied_paths=sha(repr(texanim.MULTIPLIED_ONLY_PATHS).encode()),
    )


# the exact lines (whitespace-normalised) that must stay in src/level.c: the constants, the draw call, the per-vertex fill and offset colour picks, the F78 drop and its two call sites
LEVEL_LINES = (
    "#define SI_NEUTRAL 0.5f",
    "#define SI_OFFSET_ARGB 0x00808080u",
    "#define SI_VERTEX_BUDGET 1500u",
    "DETAIL_SPLIT(DS_SELFILLUM, draw_self_illum());",
    "if (si_mode) si_fill(c);",
    "if (si_oargb) return si_oargb;",
    "out->oargb = bump_parameters ? bump_parameters : si_oargb ? si_oargb : detail_offset_n > 0.0f ? detail_fade_offset(v[i][5], detail_offset_n) : ship_fog_oargb;",
    'static const char *const TA_LAYERS_MULTIPLIED[] = { "levels\\\\a10\\\\devices\\\\command display\\\\command display" };',
    "ta_layers_multiplied_drop(m, name);   /* F78 */",
    "ta_layers_multiplied_drop(nm, tn);   /* F78 */",
)


def squash(text):
    return re.sub(r"\s+", " ", text)


from a10_displays_locked_data import LOCK  # noqa: E402


class DisplaySource(unittest.TestCase):
    def test_level_lines_of_both_displays_are_present(self):
        flat = squash(LEVEL)
        for line in LEVEL_LINES:
            with self.subTest(line=line):
                self.assertIn(squash(line), flat)
        self.assertEqual(LEVEL.count("ta_layers_multiplied_drop("), 3)   # the definition and its two model-load call sites
        self.assertEqual(LEVEL.count("draw_self_illum()"), 1)            # the call; draw_self_illum(void) is the definition

    def test_function_bodies_are_the_pinned_ones(self):
        """Comments and spacing are ignored; one changed token fails. A change a shared path needs: prove the displays identical (the bake pins below), then say so in the tracker row."""
        self.assertEqual(LOCK["source"], source_facts())


@unittest.skipUnless((A10 / "models.pak").exists() and (A10 / "bsp").exists() and (A10 / "bitmaps.pak").exists(), "a10 bake not present")
class DisplayBake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.now = facts()

    def test_f78_command_display_model_and_its_bitmaps(self):
        now = self.now["f78"]
        self.assertIsNotNone(now, "command display model missing from a10 models.pak")
        self.assertEqual(now["layers"], (0, 0), "F78: the band layer table must stay empty (multiplied_only)")
        self.assertEqual(now, LOCK["f78"])

    def test_f82_monitors_screens_in_every_bsp(self):
        self.assertEqual(sorted(self.now["f82"]["bsp"]), sorted(LOCK["f82"]["bsp"]))
        for name, g in LOCK["f82"]["bsp"].items():
            with self.subTest(bsp=name):
                self.assertEqual(self.now["f82"]["bsp"][name], g)

    def test_f82_monitors_bitmaps_and_red_mask(self):
        self.assertEqual(self.now["f82"]["bitmaps"], LOCK["f82"]["bitmaps"])
        self.assertTrue([e for e in self.now["f82"]["bitmaps"][3277] if e[0] == 0xA0], "the monitors glow RED mask (data index 0xA0) is gone")


if __name__ == "__main__":
    if "--print" in sys.argv:
        import pprint
        out = dict(source=source_facts(), f78=f78_facts(), f82=f82_facts())
        print('"""Pinned a10 DISPLAY pieces for test_a10_displays_locked.py (F78 / F82, AGENTS.md). Generated from the booted-approved a10 bake; never re-pin to silence the test."""\n')
        print("LOCK = " + pprint.pformat(out, width=170, sort_dicts=True))
    else:
        unittest.main()
