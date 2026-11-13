"""#319 view cost: tools/mapeditor/viewstats.py counts triangles, vertices, chunks and models of a view from the data the editor holds (an ESTIMATE of the game's `Tris N`, see the module
docstring for what it cannot mirror). Synthetic scene with hand-computed answers, the overlay text, the per-keyframe table on the real d20 data where it is built, and the renderer /
overlay / dock wiring pins."""
import math
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tools.mapeditor import catalog as K  # noqa: E402
from tools.mapeditor import viewstats as VS  # noqa: E402
from tools.mapeditor.camera import EditorCamera  # noqa: E402


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def box(x0, x1):
    return [x0, -5.0, -5.0], [x1, 5.0, 5.0]


def bsp(chunks):
    """chunks: [(x0, x1, triangles, material kind)] along +X, each 10 wu wide at y, z +-5."""
    lo, hi = zip(*[box(x0, x1) for x0, x1, _t, _k in chunks])
    kinds = sorted({k for *_x, k in chunks})
    return SimpleNamespace(chunk_count=len(chunks), chunk_min=np.array(lo, np.float32), chunk_max=np.array(hi, np.float32),
                           chunk_index_count=np.array([t * 3 for _a, _b, t, _k in chunks], np.int64),
                           chunk_material=np.array([kinds.index(k) for *_x, k in chunks], np.uint16),
                           materials=[SimpleNamespace(kind=k) for k in kinds])


def camera(x=0.0, yaw=0.0):
    cam = EditorCamera(position=(x, 0.0, 0.0), yaw=yaw, pitch=0.0, aspect=4.0 / 3.0)
    cam.fov = math.radians(60.0)
    return cam


class World(unittest.TestCase):
    def test_visible_chunks_triangles_translucent_and_far(self):
        # looking along +X from the origin: chunks at 10..20 and 30..40 are in front, 100..110 is in front but far, the one behind (-30..-20) is not
        scene = bsp([(10, 20, 100, 0), (30, 40, 50, 0), (100, 110, 7, 4), (-30, -20, 999, 0)])
        s = VS.view_stats(camera(), scene, [], lambda e, lod: None)
        self.assertEqual((s.chunks, s.chunks_total), (3, 4))
        self.assertEqual(s.world_tris, 100 + 50 + 7)
        self.assertEqual(s.translucent_tris, 7)                     # the glass chunk (kind 4) is the second pass
        self.assertEqual(s.world_verts, 157 + 2 * 3)                # strip estimate: tris + 2 per chunk
        self.assertAlmostEqual(s.far, math.dist((110, 5, 5), (0, 0, 0)), delta=15.0)   # the farthest visible chunk's far corner
        self.assertEqual(s.tris, 157)

    def test_turning_round_sees_the_other_chunk(self):
        scene = bsp([(10, 20, 100, 0), (-30, -20, 999, 0)])
        s = VS.view_stats(camera(yaw=math.pi), scene, [], lambda e, lod: None)
        self.assertEqual((s.chunks, s.world_tris), (1, 999))

    def test_no_bsp_or_hidden_bsp_has_no_world_numbers(self):
        self.assertEqual(VS.view_stats(camera(), None, [], lambda e, lod: None).world_tris, 0)
        self.assertEqual(VS.view_stats(camera(), bsp([(10, 20, 100, 0)]), [], lambda e, lod: None, show_bsp=False).world_tris, 0)
        empty = SimpleNamespace(chunk_count=0)
        self.assertEqual(VS.view_stats(camera(), empty, [], lambda e, lod: None).chunks_total, 0)

    def test_the_translucent_kinds_are_the_renderers(self):
        try:
            from tools.mapeditor.render import gpu
        except Exception:   # no GL package here
            self.skipTest("render.gpu needs PyOpenGL")
        self.assertEqual(tuple(VS.TRANSLUCENT_KINDS), tuple(gpu.TRANSLUCENT_KINDS))

    def test_the_planes_are_the_renderers(self):
        from tools.mapeditor.render.geometry import frustum_planes
        cam = camera()
        vp = cam.projection_matrix(cam.aspect, False).astype(np.float64) @ cam.view_matrix().astype(np.float64)   # the renderer's _matrices(): the standard projection * view
        np.testing.assert_allclose(VS.view_planes(cam), frustum_planes(vp), atol=1e-9)


