"""MULTIPLAYER: the Banshee loops of the arenas that place one (tools/assets/mp_banshee_audio.py).

Pure functions on small tables: nothing is read from assets_build and nothing is written."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

NONE32 = 0xFFFFFFFF


def type_row(vehicle_type, att_first, att_count, fn_first, fn_count):
    return dict(modes=[[0, 0, 0]] * 4, att_first=att_first, att_count=att_count,
                fn_first=fn_first, fn_count=fn_count, vehicle_type=vehicle_type)


def att_row(loop):
    return dict(lsnd=1, loop=loop, marker=-1, function=0, track_flags=3, tier=3, sclass=24,
                gain=1.0, zero_gain=1.0, one_gain=1.0, natural_pitch=1.0, zero_pitch=1.0,
                one_pitch=1.0, min_dist=1.0, max_dist=2.0, fade_in=0.0, fade_out=0.0,
                max_bend=0.0)


def fn_row():
    return dict(flags=0, wave=0, transition=0, bounds=0, scale_by=0, add=0, scale_result=0,
                turn_off=-1, lower=0.0, upper=1.0, scale=1.0)


SHOT = dict(tag=NONE32, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0)


def table(types, atts, fns, loops):
    return dict(blocks=["vehl0"], loops=loops, types=types, fns=fns, atts=atts,
                shots=[SHOT] * (2 * len(types)))


class BansheeAudioTests(unittest.TestCase):
    def donors(self):
        banshee = table([type_row(5, 0, 2, 0, 2)], [att_row(0), att_row(1)], [fn_row(), fn_row()],
                        [dict(block=0, entry=0, rate=11025), dict(block=0, entry=1, rate=7350)])
        wraith = table([type_row(4, 0, 1, 0, 4)], [att_row(0)], [fn_row()] * 4,
                       [dict(block=0, entry=0, rate=11025)])
        return banshee, wraith

    def test_arena_table_adds_the_banshee_after_the_host_rows(self):
        import mp_banshee_audio as mba
        import vehicle_audio as va
        host = table([type_row(1, 0, 1, 0, 1)], [att_row(0)], [fn_row()],
                     [dict(block=0, entry=0, rate=11025)])
        donor, _ = self.donors()
        donors = {"banshee": (donor, donor["types"][0], mba.BLOCK)}
        model = mba.arena_model(host, donors, "headlong")
        self.assertEqual(model["blocks"], ["vehl0", mba.BLOCK])
        self.assertEqual([t["att_count"] for t in model["types"]], [1, 2, 0])
        banshee = model["types"][1]
        loops = [model["atts"][banshee["att_first"] + i]["loop"] for i in range(2)]
        self.assertEqual([model["loops"][i]["block"] for i in loops], [1, 1])
        self.assertEqual([model["loops"][i]["entry"] for i in loops], [0, 1])
        self.assertEqual(len(model["shots"]), 2 * len(model["types"]))
        again = va.unpack(va.pack(model))
        self.assertEqual(again["types"][1]["att_first"], banshee["att_first"])

    def test_wraith_row_takes_the_scorpion_type_and_its_own_block(self):
        import mp_banshee_audio as mba
        host = table([type_row(1, 0, 1, 0, 1)], [att_row(0)], [fn_row()],
                     [dict(block=0, entry=0, rate=11025)])
        banshee, wraith = self.donors()
        donors = {"banshee": (banshee, banshee["types"][0], mba.BLOCK),
                  "wraith": (wraith, wraith["types"][0], mba.WRAITH_BLOCK)}
        model = mba.arena_model(host, donors, "waterworks")
        self.assertEqual(model["blocks"], ["vehl0", mba.BLOCK, mba.WRAITH_BLOCK])
        self.assertEqual([t["att_count"] for t in model["types"]], [1, 2, 1, 0])
        self.assertEqual(model["types"][2]["vehicle_type"], mba.DCVH_TYPE["wraith"])
        self.assertEqual(model["types"][2]["fn_count"], 4)
        loop = model["atts"][model["types"][2]["att_first"]]["loop"]
        self.assertEqual(model["loops"][loop]["block"], 2)
        self.assertEqual(len(model["shots"]), 2 * len(model["types"]))

    def test_a_wraith_only_arena_has_no_banshee_block(self):
        import mp_banshee_audio as mba
        host = table([type_row(1, 0, 1, 0, 1)], [att_row(0)], [fn_row()],
                     [dict(block=0, entry=0, rate=11025)])
        _, wraith = self.donors()
        model = mba.arena_model(host, {"wraith": (wraith, wraith["types"][0], mba.WRAITH_BLOCK)},
                                "triplicate")
        self.assertEqual(model["blocks"], ["vehl0", mba.WRAITH_BLOCK])
        self.assertEqual([t["att_count"] for t in model["types"]], [1, 1, 0])

    def test_sound_arenas_are_the_banshee_and_wraith_ones(self):
        import mp_banshee_audio as mba
        # Terminal too when the pack is in
        self.assertIn("waterworks", mba.wraith_arenas("bloodgulch"))
        self.assertIn("waterworks", mba.sound_arenas("bloodgulch"))
        self.assertIn("coagulation", mba.sound_arenas("bloodgulch"))
        self.assertNotIn("coagulation", mba.wraith_arenas("bloodgulch"))
        self.assertNotIn("dune", mba.sound_arenas("bloodgulch"))

    def test_tags_are_apart_from_the_other_bases(self):
        import h2_ambience
        import h2_crusher
        import h2_gate
        import mp_banshee_audio as mba
        others = (h2_ambience.H2AMB_TAG_BASE, h2_gate.SOUND_TAG, h2_crusher.SOUND_TAG_BASE,
                  0x4F560000, 0x4F570000)
        self.assertNotIn(mba.TAG_BASE >> 16, [b >> 16 for b in others])
        self.assertNotIn(mba.WRAITH_TAG_BASE >> 16, [b >> 16 for b in others + (mba.TAG_BASE,)])

    def test_clips_sit_on_aligned_offsets(self):
        import mp_banshee_audio as mba
        entry = dict(rate=11025, channels=1, samples=10)
        blob, entries = mba.pack_clips([(entry, b"a" * 5), (entry, b"b" * 40)])
        self.assertEqual([e["offset"] % mba.CLIP_ALIGN for e in entries], [0, 0])
        self.assertEqual(len(blob) % mba.CLIP_ALIGN, 0)
        self.assertEqual(blob[entries[1]["offset"]:entries[1]["offset"] + 40], b"b" * 40)


if __name__ == "__main__":
    unittest.main()
