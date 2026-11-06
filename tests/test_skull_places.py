"""Found-skull pickup places (GitHub #33, tools side): tools/assets/skull_places.json is the one source, tools/assets/export_skulls.py packs it into <map>/skulls.bin
(DCSK v1). Every place is a campaign map, a listed skull, names its source object / probe, and the file round-trips. Nothing here reads the real assets_build."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_skulls as es  # noqa: E402


class SkullPlaces(unittest.TestCase):
    def test_every_place_is_valid_and_sourced(self):
        skulls, places = es.load()
        self.assertGreaterEqual(len(places), 6)
        seen = set()
        for p in places:
            self.assertIn(p["map"], es.CAMPAIGN)
            self.assertTrue(p["source"].strip(), p)
            self.assertIn(p["confidence"], ("high", "med-high", "med", "low-med", "low"))
            self.assertNotIn((p["map"], p["skull"]), seen)   # one place per skull per map
            seen.add((p["map"], p["skull"]))
        self.assertNotIn("grunt_birthday_party", {p["skull"] for p in places})   # effect only, no place

    def test_the_final_picks_are_the_tables(self):
        _, places = es.load()
        got = {p["skull"]: (p["map"], p["x"], p["y"], p["z"]) for p in places}
        self.assertEqual(got["bandanna"], ("b30", 6.0, -13.06, -10.1))
        self.assertEqual(got["iron"], ("a10", -62.0, -2.2, 0.6))
        self.assertEqual(got["mythic"], ("a30", 57.04, -51.17, 57.6))
        self.assertEqual(got["boom"], ("a30", -90.0, -64.0, 60.0))
        self.assertEqual(got["famine"], ("b30", -34.3, 44.5, 6.6))
        self.assertEqual(got["pinata"], ("c40", 203.0, -450.0, 91.0))

    def test_the_bin_round_trips(self):
        skulls, places = es.load()
        data = es.encode(skulls, places, "b30")
        self.assertEqual(data[:4], b"DCSK")
        self.assertEqual(len(data), 8 + 20 * 2)   # bandanna + famine
        rows = es.decode(data)
        self.assertEqual({r[0] for r in rows}, {skulls.index("bandanna"), skulls.index("famine")})
        self.assertAlmostEqual([r for r in rows if r[0] == skulls.index("bandanna")][0][2], 6.0, places=4)
        self.assertEqual(es.encode(skulls, places, "d20"), b"")   # no place, no file

    def test_a_bad_file_is_a_named_exit(self):
        bad = Path(tempfile.mkdtemp(prefix="skulls_")) / "skull_places.json"
        worse = json.dumps({"skulls": ["iron"], "places": [{"map": "zz", "skull": "iron", "bsp": 0, "x": 0, "y": 0, "z": 0, "confidence": "low", "source": "s"}]})
        for text in ("{", "{}", worse):
            bad.write_text(text)
            with self.assertRaises(SystemExit) as raised:
                es.load(bad)
            self.assertIn("skull_places.json", str(raised.exception))

    def test_decode_refuses_a_wrong_length(self):
        skulls, places = es.load()
        data = es.encode(skulls, places, "b30")
        for bad in (data[:-1], data + bytes(1), data[:6], b"DCSK"):
            with self.assertRaises(ValueError):
                es.decode(bad)

    def test_a_map_without_places_removes_its_old_file(self):
        out = Path(tempfile.mkdtemp(prefix="skulls_old_"))
        (out / "skulls.bin").write_bytes(b"DCSK" + bytes([1, 0, 1, 0]))   # an earlier bake
        es.main(["--map", "d20", "--out", str(out)])
        self.assertFalse((out / "skulls.bin").exists())

    def test_main_writes_a_file_per_map(self):
        out = Path(tempfile.mkdtemp(prefix="skulls_out_"))
        es.main(["--map", "a30", "--out", str(out)])
        self.assertEqual(len(es.decode((out / "skulls.bin").read_bytes())), 2)   # mythic + boom


if __name__ == "__main__":
    unittest.main()
