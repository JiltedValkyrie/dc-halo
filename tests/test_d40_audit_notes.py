"""F-D40-BREAKABLE and F-D40-ENC2-2-SQUAD (Junior 2026-11-05): two d40 runtime_audit.json entries explained, no package change. Source pins: the converter lists
breakable_surfaces_reset / _enable as explicit substitutions (OpenCE physics/breakable_surfaces.c:153-168; the port has no break system, d40 runs with breaking off) and
d40 asks for the OpenCE reason next to its unresolved spawn (encounters.c:3128-3234 encounter_place_actor: a NONE actor variant places nothing)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class D40AuditNotes(unittest.TestCase):
    def test_breakable_ops_are_substitutions(self):
        conv = read("tools/assets/convert_campaign.py")
        optional = conv[conv.index("optional = {"):conv.index("if name in optional or")]
        self.assertIn('"breakable_surfaces_reset", "breakable_surfaces_enable"}', optional)
        self.assertIn("breakable_surfaces.c:153-168", optional)

    def test_the_port_has_no_break_system_to_wire(self):
        # the reason the substitution is faithful: nothing sets the broken-surface table, so no glass ever breaks
        others = [p.name for p in (ROOT / "src").glob("*.[ch]") if not p.name.startswith("bipmove.") and "bipmove_set_breakable_flags" in p.read_text(encoding="utf-8", errors="replace")]
        self.assertEqual(others, [])   # a caller outside bipmove would mean glass can break: then d40 must keep it off, see F-D40-BREAKABLE

    def test_d40_explains_its_unresolved_squad(self):
        d40 = read("tools/assets/campaign_maps/d40.py")
        self.assertRegex(d40, r"(?m)^NOTE_UNRESOLVED = True")
        self.assertIn("enc2_2_cov/squad2", d40)
        conv = read("tools/assets/convert_campaign.py")
        self.assertIn('if getattr(module, "NOTE_UNRESOLVED", False):', conv)
        self.assertIn("encounter_place_actor :3235 refuses a NONE or invalid actor palette entry", conv)

    def test_a_location_variant_overrides_the_squad_type(self):
        # the rule that gives squad2 one unit: location type first, the squad's second (OpenCE encounters.c:3162-3176)
        conv = read("tools/assets/convert_campaign.py")
        self.assertIn('actor_type = location["actor type"]\n                if actor_type < 0: actor_type = squad["actor type"]', conv.replace("\r\n", "\n"))


if __name__ == "__main__":
    unittest.main()
