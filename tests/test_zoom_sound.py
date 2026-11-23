"""Zoom in / zoom out sounds (weapons.bin v10 zoom_in_sound / zoom_out_sound, level.c zoom_sound_frame).

OpenCE: units.c:5814-5851 (unit_update plays the weapon tag's `zoom in sound` / `zoom out sound` when the local player's zoom level changes,
scale = level / (zoom_level_count - 1)), units.c:6336-6376 (unit_unzoom: the zoom out sound); tag fields items/weapon_definitions.h:216-217.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


@unittest.skipUnless(XISO, xiso_config.REASON)
class ZoomSoundTests(unittest.TestCase):
    def test_record_carries_both_sounds(self):
        ex = read("tools/assets/export_weapons.py")
        self.assertIn('I2I" % (FP_COUNT, FP_COUNT)', ex.replace("2fI2I", "I2I"))
        self.assertIn('idx(w["zoom in sound"]), idx(w["zoom out sound"])', ex)
        self.assertIn("VERSION = 17", ex)   # v17: #172 tracer byte
        self.assertIn("zoom_in_sound, zoom_out_sound u32", ex)
        self.assertIn('"zoom_in_sound", "zoom_out_sound"', read("tools/assets/sfx_areas.py"))
        wc = read("src/weapon.c")
        self.assertIn("sizeof(wpn_def_t) == 208", wc)
        self.assertIn("#define WEAPONS_BIN_VERSION 17", wc)
        self.assertIn("uint32_t zoom_in_sound, zoom_out_sound;", read("src/weapon.h"))

    def test_zoom_sound_follows_the_source(self):
        lv = read("src/level.c")
        body = lv[lv.index("static void zoom_sound_frame(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("d->zoom_out_sound : d->zoom_in_sound", body)
        self.assertIn("sfx_play(snd, 255, 128);", body)   # every zoom step: the scale picks between the snd!'s zero / one modifiers (1.0), never a volume (her 2x report)
        self.assertNotIn("volume", body)
        self.assertIn("zoom_level == zoom_prev", body)                    # one compare a frame, nothing in the draw loop
        self.assertLess(lv.index("after_input:\n        zoom_sound_frame();"), lv.index("static int was_walking;"))
        self.assertIn("zoom_level=-1;zoom_prev=-1;aim_has=0;", lv)         # a new level starts unzoomed, silent
        self.assertIn("if (zd && zd->zoom_levels) { PRELOAD_ONCE(zd->zoom_in_sound); PRELOAD_ONCE(zd->zoom_out_sound); }", lv)

    def test_every_zoom_sound_has_unit_modifiers(self):
        # sound_manager.c:2355 / :1049: gain x lerp(zero gain modifier, one gain modifier, scale); full gain at every zoom step needs both to be 1 (pitch too)
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        try:
            import halotags as ht
            m = ht.load_map("a30")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"no map: {e}")
        seen = 0
        for t in m.find("weap"):
            n = t.node
            if not n["zoom levels"]:
                continue
            for key in ("zoom in sound", "zoom out sound"):
                d = n[key]
                if not d or not getattr(d, "tag", None):
                    continue
                s = d.tag.node
                for f in ("zero gain modifier", "one gain modifier", "zero pitch modifier", "one pitch modifier"):
                    self.assertEqual(float(s[f]), 1.0, f"{t.path} {key} {f}")
                seen += 1
        self.assertGreaterEqual(seen, 4)   # the sniper and the pistol, in and out


if __name__ == "__main__":
    unittest.main()
