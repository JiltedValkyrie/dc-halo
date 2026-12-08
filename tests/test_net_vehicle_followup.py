"""F-NET-VEH-FOLLOWUP: horn and gun heat use spare room, nothing new on the wire. Host pins; the paired runs carry the rest."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="surrogateescape")
H = (ROOT / "src/mp_net_vehicles.h").read_text(encoding="utf-8", errors="surrogateescape")


def body(head):
    b = LEVEL[LEVEL.index(head):]
    return b[:b.index("\n}\n")]


class Followup(unittest.TestCase):
    def test_entry_size_unchanged(self):
        self.assertRegex(H, r"MP_NV_ENTRY_BYTES\s+36u?")

    def test_horn_bit_in_spare_flags(self):
        self.assertIn("MP_NV_HORN = 128u, MP_NV_FLAGS = 255u", H)
        self.assertIn("NET_INPUT_HORN", LEVEL)
        self.assertIn("MP_NV_HORN", body("MP_NV_SMALL static void mp_level_vehicle_entry("))

    def test_heat_round_trip(self):
        m = re.search(r"static inline uint16_t mp_nv_heat_pack.*?\n}\nstatic inline float mp_nv_heat_unpack[^\n]*\n", H, re.S).group(0)
        src = "#include <stdint.h>\n#include <assert.h>\n#include <sh4zam/shz_sh4zam.h>\n" + m + """
int main(void) { uint8_t o; float h = mp_nv_heat_unpack(mp_nv_heat_pack(0.5f, 1), &o); assert(o == 1 && h > 0.49f && h < 0.51f);
  h = mp_nv_heat_unpack(mp_nv_heat_pack(2.0f, 0), &o); assert(o == 0 && h == 1.0f); h = mp_nv_heat_unpack(mp_nv_heat_pack(-1.0f, 0), &o); assert(h == 0.0f); return 0; }"""
        with tempfile.TemporaryDirectory() as t:
            c = Path(t) / "t.c"
            c.write_text(src)
            subprocess.run(["cc", "-std=gnu11", "-I", str(Path(__file__).resolve().parents[1] / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-o", str(Path(t) / "t")], check=True)
            subprocess.run([str(Path(t) / "t")], check=True)

    def test_seated_bots_are_riders_on_the_wire(self):
        # #209: bots board by the player's rules (test_mp_net_vehicles.Glue.test_bots_ride); a seated bot is written as a rider (wire slot + 1) as a guest is: no new field
        b = body("MP_NV_SMALL static void mp_level_vehicle_entry(")
        self.assertIn("for (int p = 1; p < (int)r->match.game.count; p++) {", b)
        self.assertIn("e->rider[seat] = (uint8_t)(p + 1);", b)
        self.assertNotIn("p < (int)mp_level_humans(r)", b)


if __name__ == "__main__":
    unittest.main()
