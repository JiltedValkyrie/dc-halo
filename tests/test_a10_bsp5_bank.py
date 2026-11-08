"""#121 (her order 2026-11-08, F-A10-BSP5-BANK, DEPARTURE): a10's two toppled computer banks at the Jeffrey tube hatch (bsp5_door, a10f) lay in the opening and
blocked the way on: bsp5_bank (not automatic, a script creates it) and the automatic one beside it. src/level.c keeps both rows absent (no mesh, no collision)
whatever the script does, by model and position only (b3: the old rule needed the script flag and only matched bsp5_bank)."""
import json
import math
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
BANK = "levels\\a10\\devices\\h computer bank\\h computer bank"
KEPT = ((-54.64, -19.16, 2.23), (-54.11, -18.87, 2.23))


class HatchBanks(unittest.TestCase):
    def test_rows_kept_out(self):
        rule = LEVEL[LEVEL.index("static int a10_hatch_bank(const placement_t *p) {"):]
        rule = rule[:rule.index("\n}\n")]
        self.assertIn('strcmp(slash + 1, "a10") || p->kind != 0) return 0;', rule)
        self.assertNotIn("script_manual", rule)   # automatic or not: b3 still showed the automatic bank
        self.assertIn("!strcmp(name, A10_HATCH_BANK_MODEL) ? k + 1 : 0;", rule)
        self.assertIn('#define A10_HATCH_BANK_MODEL "levels\\\\a10\\\\devices\\\\h computer bank\\\\h computer bank"', LEVEL)
        self.assertIn("static const float a10_hatch_bank_pos[2][3] = { { -54.64f, -19.16f, 2.23f }, { -54.11f, -18.87f, 2.23f } };", LEVEL)
        names = LEVEL[LEVEL.index("static void assign_script_names(uint32_t count) {"):LEVEL.index("static void cryo_choreo_reset(void) {")]
        self.assertLess(names.index("a10_hatch_bank_rows[0]=a10_hatch_bank_rows[1]=-1;"), names.index("const int k=a10_hatch_bank(&placements[i]);"))
        self.assertLess(names.index("const int k=a10_hatch_bank(&placements[i]);"), names.index("if(!campaign_mode || !scripted_object_count"))   # before any early return
        self.assertIn('printf("A10 HATCH BANK: row %lu kept out (#121)\\n",(unsigned long)i);', names)
        self.assertIn("int absent=(int32_t)i==a10_hatch_bank_rows[0] || (int32_t)i==a10_hatch_bank_rows[1]", LEVEL)
        self.assertNotIn("removed_script_name", LEVEL)

    def test_data_rows_match(self):
        """the a10f placements at those points are the computer bank, one each, and no other bank sits within 4 wu of the hatch (skipped without built assets)"""
        a10 = ROOT / "assets_build" / "a10"
        pl, mj = a10 / "placements.json", a10 / "models.json"
        if not (pl.is_file() and mj.is_file()):
            self.skipTest("no built a10 assets")
        rows = json.loads(pl.read_text(encoding="utf-8"))
        models = {m["tag"]: m["name"] for m in json.loads(mj.read_text(encoding="utf-8"))}
        door = next(r for r in rows if r.get("name") == "bsp5_door")["pos"]
        for at in KEPT:
            hit = [r for r in rows if r["kind_id"] == 0 and "a10f" in r["bsps"] and math.dist(r["pos"], at) < 0.1]
            self.assertEqual([models.get(r["model_tag"]) for r in hit], [BANK], at)
        near = sorted(r["id"] for r in rows if models.get(r["model_tag"]) == BANK and "a10f" in r["bsps"] and math.dist(r["pos"], door) < 4.0)
        self.assertEqual(near, ["scenery:144", "scenery:181"])   # the next bank (scenery:135) is 5.1 wu away, 2.0 wu outside the 1.5 wu x 3 wu hatch corridor

    def test_bank_collision_box(self):
        """the bank's collision box (objcoll.pak) is the one the offline clearance check turned (0.5 x 0.475 x 0.95 wu)"""
        pak = ROOT / "assets_build" / "a10" / "campaign" / "objcoll.pak"
        mj = ROOT / "assets_build" / "a10" / "models.json"
        if not (pak.is_file() and mj.is_file()):
            self.skipTest("no built a10 assets")
        tag = next(m["tag"] for m in json.loads(mj.read_text(encoding="utf-8")) if m["name"] == BANK)
        data = pak.read_bytes()
        boxes = {}
        for i in range(struct.unpack_from("<4s3I", data, 0)[2]):
            t, _, _, *b = struct.unpack_from("<3I6f", data, 16 + 36 * i)
            boxes[t] = [round(v, 3) for v in b]
        self.assertEqual(boxes.get(tag), [-0.25, -0.25, 0.0, 0.25, 0.225, 0.95])


if __name__ == "__main__":
    unittest.main()
