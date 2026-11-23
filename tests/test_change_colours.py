"""Change colours, step 1 (docs/archive/feature/ENEMY_BEHAVIOUR.md "Change colours, step 1"): the vertex-masked change colour of the Jackal skin, the Flood forms,
the marines' faces and the crewmen (convert_models.py CC_VERTEX_MODELS, SHADER_CC, PART_PAD_PACKED; src/level.c cc_part_vertices).

Tag checks need the cache maps (skipped without them); pak checks need a models.pak built with this converter (skipped when it predates it)."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))

SHADER_CC, PART_PAD_PACKED = 8, 0x4000


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def blob_shaders_parts(blob):
    """(shaders [(tag, kind, flags)], parts [(shader, flags, first vertex, count)], vertex pad bytes) of one DCMD blob."""
    (nn, nm, nr, npm, ns, ng, npt, ver) = struct.unpack_from("<8H", blob, 4)
    vcount, = struct.unpack_from("<I", blob, 20)
    offs = struct.unpack_from("<9I", blob, 36)
    shaders = [struct.unpack_from("<IHHII", blob, offs[4] + 16 * i) for i in range(ns)]
    shaders = [(t, k, f) for t, _, k, _, f in shaders]
    parts = [struct.unpack_from("<hHII", blob, offs[6] + 40 * i) for i in range(npt)]
    pads = blob[offs[7] + 15: offs[7] + 24 * vcount: 24]
    return shaders, parts, pads


def models_pak(name):
    path = ROOT / "assets_build" / name / "models.pak"
    if not path.exists():
        return None
    d = path.read_bytes()
    n, = struct.unpack_from("<I", d, 4)
    return {t: d[o:o + s] for t, o, s in (struct.unpack_from("<III", d, 8 + 12 * i) for i in range(n))}


def tag_index(name):
    d = (ROOT / "assets_build" / name / "tagindex.bin").read_bytes()
    n, = struct.unpack_from("<I", d, 4)
    out = {}
    for i in range(n):
        if d[8 + 12 * i:12 + 12 * i] != b"edom":   # render models only (the class is stored reversed; a biped shares the path)
            continue
        off, = struct.unpack_from("<I", d, 8 + 12 * i + 4)
        out[d[off:d.index(0, off)].decode("latin1")] = i
    return out


@unittest.skipUnless(XISO, xiso_config.REASON)
class Converter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("b30")
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"b30 tags unavailable: {e}")
        import convert_models as cm
        cls.cm = cm

    def shader(self, path):
        t = next(t for t in self.m.tags if t.path == path)
        return type("Dep", (), {"cls": t.cls, "tag": t, "path": t.path})()

    def test_sources(self):
        """The Jackal's skin shaders take change colour A (their `change color source`); the shield sotr, an Elite's armour (step 2) and a
        model outside the list take none."""
        jackal = "characters\\jackal\\jackal"
        for name in ("head", "arms", "torso", "legs"):
            self.assertEqual(self.cm.cc_vertex_source(self.shader(f"characters\\jackal\\shaders\\jackal {name}"), jackal), 0, name)
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\jackal\\shaders\\jackal shield"), jackal))
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\elite\\shaders\\elite torso"), "characters\\elite\\elite"))
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\jackal\\shaders\\jackal head"), "characters\\elite\\elite"))


@unittest.skipUnless(XISO, xiso_config.REASON)
class BuiltPaks(unittest.TestCase):
    def check_model(self, name, path, want_packed):
        pak = models_pak(name)
        if pak is None:
            self.skipTest(f"{name} models.pak not built")
        tag = tag_index(name).get(path)
        if tag is None or tag not in pak:
            self.skipTest(f"{path} not in {name}")
        shaders, parts, pads = blob_shaders_parts(pak[tag])
        cc = [i for i, (_, _, f) in enumerate(shaders) if f & SHADER_CC]
        if not cc:
            self.skipTest(f"{name} models.pak predates change colours, step 1")
        packed = [p for p in parts if p[1] & PART_PAD_PACKED]
        for p in packed:
            self.assertIn(p[0], cc, "only a change colour shader's part packs its pad byte")
        if want_packed:
            self.assertTrue(packed, f"{path}: the sheen (RED) and the change colour share the pad byte on the near mesh")
        else:
            self.assertFalse(packed, f"{path}: no RED user, the mask has the whole byte")
        masked = [b for p in parts if p[0] in cc and not p[1] & PART_PAD_PACKED for b in pads[p[2]:p[2] + p[3]]]
        self.assertTrue(masked or packed, path)
        return shaders, cc

    def test_jackal_b30(self):
        shaders, cc = self.check_model("b30", "characters\\jackal\\jackal", True)
        self.assertTrue(all((shaders[i][2] >> 16) & 3 == 0 for i in cc), "change colour A")

    def test_flood_c40(self):
        for path in ("characters\\floodcombat_human\\floodcombat_human", "characters\\floodcarrier\\floodcarrier"):
            shaders, cc = self.check_model("c40", path, False)
            self.assertTrue(all((shaders[i][2] >> 16) & 3 == 1 for i in cc), f"{path}: change colour B")


@unittest.skipUnless(XISO, xiso_config.REASON)
class Step2Copies(unittest.TestCase):
    """Change colours, step 2 (docs/archive/feature/ENEMY_BEHAVIOUR.md "Change colours, step 2"): convert_bitmaps.py cc_copy_table / apply_cc_copy and level.c's VRAM
    guard (cc_copies_decide, cc_copy_texture) compiled on the host."""

    def test_bake(self):
        """A copy is the base x lerp(1, colour, BLUE): untouched where the mask is 0, base x colour where it is 1."""
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cb
        img = Image.fromarray(np.full((4, 4, 4), 200, np.uint8), "RGBA")
        mask = np.zeros((4, 4), np.float32)
        mask[:, 2:] = 1.0
        old = cb.cbm_decode_mask
        cb.cbm_decode_mask = lambda m, tag, size: mask
        try:
            out = np.asarray(cb.apply_cc_copy(None, img, (0.5, 0.25, 1.0), None))
        finally:
            cb.cbm_decode_mask = old
        self.assertEqual(out[0, 0].tolist(), [200, 200, 200, 200])
        self.assertEqual(out[0, 3].tolist(), [100, 50, 200, 200])
        self.assertEqual([round(c, 3) for c in cb.hsv_midpoint((255, 0, 0), (255, 0, 255))], [1.0, 0.0, 0.5])   # the hue's short way round

    def test_table_follows_the_palette(self):
        """b30: every copy row is the weapons.bin v9 palette row the variants of that armour pick (export_weapons.Palette, same order)."""
        try:
            import halotags as ht
            m = ht.load_map("b30")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"b30 tags unavailable: {e}")
        import convert_bitmaps as cb
        table = cb.cc_copy_table(m)
        by_name = {m.tags[k].path.split("\\")[-1]: sorted((r, tuple(round(c, 2) for c in rgb)) for r, rgb, *_ in v if len(_) == 1) for k, v in table.items()}
        self.assertEqual([c for _, c in by_name["elite torso"]], [(0.31, 0.3, 0.53), (0.25, 0.08, 0.09)])   # minor blue, major dark red
        self.assertIn((0.84, 0.47, 0.16), [c for _, c in by_name["grunt torso"]])                           # grunt minor orange
        self.assertTrue(all(r < cb.CC_COPY_ROWS for v in table.values() for r, *_ in v))
        path = ROOT / "assets_build/b30/weapons.json"
        if path.exists():
            import json
            variants = {v["path"]: v for v in json.loads(path.read_text(encoding="utf-8"))["variants"]}
            minor = variants["characters\elite\elite minor\elite minor plasma rifle"]["palette"]
            self.assertIn(minor[0], [r for r, _ in by_name["elite torso"]], "the copy row is the variant's palette row")

    def test_b30_copies_in_bitmaps_pak(self):
        """The built b30 bitmaps.pak holds the armour copies at data index 0xC0 + row (none past 0xEF), each the size of a base entry."""
        path = ROOT / "assets_build/b30/bitmaps.pak"
        if not path.exists():
            self.skipTest("b30 bitmaps.pak not built")
        d = path.read_bytes()
        n, = struct.unpack_from("<I", d, 4)
        rows = [struct.unpack_from("<IIIHHHBBBBH", d, 8 + 32 * i) for i in range(n)]
        copies = [r for r in rows if 0xC0 <= r[9] < 0xF0]
        if not copies:
            self.skipTest("b30 bitmaps.pak predates change colours, step 2")
        bases = {r[0]: r for r in rows if r[9] == 0}
        for r in copies:
            self.assertIn(r[0], bases)
            self.assertEqual((r[2], r[5], r[8]), (bases[r[0]][2], bases[r[0]][5], bases[r[0]][8]), "same bytes, side and mips as the base")

    def guard(self, script):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = (ROOT / "src/level.c").read_text(encoding="utf-8")

        def grab(pattern):
            m = re.search(pattern, src, re.M | re.S)
            self.assertIsNotNone(m, pattern)
            return m.group()
        pieces = [grab(r"^#ifndef CHANGE_COLOUR_MAPS.*?^static struct \{ uint8_t on, decided; uint32_t free_kb, need_kb, denied; \} cc_copies;"),
                  grab(r"^static void cc_copies_decide\(void\) \{.*?^\}"),
                  grab(r"^static gpu_texture \*cc_copy_texture\(int base, unsigned row, int scope\) \{.*?^\}")]
        c = r"""#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#define FIT_SLACK (192u * 1024u)
