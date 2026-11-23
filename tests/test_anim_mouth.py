"""Cutscene speech mouth: the 'DCMA' bake (tools/assets/convert_anims.py).

OpenCE units.c:11471-11489 applies the stand seat's mouth-aperture overlay (units.h _unit_seat_animation_mouth_aperture, slot 10) with
overlay_animation_apply_scaled at frame 0, and that function applies the tag-flagged nodes only (models/model_animations.c:1197-1295).
`stand talk` has ONE frame, so bake_values' keep-a-node-only-if-it-changes-between-frames rule saw no animated node in it: the baked clip was
empty and no mouth ever moved.  The mouth clip now keeps the tag's flags (bake_values tag_flag_clips); other overlays keep the old rule."""
from pathlib import Path
import re
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

PAK = ROOT / "assets_build/a10/anims.pak"
REBUILD = "python tools/assets/build_map.py --map a10 --only anims,custom-models   (custom-models re-appends the imported actors' rig rows)"


def clip(name, rot, rot_flags, pos=None, pos_flags=None, type_=1):
    """a decoded antr clip as bake_values reads it: rot (frames, nodes, 4), pos (frames, nodes, 3), the tag's own animated-node flags"""
    a = al.Anim()
    a.name, a.type, a.frames, a.loop, a.next, a.data = name, type_, len(rot), 0, -1, True
    a.rot = np.asarray(rot, np.float32)
    a.pos = np.zeros(a.rot.shape[:2] + (3,), np.float32) if pos is None else np.asarray(pos, np.float32)
    a.scale = np.ones(a.rot.shape[:2], np.float32)
    a.rot_flags = rot_flags
    a.pos_flags = pos_flags if pos_flags is not None else [False] * len(rot_flags)
    return a


def one_frame(jaw):
    """root + jaw: the jaw's constant rotation, root identity"""
    return [[(0, 0, 0, 1), jaw]]


JAW = (0, 0, 0.057, 0.998)   # the retail Keyes graph's `stand talk` jawbone, ~6.5 degrees about z
NODES = [("root", -1), ("jaw", 0)]


def flags_and_frame(blob, index, nodes=2):
    """-> (the clip's node flag bytes, its first frame's data bytes) in a DCN2 blob"""
    table = 64 + ((nodes * 2 + 3) & ~3)
    offset = struct.unpack_from("<I", blob, table + 48 * index + 40)[0]
    flags = bytes(blob[offset:offset + nodes])
    stride = sum((8 if f & 1 else 0) + (12 if f & 2 else 0) for f in flags)
    frames = offset + ((nodes + 3) & ~3) + nodes * 20
    return list(flags), bytes(blob[frames:frames + stride])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MouthBakeTests(unittest.TestCase):
    def test_one_frame_overlay_is_empty_under_the_change_rule(self):
        """what the bake did to every stand talk clip"""
        blob, count, _ = ca.bake_values(NODES, [clip("stand talk", one_frame(JAW), [False, True])])
        self.assertEqual(count, 1)
        self.assertEqual(flags_and_frame(blob, 0)[0], [0, 0])

    def test_tag_flag_clip_keeps_the_flagged_nodes_and_their_frame_data(self):
        talk = clip("stand talk", one_frame(JAW), [False, True])
        blob, _, _ = ca.bake_values(NODES, [talk], tag_flag_clips={0})
        flags, frame = flags_and_frame(blob, 0)
        self.assertEqual(flags, [0, 1])
        self.assertEqual(frame, ca.q16(JAW).tobytes())

    def test_the_tag_flags_decide_not_the_values(self):
        """an unflagged node with a non-identity constant stays out (a30 torpedo_bridge: unused default data, OpenCE skips it); a flagged
        translation comes with it"""
        rot = [[(0, 0, 0.3, 0.95), JAW]]
        pos = [[(0, 0, 0), (-0.0002, -0.0004, 0)]]
        blob, _, _ = ca.bake_values(NODES, [clip("stand talk", rot, [False, True], pos, [False, True])], tag_flag_clips={0})
        flags, frame = flags_and_frame(blob, 0)
        self.assertEqual(flags, [0, 3])
        self.assertEqual(frame, ca.q16(JAW).tobytes() + np.asarray((-0.0002, -0.0004, 0), "<f4").tobytes())

    def test_only_the_named_clip_changes(self):
        """the other overlays (aim-still, look, ping, fire) keep the rule they were tuned and booted with; so does a base clip"""
        other = clip("stand look", one_frame(JAW), [False, True])
        base = clip("stand idle", one_frame(JAW), [False, True], type_=0)
        talk = clip("stand talk", one_frame(JAW), [False, True])
        blob, count, _ = ca.bake_values(NODES, [other, talk, base], tag_flag_clips={1, 2})
        self.assertEqual(count, 3)
        self.assertEqual(flags_and_frame(blob, 0)[0], [0, 0])    # not named
        self.assertEqual(flags_and_frame(blob, 1)[0], [0, 1])    # the mouth
        self.assertEqual(flags_and_frame(blob, 2)[0], [0, 0])    # named, but not an overlay

    def test_clip_named_by_antr_index_not_baked_index(self):
        """a clip without data is dropped and shifts the baked indices: tag_flag_clips holds antr indices, as mouth_source_clip gives them"""
        dropped = clip("stand broken", one_frame(JAW), [False, True])
        dropped.data = None
        talk = clip("stand talk", one_frame(JAW), [False, True])
        blob, count, _ = ca.bake_values(NODES, [dropped, talk], tag_flag_clips={1})
        self.assertEqual(count, 1)
        self.assertEqual(flags_and_frame(blob, 0)[0], [0, 1])

    def test_default_set_changes_nothing(self):
        talk = clip("stand talk", one_frame(JAW), [False, True])
        self.assertEqual(ca.bake_values(NODES, [talk]), ca.bake_values(NODES, [talk], tag_flag_clips=()))


