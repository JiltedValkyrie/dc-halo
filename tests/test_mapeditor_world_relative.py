"""#288 (editor half): a cutscene actor whose idle clip is WORLD RELATIVE (src/anim.c anim_world_relative, DCN2 spare word 0x4000) has its node 0 in world space, so the editor must not
apply the placement's position and facing on top (it did: d20 x20's captain, flood_captain, was drawn at placement + node 0, 22 wu away). Synthetic graph + entity tests, and the real d20
x20 keyes_flood captain where the baked assets exist."""
import math
import struct
from dataclasses import replace
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tools.mapeditor import catalog as K  # noqa: E402
from tools.mapeditor import formats as F  # noqa: E402


def graph(spare, name="stand unarmed idle", nodes=2, frames=4):
    """A minimal DCN2 graph: `nodes` nodes in a chain, one clip `name` with the given spare word."""
    blob = bytearray(64)
    blob[0:4] = b"DCN2"
    struct.pack_into("<HH", blob, 4, nodes, 1)
    parents = list(range(-1, nodes - 1))
    blob += struct.pack("<%dh" % nodes, *parents)
    while len(blob) % 4:
        blob += b"\0"
    entry_at = len(blob)
    blob += b"\0" * 48
    data_at = len(blob)
    struct.pack_into("<32sHHhHIBBH", blob, entry_at, name.encode(), frames, 0, -1, 0, data_at, 0, 0, spare)
    return bytes(blob)


class Flag(unittest.TestCase):
    def test_the_idle_clips_spare_bit_14_alone_is_world_relative(self):
        self.assertTrue(F.graph_idle_world_relative(graph(0x4000)))
        self.assertFalse(F.graph_idle_world_relative(graph(0)))
        self.assertFalse(F.graph_idle_world_relative(graph(0x8000)))     # a class idle marker, not world relative
        self.assertFalse(F.graph_idle_world_relative(graph(0xC000)))     # both high bits: src/anim.c reads that as not world relative
        self.assertFalse(F.graph_idle_world_relative(graph(0x4000, name="walk forward")))   # no idle clip: nothing to say

    def test_a_rigless_tag_is_not_world_relative(self):
        self.assertFalse(F.idle_world_relative(7, {}))
        self.assertFalse(F.idle_world_relative(7, None))


class Matrix(unittest.TestCase):
    def entity(self, **kw):
        base = dict(key="cs:x20:99", source="cutscene", label="keyes_flood", kind="biped", model_tag=62, model_name="flood_captain",
                    position=(22.9, -107.2, -72.4), rotation=(1.0, 0.0, 0.0))
        base.update(kw)
        return K.Entity(**base)

    def setUp(self):
        self.saved = K._WORLD_RELATIVE[0]
        self.addCleanup(lambda: K._WORLD_RELATIVE.__setitem__(0, self.saved))

    def test_a_world_relative_idle_is_drawn_without_the_placement(self):
        K._WORLD_RELATIVE[0] = lambda tag: tag == 62
        m = self.entity().matrix()
        np.testing.assert_allclose(m[:3, :3], np.eye(3), atol=1e-9)       # no facing
        np.testing.assert_allclose(m[:3, 3], [0, 0, 0], atol=1e-9)        # no position: node 0 already carries it
        # `position` is the scenario placement + the offset (State.resolve), so the base is position - offset
        moved = self.entity(position=(22.9 + 3.0, -107.2 - 2.0, -72.4 + 1.0), offset=(3.0, -2.0, 1.0)).matrix()   # the Offset still moves it
        np.testing.assert_allclose(moved[:3, 3], [3.0, -2.0, 1.0], atol=1e-9)
        base = np.array([22.9, -107.2, -72.4])
        for yaw in (90, 180, -45):                                          # the yaw turns it about the actor's BASE (Senior's game rule), not the world origin
            turned = self.entity(yaw_offset=yaw, position=tuple(base)).matrix()
            rot = F.opence_rotation(math.radians(yaw), 0.0, 0.0)
            np.testing.assert_allclose(turned[:3, :3], rot, atol=1e-9)
            np.testing.assert_allclose(turned[:3, :3] @ base + turned[:3, 3], base, atol=1e-9)   # the base point stays where it is
            probe = base + np.array([1.0, 0.5, 0.2])
            np.testing.assert_allclose(turned[:3, :3] @ probe + turned[:3, 3], base + rot @ (probe - base), atol=1e-9)   # R (x - base) + base

    def test_everything_else_keeps_the_placement(self):
        K._WORLD_RELATIVE[0] = lambda tag: tag == 62
        placed = self.entity(model_tag=63).matrix()                       # another model
        np.testing.assert_allclose(placed[:3, 3], [22.9, -107.2, -72.4])
        np.testing.assert_allclose(placed[:3, :3], F.opence_rotation(1.0, 0.0, 0.0))
        self.assertFalse(self.entity(clip_index=3).world_relative_pose())  # an ANIMATION clip was chosen: the idle rule does not apply
        self.assertFalse(self.entity(source="placement").world_relative_pose())   # gameplay placements are drawn as before
        np.testing.assert_allclose(self.entity(source="placement").matrix()[:3, 3], [22.9, -107.2, -72.4])
        K._WORLD_RELATIVE[0] = lambda tag: False
        np.testing.assert_allclose(self.entity().matrix()[:3, 3], [22.9, -107.2, -72.4])


