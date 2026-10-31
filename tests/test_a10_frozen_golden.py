"""GOLDEN for the FROZEN a10 work (AGENTS.md "F78 and F82 are FROZEN"): any change to shared code (level.c SI_*, texanim.py, convert_bsp / device texture rows,
convert_bitmaps self_illum_entry, export_dynamic_lights) that alters a10's baked output fails here. Never re-pin to make it pass: prove a10 identical instead.
F78: the a10 command display model (models.pak tag 1704) keeps its texanim section and NO extra layer table (multiplied_only drops the seven band rows).
F82: per a10 BSP the self-illumination rows (the `monitors` family: scale, flags, on / off colour, function, period, phase), the materials that carry them,
the BSP texanim table, and the derived RED masks (bitmaps.pak data index 0xA0). Baked files are skipped when absent; the level.c source pins always run."""
import hashlib
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A10 = ROOT / "assets_build" / "a10"
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
CMD_DISPLAY_TAG = 1704
SI_ROW = struct.Struct("<IIfI3f3fb3xff12x")        # export_dynamic_lights.SELF_ILLUM
DYL_HEADER = struct.Struct("<4sI7HH8x")
DYL_OBJECT, DYL_CC, DYL_LIGHT, DYL_FUNCTION, DYL_GEL = 48, 32, 128, 64, 6 * 16 * 16 * 3


def sha(b):
    return hashlib.sha256(b).hexdigest()[:16]


def pak_rows(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    return data, [struct.unpack_from("<III", data, 8 + 12 * i) for i in range(count)]


def command_display():
    data, rows = pak_rows(A10 / "models.pak")
    for tag, off, size in rows:
        if tag == CMD_DISPLAY_TAG:
            b = data[off:off + size]
            return dict(size=size, version=struct.unpack_from("<H", b, 18)[0], texanim=struct.unpack_from("<II", b, 96), layers=struct.unpack_from("<II", b, 104), sha=sha(b))
    return None


def si_rows(dyl):
    y = dyl.read_bytes()
    _, _, n_obj, n_light, n_fn, n_gel, n_lit, n_cc, n_si, n_fl = DYL_HEADER.unpack_from(y, 0)
    at = DYL_HEADER.size + n_obj * DYL_OBJECT + n_fn * DYL_FUNCTION + n_cc * DYL_CC + n_light * DYL_LIGHT + n_gel * DYL_GEL + n_lit * 4
    return [tuple(round(v, 6) if isinstance(v, float) else v for v in SI_ROW.unpack_from(y, at + i * SI_ROW.size)) for i in range(n_si)]


def bsp_facts(dcb, dyl):
    b = dcb.read_bytes()
    version = struct.unpack_from("<I", b, 4)[0]
    n_mat = struct.unpack_from("<I", b, 8)[0]
    mat_off = struct.unpack_from("<I", b, 64)[0]
    rows = si_rows(dyl)
    shaders = {r[0] for r in rows}
    mats = []
    for i in range(n_mat):
        shader, lm, flags, base, kind, two = struct.unpack_from("<IhHIHH", b, mat_off + 16 * i)
        if shader in shaders:
            mats.append((i, shader, kind, flags, two))
    table = b""
    if version >= 7:
        t_off, t_n = struct.unpack_from("<II", b, 128)
        table = b[t_off:t_off + 80 * t_n]
    return dict(version=version, si=rows, si_materials=mats, texanim=(len(table) // 80, sha(table)))


def mask_facts():
    data, rows = pak_rows(A10 / "bitmaps.pak")
    out = {}
    for tag, off, size in rows:     # the pak index key is the tag id; the data index lives in the entry itself (texture_audit.pak_entries)
        pass
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import texture_audit as ta
    for (tag, idx), e in sorted(ta.pak_entries(data).items()):
        if idx == 0xA0:
            out[tag] = (e["size"], e["side"], e["height"], sha(data[e["off"]:e["off"] + e["size"]]))
    return out


def facts():
    bsp = {}
    for dcb in sorted((A10 / "bsp").glob("*.dcb")):
        dyl = dcb.with_suffix(".dyl")
        if dyl.exists():
            bsp[dcb.stem] = bsp_facts(dcb, dyl)
    return dict(command_display=command_display(), bsp=bsp, masks=mask_facts())


GOLDEN = None   # filled below


def body(name):
    i = LEVEL.index(f"static void {name}(")
    return LEVEL[i:LEVEL.index("\n}\n", i)]


def code_only(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"\s+", " ", re.sub(r"//[^\n]*", "", text)).strip()


class A10FrozenSource(unittest.TestCase):
    def test_f82_self_illum_pass_code_is_unchanged(self):
        """The F82 multiply: constants, the draw_self_illum body (comments and spacing ignored) and the loader's material -> row match."""
        self.assertIn("#define SI_NEUTRAL 0.5f", LEVEL)
        self.assertIn("#define SI_OFFSET_ARGB 0x00808080u", LEVEL)
        self.assertEqual(SRC["draw_self_illum"], sha(code_only(body("draw_self_illum")).encode()))
        self.assertEqual(SRC["si_fill"], sha(code_only(body("si_fill")).encode()))

    def test_f78_command_display_layer_drop_is_unchanged(self):
        self.assertIn('static const char *const TA_LAYERS_MULTIPLIED[] = { "levels\\\\a10\\\\devices\\\\command display\\\\command display" };', LEVEL)
        self.assertEqual(SRC["ta_layers_multiplied_drop"], sha(code_only(body("ta_layers_multiplied_drop")).encode()))
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import texanim
        self.assertEqual(texanim.MULTIPLIED_ONLY_PATHS, ("levels\\a10\\devices\\command display\\shaders\\",))
        src = Path(texanim.__file__).read_text(encoding="utf-8")
        i = src.index("def multiplied_only(")
        self.assertEqual(SRC["multiplied_only"], sha(code_only(src[i:src.index("\n\n\n", i)]).encode()))


@unittest.skipUnless((A10 / "models.pak").exists() and (A10 / "bsp").exists() and (A10 / "bitmaps.pak").exists(), "a10 bake not present")
class A10FrozenBake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.now = facts()

    def test_f78_command_display_blob_is_the_pinned_one(self):
        c = self.now["command_display"]
        self.assertIsNotNone(c, "command display model missing from a10 models.pak")
        self.assertEqual(c["layers"], (0, 0), "F78: the band layer table must stay empty")
        self.assertEqual(c, GOLDEN["command_display"])

    def test_f82_self_illumination_rows_and_materials_per_bsp(self):
        self.assertEqual(sorted(self.now["bsp"]), sorted(GOLDEN["bsp"]))
        for name, g in GOLDEN["bsp"].items():
            with self.subTest(bsp=name):
                self.assertEqual(self.now["bsp"][name], g)

    def test_f82_red_masks_are_unchanged(self):
        self.assertEqual(self.now["masks"], GOLDEN["masks"])


if __name__ == "__main__":
    unittest.main()
