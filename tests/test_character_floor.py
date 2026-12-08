"""Character near floor (user rulings 2026-10-22: "Far is way too scary for LOD low... never show that up close"; docs/PERF_NOTES.md "Character
near floor"). A non-hero character draws its far mesh (super low) only below its own OpenCE super-low cutoff, detail_cutoff_pixels[1] of the
projected bounding sphere (models.c:1059-1063): convert_models.py CHARACTER_FLOOR writes that cutoff and the biped's bounding radius as a far head in
the model's tier table, level.c draw_models (character_floor) keeps the near mesh above it against the port's card, budget and character LOD rules.
Also CUT_REJECTS: the armoured marine's far cut of the two cap heads (the "pointy white hat") is left out for Halo's own super low."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
MARINE = "characters\\marine_armored\\marine_armored"


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def body(name):
    start = LEVEL.index(name)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


@unittest.skipUnless(XISO, xiso_config.REASON)
class Rule(unittest.TestCase):
    def test_character_floor_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "character_floor_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/character_floor_test.c"), str(ROOT / "src/impostor.c"), "-o", str(exe), "-lm"], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("character floor ok", result.stdout)
            self.assertIn("marine  cutoff 30 px  radius 0.40  floor 12.19 wu", result.stdout)

    def test_wiring(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("return m->character && !m->hero && !pl->vehicle && m->tier.far_pixels > 0.0f;", body("static int character_floor("))
        self.assertIn("model_tier_far_hold(&m->tier, tier_focal, pl->scale, lod_depth, (cinema_mode && pl->movie_star) || johnson_high,", draw)   # the edge's hold band
        self.assertIn("if (floor_far_state && !translucent) *floor_far_state = (uint8_t)(lod_far | (*floor_far_state & SXFAR_STATE));", draw)   # only the opaque pass moves the state (bit 1: SUPER XFAR, test_super_xfar)
        self.assertIn("placement_floor_far = calloc(placement_capacity, 1);", LEVEL)
        self.assertEqual(LEVEL.count("free(placement_floor_far);"), 3)
        self.assertIn("const int floor_near = (char_floor && !lod_far) || near_guard;", draw)   # near_guard: her rule 2026-10-25, no far model up close for an enemy or bot without a floor of its own
        self.assertIn("const int halo_lod_far = lod_far && !char_floor;", draw)   # the Chief and the vehicles keep the forced far mesh
        self.assertIn(".floor_near = floor_near,", draw)
        self.assertIn("mode = lod_far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;", draw)
        self.assertIn(".character = m->character && !char_floor,", draw)        # the 12 wu / 5000 triangle rule retired for them
        self.assertLess(draw.index(".floor_near = floor_near,"), draw.index("mode = impostor_choose(&choice);"))
        self.assertIn('"CHARS near %lu far %lu card %lu  floor kept %lu  verts %lu  latch %d"', LEVEL)


def tag(index, path, cutoffs, regions=None):
    node = {f"{name} detail cutoff": value for name, value in zip(("super high", "high", "medium", "low", "super low"), cutoffs)}
    node["regions"] = regions or []
    return SimpleNamespace(index=index, path=path, cls="mode", node=node)


@unittest.skipUnless(XISO, xiso_config.REASON)
class Converter(unittest.TestCase):
    def maps(self, model, radius):
        bipd = SimpleNamespace(cls="bipd", node={"model": SimpleNamespace(tag=model), "bounding radius": radius})
        return SimpleNamespace(tags=[bipd])

    def test_floor_head(self):
        marine = tag(420, MARINE, (0.0, 30.0, 80.0, 200.0, 280.0))   # halotags order: index 1 ("high detail cutoff") is the super-low switch
        with mock.patch.object(cm, "BIPED_MODELS", {420}):
            self.assertEqual(cm.floor_head(self.maps(marine, 0.4), marine), (30.0, 0.4))
            crewman = tag(420, "characters\\crewman\\crewman", (0.0,) * 5)
            self.assertIsNone(cm.floor_head(self.maps(crewman, 0.38), crewman))     # no cutoff: the port's rules
            self.assertIsNone(cm.floor_head(SimpleNamespace(tags=[]), marine))       # no biped: no radius
            with mock.patch.object(cm, "CHARACTER_FLOOR", False):
                self.assertIsNone(cm.floor_head(self.maps(marine, 0.4), marine))
            with mock.patch.object(cm, "GALLERY", True):
                self.assertIsNone(cm.floor_head(self.maps(marine, 0.4), marine))    # DREAMCAST MAGIC draws one geometry
        with mock.patch.object(cm, "BIPED_MODELS", set()):
            self.assertIsNone(cm.floor_head(self.maps(marine, 0.4), marine))        # not a biped's model
        chief = tag(9, "characters\\cyborg\\cyborg", (0.0, 50.0, 120.0, 250.0, 400.0))
        with mock.patch.object(cm, "BIPED_MODELS", {9}):
            self.assertIsNone(cm.floor_head(self.maps(chief, 0.45), chief))         # a hero: HALO_LODS has its own head

    def test_rejected_geometries(self):
        perms = [{"name": "__base", "super low": 17, "low": 13}, {"name": "head_marcus_cap-101", "super low": 35, "low": 34},
                 {"name": "sgt_johnson-100", "super low": 60, "low": 58}]
        marine = tag(420, MARINE, (0.0,) * 5, [{"name": "arms", "permutations": [{"name": "sgt_johnson-100", "super low": 59}]},
                                               {"name": "head", "permutations": perms}])
        self.assertEqual(cm.rejected_geometries(marine), {35, 60})   # the caps' far cuts, not the base helmet's, not Johnson's arms
        self.assertEqual(cm.rejected_geometries(tag(1, "characters\\grunt\\grunt", (0.0,) * 5)), set())


@unittest.skipUnless(XISO, xiso_config.REASON)
class LowTier(unittest.TestCase):
    """LOW_TIER_UNCUT: an uncut character's Performance blob is Halo's own lowest drawn slot whole; Balanced and Fidelity keep the model as before."""

    def test_opence_low_slot(self):
        self.assertEqual(cm.opence_low_slot(tag(1, "characters\marine\marine", (0.0, 30.0, 80.0, 200.0, 280.0))), "low")
        self.assertEqual(cm.opence_low_slot(tag(2, "characters\elite\elite", (0.0, 50.0, 100.0, 150.0, 300.0))), "low")
        # the Flood combat human: index 1 and 2 cutoffs 0, so OpenCE never draws below medium
        self.assertEqual(cm.opence_low_slot(tag(3, "characters\floodcombat_human\floodcombat_human", (0.0, 0.0, 0.0, 120.0, 300.0))), "medium")
        self.assertEqual(cm.opence_low_slot(tag(4, "characters\crewman\crewman", (0.0,) * 5)), "super high")   # one geometry: no lighter slot

    def test_candidates(self):
        elite = tag(2, "characters\elite\elite", (0.0, 50.0, 100.0, 150.0, 300.0))
        with mock.patch.object(cm, "BIPED_MODELS", {2}), mock.patch.object(cm, "character_tiered", lambda t: False):
            self.assertTrue(cm.low_tier_candidate(elite))
            with mock.patch.object(cm, "LOW_TIER_UNCUT", False):
                self.assertFalse(cm.low_tier_candidate(elite))
            with mock.patch.object(cm, "CHARACTER_TIERS_ON", False):   # --no-character-tiers / --lod-only-low
                self.assertFalse(cm.low_tier_candidate(elite))
        with mock.patch.object(cm, "BIPED_MODELS", {2}), mock.patch.object(cm, "character_tiered", lambda t: True):
            self.assertFalse(cm.low_tier_candidate(elite))   # the hand cut characters keep CHARACTER_TIERS

    def test_convert_low_tier_order(self):
        calls = []

        def fake(m, t, only_low=False):
            calls.append(cm.CHAR_TIER_SLOT)
            return (b"low" if cm.CHAR_TIER_SLOT else b"plain", {"triangles": 600 if cm.CHAR_TIER_SLOT else 1200}, None)
        elite = tag(2, "characters\elite\elite", (0.0, 50.0, 100.0, 150.0, 300.0))
        with mock.patch.object(cm, "convert", fake):
            tiers, plain = cm.convert_low_tier(None, elite)
        self.assertEqual(calls, [None, "low"])
        self.assertIsNone(cm.CHAR_TIER_SLOT)
        self.assertEqual((tiers["performance"][0], tiers["balanced"][0], tiers["fidelity"][0], plain[0]), (b"low", b"plain", b"plain", b"plain"))
        with mock.patch.object(cm, "convert", lambda m, t, only_low=False: (b"x", {"triangles": 950}, None)):
            tiers, plain = cm.convert_low_tier(None, tag(4, "characters\crewman\crewman", (0.0,) * 5))
        self.assertIsNone(tiers)   # not lighter: the model as before, stored once

    def test_main_wiring(self):
        src = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("tiers, plain = convert_low_tier(m, t)", src)
        self.assertIn("blob, stats, data = plain or convert(m, t, \"--lod-only-low\" in argv)", src)


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealBlob(unittest.TestCase):
    """a10's armoured marine converted: the far head in its tier table, model_tier.h's layout."""

    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("a10")
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")
        cls.tags = {t.path: t for t in cls.m.find("mode")}
        cls.bipeds = {t.node["model"].tag.index for t in cls.m.tags if t.cls == "bipd" and t.node["model"]}

    def convert(self, path):
        tag = self.tags[path]
        with mock.patch.object(cm, "BIPED_MODELS", self.bipeds - {self.tags["characters\cyborg\cyborg"].index}),                 mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True), mock.patch.object(cm, "DECIMATE", None),                 mock.patch.object(cm, "CHARACTER_TIERS_ON", False):
            return cm.convert(self.m, tag)

    def test_far_head(self):
        blob, stats, _ = self.convert(MARINE)
        perms = struct.unpack_from("<8H", blob, 4)[3]
        off, count = struct.unpack_from("<II", blob, 88)
        self.assertEqual(count, perms | 1 << 16)   # one word per permutation, no ladder
        self.assertEqual(struct.unpack_from("<2f", blob, off), (30.0, struct.unpack("<f", struct.pack("<f", 0.4))[0]))
        self.assertEqual(set(struct.unpack_from(f"<{perms}h", blob, off + 8)), {-1})
        self.assertEqual(stats["floor"]["far_pixels"], 30.0)
        crewman, cstats, _ = self.convert("characters\crewman\crewman")   # all-zero cutoffs: no head
        self.assertEqual(struct.unpack_from("<II", crewman, 88), (0, 0))
        self.assertNotIn("floor", cstats)


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealMarine(unittest.TestCase):
    """a10's armoured marine as built: the far head in every tier blob, Halo's own super low cap heads."""

    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            import import_3d as i3
            cls.m = ht.load_map("a10")
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")
        cls.tag = next(t for t in cls.m.find("mode") if t.path == MARINE)
        cls.cuts = i3.model_overrides(cls.m, cls.tag, i3.model_names(cls.m.find("mode")), "a10")
        if not cls.cuts:
            raise unittest.SkipTest("the armoured marine's cuts (import/3d) are not here")

    def test_rejected_caps_and_far_head(self):
        self.assertEqual(cm.rejected_geometries(self.tag), {35, 60})
        self.assertTrue({k for k in self.cuts if k[0] in (35, 60)})   # the cut exists: the build leaves it out
        bipeds = {t.node["model"].tag.index for t in self.m.tags if t.cls == "bipd" and t.node["model"]}
        with mock.patch.object(cm, "BIPED_MODELS", bipeds):
            self.assertEqual(cm.floor_head(self.m, self.tag), (30.0, 0.4000000059604645))


if __name__ == "__main__":
    unittest.main()
