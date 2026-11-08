"""#121 (F-A10-BSP5-BANK): a10's toppled computer bank bsp5_bank (scenery:181, not automatic) stood in the Jeffrey tube hatch (bsp5_door, a10f) and blocked
the way on. Cause: load_models reset static_placement_count to 0 and set it only after add_object_collision, whose apply_scripted_objects walks the static
rows, so at a load no uncreated not automatic row went absent (drawn and solid until the next object event). OpenCE never places it: objects.c:4083
object_new_from_scenario and object_types.c:1133 object_types_place_objects skip a not automatic row no script created, and no a10 script names it.
The 2ab968dc keep-out (a10_hatch_bank, by model and position) is gone; the automatic bank beside it (scenery:144) stays, as in OpenCE."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
CAMPAIGN = ROOT / "assets_build" / "a10" / "campaign"


def body(text, head):
    start = text.index(head)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


class HatchBank(unittest.TestCase):
    def test_static_rows_before_collision(self):
        load = body(LEVEL, "static int load_models(const char *name) {")
        names = load.index("assign_script_names(placement_count);")
        static = load.index("static_placement_count=placement_count;")
        self.assertLess(names, static)
        self.assertLess(static, load.index("add_object_collision();"))   # the absent pass sees every .pl row
        self.assertIn("for(uint32_t i=0;i<static_placement_count;i++) {", body(LEVEL, "static void apply_scripted_objects(void) {"))

    def test_keep_out_gone(self):
        for text in ("a10_hatch_bank", "A10_HATCH_BANK", "A10 HATCH BANK"):
            self.assertNotIn(text, LEVEL)
        apply = body(LEVEL, "static void apply_scripted_objects(void) {")
        self.assertIn("int absent=p->script_name>=0 && !campaign_object_alive(&campaign,(uint32_t)p->script_name,!p->script_manual);", apply)

    def test_no_script_creates_bsp5_bank(self):
        """the scenario data: bsp5_bank is not automatic and no a10 script names it, so it never exists; scenery:144 is automatic (skipped without built assets)"""
        inv_path, scripts_path = CAMPAIGN / "inventory.json", CAMPAIGN / "scripts.json"
        if not (inv_path.is_file() and scripts_path.is_file()):
            self.skipTest("no built a10 assets")
        inv = json.loads(inv_path.read_text(encoding="utf-8"))
        name = next(i for i, n in enumerate(inv["object names"]) if n["name"] == "bsp5_bank")
        self.assertEqual(inv["scenery"][181]["name"], name)
        self.assertEqual(inv["scenery"][181]["not placed"], 1)
        self.assertEqual(inv["scenery"][144]["not placed"], 0)
        self.assertEqual(inv["scenery"][144]["name"], -1)
        scripts = json.loads(scripts_path.read_text(encoding="utf-8"))
        refs = [n for n in scripts["nodes"] if n["type_id"] >= 27 and not n.get("text") and n["data"] & 0xFFFF == name]
        self.assertEqual(refs, [])   # no object_create / device / ai use of the name
        nodes = {n["slot"]: n for n in scripts["nodes"]}
        for ex in scripts["expressions"]:
            for call in ex["calls"]:
                if "containing" in call["name"]:
                    for arg in call["arguments"]:
                        text = nodes.get(arg & 0xFFFF, {}).get("text") or ""
                        self.assertFalse(text and text in "bsp5_bank", (ex["name"], call["name"], text))


if __name__ == "__main__":
    unittest.main()
