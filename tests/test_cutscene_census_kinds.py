"""Cutscene census kinds made real or honestly classified (2026-10-30). docs/cutscenes/*.md come from tools/assets/cinematic_table.py:
- object_set_permutation (the monitor's lightning in c20 / d40, Keyes' punched head in d20): the permutation's own variant number becomes OP_VARIANT (objects.c object_permute_region);
- device_set_position_immediate (c20 / c40): DEVICE aux 2 -> devices_set_actual_position;
- cinematic_show_letterbox / show_hud: CONFIRMED (the baked scene is cinematic mode); ai_kill / ai_erase / ai_attach / ai_set_blind / ai_set_deaf / object_cannot_take_damage: DEPARTURE
  (no AI or damage in a baked scene)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs/cutscenes"


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def rows(function):
    out = []
    for f in sorted(DOCS.glob("*.md")):
        for line in f.read_text(encoding="utf-8").splitlines():
            if line.startswith("|") and f"`({function} " in line:
                out.append((f.name, line))
    return out


class Census(unittest.TestCase):
    def test_permutations_are_rows_of_a_variant(self):
        found = rows("object_set_permutation")
        self.assertGreaterEqual(len(found), 7)
        for name, line in found:
            self.assertNotIn("| MISSING |", line, (name, line))

    def test_device_set_position_immediate(self):
        found = rows("device_set_position_immediate")
        self.assertGreaterEqual(len(found), 3)
        for name, line in found:
            self.assertNotIn("| MISSING |", line, (name, line))

    def test_no_ai_or_damage_rows_are_classified(self):
        for function in ("ai_kill", "ai_erase", "ai_erase_all", "ai_attach", "ai_set_blind", "ai_set_deaf", "object_cannot_take_damage", "cinematic_show_letterbox", "show_hud"):
            for name, line in rows(function):
                self.assertNotIn("| MISSING |", line, (name, line))


class Wiring(unittest.TestCase):
    def test_compiler_and_runtime(self):
        bc = read("tools/assets/build_cinematics.py")
        self.assertIn('elif name == "object_set_permutation" and self.animations and MAP != "a10":', bc)   # a10 stays the frozen b10 bake
        self.assertIn("def permutation_variant(self, model, region, permutation):", bc)
        self.assertIn('name == "device_set_position_immediate" and MAP != "a10"', bc)
        self.assertIn("e->aux > 2", read("src/cinematic.c"))
        self.assertIn("if(event.volume==2) devices_set_actual_position(&devices,event.tag,event.pos[0]);", read("src/level.c"))


if __name__ == "__main__":
    unittest.main()