ASSETS = ROOT / "assets_build" / "d20"
HAVE_D20 = (ASSETS / "anims.pak").is_file() and (ASSETS / "campaign" / "cinematics.bin").is_file() and (ASSETS / "models.pak").is_file()


@unittest.skipUnless(HAVE_D20, "assets_build/d20 not built here")
class D20Captain(unittest.TestCase):
    """d20 x20 keyes_flood (cs:x20:99, flood_captain): node 0 of his idle clip is (22.54, -106.92, -71.34), the placement (22.94, -107.18, -72.40)."""

    @classmethod
    def setUpClass(cls):
        cls.cat = K.Catalog.open(ROOT, "d20")

    def drawn(self, scene, yaw=0):
        timeline = self.cat.timeline(scene)
        tick = timeline.alive_range(99)[0] + 1                       # a tick he is alive at
        entity = next(e for e in timeline.entities_at(tick) if e.key == "cs:%s:99" % scene)
        self.assertTrue(entity.world_relative_pose())
        entity = replace(entity, yaw_offset=yaw)
        mesh = self.cat.model(entity.model_tag, cinematic=True).positions.astype(np.float64)
        m = entity.matrix()
        return entity, (m[:3, :3] @ mesh.T).T + m[:3, 3]

    def test_x20_the_captain_stands_on_his_placement(self):
        for scene in ("x20", "x10"):
            for yaw in (0, 90, 180):   # the Offset's yaw turns him about his base (Parity 2026-11-12): he stays on his placement at every yaw
                entity, world = self.drawn(scene, yaw)
                centre = (world.min(0) + world.max(0)) / 2
                self.assertLess(math.hypot(*(centre[:2] - np.array(entity.position[:2]))), 2.0, (scene, yaw))   # within 2 wu of the placement across the floor
                self.assertLess(abs(world[:, 2].min() - entity.position[2]), 1.0, (scene, yaw))                # his feet at the placement's height (it was 22 wu out)
                self.assertLess(world[:, 2].max() - world[:, 2].min(), 6.0)                                      # one person, not stretched

    def test_the_only_world_relative_idle_actors(self):
        # the scan of every built map (2026-11-12): d20's flood_captain in x10 and x20 is the one cutscene actor with a world relative idle; c20's 'index platform' has one
        # too but no cutscene actor
        tags = [t for t in self.cat.models if F.idle_world_relative(t, self.cat.anims)]
        self.assertEqual({self.cat.models[t].name.split("\\")[-1] for t in tags}, {"flood_captain"})


if __name__ == "__main__":
    unittest.main()
