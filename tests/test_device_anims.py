"""Device (machine) animation bake: DCDV side blob, synthesised model nodes, overlay offsets, real a10 door clips."""
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
sys.path.insert(0, str(ROOT / "tests"))
import xiso_config  # noqa: E402   (HALO_XISO: the environment, then config/config.local, else a skip naming the key)
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None


def overlay(name, rot, pos, type_=1):
    a = al.Anim()
    a.name, a.type, a.frames, a.loop, a.next, a.data = name, type_, len(rot), 0, -1, True
    a.rot, a.pos, a.scale = np.asarray(rot, np.float32), np.asarray(pos, np.float32), np.ones(np.asarray(rot).shape[:2], np.float32)
    return a


def identity(frames, nodes):
    r = np.zeros((frames, nodes, 4), np.float32)
    r[..., 3] = 1
    return r


@unittest.skipUnless(INVADER, invader_defs.REASON)
class DeviceBakeTests(unittest.TestCase):
    def test_dcdv_blob_maps_antr_indices_to_baked_indices(self):
        index = {0: 0, 2: 1}   # antr clip 1 had no data and was dropped
        self.assertEqual(ca.bake_devices(0, -1, index), b"DCDV" + struct.pack("<hh", 0, -1))
        self.assertEqual(ca.bake_devices(2, 0, index), b"DCDV" + struct.pack("<hh", 1, 0))
        self.assertEqual(ca.bake_devices(1, 5, index), b"DCDV" + struct.pack("<hh", -1, -1))

    def test_identity_map_keeps_repeated_names(self):
        raw, missing = ca.bake_map(7, ["a", "a", "b"], [{"name": "a"}, {"name": "a"}, {"name": "b"}], identity=True)
        self.assertEqual((list(raw[12:15]), missing), ([0, 1, 2], 0))
        raw, _ = ca.bake_map(7, ["a", "a", "b"], [{"name": "a"}, {"name": "a"}, {"name": "b"}])
        self.assertEqual(list(raw[12:15]), [0, 0, 2])

    def test_constant_overlay_offset_survives_only_for_machines(self):
        pos = np.zeros((3, 2, 3), np.float32)
        pos[:, 1] = (0, 0, -0.04)       # constant, not identity
        pos[:, 0, 1] = (0, 0.5, 1.0)    # moves
        clip = overlay("device position", identity(3, 2), pos)
        nodes = [("root", -1), ("lamp", 0)]
        for keep, expected in ((False, [2, 0]), (True, [2, 2])):
            blob, count, _ = ca.bake_values(nodes, [clip], overlay_offsets=keep)
            self.assertEqual(count, 1)
            table = 64 + ((2 * 2 + 3) & ~3)
            offset = struct.unpack_from("<I", blob, table + 40)[0]
            self.assertEqual(list(blob[offset:offset + 2]), expected)

    def test_dropped_clip_is_reported_and_indices_follow(self):
        good, bad = overlay("device position", identity(3, 1), np.zeros((3, 1, 3))), overlay("bad", identity(3, 1), np.zeros((3, 1, 3)))
        bad.data = None
        index = ca.usable_index([bad, good])
        self.assertEqual(index, {1: 0})
        rows = ca.device_report([bad, good], index)
        self.assertEqual([r["baked"] for r in rows], [False, True])
        self.assertTrue(rows[1]["frame0_identity"])

    def test_frame0_identity_detects_a_constant_offset(self):
        pos = np.zeros((2, 1, 3), np.float32)
        pos[:, 0, 2] = 0.3
        row = ca.device_report([overlay("x", identity(2, 1), pos)], {0: 0})[0]
        self.assertFalse(row["frame0_identity"])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealDoorTests(unittest.TestCase):
    """a10 machine graphs have no antr node list: they must now bake from the model's nodes with frame 0 = closed."""

    def test_a10_door_clips_bake_with_identity_frame_zero(self):
        root = ROOT / "assets_build/a10"
        if not (root / "tags.pak").exists():
            self.skipTest("converted owned tags unavailable")
        try:
            import halotags as ht
            from convert_collision import read_pak
            m = xiso_config.load_map("a10")
            scn = m.find("scnr")[0].node
        except Exception as exc:   # no game image configured
            self.skipTest(f"map unavailable: {exc}")
        pak = read_pak(root)
        doors = 0
        for e in scn["machine palette"]:
            o = e["name"].tag.node
            if not (o["model"] and o["animation graph"]) or "\\doors\\" not in e["name"].tag.path:
                continue
            at, nodes = o["animation graph"].tag.index, o["model"].tag.node["nodes"]
            names, anims = al.load_antr(pak[at][1], model_nodes=nodes)
            self.assertEqual(len(names), len(nodes), e["name"].tag.path)
            self.assertTrue(anims and all(a.data is not None for a in anims), f"{e['name'].tag.path}: clip dropped")
            position, _ = al.device_animations(o["animation graph"].tag.node)
            self.assertEqual(position, 0)
            if "bashed" in e["name"].tag.path:   # d40's 120 frame scripted bash: frame 0 is its authored start pose, not "closed"
                continue
            self.assertTrue(all(row.get("frame0_identity") for row in ca.device_report(anims, ca.usable_index(anims))))
            doors += 1
        self.assertGreaterEqual(doors, 7)


if __name__ == "__main__":
    unittest.main()