def entity(**kw):
    base = dict(key="cs:x10:1", source="cutscene", label="grunt", kind="biped", model_tag=5, model_name="grunt", position=(20.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0))
    base.update(kw)
    return K.Entity(**base)


def model(tris=300, verts=180, half=1.0):
    return SimpleNamespace(bounds_min=np.array([-half, -half, -half]), bounds_max=np.array([half, half, half]), triangle_count=tris, positions=np.zeros((verts, 3)))


class Models(unittest.TestCase):
    def test_meshes_cards_and_what_is_not_counted(self):
        ents = [entity(key="a", position=(20, 0, 0)),                                 # in front: a mesh
                entity(key="b", position=(25, 2, 0), override="card"),                # in front: a card (one quad)
                entity(key="c", position=(-20, 0, 0)),                                # behind the camera
                entity(key="d", position=(22, 0, 0), source="gameplay"),             # a marker / volume: the game does not draw it
                entity(key="e", position=(24, 0, 0), model_tag=None)]                 # no model
        s = VS.view_stats(camera(), None, ents, lambda e, lod: model())
        self.assertEqual((s.models, s.cards), (1, 1))
        self.assertEqual((s.model_tris, s.model_verts), (300, 180))
        self.assertEqual(s.tris, 300 + VS.CARD_TRIS)
        self.assertEqual(s.verts, 180 + VS.CARD_VERTS)

    def test_the_detail_choice_reaches_the_model_lookup(self):
        seen = []
        VS.view_stats(camera(), None, [entity()], lambda e, lod: seen.append(lod) or model(), draw_lod=lambda e: 1)
        self.assertEqual(seen, [1])
        seen.clear()
        VS.view_stats(camera(), None, [entity(override="card")], lambda e, lod: seen.append(lod) or model(), draw_lod=lambda e: 1)
        self.assertEqual(seen, [0])                                                   # a card is looked up at full detail (its size)

    def test_a_missing_model_is_skipped(self):
        s = VS.view_stats(camera(), None, [entity()], lambda e, lod: None)
        self.assertEqual((s.models, s.tris), (0, 0))

    def test_a_world_relative_actor_is_seen_where_its_mesh_is(self):
        saved = K._WORLD_RELATIVE[0]
        K._WORLD_RELATIVE[0] = lambda tag: True
        try:
            # its mesh lives in world space around (20, 0, 0); the placement is far behind the camera and must not hide it
            data = SimpleNamespace(bounds_min=np.array([19.0, -1.0, -1.0]), bounds_max=np.array([21.0, 1.0, 1.0]), triangle_count=300, positions=np.zeros((180, 3)))
            s = VS.view_stats(camera(), None, [entity(position=(-500.0, 0.0, 0.0))], lambda e, lod: data)
        finally:
            K._WORLD_RELATIVE[0] = saved
        self.assertEqual(s.models, 1)


class Numbers(unittest.TestCase):
    def test_the_estimate_is_vertices_times_the_perf_notes_costs(self):   # BSP 0.86 - 1.5 us (Boot B), models 2.0 - 3.2 us; the mids are midpoints
        s = VS.ViewStats(world_verts=1000, model_verts=500)
        low, mid, high = s.ms
        self.assertAlmostEqual(low, (1000 * 0.86 + 500 * 2.0) / 1000.0)
        self.assertAlmostEqual(mid, (1000 * 1.18 + 500 * 2.6) / 1000.0)
        self.assertAlmostEqual(high, (1000 * 1.5 + 500 * 3.2) / 1000.0)

    def test_heavy_is_over_the_six_thousand_polygon_budget(self):
        self.assertFalse(VS.ViewStats(world_tris=6000).heavy)
        self.assertTrue(VS.ViewStats(world_tris=6000, cards=1).heavy)

    def test_the_overlay_text_says_estimate_and_flags_heavy(self):
        text = VS.ViewStats(chunks=542, chunks_total=775, world_tris=20605, models=3, model_tris=2463, world_verts=21700, model_verts=1500, far=39.0).lines()
        self.assertIn("estimate", text[0])
        self.assertIn("Tris 23,068", text[1])
        self.assertIn("world 20,605", text[1])
        self.assertIn("Chunks 542/775", text[2])
        self.assertIn("Lights -", text[3])                    # no light data yet
        self.assertTrue(text[5].endswith("HEAVY"))
        self.assertFalse(VS.ViewStats(world_tris=100).lines()[5].endswith("HEAVY"))


