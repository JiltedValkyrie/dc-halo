"""#474: the held skull's RAM side is two switches, both defaulting to nothing cut (her pick pending 2026-11-24).
tools/assets/skull_arm_set.json drop_clips: arm set clips not baked (the bake and the stale check read it). level.c skull_ram_rows: ladder steps (L1 shadow proxy rows, L2 enemy base tier) taken
on a map while its skull art is wanted. Plus the boot row that says whether the ball map uploaded in the load pass."""
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import custom_models as cust  # noqa: E402
import export_skulls as E  # noqa: E402
import skull_model as K  # noqa: E402
import verify_build_inputs as V  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="latin-1")


class ArmSetSwitch(unittest.TestCase):
    def test_default_cuts_nothing(self):
        self.assertEqual(json.loads(K.ARM_SET.read_text(encoding="utf-8"))["drop_clips"], [])
        self.assertEqual(K.dropped_clips(), ["first-person posing"])   # only the never played clip, as before #474

    def test_a_clip_name_that_is_not_one_of_the_five_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            old = K.ARM_SET
            K.ARM_SET = Path(tmp) / "arm.json"
            self.addCleanup(setattr, K, "ARM_SET", old)
            K.ARM_SET.write_text(json.dumps({"drop_clips": ["first-person idel"]}), encoding="utf-8")
            with self.assertRaises(SystemExit):
                K.dropped_clips()
            K.ARM_SET.write_text(json.dumps({"drop_clips": ["first-person overlays"]}), encoding="utf-8")
            self.assertEqual(K.dropped_clips(), ["first-person posing", "first-person overlays"])

    def test_the_stale_check_follows_the_switch(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            name = "c20"
            (work / name).mkdir()
            tag = struct.pack("<4sII", b"edom", 8 + 12, 1)
            (work / name / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", 1) + tag + K.MODEL_NAME.encode("latin-1") + b"\0")
            rows = [(K.BALL_GUN_KEY | 0, b"DCAR"), (K.BALL_ARMS_KEY | 0, b"DCAR"), (K.GRAPH_KEY | K.BALL_FP_ANTR_KEY, b"DCN2")]
            (work / name / "anims.pak").write_bytes(cust.write_anims(rows))
            report = {"model_tag": 0, "own_bitmap": True, "bitmap_format": "pal8", "ball_fp": {"dropped": ["first-person posing"]}}
            (work / name / "skull_model.json").write_text(json.dumps(report), encoding="utf-8")
            self.assertEqual(V.skull_model_problem(work, name, ROOT), "")   # the default switch matches a default bake
            report["ball_fp"]["dropped"] = ["first-person posing", "first-person melee"]
            (work / name / "skull_model.json").write_text(json.dumps(report), encoding="utf-8")
            self.assertIn("another arm set", V.skull_model_problem(work, name, ROOT))   # a bake that cut a clip the switch does not name
        self.assertEqual(tuple(V.SKULL_CLIPS_ALWAYS_DROPPED), tuple(K.BALL_CLIPS_DROPPED))
        self.assertEqual(V.SKULL_ARM_SET, K.ARM_SET)

    def test_the_runtime_skips_a_state_whose_clip_is_missing(self):
        fp = (ROOT / "src/fp_weapon.c").read_text(encoding="utf-8")
        self.assertIn("int anim = anim_slot(fp->set, state_slot(state));\n    if (anim < 0)\n        return;", fp)


class LadderRows(unittest.TestCase):
    def rows(self):
        body = LEVEL[LEVEL.index("static const skull_ram_row_t skull_ram_rows[] = {"):]
        body = body[:body.index("};")]
        return re.findall(r'\{ "(\w+)", (\d), (\d) \}', body)

    def test_every_campaign_map_has_a_row_and_none_cuts_anything(self):
        rows = self.rows()
        self.assertEqual([r[0] for r in rows], list(E.CAMPAIGN))
        self.assertTrue(all(r[1] == "0" and r[2] == "0" for r in rows), rows)   # her pick pending: nothing taken

    def test_the_hooks(self):
        self.assertIn("if (skull_ram_row() && skull_ram_row()->l1_shadow_proxy) return;", LEVEL)   # shadow_proxy_attach
        self.assertIn("hero_tier == MODEL_TIER_BALANCED && skull_ram_row() && skull_ram_row()->l2_enemy_base_tier) { ram_l2_char_base = 1;", LEVEL)
        row = LEVEL[LEVEL.index("static const skull_ram_row_t *skull_ram_row(void) {"):]
        row = row[:row.index("\n}\n")]
        self.assertIn("!skull_art_wanted()", row)   # nothing runs with the skull art off

    def test_the_boot_row_says_whether_the_ball_map_uploaded(self):
        self.assertIn('printf("SKULL art: ball map %s (%lu B), VRAM %lu KB free, fit levels %lu saved %lu KB', LEVEL)
        self.assertIn('textures[e].mem ? "resident" : "NOT resident"', LEVEL)
        self.assertIn("preload_model_textures(0);   /* before the cards take VRAM", LEVEL)   # the load pass that uploads a model's base map (the skull's parked row is a model)

    def test_the_ledger_line_carries_exact_free_and_reserve_bytes(self):
        """Her 11-24 ask: the KB line rounds a margin of 0..1,023 B away; the exact bytes (free, reserve) settle whether the 2,752 B skull map fits without a fit step."""
        rows = re.findall(r'printf\("VRAM LEDGER: end of load: %lu KB free \(reserve %lu KB\), cards %lu KB, fit levels %lu saved %lu KB, free %lu B, reserve %lu B\\n"[^;]*;', LEVEL)
        self.assertEqual(len(rows), 2)   # the cutscene load and the gameplay load
        for row in rows:
            self.assertIn("(unsigned long)pvr_mem_available(), (unsigned long)lazy_reserve);", row)


if __name__ == "__main__":
    unittest.main()
