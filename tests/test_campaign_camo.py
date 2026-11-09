"""#140 campaign active camouflage, the data and the draw (Cortana; the tick is Senior's, gameplay.c).

OpenCE ai/actors.c:2503-2517 actor_customize_unit: an actor variant with the actv flag `active camouflage` (bit 4) or `super active camouflage` (bit 5) spawns
cloaked (unit active_camouflage 1.0); render/render_objects.c:584-593 draws it with the camouflage effect, :815-817 its shadow x (1 - camo). The port: the actv
flags ride in the variant row (wpn_variant_t.actor_flags, the high half of the old u32 dialogue_count, so an older weapons.bin reads 0 = no camouflage), the body
is drawn on the translucent list at the MP cloak's opacity (mp_camo_cloak_alpha, 20 % at full camo; DEPARTURE: no refraction, the PVR has no frame grab) and
its shadow fades with it. Built-map rows skip when weapons.json predates the field."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_weapons as ew  # noqa: E402

# map -> the variants OpenCE spawns cloaked (actv flags & 0x30), from the shipped tags
STEALTH = {"a50": 3, "b30": 2, "b40": 3, "c40": 2, "d40": 1}


class VariantRow(unittest.TestCase):
    def test_layout_keeps_144_bytes(self):
        self.assertEqual(ew.VARIANT, "<6I2H3f2H2f2H6IHHf24s32s")
        self.assertEqual(struct.calcsize(ew.VARIANT), 144)
        self.assertEqual(struct.calcsize(ew.VARIANT[:ew.VARIANT.index("2f2H") + 2]), 52)   # dialogue_count at +52, actor_flags at +54

    def test_an_older_row_reads_no_camouflage(self):
        old = struct.pack("<I", 4)   # a v16 file's u32 dialogue_count of 4
        self.assertEqual(struct.unpack("<HH", old), (4, 0))

    def test_header_fields(self):
        h = (ROOT / "src" / "weapon.h").read_text(encoding="utf-8")
        self.assertIn("#define WPN_AV_ACTIVE_CAMO 0x10u", h)
        self.assertIn("#define WPN_AV_SUPER_CAMO 0x20u", h)
        self.assertIn("uint16_t dialogue_count;", h)
        self.assertIn("uint16_t actor_flags;", h)
        src = (ROOT / "tools" / "assets" / "export_weapons.py").read_text(encoding="utf-8")
        self.assertIn('len(dialogue), int(a["flags"]) & 0xFFFF, *(dialogue + [NONE] * (6 - len(dialogue))),', src)


class Draw(unittest.TestCase):
    def test_veil_and_shadow(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("return !mp_mode && pl->actor >= 0 && pl->actor < GP_MAX_ACTORS ? gameplay.actor_camo[pl->actor] : 0.0f;", src)
        self.assertIn("const float cloak = mp_camo_cloak_alpha(campaign_actor_camo(pl));", src)
        self.assertIn("shadow_intensity(q->diameter, colour, campaign_actor_camo(pl));", src)


class BuiltMaps(unittest.TestCase):
    def test_stealth_variants_carry_the_flag(self):
        seen = 0
        for m, want in STEALTH.items():
            f = ROOT / "assets_build" / m / "weapons.json"
            if not f.exists():
                continue
            vs = json.loads(f.read_text()).get("variants", [])
            if not vs or "actor_flags" not in vs[0]:
                continue
            seen += 1
            self.assertEqual(sum(1 for v in vs if v["actor_flags"] & 0x30), want, m)
        if not seen:
            self.skipTest("no map built with actor_flags (rebuild: build_map.py --map <m> --only weapons)")


if __name__ == "__main__":
    unittest.main()
