"""F33 c10 x50 riders: a seated cast unit idles on its seat's weapon class idle BY INDEX (tools/assets/build_cinematics.py seat_class_idle; OpenCE units.c:3118-3127
unit_enter_seat -> :8151 unit_set_or_test_seat_and_weapon_label), not on a name built from the seat label. c10's marine graph points the P-riderRB / LB / RM rifle
class at "P-riderLM rifle idle"; the old name rule found nothing there and the three riders stood on their seats. Needs HALO_XISO (skips without it)."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def available():
    try:
        import halotags
        return bool(halotags.config().get("HALO_XISO")) and Path(halotags.config()["HALO_XISO"]).exists()
    except Exception:
        return False


@unittest.skipUnless(available(), "HALO_XISO not available")
class SeatClassIdle(unittest.TestCase):
    def setUp(self):
        import build_cinematics
        self.bc, self.old_map = build_cinematics, build_cinematics.MAP
        build_cinematics.MAP = "c10"

    def tearDown(self):
        self.bc.MAP = self.old_map

    def marine(self):
        return next(t.index for t in self.bc.map_tags().values() if t.cls == "bipd" and t.path == "characters\\marine\\marine")

    def test_pelican_riders(self):
        marine = self.marine()
        for seat in ("P-riderRB", "p-riderlb", "P-riderRM", "P-riderLM"):   # _stricmp, as the scripts write it
            self.assertEqual(self.bc.seat_class_idle(marine, seat), "P-riderLM rifle idle", seat)
        self.assertEqual(self.bc.seat_class_idle(marine, "P-riderRF"), "P-riderRF rifle idle")
        self.assertEqual(self.bc.seat_class_idle(marine, "W-driver"), "W-driver unarmed idle")
        self.assertIsNone(self.bc.seat_class_idle(marine, "no such seat"))


@unittest.skipUnless(available(), "HALO_XISO not available")
class A10Frozen(unittest.TestCase):
    """a10 is frozen (AGENTS.md F78 / F82): its seat clips stay the old name rule's, byte for byte. Every a10 cast seat statement (docs/cutscenes/a10_x10.md, a10_x20.md):
    the chair crews and dave keep NO seat clip (stand idle; OpenCE's class rule would give "pchair-driver unarmed idle%0"), the warthog crews their named idles."""
    WANT = {"pchair-driver": None, "W-driver": "W-driver unarmed idle", "W-gunner": "W-gunner fixed idle", "W-passenger": "W-passenger rifle idle"}
    UNITS = {"pchair-driver": ("dave", "x10_crew_1l", "x10_crew_1r", "x10_crew_2l", "x10_crew_3l", "x10_crew_pl", "x10_crew_pr", "space_crew_1", "space_crew_2"),
             "W-driver": ("hog_1_driver", "hog_2_driver", "hog_3_driver"), "W-gunner": ("hog_1_gunner",), "W-passenger": ("hog_1_passenger",)}

    def setUp(self):
        import build_cinematics
        self.bc, self.old_map = build_cinematics, build_cinematics.MAP
        build_cinematics.MAP = "a10"

    def tearDown(self):
        self.bc.MAP = self.old_map

    def test_seat_pose_keeps_the_old_rule(self):
        bc = self.bc
        tags = bc.map_tags()
        byid = {t.id: t for t in tags.values()}
        scenario = next(t for t in tags.values() if t.id == t.m.scenario_id).node
        names = [o["name"] for o in scenario["object names"]]
        palette = [p["name"] for p in scenario["biped palette"]]
        bipeds = {names[b["name"]]: byid[palette[b["type"]].id].index for b in scenario["bipeds"] if 0 <= b["name"] < len(names) and 0 <= b["type"] < len(palette)}
        for seat, units in self.UNITS.items():
            for unit in units:
                clips = {a["name"] for a in tags[bipeds[unit]].node["animation graph"].tag.node["animations"]}
                self.assertEqual(bc.seat_name_idle((clips,), seat), self.WANT[seat], (unit, seat))
        # seat_pose takes the name rule on a10 (the gate), the class rule elsewhere
        source = Path(bc.__file__).read_text(encoding="utf-8")
        body = source[source.index("    def seat_pose("):source.index("    def is_card_weapon(")]
        self.assertIn('if MAP == "a10":', body)
        self.assertLess(body.index("seat_name_idle(motion, seat_label)"), body.index("seat_class_idle("))


if __name__ == "__main__":
    unittest.main()
