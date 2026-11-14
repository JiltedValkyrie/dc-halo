"""#334 (her b6, the second time): the OUTPOST / FIREFIGHT bodies (Chief-rig marines, the female Spartan, the squad) played idle only on a10. Cause: a10's ffbody.bin was the file of
2026-11-06 (35 clips: the crouch moves, no stand moves, no crouch idles) because a10 is never part of --all and no stale check covered its anims step. These pins read the BAKED data:
assets_build/a10/ffbody.bin must carry the stand moves of the rifle / pistol / missile classes and the crouch idles (F-A10-BODY-LOCO), and every other FIREFIGHT map's anims_ff.pak the
stand moves of its whole graph. Without an assets_build the real-data tests skip and the fake DCFB tests still run (CI)."""
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.append(str(ROOT / "tools" / "assets"))   # appended: tools/ never shadows a tools/assets module
BUILT = ROOT / "assets_build"
CLASSES = ("rifle", "pistol", "missile")
MOVES = ("move-front", "move-back", "move-left", "move-right")
A10_MIN_CLIPS = 50                      # 152,184 B: 35 clips of the 2026-11-06 file + 12 stand moves + 3 crouch idles
FIREFIGHT_MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # convert_anims.FIREFIGHT_BODY_MAPS without a10 (a10 has its own rule)
CLIP = re.compile(rb"(?:stand|crouch) (?:rifle|pistol|missile|support|unarmed)[a-z0-9 \-]*")


def clip_names(data):
    """The 'stand|crouch <class> <what>' clip names a baked graph carries (the %N permutation suffix cut), as a set."""
    return {m.group(0).decode().strip() for m in CLIP.finditer(data.replace(b"%", b" %"))}


def ffbody_problems(data):
    """Why an a10 ffbody.bin leaves the contract bodies without locomotion; [] when it carries it."""
    if len(data) < 16 or data[:4] != b"DCFB":
        return ["not a DCFB file"]
    names = {n.split(" %")[0].strip() for n in clip_names(data)}
    out = [f"stand {c} {m}" for c in CLASSES for m in MOVES if f"stand {c} {m}" not in names]
    out += [f"crouch {c} idle" for c in CLASSES if f"crouch {c} idle" not in names]
    return [f"missing clip '{o}'" for o in out]


def fake_dcfb(names):
    return b"DCFB" + struct.pack("<I", 7) + b"".join(n.encode() + b"\0" + b"\x01" * 8 for n in names)


GOOD = [f"stand {c} {m}" for c in CLASSES for m in MOVES] + [f"crouch {c} idle" for c in CLASSES] + ["crouch rifle move-front", "stand rifle turn-left"]


class Fake(unittest.TestCase):
    def test_a_file_with_the_stand_moves_and_crouch_idles_passes(self):
        self.assertEqual(ffbody_problems(fake_dcfb(GOOD)), [])

    def test_the_2026_11_06_file_is_refused(self):
        old = [n for n in GOOD if not n.startswith("stand ") or "turn" in n]   # crouch moves only: what her b6 tree held
        old = [n for n in old if "idle" not in n]
        bad = ffbody_problems(fake_dcfb(old))
        self.assertIn("missing clip 'stand rifle move-front'", bad)
        self.assertIn("missing clip 'stand missile move-right'", bad)
        self.assertIn("missing clip 'crouch pistol idle'", bad)

    def test_one_missing_class_is_named(self):
        bad = ffbody_problems(fake_dcfb([n for n in GOOD if "missile" not in n]))
        self.assertEqual(len(bad), 5)
        self.assertTrue(all("missile" in b for b in bad))

    def test_a_non_dcfb_file_is_refused(self):
        self.assertEqual(ffbody_problems(b"DCAP" + b"\0" * 32), ["not a DCFB file"])


class Wiring(unittest.TestCase):
    """The code that keeps the data current (so it cannot go stale a third time)."""

    def test_the_converter_bakes_the_stand_moves_for_a10_only(self):
        text = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
        self.assertIn('FFBODY_STAND_MOVE_MAPS = frozenset({"a10"})', text)
        self.assertIn('FFBODY_STAND_MOVE_CLASSES = ("rifle", "pistol", "missile")', text)
        self.assertIn('FFBODY_CROUCH_IDLE_CLASSES = ("rifle", "pistol", "missile")', text)

    def test_the_runtime_takes_a_class_move_from_the_merged_graph_in_firefight(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn('if (firefight_mode && m->stance_move[k] < 0) m->stance_move[k] = (int16_t)anim_find_related(&g->set, idle, "move-front");', text)
        self.assertIn("if (firefight_mode) ff_body_merge(gtag);", text)

    def test_a10_staging_copies_ffbody(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('"ffbody.bin"', text[text.index("def stage_a10_disc"):])

    def test_the_anims_step_is_a_recorded_step_so_a_stale_a10_is_rebaked(self):
        import verify_build_inputs as vbi
        self.assertEqual(vbi.STEP_SOURCES["anims"], ("tools/assets/convert_anims.py", "tools/assets/anim_lib.py"))
        self.assertIn(("anims.pak", "anims"), vbi.STEP_OUTPUTS)


class Baked(unittest.TestCase):
    def test_a10_ffbody_carries_the_stand_moves_and_crouch_idles(self):
        path = BUILT / "a10" / "ffbody.bin"
        if not path.is_file():
            self.skipTest("assets_build/a10 is not built here")
        data = path.read_bytes()
        self.assertEqual(ffbody_problems(data), [], f"a10/ffbody.bin ({len(data)} B) is the old file: rebake a10 anims (build_map.py --map a10 --only anims, or the launcher's stale gate)")
        self.assertGreaterEqual(len({n.split(" %")[0] for n in clip_names(data)}), 25)
        self.assertGreaterEqual(len(data), 150000)   # 152,184 B with the 50 clips; the 2026-11-06 file was 102,480 B

    def test_every_other_firefight_map_has_the_stand_moves_in_its_whole_graph(self):
        seen = 0
        for name in FIREFIGHT_MAPS:
            path = BUILT / name / "anims_ff.pak"
            if not path.is_file():
                continue
            seen += 1
            names = clip_names(path.read_bytes())
            missing = [f"stand {c} {m}" for c in CLASSES for m in MOVES if f"stand {c} {m}" not in {n.split(" %")[0] for n in names}]
            self.assertEqual(missing, [], f"{name}/anims_ff.pak lacks {missing[:3]}")
        if not seen:
            self.skipTest("no FIREFIGHT map is built here")


if __name__ == "__main__":
    unittest.main()
