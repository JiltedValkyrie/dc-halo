"""Hero detail tiers (user ruling 2026-10-20, "better looking Chief", the polygon budget broken on purpose): convert_models.py HERO_TIERS stores the
Chief and his first person hands at Balanced and Fidelity (the whole Xbox source, OpenCE models.c:1046-1051 / first_person_weapons.c:583-596) next to
the Performance lod0; src/model_tier.h picks one by OBJECT DETAIL (compiled and run on the host), level.c draw_regions applies it."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
CHIEF, HANDS = "characters\\cyborg\\cyborg", "characters\\cyborg\\fp\\fp"


class RuleTests(unittest.TestCase):
    def test_model_tier_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "model_tier_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests" / "model_tier_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("model tier ok", result.stdout)

    def test_wiring(self):
        self.assertIn('#include "model_tier.h"', LEVEL)
        self.assertIn("m->tier = model_tier_table(d, size, m->perms);", LEVEL)
        self.assertIn("hero_tier = (unsigned)(object_detail - impostor_detail_levels);", LEVEL)   # OBJECT DETAIL 0 / 1 / 2
        start = LEVEL.index("static void draw_regions(")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn("if (!lod && m->tier) g = (int16_t)model_tier_geom(m->tier, perm, hero_tier, g, m->geoms);", body)   # near only, far untouched


def tier_rows(blob):
    off, count = struct.unpack_from("<II", blob, 88)
    return [struct.unpack_from("<hh", blob, off + 4 * i) for i in range(count)]


def geom_tris(blob, g):
    offs = struct.unpack_from("<9I", blob, 36)
    first, count = struct.unpack_from("<HH", blob, offs[5] + 8 * g)
    return sum(struct.unpack_from("<I", blob, offs[6] + 40 * k + 16)[0] for k in range(first, first + count)) // 3


class ConvertTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("a10")
            cls.tags = {t.path: t for t in cls.m.find("mode")}
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")

    def convert(self, path, budget):
        tag = self.tags[path]
        with mock.patch.dict(cm.BUDGETS, {tag.index: budget, -1: 0} if budget else {}, clear=True), \
                mock.patch.object(cm, "DECIMATE", cm.MODEL_DECIMATE.get(path)):
            return cm.convert(self.m, tag)

    def test_chief_tiers(self):
        blob, stats, _ = self.convert(CHIEF, 1200)
        self.assertEqual((stats["triangles"], stats["vertices"]), (1423, 1952))   # Performance (lod0 + far) unchanged: the seated Chief gate
        rows = tier_rows(blob)
        self.assertEqual(len(rows), stats["perms"])
        near = struct.unpack_from("<h", blob, struct.unpack_from("<9I", blob, 36)[2] + 32)[0]
        balanced, fidelity = (geom_tris(blob, g) for g in rows[0])
        self.assertLess(geom_tris(blob, near), balanced)
        self.assertLess(balanced, fidelity)
        self.assertEqual(fidelity, 2023)   # the whole super high geometry (strip_to_list of the Xbox strips)
        self.assertEqual([(t["tier"], t["triangles"]) for t in stats["tiers"]], [("balanced", balanced), ("fidelity", fidelity)])

    def test_chief_tier_visor_is_the_near_visor(self):
        blob, _, _ = self.convert(CHIEF, 1200)
        offs = struct.unpack_from("<9I", blob, 36)
        nparts = struct.unpack_from("<H", blob, 16)[0]
        parts = [struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k) + struct.unpack_from("<HH", blob, offs[6] + 40 * k + 32) for k in range(nparts)]
        visors = [p for p in parts if p[0] == 3 and p[6]]   # shader 3 is the visor; the records with tessellated alternatives
        self.assertEqual(len(visors), 3)                    # Performance near, Balanced, Fidelity: one record each
        self.assertEqual(len({p[2:] for p in visors}), 1)   # the same vertices, indices and 4x / 16x alternatives
        self.assertEqual(visors[0][5] // 3, 104)

    def test_hands_tiers(self):
        blob, stats, _ = self.convert(HANDS, None)
        self.assertEqual(stats["triangles"], 990)   # Performance: MODEL_DECIMATE 0.5
        balanced, fidelity = (geom_tris(blob, g) for g in tier_rows(blob)[0])
        self.assertTrue(990 < balanced < fidelity)
        self.assertEqual(fidelity, 1618)            # the whole Xbox hands

    def test_other_models_have_no_tier_table(self):
        tag = self.tags["characters\\marine\\marine"] if "characters\\marine\\marine" in self.tags else next(
            t for p, t in self.tags.items() if p.startswith("characters\\") and p not in (CHIEF, HANDS))
        with mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True), mock.patch.object(cm, "DECIMATE", None):
            blob, stats, _ = cm.convert(self.m, tag)
        self.assertEqual(struct.unpack_from("<II", blob, 88), (0, 0))
        self.assertNotIn("tiers", stats)

    def test_lod_only_low_has_no_tiers(self):
        tag = self.tags[CHIEF]
        with mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True), mock.patch.object(cm, "DECIMATE", None):
            blob, _, _ = cm.convert(self.m, tag, True)
        self.assertEqual(struct.unpack_from("<II", blob, 88), (0, 0))


if __name__ == "__main__":
    unittest.main()