typedef struct { uint32_t tag; uint32_t size; uint8_t data_index; } pak_texture;
typedef struct { void *mem; int tried; uint32_t fail_free; } gpu_texture;
static pak_texture entries[8]; static gpu_texture textures[8]; static uint32_t entry_count; static int cinema_mode;
static size_t avail; static int uploads;
#define OB_RECRUIT_ROW0 30u   /* outpost_bodies.h: the recruits' copy rows; cc_copies_decide counts them only when a FIREFIGHT match's bots wear them */
static int firefight_mode; static uint64_t ff_cc_rows;
static size_t pvr_mem_available(void) { return avail; }
static size_t vram_free_now(void) { return avail; }
static int find_entry(uint32_t tag, int di) { for (uint32_t i = 0; i < entry_count; i++) if (entries[i].tag == tag && entries[i].data_index == di) return (int)i; return -1; }
static gpu_texture *texture_for_scope(int e, int scope) { (void)scope; if (!textures[e].mem) { uploads++; textures[e].mem = &textures[e]; avail -= entries[e].size; } return &textures[e]; }
""" + "\n".join(pieces) + r"""
int main(void) {
    entries[0] = (pak_texture){ 100, 7510, 0 };       /* elite torso */
    entries[1] = (pak_texture){ 100, 7510, 0xC2 };    /* its copy for palette row 2 */
    entries[2] = (pak_texture){ 100, 7510, 0xC3 };
    entry_count = 3;
""" + script + r"""
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "g.c").write_text(c, encoding="utf-8")
            exe = Path(tmp) / "g.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", str(Path(tmp) / "g.c"), "-o", str(exe)], check=True)
            return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout

    def test_guard_off_when_short(self):
        """After the load 300 KB free: the copies (2 x 7.5 KB) + the 192 KB kept free fit -> on; 200 KB -> off, the armour keeps its base map."""
        out = self.guard(r"""
    avail = 300 * 1024; cc_copies_decide();
    printf("on %d need %u\n", cc_copies.on, (unsigned)cc_copies.need_kb);
    printf("copy %d\n", cc_copy_texture(0, 2, 0) == &textures[1]);
    avail = 200 * 1024; textures[1].mem = NULL; cc_copies_decide();
    const int off_copy = cc_copy_texture(0, 2, 0) != NULL;
    printf("on %d copy %d uploads %d\n", cc_copies.on, off_copy, uploads);
""")
        self.assertIn("on 1 need 206", out)
        self.assertIn("copy 1", out)
        self.assertIn("on 0 copy 0 uploads 1", out)

    def test_lazy_upload_never_spends_the_slack(self):
        """Allowed after the load, but by the time the copy is first drawn the pool fell under copy + 192 KB: refused, counted, base map kept."""
        out = self.guard(r"""
    avail = 300 * 1024; cc_copies_decide();
    avail = 195 * 1024;
    const int got = cc_copy_texture(0, 2, 0) != NULL, other = cc_copy_texture(0, 9, 0) != NULL;
    printf("copy %d denied %u uploads %d row %d\n", got, (unsigned)cc_copies.denied, uploads, other);
""")
        self.assertIn("copy 0 denied 1 uploads 0 row 0", out)


if __name__ == "__main__":
    unittest.main()
