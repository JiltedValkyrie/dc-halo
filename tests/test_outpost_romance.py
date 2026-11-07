"""#51 F-OST-NO-SAMESEX-FLIRT / F-OST-NO-PARTNER-FLIRT: src/outpost_persona.h opx_people is what the chat reads (outpost_chat.h oaf_flirt_allowed).
Scholar's canon (2026-11-07): the partnered or widowed never flirt; every flirting character is single and interested only in the opposite sex."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NEVER = {"REEF", "QUILL", "HASP", "HOLLER", "PAPER", "KILN", "MOTHBALL"}   # partnered (Bram, Pilar, Anja), widowed, or canon says no
ROW = re.compile(r'\{ "([A-Z ()]+)",\s*OPX_K_\w+,\s*OPX_(MALE|FEMALE),\s*OPX_V_\w+,\s*\d,\s*(\d),\s*([A-Z_| 0-9]+?),\s')


def rows():
    text = (ROOT / "src" / "outpost_persona.h").read_text(encoding="utf-8")
    out = {}
    for m in ROW.finditer(text):
        into = m.group(4).replace(" ", "")
        mask = 0
        if "OPX_INTERESTED_M" in into: mask |= 1
        if "OPX_INTERESTED_F" in into: mask |= 2
        if into == "0": mask = 0
        out[m.group(1)] = (m.group(2), int(m.group(3)), mask)
    return out


class RomanceTests(unittest.TestCase):
    def test_all_rows_parsed(self):
        r = rows()
        self.assertEqual(len(r), 21, sorted(r))

    def test_partnered_and_never_list_do_not_flirt(self):
        r = rows()
        for name in NEVER:
            self.assertEqual(r[name][1], 0, name)

    def test_no_same_sex_flirt(self):
        for name, (gender, flirt, mask) in rows().items():
            if not flirt:
                continue
            want = 1 if gender == "FEMALE" else 2   # a woman: interested in men (bit 0); a man: in women (bit 1)
            self.assertEqual(mask, want, name)

    def test_flirt_set_is_scholars_list(self):
        flirting = {n for n, (_, f, _) in rows().items() if f}
        allowed = {"SALVE", "SLOE", "LANTERN", "TALLOW", "JUNEBUG", "CINDER", "FLINT", "TORQUE", "BRIGAND", "GANTRY", "BISCUIT", "SPUD", "NAILS"}
        self.assertTrue(flirting <= allowed, sorted(flirting - allowed))
        self.assertFalse(flirting & NEVER)


if __name__ == "__main__":
    unittest.main()