ASSETS = ROOT / "assets_build" / "d20"
HAVE_D20 = (ASSETS / "anims.pak").is_file() and (ASSETS / "campaign" / "cinematics.bin").is_file() and (ASSETS / "models.pak").is_file()


@unittest.skipUnless(HAVE_D20, "assets_build/d20 not built here")
class D20Table(unittest.TestCase):
    """The per-keyframe table on the real d20 cutscenes: the sweeps are the dear shots (2026-11-12 measurement, frustum only)."""

    @classmethod
    def setUpClass(cls):
        cls.cat = K.Catalog.open(ROOT, "d20")

    def rows(self, scene):
        def make(cam):
            c = EditorCamera(aspect=4.0 / 3.0)
            c.apply_camera_state(cam, "port")
            return c

        def model_of(e, lod):
            try:
                return self.cat.model(int(e.model_tag), int(e.variant or 0), lod, e.source == "cutscene")
            except (KeyError, ValueError):
                return None
        listed = VS.key_rows(self.cat.timeline(scene), self.cat, make, model_of, lambda e: int(getattr(e, "draw_lod", 0) or 0))
        by_key = {(r["tick"], int(r["duration"])): r["stats"] for r in listed}   # two keys of one tick and length (a repeated cut) share an entry: the count is of the list
        by_key["count"] = len(listed)
        return by_key

    def test_x20_the_two_sweeps_are_the_dear_keyframes(self):
        rows = self.rows("x20")
        self.assertEqual(rows["count"], 13)
        sweep_a, sweep_b, still = rows[(45, 300)], rows[(195, 180)], rows[(475, 180)]
        self.assertEqual((sweep_a.world_tris, sweep_a.chunks), (18930, 497))
        self.assertEqual((sweep_b.world_tris, sweep_b.chunks), (20605, 542))
        self.assertEqual((still.world_tris, still.chunks), (1521, 37))
        self.assertTrue(sweep_a.heavy and sweep_b.heavy and not still.heavy)
        self.assertGreater(sweep_b.tris, 4 * still.tris)

    def test_x10_the_sweeps_and_a_sky_shot(self):
        rows = self.rows("x10")
        self.assertEqual(rows["count"], 18)
        self.assertEqual((rows[(530, 240)].world_tris, rows[(530, 240)].chunks), (18219, 440))
        self.assertEqual((rows[(655, 240)].world_tris, rows[(655, 240)].chunks), (17100, 430))
        self.assertEqual(rows[(1005, 180)].chunks, 0)       # looking at the sky: no world at all


class Wiring(unittest.TestCase):
    def test_the_renderer_overlay_and_dock_use_it(self):
        renderer, overlay, app = read("tools/mapeditor/render/renderer.py"), read("tools/mapeditor/render/overlay.py"), read("tools/mapeditor/app.py")
        self.assertIn('"detail": "auto", "cost": True, "char_lod": 12.0}', renderer)
        self.assertIn("def view_cost(self, camera):", renderer)
        self.assertIn("viewstats.view_stats(camera, self.bsp, self._drawn_entities(), self._cost_model_of, self.draw_lod", renderer)
        self.assertIn('renderer.show.get("cost")', overlay)
        self.assertIn("stats = renderer.view_cost(camera)", overlay)
        self.assertIn('self.addTab(cpage, "Cameras")', app)
        self.assertIn("VS.stats_at(", app)
        self.assertIn("self.a_view_cost", app)
        self.assertIn('self._vp("set_show_options", cost=bool(on))', app)
        self.assertIn("cameraKeyActivated", app)

    def test_no_qt_or_gl_in_the_counting_module(self):
        text = read("tools/mapeditor/viewstats.py")
        self.assertNotIn("PySide6", text)
        self.assertNotIn("OpenGL", text)
        self.assertNotIn("from .render.gpu", text)


if __name__ == "__main__":
    unittest.main()
