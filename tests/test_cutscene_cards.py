"""Cutscene card rows (her ruling 2026-10-30, docs/archive/graphics/IMPOSTORS.md "Cutscene card rows"): impostors stay deprecated in gameplay, FIREFIGHT and OUTPOST,
but a baked scene's card rows draw their cards again as in b10. tools/assets/cutscene_cards.py keeps impostors.pak's atlases of exactly the models
those rows ask for (cinematics.bin REPRESENTATION = 2 actors, .pl card rows), byte for byte; level.c opens it and the clip cards in a cutscene only."""
import importlib.util
import re
import struct
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("cutscene_cards", ROOT / "tools" / "assets" / "cutscene_cards.py")
cc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cc)
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
BUILD = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")


def function(name):
    i = LEVEL.index(name + "(void) {") if name + "(void) {" in LEVEL else LEVEL.index(name + "(")
    i = LEVEL.rindex("\n", 0, i) + 1
    return LEVEL[i:LEVEL.index("\n}\n", i)]


def dcci(events):
    """One scene of events (tick, op, arg, aux)."""
    body = b"".join(struct.pack("<4I8f", *e, *([0.0] * 8)) for e in events)
    return b"DCCI" + struct.pack("<5I", 1, 1, len(events), 48, 0) + struct.pack("<4I", 0, len(events), 100, 0) + body


def dcpl(rows):
    """.pl rows (tag, byte 29)."""
    out = bytearray(b"DCPL" + struct.pack("<I", len(rows)))
    for tag, flags in rows:
        row = bytearray(48)
        struct.pack_into("<I", row, 0, tag)
        row[29] = flags
        out += row
    return bytes(out)


class Runtime(unittest.TestCase):
    def test_cards_load_in_a_cutscene_only(self):
        load = function("static void load_cards")
        self.assertIn('FILE *f = IMPOSTORS_DEPRECATED && !cinema_mode ? NULL : fopen(map_file(IMPOSTORS_DEPRECATED ? "cutscene_cards.pak" : "impostors.pak"), "rb");', load)
        self.assertIn("int held = 0;", load)       # no held weapon card (CINE_HELD_CARDS) and no gameplay card kind
        self.assertIn("int ship = 0;", load)
        motion = function("static void load_motion_cards")
        self.assertIn("if (IMPOSTORS_DEPRECATED && !cinema_mode) return;", motion)
        self.assertIn("if (!cinema_mode) return;", motion)
        self.assertRegex(LEVEL, r"#define IMPOSTORS_DEPRECATED 1\b")
        self.assertIn("if (!cinema_mode) return 0;", function("static int placement_may_card"))   # gameplay: never a card

    def test_a_row_without_its_atlas_keeps_the_far_mesh(self):
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && pl->card_far && cinema_mode", LEVEL)   # (X10PERF row 17 adds a gate)


class Filter(unittest.TestCase):
    def test_only_the_rows_models_byte_for_byte(self):
        with tempfile.TemporaryDirectory() as d:
            a = Path(d)
            (a / "campaign").mkdir()
            (a / "bsp").mkdir()
            # actor 7 (model 30) is a card; actor 8 (model 31) is hidden first; actor 9 (model 32) stays a mesh
            (a / "campaign" / "cinematics.bin").write_bytes(dcci([(0, 3, 7, 30), (0, 3, 8, 31), (0, 3, 9, 32), (0, 25, 8, 1),
                                                                  (1, 18, 7, 2), (1, 18, 8, 2), (1, 18, 9, 1)]))
            (a / "bsp" / "x.pl").write_bytes(dcpl([(40, 2), (41, 2 | 0x10), (42, 1), (43, 2 | 4)]))   # 41 hidden in cutscenes, 43 card + LOD bits
            blobs = {t: bytes([t]) * (64 + t) for t in (30, 31, 32, 40, 41, 42, 43, 50)}
            (a / "impostors.pak").write_bytes(cc.write_dcip(sorted(blobs.items())))
            info = cc.build(a)
            out = (a / cc.PAK_NAME).read_bytes()
            rows = cc.read_dcip(out)
            self.assertEqual([t for t, _, _ in rows], [30, 40, 43])
            for t, o, s in rows:
                self.assertEqual(out[o:o + s], blobs[t])   # the full bake's blob, unchanged
                self.assertEqual(o % 32, 0)
            self.assertEqual(info["no_atlas"], [])

    def test_a_map_without_card_rows_stages_nothing(self):
        with tempfile.TemporaryDirectory() as d:
            a = Path(d)
            (a / "bsp").mkdir()
            info = cc.build(a)
            self.assertEqual(info["rows"], [])
            self.assertFalse((a / cc.PAK_NAME).exists())


class Build(unittest.TestCase):
    def test_staged_and_baked_for_cutscenes_only(self):
        self.assertIn('"cutscene-cards": [T + "cutscene_cards.py", *m]', BUILD)
        self.assertIn('table["cutscene-cards"] = table.pop("cutscene-cards")', BUILD)   # last: after the placements and the campaign
        self.assertIn('IMPOSTOR_STEPS = ("impostors",)', BUILD)                       # the full bake stays out of a map build
        self.assertIn('"cinematics", "scripted-impostors", "cutscene-cards"]}', BUILD)
        self.assertEqual(2, BUILD.count('"cutscene_cards.pak", "anims.pak"'))       # stage_map and stage_a10_disc
        self.assertEqual(2, len(re.findall(r'"cinematic_anims\.pak", "scripted_impostors\.pak"', BUILD)))
        for line in BUILD.splitlines():   # impostors.pak itself is never staged
            if "for f in (" in line or "for name in (" in line:
                self.assertNotIn('"impostors.pak"', line)


class MapPins(unittest.TestCase):
    """a50 / b30 / c10: the Card rows of the map's own editor pin reach the .pl (convert_placements.card_rows_of_map_pin); the rest of the pin is applied by convert_placements.main through cutscene_profiles.map_pin (tests/test_map_pin_bake.py); this checks the Card-only fallback."""

    def test_only_the_card_rows_and_only_the_three_maps(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_placements as cpl
        self.assertEqual(cpl.CARD_PIN_MAPS, ("a50", "b30", "c10"))
        self.assertIsNone(cpl.card_rows_of_map_pin("a30", ROOT))   # a30's pin holds disabled / LOD rows too: never applied here
        assets = cpl.cp.ROOT / "assets_build" / "b30"
        missing = [rel for rel in cpl.cp.IDENTITY_FILES if not (assets / rel).is_file()]
        if missing:
            self.skipTest("b30 map pin build inputs missing: " + ", ".join(missing))
        pin = cpl.card_rows_of_map_pin("b30", ROOT)
        if pin is None:
            self.skipTest("no b30 map pin or build")
        self.assertTrue(pin["placements"] and all(r["representation"] == "card" for r in pin["placements"]))
        self.assertTrue(all(set(r) <= {"kind", "block_index", "name", "model_tag", "model_name", "pos", "id", "representation"} for r in pin["placements"]))
        self.assertEqual(pin["actors"], [])


if __name__ == "__main__":
    unittest.main()
