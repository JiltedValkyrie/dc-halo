"""The biped aiming screen data (tools/assets/convert_anims.py bake_aim, 'DCAI', AIM_KEY; FIREFIGHT pose, Halo: DCE DEPARTURE for the mode, the overlay is OpenCE's).

OpenCE units.c unit_preprocess_node_orientations (:11481-11556) lays the weapon class' aiming screen (class animation slots 25 aiming_still / 26 aiming_moving, units.c:10819-10847) over an
armed biped's idle / move pose with aiming_screen_apply (models/model_animations.c:1756) and the class' animation_aiming_screen_bounds (model_animation_definitions.h:115). Without it the arms
stay in the base clip: everyone fires from the hip (her second playtest, item 2). The table is the class idle clip and the four frame counts and deltas; the clips are found by name."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def klass(idle=0, still=-1, moving=-1, counts=(1, 1, 1, 1), deltas=(1.5707964, 1.5707964, 1.5707964, 1.5707964)):
    slots = [{"animation": -1}] * 27
    slots = [dict(s) for s in slots]
    slots[0]["animation"] = idle
    slots[25]["animation"] = still
    slots[26]["animation"] = moving
    return {"animations": slots, "right frame count": counts[0], "left frame count": counts[1], "down pitch frame count": counts[2], "up pitch frame count": counts[3],
            "right yaw per frame": deltas[0], "left yaw per frame": deltas[1], "down pitch per frame": deltas[2], "up pitch per frame": deltas[3], "weapon types": []}


class AimTable(unittest.TestCase):
    def setUp(self):
        try:
            import convert_anims
        except Exception as e:
            self.skipTest(f"convert_anims not importable here: {e!r}")
        self.ca = convert_anims

    def test_rows_are_the_stand_and_crouch_classes_with_a_baked_idle_and_an_aiming_clip(self):
        antr = {"units": [
            {"label": "Stand", "weapons": [klass(idle=10, still=20, moving=21), klass(idle=11, still=22, counts=(1, 1, 2, 2), deltas=(1.5, 1.5, 0.7, 0.8)),
                                            klass(idle=12), klass(idle=99, still=23), klass(idle=-1, still=24)]},
            {"label": "crouch", "weapons": [klass(idle=13, moving=25)]},
            {"label": "alert", "weapons": [klass(idle=14, still=26)]},
        ]}
        index = {10: 0, 11: 1, 12: 2, 13: 3, 14: 4}   # antr animation index -> baked clip (99 is not baked)
        blob, rows = self.ca.bake_aim(antr, index)
        magic, version, count = self.ca.AIM_HEAD.unpack_from(blob, 0)
        self.assertEqual((magic, version, count), (b"DCAI", 1, 3))
        self.assertEqual(len(blob), self.ca.AIM_HEAD.size + 3 * self.ca.AIM_ROW.size)
        r0 = self.ca.AIM_ROW.unpack_from(blob, self.ca.AIM_HEAD.size)
        self.assertEqual(r0[0], 0)                       # the idle clip as baked
        self.assertEqual(r0[1:5], (1, 1, 1, 1))
        self.assertAlmostEqual(r0[5], 1.5707964, places=5)
        r1 = self.ca.AIM_ROW.unpack_from(blob, self.ca.AIM_HEAD.size + self.ca.AIM_ROW.size)
        self.assertEqual((r1[0], r1[1:5]), (1, (1, 1, 2, 2)))
        self.assertAlmostEqual(r1[7], 0.7, places=5)    # the down pitch delta
        r2 = self.ca.AIM_ROW.unpack_from(blob, self.ca.AIM_HEAD.size + 2 * self.ca.AIM_ROW.size)
        self.assertEqual(r2[0], 3)                       # the crouch seat's class (aiming_moving only still counts)
        self.assertEqual([(s, c) for s, c, *_ in rows], [("stand", 0), ("stand", 1), ("crouch", 0)])   # not the class with no aiming clip, not the unbaked idle, not the alert seat

    def test_the_key_and_the_gate(self):
        self.assertEqual(self.ca.AIM_KEY, 0x70000000)
        self.assertEqual(self.ca.AIM_ROW.size, 24)
        text = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
        self.assertEqual(text.count("if name in FIREFIGHT_BODY_MAPS:\n                    aim_blob"), 2)   # both places a biped graph is baked; every other map's pak is unchanged
        self.assertEqual(text.count("add(AIM_KEY | at, aim_blob)"), 2)
        for cls in ("rifle", "pistol", "missile"):
            self.assertIn(cls, self.ca.FFBODY_AIM_CLASSES)

    def test_the_aim_clips_ride_in_ffbody(self):
        from types import SimpleNamespace
        names = ["stand rifle idle", "stand rifle aim-still", "stand rifle aim-move", "crouch pistol aim-still", "stand missile aim-move", "stand support aim-still", "stand unarmed aim-still",
                 "crouch unarmed aim-still"]
        anims = [SimpleNamespace(name=n, data=b"x", frames=9) for n in names]
        got = [names[i] for i in self.ca.firefight_body_extra(anims, {0}, set())]
        self.assertEqual(got, ["stand rifle aim-still", "stand rifle aim-move", "crouch pistol aim-still", "stand missile aim-move"])


if __name__ == "__main__":
    unittest.main()
