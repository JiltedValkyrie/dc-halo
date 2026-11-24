"""#331: the held skull's oddball arm set (tools/assets/skull_model.py ball_fp_rows / apply_ball_fp, verify_build_inputs.ball_fp_present): three anims.pak rows per map with a skull place.
The rows are tested with a fake graph; the real ball graph (the Xbox map) is read only when assets_build/bloodgulch is built here."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import custom_models as cust  # noqa: E402
import skull_model as K  # noqa: E402
import verify_build_inputs as V  # noqa: E402

NAMES = ["frame bone24", "frame l upperarm", "frame r upperarm", "frame skull", "frame l hand"]   # a fake graph; the real one has 38 nodes, `frame skull` at 17
MTAG = 3361


def skull_blob(nodes=1):
    return b"DCMD" + struct.pack("<8H", nodes, 0, 1, 1, 1, 1, 1, 2) + b"\0" * 80


def hands(*names):
    return [{"name": n} for n in names]


def tree(tmp, with_rows=True, report=True):
    d = Path(tmp) / "a10"
    d.mkdir()
    (d / "models.pak").write_bytes(cust.write_models([(MTAG, skull_blob())]))
    (d / "anims.pak").write_bytes(cust.write_anims([(7, b"DCAR0000"), (0x80000007, b"DCN2")]))
    ball = dict(graph=b"DCN2" + b"\1" * 28, names=NAMES, clips=["first-person idle", "first-person melee"], dropped=["first-person posing"], count=2)
    rep = {"model_tag": MTAG, "own_bitmap": True, "bitmap_format": "pal8"}
    if with_rows:
        rep["ball_fp"] = K.apply_ball_fp(d, MTAG, ball, hands("frame bone24", "frame r upperarm", "frame l hand", "no such node"))
    if report:
        (d / "skull_model.json").write_text(json.dumps(rep), encoding="utf-8")
    return d, ball


class Rows(unittest.TestCase):
    def test_three_rows_with_their_keys_and_the_rig_maps(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, ball = tree(tmp)
            rows = dict(cust.read_anims((d / "anims.pak").read_bytes()))
            self.assertEqual(sorted(k for k in rows if k >= 0x8F000000 or k in (K.BALL_GUN_KEY | MTAG, K.BALL_ARMS_KEY | MTAG)),
                             sorted([K.GRAPH_KEY | K.BALL_FP_ANTR_KEY, K.BALL_GUN_KEY | MTAG, K.BALL_ARMS_KEY | MTAG]))
            self.assertEqual(rows[K.GRAPH_KEY | K.BALL_FP_ANTR_KEY], ball["graph"])
            gun = rows[K.BALL_GUN_KEY | MTAG]
            self.assertEqual(struct.unpack_from("<4sIHH", gun), (b"DCAR", K.BALL_FP_ANTR_KEY, 1, 0))
            self.assertEqual(gun[12], NAMES.index("frame skull"))                       # the skull model's node 0 rides `frame skull`
            arms = rows[K.BALL_ARMS_KEY | MTAG]
            self.assertEqual(struct.unpack_from("<4sIHH", arms), (b"DCAR", K.BALL_FP_ANTR_KEY, 4, 0))
            self.assertEqual(list(arms[12:16]), [0, 2, 4, 255])                          # by node name, 255 for a hand node the graph lacks
            self.assertEqual(rows[7], b"DCAR0000")                                       # every other row is kept

    def test_a_second_run_replaces_its_rows_and_changes_nothing_else(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, ball = tree(tmp)
            first = (d / "anims.pak").read_bytes()
            K.apply_ball_fp(d, MTAG, ball, hands("frame bone24", "frame r upperarm", "frame l hand", "no such node"))
            self.assertEqual((d / "anims.pak").read_bytes(), first)                      # byte stable: no loop, no growth

    def test_the_world_skull_gets_no_rig_of_its_own(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, _ = tree(tmp)
            self.assertNotIn(MTAG, dict(cust.read_anims((d / "anims.pak").read_bytes())))   # the plain model-tag key stays free: the pickup skull draws as before

    def test_the_posing_clip_is_left_out_and_the_keys_are_free(self):
        self.assertEqual(K.BALL_CLIPS_DROPPED, ("first-person posing",))
        text = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
        for key in (K.BALL_GUN_KEY, K.BALL_ARMS_KEY):
            self.assertNotIn("0x%08X" % key, text.upper().replace("0X", "0x"))              # no converter key uses these top nibbles
            self.assertTrue(key & 0xF0000000 not in (0x80000000, 0x40000000, 0xC0000000, 0x20000000, 0xA0000000, 0xE0000000, 0x30000000, 0x90000000, 0x60000000, 0x70000000, 0x50000000))


class Stale(unittest.TestCase):
    def check(self, built, name="a10"):
        return V.skull_model_problem(built, name, ROOT)

    def test_rows_present_is_not_stale(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, _ = tree(tmp)
            self.assertTrue(V.ball_fp_present(d / "anims.pak", MTAG))

    def test_an_anims_rewrite_that_dropped_the_rows_is_found(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, _ = tree(tmp)
            (d / "anims.pak").write_bytes(cust.write_anims([(7, b"DCAR0000")]))
            self.assertFalse(V.ball_fp_present(d / "anims.pak", MTAG))
            self.assertFalse(V.ball_fp_present(d / "missing.pak", MTAG))

    def test_an_older_report_without_ball_fp_reruns_the_step(self):
        src = (ROOT / "tools/verify_build_inputs.py").read_text(encoding="utf-8")
        self.assertIn('if "ball_fp" not in rep:', src)
        self.assertIn('"custom-models", "skull-model", "anims")', src)   # an anims rebake brings skull-model back after it


@unittest.skipUnless((ROOT / "assets_build" / "bloodgulch" / "tags.pak").is_file(), "assets_build/bloodgulch is not built here")
class Real(unittest.TestCase):
    def test_the_real_ball_graph_has_the_five_clips_and_the_skull_node(self):
        ball = K.build_ball_fp()
        self.assertEqual(ball["clips"], ["first-person idle", "first-person melee", "first-person moving", "first-person overlays", "first-person ready"])
        self.assertEqual(ball["names"].index("frame skull"), 17)
        self.assertEqual(len(ball["names"]), 38)
        self.assertLess(len(ball["graph"]), 16 * 1024)     # 13,812 B measured on a10: the cost per map with a skull place


if __name__ == "__main__":
    unittest.main()