def seat(label, slots):
    return {"label": label, "animations": [{"animation": a} for a in slots]}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MouthSlotTests(unittest.TestCase):
    def test_mouth_key_matches_the_c_header(self):
        header = (ROOT / "src/anim.h").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"#define ANIM_MOUTH_KEY (0x[0-9A-Fa-f]+)u", header).group(1), 16), ca.MOUTH_KEY)

    def test_stand_seat_slot_ten(self):
        slots = [None] * 12
        slots[10], slots[11] = 7, 9    # 10 mouth aperture, 11 emotions (units.h)
        self.assertEqual(ca.mouth_source_clip({"units": [seat("Stand", slots)]}), 7)
        self.assertEqual(ca.mouth_source_clip({"units": [seat("crouch", slots), seat("STAND", slots)]}), 7)

    def test_no_mouth_clip(self):
        slots = [3] * 12
        self.assertEqual(ca.mouth_source_clip({"units": []}), -1)
        self.assertEqual(ca.mouth_source_clip({"units": [seat("crouch", slots)]}), -1)
        self.assertEqual(ca.mouth_source_clip({"units": [seat("stand", [3] * 10)]}), -1)            # the seat stops before slot 10
        self.assertEqual(ca.mouth_source_clip({"units": [seat("stand", [3] * 10 + [None])]}), -1)    # slot unset
        self.assertEqual(ca.mouth_source_clip({"units": [seat("stand", [3] * 10 + [-1])]}), -1)

    def test_dcma_row_maps_the_antr_index_to_the_baked_one(self):
        slots = [None] * 11
        slots[10] = 7
        node = {"units": [seat("stand", slots)]}
        self.assertEqual(ca.bake_mouth(node, {7: 3}), b"DCMA" + struct.pack("<hH", 3, 0))
        self.assertEqual(ca.bake_mouth(node, {6: 3}), b"DCMA" + struct.pack("<hH", -1, 0))      # the clip had no data and was dropped
        self.assertEqual(ca.bake_mouth({"units": []}, {7: 3}), b"DCMA" + struct.pack("<hH", -1, 0))


def read_pak(path):
    d = Path(path).read_bytes()
    magic, count = struct.unpack_from("<4sI", d)
    assert magic == b"DCAP"
    rows = {}
    for i in range(count):
        key, offset, size = struct.unpack_from("<III", d, 8 + 12 * i)
        rows[key] = d[offset:offset + size]
    return rows


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealA10Tests(unittest.TestCase):
    """the built a10 anims.pak: every mouth clip moves a node.  This is the regression guard of the empty-clip bug."""

    @classmethod
    def setUpClass(cls):
        if not PAK.exists():
            raise unittest.SkipTest("converted owned a10 anims unavailable")
        cls.rows = read_pak(PAK)

    def mouth(self, antr):
        """-> (clip index, type, frames, flag bytes) of the graph's baked mouth clip, None when the graph has none"""
        row = self.rows.get(ca.MOUTH_KEY | antr)
        if row is None:
            return None
        self.assertEqual((row[:4], len(row)), (b"DCMA", 8))
        clip_index, = struct.unpack_from("<h", row, 4)
        if clip_index < 0:
            return None
        graph = self.rows[ca.GRAPH_KEY | antr]
        nodes, count = struct.unpack_from("<HH", graph, 4)
        self.assertLess(clip_index, count)
        table = 64 + ((nodes * 2 + 3) & ~3)
        frames, _, _, type_, offset = struct.unpack_from("<HHhHI", graph, table + 48 * clip_index + 32)
        return clip_index, type_, frames, list(graph[offset:offset + nodes])

    def test_every_baked_mouth_clip_is_an_overlay_that_moves_a_node(self):
        antrs = sorted(k & 0xFFFF for k in self.rows if k & 0xFFFF0000 == ca.MOUTH_KEY)
        found = 0
        for antr in antrs:
            mouth = self.mouth(antr)
            if mouth is None:
                continue
            found += 1
            _, type_, frames, flags = mouth
            self.assertEqual((type_, frames), (1, 1), f"antr {antr}: stand talk is a one frame overlay")
            self.assertTrue(any(f & 3 for f in flags),
                            f"antr {antr}: the baked mouth clip has no animated node (stale anims.pak?)  rebuild: {REBUILD}")
        self.assertGreaterEqual(found, 4)

    def test_the_cutscene_speakers(self):
        """a10 x10/x20/x30 speakers (models of cinematics.bin SOUND cues with a source object): Keyes 402, the Captain-graph actor 390, the
        marines 420 / 208, Cortana's 1913.  The Chief (1386, empty cinematic graph) has no mouth."""
        for model, antr in {402: 413, 390: 399, 420: 239, 208: 239, 1913: 1919}.items():
            dcar = self.rows[model]
            self.assertEqual(struct.unpack_from("<I", dcar, 4)[0], antr, f"model {model}")
            mouth = self.mouth(antr)
            self.assertIsNotNone(mouth, f"model {model} / antr {antr} lost its mouth clip")
            self.assertTrue(any(f & 3 for f in mouth[3]), f"model {model}: empty mouth clip, rebuild: {REBUILD}")
        self.assertIsNone(self.mouth(struct.unpack_from("<I", self.rows[1386], 4)[0]))


if __name__ == "__main__":
    unittest.main()
