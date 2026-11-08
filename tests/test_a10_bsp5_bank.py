"""#121 (her order 2026-11-08, F-A10-BSP5-BANK, DEPARTURE): a10's bsp5_bank, the toppled computer bank a script creates in a10f, stood across the
Jeffrey tube hatch and blocked the way on. src/level.c keeps that one row absent (no mesh, no collision) whatever the script does."""
import json
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class Bsp5Bank(unittest.TestCase):
    def test_row_kept_out(self):
        rule = LEVEL[LEVEL.index("static int a10_bsp5_bank_row(const placement_t *p) {"):]
        rule = rule[:rule.index("\n}\n")]
        self.assertIn('strcmp(slash + 1, "a10")', rule)
        self.assertIn("p->kind != 0 || !p->script_manual", rule)
        self.assertIn("!strcmp(name, A10_BSP5_BANK_MODEL)", rule)
        self.assertIn('#define A10_BSP5_BANK_MODEL "levels\\\\a10\\\\devices\\\\h computer bank\\\\h computer bank"', LEVEL)
        self.assertIn("static const float a10_bsp5_bank_pos[3] = { -54.64f, -19.16f, 2.23f };", LEVEL)
        names = LEVEL[LEVEL.index("static void assign_script_names(uint32_t count) {"):LEVEL.index("static void cryo_choreo_reset(void) {")]
        self.assertLess(names.index("removed_script_name=-1;"), names.index("placements[i].script_name=-1"))
        self.assertLess(names.index("free(pair);free(taken);"), names.index("a10_bsp5_bank_row(&placements[i])"))
        self.assertIn("(p->script_name==removed_script_name || !campaign_object_alive(", LEVEL)

    def test_data_row_matches(self):
        """the a10 objects.bin row named bsp5_bank is the computer bank at that point and not automatic (skipped without built assets)"""
        a10 = ROOT / "assets_build" / "a10"
        ob, inv, mj = a10 / "campaign" / "objects.bin", a10 / "campaign" / "inventory.json", a10 / "models.json"
        if not (ob.is_file() and inv.is_file() and mj.is_file()):
            self.skipTest("no built a10 assets")
        names = [o["name"] for o in json.loads(inv.read_text(encoding="utf-8"))["object names"]]
        models = {m["tag"]: m["name"] for m in json.loads(mj.read_text(encoding="utf-8"))}
        data = ob.read_bytes()
        rows = [struct.unpack_from("<3I3fI", data, 8 + 28 * i) for i in range(struct.unpack_from("<I", data, 4)[0])]
        bank = [r for r in rows if r[0] < len(names) and names[r[0]] == "bsp5_bank"]
        self.assertEqual(len(bank), 1)
        _, kind, tag, x, y, z, flags = bank[0]
        self.assertEqual((kind, flags & 1), (0, 1))
        self.assertEqual(models.get(tag), "levels\\a10\\devices\\h computer bank\\h computer bank")
        self.assertLess((x + 54.64) ** 2 + (y + 19.16) ** 2 + (z - 2.23) ** 2, 0.01)


if __name__ == "__main__":
    unittest.main()
