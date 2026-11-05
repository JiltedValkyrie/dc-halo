"""F-CINE-BANSHEE-AUDIO bake side (2026-11-05): d40's Banshee engine + contrail loops were judged "also played as a one-shot" because the scenario `references`
list reaches the cutscene Banshee's vehi tag; on d40 the walk now drops that vehi -> lsnd edge. The loops bake at full quality; a per-map, per-loop rate ceiling
(LOOP_RATE_CAPS, empty today) is one edit.
Run: python -m unittest tests.test_banshee_loops"""
import importlib.util
import sys
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools/assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


va = load("vehicle_audio")
import ambient_bank as ab   # the modules vehicle_audio imports itself, not copies
import sfx_areas as sa

CONTRAIL = "sound\\sfx\\vehicles\\banshee_contrail"


def tag(cls, path, index):
    return type("Tag", (), {"cls": cls, "path": path, "index": index})()


class BansheeReach(unittest.TestCase):
    def reach_of(self, name):
        with mock.patch.object(ab, "other_users", side_effect=lambda m, reach, scn: reach):
            return va.other_users(None, name, None)

    def test_d40_drops_the_vehi_to_lsnd_edge_of_a_banshee_and_nothing_else(self):
        lsnd, model, effect = tag("lsnd", r"vehicles\banshee\banshee_engine_lsnd", 10), tag("mod2", r"vehicles\banshee\banshee", 11), tag("effe", r"vehicles\banshee\explode", 12)
        reach = self.reach_of("d40")
        with mock.patch.object(sa.Reach, "deps_of", return_value=[lsnd, model, None, effect]):
            for path in (r"vehicles\banshee\banshee_cinematic", r"vehicles\banshee\banshee"):
                self.assertEqual(reach.deps_of(tag("vehi", path, 1)), [model, None, effect], path)   # the model and the effect keep their reach
            warthog = tag("vehi", r"vehicles\warthog\warthog", 3)
            self.assertEqual(reach.deps_of(warthog), [lsnd, model, None, effect])   # every other vehicle keeps the whole walk
            self.assertEqual(reach.deps_of(tag("snd!", r"sound\sfx\vehicles\banshee_engine", 4)), [lsnd, model, None, effect])   # a banshee path that is no vehi tag
            self.assertEqual(reach.deps_of(tag("scnr", r"levels\d40\d40", 5)), [lsnd, model, None, effect])

    def test_every_other_campaign_map_walks_the_whole_graph(self):
        self.assertIs(type(self.reach_of("a30")), sa.Reach)
        self.assertIs(type(self.reach_of("c10")), sa.Reach)
        self.assertEqual(va.BANSHEE_REFERENCE_MAPS, ("d40",))

    def test_a_multiplayer_vehicle_map_keeps_its_own_rule(self):
        reach = self.reach_of("bloodgulch")
        with mock.patch.object(sa.Reach, "deps_of", return_value=[tag("lsnd", "x", 1)]):
            self.assertEqual(reach.deps_of(tag("vehi", r"vehicles\warthog\warthog", 5)), [])   # ObjectReach: the whole vehi edge set is cut
            self.assertEqual(reach.deps_of(tag("vehi", r"vehicles\banshee\banshee", 6)), [])


class LoopSizes(unittest.TestCase):
    """The real make_loop lengths (crossfade trim XFADE 0.1 s, (n - xf) & ~7), not a formula: 4 bit ADPCM is length / 2 bytes."""
    def length(self, samples, rate):
        return ab.make_loop(np.zeros(samples), rate)[1]

    def test_full_quality_banshee_loops(self):
        self.assertEqual(self.length(19424, 11025), 18320)   # banshee_engine, snd 1288: 9,160 B
        self.assertEqual(self.length(54432, 11025), 53328)   # banshee_contrail, snd 1290: 26,664 B
        self.assertEqual((18320 // 2, 53328 // 2), (9160, 26664))

    def test_a_ceiling_lowers_the_contrail_by_the_real_amount(self):
        capped = self.length(36288, 7350)
        self.assertEqual(capped, 35552)   # 17,776 B
        self.assertEqual(53328 // 2 - capped // 2, 8888)

    def test_loop_rate_without_a_ceiling_is_unchanged(self):
        self.assertEqual(ab.loop_rate(5.0), 11025)
        self.assertEqual(ab.loop_rate(5.0, None), 11025)
        self.assertEqual(ab.loop_rate(12.0), ab.MIN_RATE)   # a long version runs down to the floor

    def test_a_ceiling_lowers_the_rate_but_never_below_the_floor(self):
        self.assertEqual(ab.loop_rate(5.0, 7350), 7350)
        self.assertEqual(ab.loop_rate(5.0, 9000), 9000)
        self.assertEqual(ab.loop_rate(5.0, 100), ab.MIN_RATE)
        self.assertEqual(ab.loop_rate(12.0, 11025), ab.loop_rate(12.0))


class CeilingTable(unittest.TestCase):
    def test_the_table_is_empty_today_so_every_loop_keeps_its_rate(self):
        self.assertEqual(va.LOOP_RATE_CAPS, {"d40": {}})
        self.assertIsNone(va.loop_cap("d40", CONTRAIL))
        self.assertIsNone(va.loop_cap("a30", CONTRAIL))

    def test_an_entry_applies_to_its_map_and_loop_only(self):
        with mock.patch.dict(va.LOOP_RATE_CAPS, {"d40": {CONTRAIL: 7350}}):
            self.assertEqual(va.loop_cap("d40", "SOUND\\sfx\\vehicles\\Banshee_Contrail"), 7350)   # the path compares lower case
            self.assertIsNone(va.loop_cap("a30", CONTRAIL))   # another map: byte identical
            self.assertIsNone(va.loop_cap("d40", "sound\\sfx\\vehicles\\banshee_engine"))

    def test_the_ceiling_reaches_the_bake(self):
        source = (ROOT / "tools/assets/vehicle_audio.py").read_text(encoding="utf-8")
        self.assertIn("max_rate=job[1]", source)
        self.assertIn('loop_cap(name, a["track"]["snd_path"])', source)
        self.assertIn("cap_of.get(tag)", source)


if __name__ == "__main__":
    unittest.main()
