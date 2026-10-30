"""Map editor viewport: pure geometry/card maths (no GL), and GL tests (offscreen context, skipped without OpenGL 3.3):
snapshot renders, exact id picking through occlusion, marquee, cards vs models, and the UE5 navigation event sequences."""
import math
import os
import sys
import time
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tools.mapeditor.render import cards as RC  # noqa: E402
from tools.mapeditor.render import geometry as G  # noqa: E402
from tools.mapeditor.camera import EditorCamera  # noqa: E402

try:
    from tools.mapeditor.paths import AssetsMissing
    from tools.mapeditor.catalog import Catalog, Entity
    CATALOG = Catalog.open()
except Exception as exc:  # noqa: BLE001  (assets_build/a10 not built: the data tests skip)
    CATALOG, Entity, AssetsMissing = None, None, Exception
    CATALOG_ERROR = str(exc)

OUT = os.environ.get("MAPEDITOR_TEST_OUT")
MARINE = 420


def need_catalog(test):
    return unittest.skipIf(CATALOG is None, "assets_build/a10 not built")(test)


def placed(key, tag, pos, rot=(0.0, 0.0, 0.0), override=None, scale=1.0, source="placement"):
    name = CATALOG.model_name(tag) if CATALOG else ""
    return Entity(key, source, name.split("\\")[-1] or key, "scenery", tag, name, tuple(pos), tuple(rot), scale=scale,
                  override=override)


# ------------------------------------------------------------------------------------------------------ pure maths
class Geometry(unittest.TestCase):
    def test_frustum_planes_cull_spheres(self):
        cam = EditorCamera(position=(0, 0, 0), yaw=0.0, pitch=0.0, fov=math.pi / 2, aspect=1.0)
        planes = G.frustum_planes(cam.view_projection(1.0))
        centres = np.array([[10, 0, 0], [10, 30, 0], [-10, 0, 0], [10, 0, 30], [30000, 0, 0], [5, 4.9, 0]], float)
        vis = G.spheres_visible(planes, centres, np.full(6, 0.5))
        self.assertEqual(list(vis), [True, False, False, False, False, True])
        # a big sphere centred outside still reaches in
        self.assertTrue(G.spheres_visible(planes, [[10, 12, 0]], [4.0])[0])

    def test_aabb_visible(self):
        cam = EditorCamera(position=(0, 0, 0), yaw=0.0, pitch=0.0, fov=math.pi / 2, aspect=1.0)
        planes = G.frustum_planes(cam.view_projection(1.0))
        lo = np.array([[5, -1, -1], [5, 40, -1], [-9, -1, -1]], float)
        hi = lo + 2.0
        self.assertEqual(list(G.aabbs_visible(planes, lo, hi)), [True, False, False])

    def test_project_points_matches_camera_ray(self):
        cam = EditorCamera(position=(1, 2, 3), yaw=0.4, pitch=-0.2, aspect=16 / 9)
        w, h = 1600, 900
        vp = cam.view_projection(w / h).astype(np.float64)
        for sx, sy in ((100, 200), (800, 450), (1500, 850)):
            origin, d = cam.screen_ray(sx, sy, w, h)
            p = G.project_points(vp, origin + d * 17.0, w, h)[0]
            self.assertAlmostEqual(p[0], sx, places=2)
            self.assertAlmostEqual(p[1], sy, places=2)
        behind = G.project_points(vp, cam.position - cam.forward() * 5, w, h)[0]
        self.assertLess(behind[2], 0.0)

    def test_letterbox_is_four_by_three_and_centred(self):
        self.assertEqual(G.letterbox_rect(1280, 720), (160, 0, 960, 720))
        self.assertEqual(G.letterbox_rect(800, 800), (0, 100, 800, 600))
        x, y, w, h = G.letterbox_rect(1001, 333)
        self.assertAlmostEqual(w / h, 4 / 3, delta=0.02)


class FakeCard:
    """A card with the layout of impostor.h: 3 cels around the model, enough for the maths."""
    half = 0.7
    grid = 2

    def __init__(self):
        d = np.array([[1, 0, 0], [0, 1, 0], [0.6, 0.0, 0.8], [0, 0, 1.0]], float)
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        up = np.array([[0, 0, 1], [0, 0, 1], [-0.8, 0, 0.6], [1.0, 0, 0]], float)
        self.directions = d
        self.up = up
        self.right = np.cross(up, d)       # whatever is consistent: the maths only needs unit vectors
        self.centre = np.array([0.05, -0.02, 0.4])


def c_impostor_card(c, up, right, half, bias, near_z):
    """Scalar transcription of src/impostor.c impostor_card (the reference the vectorised maths must equal)."""
    su = np.array([up[0], up[1]])
    len2 = su @ su
    if len2 < 0.09:
        right2 = right[0] ** 2 + right[1] ** 2
        if right2 < 1e-8:
            su = np.array([0.0, 1.0])
        else:
            su = np.array([-right[1], right[0]]) / math.sqrt(right2)
    else:
        su = su / math.sqrt(len2)
    sr = np.array([su[1], -su[0]])
    dist2 = float(np.dot(c, c))
    dist = math.sqrt(dist2) if dist2 > 1e-12 else 0.0
    k = 1.0
    if bias > 0.0 and dist > 1e-6:
        k = (dist - (bias if bias < dist * 0.5 else dist * 0.5)) / dist
    centre = np.array(c) * k
    h = half * k
    if centre[2] <= near_z:
        return None
    out = []
    for i in range(4):
        sx = 1.0 if i & 1 else -1.0
        sy = -1.0 if i & 2 else 1.0
        o = (sr * sx + su * sy) * h
        out.append((centre[0] + o[0], centre[1] + o[1], centre[2]))
    return np.array(out)


class CardMaths(unittest.TestCase):
    def test_card_quads_equal_the_c_maths(self):
        rng = np.random.default_rng(7)
        card = FakeCard()
        cam = EditorCamera(position=(2.0, -3.0, 1.5), yaw=0.8, pitch=-0.1)
        f, r, u = cam.forward(), cam.right(), cam.up()
        n = 200
        pos = rng.uniform(-6, 6, (n, 3)) + np.array([2.0, -3.0, 1.5]) + f * 4.0
        rot = np.array([self._rotation(*rng.uniform(-3, 3, 3)) for _ in range(n)])
        scl = rng.uniform(0.7, 1.6, n)
        corners, cel, rects, valid = RC.card_quads(cam.position, (r, u, f), card, pos, rot, scl, near=cam.near)
        basis = np.stack([r, u, f])
        checked = 0
        for i in range(n):
            centre = pos[i] + rot[i] @ card.centre * scl[i]
            offset = cam.position - centre
            local = rot[i].T @ offset
            c = int(np.argmax(card.directions @ local))
            self.assertEqual(c, cel[i])
            vr = basis @ (rot[i] @ card.right[c])
            vu = basis @ (rot[i] @ card.up[c])
            view = basis @ (centre - cam.position)
            ref = c_impostor_card(view, vu, vr, card.half * scl[i], card.half * scl[i] * RC.CARD_BIAS, cam.near)
            self.assertEqual(ref is not None, bool(valid[i]))
            if ref is None:
                continue
            got = (corners[i] - cam.position) @ basis.T
            np.testing.assert_allclose(got, ref, atol=1e-9)
            checked += 1
        self.assertGreater(checked, 100)

    @staticmethod
    def _rotation(a, b, c):
        ca, sa, cb, sb, cc, sc = math.cos(a), math.sin(a), math.cos(b), math.sin(b), math.cos(c), math.sin(c)
        rz = np.array([[ca, -sa, 0], [sa, ca, 0], [0, 0, 1]])
        ry = np.array([[cb, 0, sb], [0, 1, 0], [-sb, 0, cb]])
        rx = np.array([[1, 0, 0], [0, cc, -sc], [0, sc, cc]])
        return rz @ ry @ rx

    def test_card_is_pulled_toward_the_eye_and_faces_the_camera(self):
        card = FakeCard()
        cam = EditorCamera(position=(0, 0, 0), yaw=0.0, pitch=0.0)
        f, r, u = cam.forward(), cam.right(), cam.up()
        corners, cel, rects, valid = RC.card_quads(cam.position, (r, u, f), card, [[10.0, 0, 0]], np.eye(3)[None], [1.0])
        self.assertTrue(valid[0])
        depth = (corners[0] - cam.position) @ f
        centre_depth = 10.0 + 0.05
        pulled = centre_depth - card.half * RC.CARD_BIAS            # dist - bias (bias < dist / 2)
        np.testing.assert_allclose(depth, pulled * (1 + 0.0), rtol=0.01)
        self.assertTrue(np.allclose(depth, depth[0]))               # one depth: a camera-facing quad
        # a card behind the near plane is dropped
        _, _, _, valid = RC.card_quads(cam.position, (r, u, f), card, [[-5.0, 0, 0]], np.eye(3)[None], [1.0])
        self.assertFalse(valid[0])

    def test_uv_rect_matches_impostor_uv(self):
        card = FakeCard()
        cam = EditorCamera(position=(0, 0, 0))
        corners, cel, rects, valid = RC.card_quads(cam.position, (cam.right(), cam.up(), cam.forward()), card,
                                                   [[10.0, 0, 0], [0, 10.0, 0]], np.stack([np.eye(3)] * 2), [1.0, 1.0])
        for c, rect in zip(cel, rects):
            u0, v0 = (c % 2) * 0.5, (c // 2) * 0.5
            np.testing.assert_allclose(rect, (u0, v0, u0 + 0.5, v0 + 0.5))


class RenderRules(unittest.TestCase):
    """CPU-side rules of the renderer and overlay (no GL): the detail level drawn and the removed label."""

    def entity(self, **kw):
        from tools.mapeditor.catalog import Entity as E
        e = E("pl:scenery:0", "placement", "crate #0", "scenery", 1, "scenery\\crate\\crate", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))
        for k, v in kw.items():
            setattr(e, k, v)
        return e

    def test_hidden_in_cutscene_is_a_ghost_there_and_gone_in_game_view(self):
        from tools.mapeditor.render.renderer import Renderer, cutscene_hidden, ghosted
        level = self.entity(cutscene_hidden=True)                     # a level placement: gameplay still draws it
        prop = self.entity(cutscene_hidden=True, context=True)        # the same row as cutscene dressing
        actor = self.entity(cutscene_hidden=True, source="cutscene")
        self.assertEqual([cutscene_hidden(e) for e in (level, prop, actor)], [False, True, True])
        self.assertEqual([ghosted(e) for e in (level, prop, actor)], [False, True, True])
        self.assertTrue(ghosted(self.entity(disabled=True)) and not ghosted(self.entity(disabled=True, context=True)))
        r = Renderer()
        r.entities = [level, prop, actor]
        self.assertEqual(len(r._drawn_entities()), 3)
        r.set_show(game_view=True)
        self.assertEqual(r._drawn_entities(), [level])

    def test_draw_lod_follows_the_choice_and_the_preview(self):
        from tools.mapeditor.render.renderer import Renderer
        r = Renderer()
        self.assertEqual(r.draw_lod(self.entity()), 0)
        self.assertEqual(r.draw_lod(self.entity(lod="low")), 1)
        self.assertEqual(r.draw_lod(self.entity(lod="high")), 0)
        self.assertEqual(r.draw_lod(self.entity(lod="low", full_detail=True)), 0)     # heroes / movie stars: always high
        r.set_show(detail="low")
        self.assertEqual(r.draw_lod(self.entity()), 1)
        self.assertEqual(r.draw_lod(self.entity(full_detail=True)), 0)
        r.set_show(detail="high")
        self.assertEqual(r.draw_lod(self.entity(lod="low")), 0)
        with self.assertRaises(ValueError):
            r.set_show(detail="medium")

    def test_removed_label(self):
        from tools.mapeditor.render.overlay import _label_text
        from tools.mapeditor.render.renderer import EntRec
        e = self.entity(disabled=True)
        rec = EntRec(0, e, "model", (1, 0, False, 0), np.eye(4), np.zeros(3), 1.0, np.zeros(3), np.ones(3), ghost=True)
        self.assertEqual(_label_text(rec), "crate #0  [REMOVED]")
        low = EntRec(0, self.entity(lod="low"), "model", (1, 0, False, 1), np.eye(4), np.zeros(3), 1.0, np.zeros(3), np.ones(3))
        self.assertEqual(_label_text(low), "crate #0  [MODEL, LOW DETAIL]")


# ------------------------------------------------------------------------------------------------------ GL
_GL = {}


def gl_context():
    """One offscreen OpenGL 3.3 context for the whole module (None when there is no driver)."""
    if "ctx" not in _GL:
        try:
            from tools.mapeditor.snapshot import OffscreenGL
            _GL["ctx"] = OffscreenGL()
        except Exception as exc:  # noqa: BLE001
            _GL["ctx"] = None
            _GL["error"] = str(exc)
    return _GL["ctx"]


def make_renderer(entities, bsp=None, **show):
    from tools.mapeditor.render.renderer import Renderer
    r = Renderer()
    r.initialize()
    r.set_catalog(CATALOG)
    r.set_environment(bsp)
    r.set_entities(entities)
    if show:
        r.set_show(**show)
    return r


class GLBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if CATALOG is None:
            raise unittest.SkipTest("assets_build/a10 not built")
        if gl_context() is None:
            raise unittest.SkipTest("no OpenGL 3.3 context: " + _GL.get("error", ""))

    def setUp(self):
        gl_context().context.makeCurrent(gl_context().surface)


class Snapshots(GLBase):
    def render(self, r, cam, size=(480, 360)):
        from tools.mapeditor.snapshot import render_image
        img = render_image(r, cam, size, overlay=False)
        w, h = size
        ptr = img.constBits()
        return np.frombuffer(ptr, np.uint8).reshape(h, img.bytesPerLine() // 4, 4)[:, :w].copy()

    def front_camera(self, size=(480, 360), dist=2.6, height=0.55):
        cam = EditorCamera(position=(dist, 0.0, height), yaw=math.pi, pitch=0.0, fov=math.radians(60), aspect=size[0] / size[1])
        return cam

    def test_snapshot_is_not_blank_and_shows_the_model(self):
        r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0))])
        img = self.render(r, self.front_camera())
        self.assertGreater(len(np.unique(img.reshape(-1, 4), axis=0)), 500)
        # the marine stands in the middle: the centre column differs from the sky/ground colour at the image corners
        centre = img[150:250, 220:260, :3].astype(int)
        corner = img[10:40, 10:40, :3].astype(int)
        self.assertGreater(np.abs(centre.mean((0, 1)) - corner.mean((0, 1))).max(), 8)
        if OUT:
            from tools.mapeditor.snapshot import array_to_qimage
            array_to_qimage(img).save(str(Path(OUT) / "render_marine.png"))
        r.dispose()

    def test_cards_differ_from_models_and_a_missing_card_is_red(self):
        cam = self.front_camera()
        shots = {}
        for name, override in (("model", "mesh"), ("card", "card")):
            r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0), override=override)])
            shots[name] = self.render(r, cam)
            r.dispose()
        crop = (slice(100, 300), slice(190, 290))
        diff = np.abs(shots["model"].astype(int) - shots["card"].astype(int))[crop][:, :, :3].max(axis=2)
        self.assertGreater((diff > 30).mean(), 0.02)
        # both put pixels where the marine is, and nothing at a far corner
        for img in shots.values():
            self.assertGreater(np.abs(img[150:250, 220:260, :3].astype(int) - img[10:40, 10:40, :3].astype(int).mean((0, 1))).max(), 8)

    # -- what the Dreamcast does with a Card request it cannot meet (src/impostor.c impostor_card_verdict, level.c:2457-2484)
    CASKET = 133    # EXCLUDED from baking: never a card

    def red_pixels(self, r, cam):
        img = self.render(r, cam)[:, :, :3].astype(int)
        return int(((img[:, :, 0] > 150) & (img[:, :, 1] < 90) & (img[:, :, 2] < 90)).sum())

    def test_unsatisfiable_card_request_falls_back_to_the_model_like_the_game(self):
        # the old editor drew a red NO CARD quad for this. The runtime degrades the request to the mesh, for every model
        # (level.c resolve_card_requests): the editor must show the model, and say so.
        self.assertIsNone(CATALOG.card(self.CASKET))
        cam = EditorCamera(position=(2.5, 0.0, 0.8), yaw=math.pi, pitch=0.0, fov=math.radians(60), aspect=480 / 360)
        r = make_renderer([placed("pl:scenery:1", self.CASKET, (0, 0, 0), override="card")])
        r._prepare()
        rec = r.rec_by_key["pl:scenery:1"]
        self.assertEqual(rec.kind, "model")
        self.assertTrue(rec.note.startswith("falls back to the model"), rec.note)
        self.assertLess(self.red_pixels(r, cam), 200)
        as_card = self.render(r, cam)
        r.dispose()
        r = make_renderer([placed("pl:scenery:1", self.CASKET, (0, 0, 0), override="mesh")])
        np.testing.assert_array_equal(as_card, self.render(r, cam))                 # pixel for pixel the Model override
        r.dispose()

    def test_vehicle_without_a_ready_card_falls_back_to_the_model_like_any_model(self):
        from unittest import mock
        from tools.mapeditor.catalog import CardStatus, NEEDS_SCRIPTED_BAKE
        warthog = 1441
        cam = EditorCamera(position=(7.0, 0.0, 1.4), yaw=math.pi, pitch=-0.1, fov=math.radians(60), aspect=480 / 360)
        r = make_renderer([placed("pl:vehicle:0", warthog, (0, 0, 0))])                    # Default: the model, vehicles too
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:vehicle:0"].kind, "model")
        r.dispose()
        r = make_renderer([placed("pl:vehicle:0", warthog, (0, 0, 0), override="card")])   # a vehicle's card is READY here
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:vehicle:0"].kind, "card")
        r.dispose()
        with mock.patch.object(CATALOG, "card_status", return_value=CardStatus(NEEDS_SCRIPTED_BAKE, "2 of 2 clips are not baked")):
            r = make_renderer([placed("pl:vehicle:0", warthog, (0, 0, 0), override="card")])
            r._prepare()
            rec = r.rec_by_key["pl:vehicle:0"]
            self.assertEqual(rec.kind, "model")                                      # degraded to the mesh, never hidden
            self.assertTrue(rec.note.startswith("falls back to the model"), rec.note)
            self.assertNotIn("hides", rec.note)
            self.assertLess(self.red_pixels(r, cam), 200)                            # no red NO CARD quad
            as_card = self.render(r, cam)
            r.dispose()
        r = make_renderer([placed("pl:vehicle:0", warthog, (0, 0, 0), override="mesh")])
        np.testing.assert_array_equal(as_card, self.render(r, cam))                 # pixel for pixel the Model override
        r.dispose()

    def test_card_verdict_is_per_scene_clips_not_just_the_static_atlas(self):
        from unittest import mock
        from tools.mapeditor.catalog import CardStatus, NEEDS_SCRIPTED_BAKE, READY

        def status(tag, scene=None):
            return CardStatus(READY, "") if scene is None else CardStatus(NEEDS_SCRIPTED_BAKE, "1 of 3 animation clips not baked")
        crew = placed("cs:x10:0", 208, (0, 0, 0), override="card", source="cutscene")
        crew.scene = "x10"
        level = placed("pl:scenery:0", 208, (2, 0, 0), override="card")
        with mock.patch.object(CATALOG, "card_status", side_effect=status):
            r = make_renderer([crew, level])
            r._prepare()
            self.assertEqual(r.rec_by_key["cs:x10:0"].kind, "model")                 # the scene's clips are incomplete: mesh
            self.assertEqual(r.rec_by_key["pl:scenery:0"].kind, "card")             # the same model as a placement: static atlas is enough
            r.dispose()

    def test_card_of_an_animated_actor_is_labelled_a_static_idle_view(self):
        # the game draws the baked motion card at the clip frame; the editor only has the static cel
        crew = placed("cs:x10:0", 208, (0, 0, 0), override="card", source="cutscene")
        crew.scene, crew.clip, crew.clip_index = "x10", "cr_panic", 3
        still = placed("cs:x10:1", 208, (2, 0, 0), override="card", source="cutscene")
        still.scene = "x10"
        r = make_renderer([crew, still])
        r._prepare()
        a, b = r.rec_by_key["cs:x10:0"], r.rec_by_key["cs:x10:1"]
        self.assertEqual((a.kind, b.kind), ("card", "card"))
        self.assertIn("static idle view", a.note)
        self.assertEqual(b.note, "")
        r.dispose()

    def test_unused_campaign_rows_are_dimmed_not_hidden(self):
        used = placed("pl:scenery:0", MARINE, (0, 0, 0))
        unused = placed("pl:biped:0", MARINE, (0, 0, 0))
        unused.in_campaign = False
        cam = self.front_camera()
        shots = {}
        for name, ents in (("empty", []), ("used", [used]), ("unused", [unused])):
            r = make_renderer(ents)
            shots[name] = self.render(r, cam)[:, :, :3].astype(float)
            r.dispose()
        on_model = np.abs(shots["used"] - shots["empty"]).max(axis=2) > 25            # the pixels the marine covers
        self.assertGreater(on_model.sum(), 500)
        ratio = shots["unused"][on_model].mean() / shots["used"][on_model].mean()
        self.assertAlmostEqual(ratio, 0.4, delta=0.1)                                 # drawn, at UNUSED_DIM brightness

    def test_selection_draws_an_orange_outline(self):
        cam = self.front_camera()
        e = [placed("pl:scenery:0", MARINE, (0, 0, 0))]
        r = make_renderer(e)
        plain = self.render(r, cam)
        r.set_selection({"pl:scenery:0"})
        picked = self.render(r, cam)
        orange = lambda a: ((a[:, :, 0] > 200) & (a[:, :, 1] > 90) & (a[:, :, 1] < 190) & (a[:, :, 2] < 80)).sum()  # noqa: E731
        self.assertGreater(orange(picked[:, :, :3].astype(int)), 150)
        self.assertLess(orange(plain[:, :, :3].astype(int)), 20)
        r.dispose()

    def test_selection_outline_survives_textures_still_streaming(self):
        """Regression: an id buffer drawn while textures were deferred was cached with holes (no outline on those models)."""
        from tools.mapeditor.snapshot import _target_fbo
        cam = self.front_camera()
        r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0))])
        r.set_selection({"pl:scenery:0"})
        r.texture_budget = 0.0                           # nothing decodes in the first frames
        fbo, rb = _target_fbo(480, 360)
        r.render(cam, fbo, 480, 360)
        self.assertTrue(r.needs_redraw)
        r.texture_budget = 0.05
        for _ in range(100):
            r.render(cam, fbo, 480, 360)
            if not r.needs_redraw:
                break
        img = r.read_pixels()[:, :, :3].astype(int)
        orange = ((img[:, :, 0] > 200) & (img[:, :, 1] > 90) & (img[:, :, 1] < 190) & (img[:, :, 2] < 80)).sum()
        self.assertGreater(orange, 150)
        self.assertEqual(r.pick(cam, 240, 200, 480, 360), "pl:scenery:0")
        r.dispose()

    def test_game_view_hides_the_grid(self):
        r = make_renderer([])
        cam = EditorCamera(position=(0.0, 0.0, 3.0), yaw=0.0, pitch=-0.6, fov=math.radians(70), aspect=480 / 360)
        with_grid = self.render(r, cam)[:, :, :3].astype(int)
        r.set_show(game_view=True)
        without = self.render(r, cam)[:, :, :3].astype(int)
        self.assertGreater((np.abs(with_grid - without).max(axis=2) > 25).sum(), 800)
        r.dispose()

    def test_hover_outline_is_pale_and_differs_from_selection(self):
        cam = self.front_camera()
        r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0))])
        plain = self.render(r, cam)[:, :, :3].astype(int)
        r.set_hover("pl:scenery:0")
        hover = self.render(r, cam)[:, :, :3].astype(int)
        pale = lambda a: ((a[:, :, 0] > 220) & (a[:, :, 1] > 200) & (a[:, :, 2] > 110) & (a[:, :, 2] < 190)).sum()  # noqa: E731
        self.assertGreater(pale(hover), 40)
        self.assertLess(pale(plain), 10)
        r.dispose()

    def test_render_leaves_the_gl_state_qt_expects(self):
        """Qt's painter (glyph cache, QImage uploads) assumes default pixel store, depth func, no cull/scissor/blend, no program."""
        from OpenGL import GL
        r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0))], CATALOG.bsp("x10hangar"))
        r.set_selection({"pl:scenery:0"})
        self.render(r, self.front_camera())
        r.pick(self.front_camera(), 10, 10, 480, 360)
        r.depth_point(self.front_camera(), 240, 180, 480, 360)                      # the pivot reseed after a fly
        geti = lambda p: int(np.asarray(GL.glGetIntegerv(p)).reshape(-1)[0])  # noqa: E731
        self.assertEqual(geti(GL.GL_UNPACK_ALIGNMENT), 4)
        self.assertEqual(geti(GL.GL_PACK_ALIGNMENT), 4)
        self.assertEqual(geti(GL.GL_DEPTH_FUNC), GL.GL_LESS)
        for cap in (GL.GL_CULL_FACE, GL.GL_SCISSOR_TEST, GL.GL_BLEND, GL.GL_DEPTH_TEST, GL.GL_POLYGON_OFFSET_FILL):
            self.assertFalse(GL.glIsEnabled(cap), cap)
        self.assertEqual(geti(GL.GL_CURRENT_PROGRAM), 0)
        self.assertEqual(geti(GL.GL_VERTEX_ARRAY_BINDING), 0)
        self.assertEqual(geti(GL.GL_ACTIVE_TEXTURE), GL.GL_TEXTURE0)
        self.assertEqual(geti(GL.GL_SAMPLER_BINDING), 0)
        self.assertEqual(geti(GL.GL_TEXTURE_BINDING_2D), 0)
        if r.reverse_z:
            self.assertEqual(geti(0x935C), 0x8CA1)      # GL_CLIP_ORIGIN lower left
            self.assertEqual(geti(0x935D), 0x935E)      # GL_CLIP_DEPTH_MODE -1..1
        r.dispose()

    def test_pilot_view_has_no_grid_or_axes(self):
        r = make_renderer([])
        cam = EditorCamera(position=(0.0, 0.0, 3.0), yaw=0.0, pitch=-0.6, fov=math.radians(70), aspect=480 / 360)
        with_grid = self.render(r, cam)[:, :, :3].astype(int)
        r.pilot = True
        no_grid = self.render(r, cam)[:, :, :3].astype(int)
        self.assertGreater((np.abs(with_grid - no_grid).max(axis=2) > 25).sum(), 800)
        # the pilot image is the smooth sky/ground gradient only: neighbouring rows differ by almost nothing
        self.assertLess(np.abs(np.diff(no_grid, axis=1)).max(), 6)
        r.pilot = False
        r.dispose()

    def test_standard_depth_fallback_matches_reverse_z(self):
        """Without ARB_clip_control the renderer falls back to a standard float depth buffer: same picture, same picks."""
        cam = self.front_camera()
        ents = [placed("pl:scenery:0", MARINE, (0, 0, 0)), placed("pl:scenery:1", MARINE, (1.5, 0.5, 0))]
        r = make_renderer(ents, CATALOG.bsp("x10hangar"))
        if not r.reverse_z:
            self.skipTest("this driver has no reverse-Z path to compare with")
        a = self.render(r, cam)
        r.reverse_z = False
        b = self.render(r, cam)
        self.assertLess(np.abs(a.astype(int) - b.astype(int)).mean(), 2.0)
        self.assertIn(r.pick(cam, 240, 200, 480, 360), (None, "pl:scenery:0", "pl:scenery:1"))
        r.reverse_z = True
        r.dispose()

    def test_invalidate_reuploads_models_and_cards(self):
        r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0), override="card")])
        cam = self.front_camera()
        first = self.render(r, cam)
        r.invalidate()
        again = self.render(r, cam)
        np.testing.assert_array_equal(first, again)
        r.dispose()

    def test_bsp_renders_with_vertex_light_and_textures(self):
        bsp = CATALOG.bsp("x10hangar")
        r = make_renderer([], bsp)
        s = bsp.start
        cam = EditorCamera((s[0], s[1], s[2] + 0.6), s[3], 0.0, math.radians(75), aspect=480 / 360)
        img = self.render(r, cam)
        self.assertGreater(len(np.unique(img[:, :, :3].reshape(-1, 3), axis=0)), 2000)
        r.dispose()

    def test_wireframe_unlit_representation_modes_differ(self):
        cam = self.front_camera()
        shots = []
        for mode in ("lit", "unlit", "wireframe", "representation"):
            r = make_renderer([placed("pl:scenery:0", MARINE, (0, 0, 0))])
            r.set_view_mode(mode)
            shots.append(self.render(r, cam)[:, :, :3].astype(int))
            r.dispose()
        crop = (slice(100, 300), slice(190, 290))
        for i in range(4):
            for j in range(i + 1, 4):
                self.assertGreater((np.abs(shots[i] - shots[j])[crop].max(axis=2) > 12).mean(), 0.02, (i, j))

    def test_snapshot_cli_writes_a_png(self):
        import subprocess
        out = Path(OUT or os.environ.get("TEMP", ".")) / "cli_snapshot.png"
        env = dict(os.environ, PYTHONPATH=str(ROOT))
        res = subprocess.run([sys.executable, "-m", "tools.mapeditor.snapshot", "--model", str(MARINE), "--out", str(out),
                              "--size", "320x240"], cwd=str(ROOT), env=env, capture_output=True, text=True, timeout=120)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertTrue(out.exists() and out.stat().st_size > 2000)


class ShaderMath(GLBase):
    """The surface fragment shader's colour/alpha maths against src/level.c: one fullscreen triangle with a constant normal and
    vertex colour through the real SURFACE_FS, read back from an RGBA8 target (no sRGB, no blending: the raw shader output)."""
    VS = '''
    uniform vec3 uNormal;
    uniform vec4 uVertexColor;
    out vec2 vUv; out vec3 vN; out vec4 vCol; out vec3 vWorld; flat out uint vId;
    void main() {
        vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
        gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
        vUv = vec2(0.5); vN = uNormal; vCol = uVertexColor; vWorld = vec3(0.0); vId = 0u;
    }'''

    def setUp(self):
        super().setUp()
        from OpenGL import GL
        from tools.mapeditor.render import shaders as S
        from tools.mapeditor.render.gpu import TextureStore
        self.GL, self.S, self.TextureStore = GL, S, TextureStore
        self.programs = {d: S.Program(self.VS, S.SURFACE_FS, d, "test") for d in (("MODEL",), ("BSP",))}
        self.vao = int(GL.glGenVertexArrays(1))
        self.fbo, self.tex = int(GL.glGenFramebuffers(1)), int(GL.glGenTextures(1))
        GL.glBindTexture(GL.GL_TEXTURE_2D, self.tex)
        GL.glTexImage2D(GL.GL_TEXTURE_2D, 0, GL.GL_RGBA8, 4, 4, 0, GL.GL_RGBA, GL.GL_UNSIGNED_BYTE, None)
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, self.fbo)
        GL.glFramebufferTexture2D(GL.GL_FRAMEBUFFER, GL.GL_COLOR_ATTACHMENT0, GL.GL_TEXTURE_2D, self.tex, 0)

    def tearDown(self):
        GL = self.GL
        for p in self.programs.values():
            p.delete()
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, 0)
        GL.glDeleteFramebuffers(1, [self.fbo])
        GL.glDeleteTextures(1, [self.tex])
        GL.glDeleteVertexArrays(1, [self.vao])

    def shade(self, define, kind=0, texture=None, normal=(0.0, 0.0, 1.0), vcolor=(1, 1, 1, 1), amb=0.45, gain=1.0, floor=0.0,
              alpha=1.0):
        """-> (r, g, b, a) floats of the pixel the shader writes."""
        GL, S = self.GL, self.S
        prog = self.programs[(define,)]
        prog.use()
        GL.glBindFramebuffer(GL.GL_FRAMEBUFFER, self.fbo)
        GL.glViewport(0, 0, 4, 4)
        GL.glDisable(GL.GL_BLEND)
        GL.glDisable(GL.GL_DEPTH_TEST)
        GL.glDisable(GL.GL_CULL_FACE)
        GL.glClearColor(0, 0, 0, 0)
        GL.glClear(GL.GL_COLOR_BUFFER_BIT)
        tex = 0
        if texture is not None:
            tex = self.TextureStore.upload(np.tile(np.array(texture, np.uint8), (2, 2, 1)))
            GL.glActiveTexture(GL.GL_TEXTURE0)
            GL.glBindTexture(GL.GL_TEXTURE_2D, tex)
            GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MIN_FILTER, GL.GL_NEAREST)
            GL.glTexParameteri(GL.GL_TEXTURE_2D, GL.GL_TEXTURE_MAG_FILTER, GL.GL_NEAREST)
        n = np.array(normal, float)
        n = n / np.linalg.norm(n)
        for name, value in (("uNormal", n), ("uSun", S.SUN), ("uRep", (0, 0, 0)), ("uWire", (0, 0, 0))):
            prog.v3(name, value)
        GL.glUniform4f(prog.loc("uVertexColor"), *vcolor)
        for name, value in (("uMode", 0), ("uKind", kind), ("uTexState", 0 if texture is not None else 1), ("uTex", 0)):
            prog.i(name, value)
        for name, value in (("uExposure", 1.0), ("uDim", 1.0), ("uFloor", floor), ("uAmb", amb), ("uGain", gain),
                            ("uAlpha", alpha)):          # uAlpha: 1, or GHOST_ALPHA for a thing removed from the game
            prog.f(name, value)
        GL.glBindVertexArray(self.vao)
        GL.glDrawArrays(GL.GL_TRIANGLES, 0, 3)
        data = GL.glReadPixels(1, 1, 1, 1, GL.GL_RGBA, GL.GL_UNSIGNED_BYTE)
        GL.glBindVertexArray(0)
        GL.glUseProgram(0)
        if tex:
            GL.glDeleteTextures(1, [tex])
        px = np.frombuffer(data, np.uint8) if isinstance(data, (bytes, bytearray)) else np.asarray(data, np.uint8).reshape(-1)
        return px[:4].astype(float) / 255.0

    def test_glass_with_a_bitmap_is_the_texture_times_the_tint_at_alpha_72_times_texture_alpha(self):
        # level.c:1857 vertex colour (.65,.78,.90) and 1995-1997 / 2650-2653 the texture's header at alpha 72: the PVR multiplies them.
        # The old shader ignored the texture and drew a flat tint.
        tex = (200, 100, 50, 128)
        r, g, b, a = self.shade("MODEL", 4, tex)
        np.testing.assert_allclose([r, g, b], [200 / 255 * 0.65, 100 / 255 * 0.78, 50 / 255 * 0.90], atol=0.02)
        self.assertAlmostEqual(a, (128 / 255) * (72 / 255), delta=0.01)
        r, g, b, a = self.shade("MODEL", 4, None)                                    # glass without a bitmap: just the tint
        np.testing.assert_allclose([r, g, b], [0.65, 0.78, 0.90], atol=0.01)
        self.assertAlmostEqual(a, 72 / 255, delta=0.01)

    def test_bsp_glass_uses_the_bsp_tint(self):
        r, g, b, _ = self.shade("BSP", 4, None)
        np.testing.assert_allclose([r, g, b], [0.68, 0.78, 0.88], atol=0.01)         # level.c:1001 (models use .65 .78 .90)

    def test_ghost_alpha_scales_the_written_alpha_only(self):
        from tools.mapeditor.render.renderer import GHOST_ALPHA
        full = self.shade("MODEL", 0, (200, 100, 50, 255))
        ghost = self.shade("MODEL", 0, (200, 100, 50, 255), alpha=GHOST_ALPHA)
        np.testing.assert_allclose(ghost[:3], full[:3], atol=0.01)                   # same colour ...
        self.assertAlmostEqual(ghost[3], GHOST_ALPHA * full[3], delta=0.01)          # ... see-through

    def test_alpha_tested_kind_3_blends_by_the_texture_alpha(self):
        # the Dreamcast has no punch-through list here (level.c:2636): kind 3 is drawn blended, not cut out at 0.5
        for alpha in (40, 128, 230):
            _, _, _, a = self.shade("MODEL", 3, (255, 255, 255, alpha))
            self.assertAlmostEqual(a, alpha / 255, delta=0.01)
        r, _, _, a = self.shade("MODEL", 3, (255, 255, 255, 10))
        self.assertAlmostEqual(a, 10 / 255, delta=0.01)                              # nothing is discarded any more

    def lit_normal(self, lit):
        sun = np.array(self.S.SUN)
        s_hat = sun / np.linalg.norm(sun)
        perp = np.cross(s_hat, (0.0, 0.0, 1.0))
        perp /= np.linalg.norm(perp)
        a = lit / np.linalg.norm(sun)
        return a * s_hat + math.sqrt(1 - a * a) * perp

    def test_model_shade_formula_normal_and_space(self):
        # level.c:1853-1855: normal (0.45 + 0.55 lit); cinematic on a10_space (0.65 + 0.35 lit) * 1.3
        for lit in (0.0, 0.2):
            normal = self.shade("MODEL", 0, None, self.lit_normal(lit))[0]
            self.assertAlmostEqual(normal, 0.45 + 0.55 * lit, delta=0.01)
            space = self.shade("MODEL", 0, None, self.lit_normal(lit), amb=0.65, gain=1.3)[0]
            self.assertAlmostEqual(space, (0.65 + 0.35 * lit) * 1.3, delta=0.01)
        self.assertAlmostEqual(self.shade("MODEL", 0, None, self.lit_normal(0.0), amb=0.65, gain=1.3)[0], 0.845, delta=0.01)

    def test_bsp_floor_is_off_by_default_and_lifts_only_when_asked(self):
        dark = (0.02, 0.02, 0.02, 1.0)
        self.assertAlmostEqual(self.shade("BSP", 0, None, vcolor=dark, floor=0.0)[0], 0.02, delta=0.01)
        # flashlight_floor: the brightest channel m is scaled by min(floor / m, 6), a black vertex becomes floor / 2
        self.assertAlmostEqual(self.shade("BSP", 0, None, vcolor=dark, floor=0.45)[0], 0.12, delta=0.01)       # the 6x cap
        self.assertAlmostEqual(self.shade("BSP", 0, None, vcolor=dark, floor=0.10)[0], 0.10, delta=0.01)
        self.assertAlmostEqual(self.shade("BSP", 0, None, vcolor=(0, 0, 0, 1), floor=0.45)[0], 0.225, delta=0.01)
        self.assertAlmostEqual(self.shade("BSP", 0, None, vcolor=(0, 0, 0, 1), floor=0.0)[0], 0.0, delta=0.005)


class RenderPolicy(GLBase):
    """Renderer decisions that are not pixels: translucency kinds, light and texture defaults, space shading, context props."""

    def test_alpha_tested_surfaces_are_blended_translucent_surfaces_like_the_game(self):
        from tools.mapeditor.render.gpu import TRANSLUCENT_KINDS
        self.assertEqual(sorted(TRANSLUCENT_KINDS), [1, 2, 3, 4, 5])   # + 5 multiply (gpu.py), blended like the others
        r = make_renderer([])
        r._begin_state((0, 0, 8, 8))
        r.p_model.use()
        for kind, mode in ((0, None), (1, "alpha"), (2, "add"), (3, "alpha"), (4, "alpha")):
            r._blend = "unset"
            r._bind_material(r.p_model, kind, False, 0xFFFFFFFF if kind == 4 else 0xFFFFFFFE, False, False, False)
            self.assertEqual(r._blend, mode, kind)
            self.assertEqual(r._depth_write, mode is None, kind)                    # translucent: no depth writes
        r._end_state()
        r.dispose()

    def test_default_light_is_the_baked_colour_without_a_lift(self):
        from tools.mapeditor.render.renderer import Renderer
        self.assertEqual(Renderer().bsp_floor, 0.0)

    def test_default_textures_are_the_dreamcast_ones_and_the_switch_changes_the_source(self):
        from unittest import mock
        bsp = CATALOG.bsp("x10hangar")
        s = bsp.start
        cam = EditorCamera((s[0], s[1], s[2] + 0.6), s[3], 0.0, math.radians(75), aspect=1.0)
        r = make_renderer([], bsp)
        self.assertEqual(r.texture_source, "pak")
        calls = []
        real = CATALOG.texture

        def spy(tag, index=0, source="auto"):
            calls.append(source)
            return real(tag, index, source)
        with mock.patch.object(CATALOG, "texture", side_effect=spy):
            r.render(cam, 0, 64, 64)
            self.assertTrue(calls and set(calls) == {"pak"}, set(calls))
            calls.clear()
            r.set_show(texture_source="auto")
            r.render(cam, 0, 64, 64)                                                 # the old textures are dropped, the new source loads
            self.assertTrue(calls and set(calls) == {"auto"}, set(calls))
        with self.assertRaises(ValueError):
            r.set_show(texture_source="hd")
        r.dispose()

    def test_space_shot_needs_a_cutscene_on_the_a10_space_bsp(self):
        from types import SimpleNamespace
        r = make_renderer([])
        r.set_environment(SimpleNamespace(name="a10_space"))
        self.assertFalse(r.space_shot)                                               # a level view of that BSP: normal shading
        r.set_show(cinematic=True)
        self.assertTrue(r.space_shot)
        r.set_environment(SimpleNamespace(name="a10b"))
        self.assertFalse(r.space_shot)
        r.dispose()

    def test_context_props_are_clicked_but_never_swept_listed_or_framed(self):
        cam = EditorCamera(position=(6.0, 0.0, 1.2), yaw=math.pi, pitch=-0.05, fov=math.radians(60), aspect=640 / 480)
        actor = placed("cs:x10:0", MARINE, (0, 1.0, 0), source="cutscene")
        prop = placed("pl:scenery:5", MARINE, (0, -1.0, 0))
        prop.context = True
        r = make_renderer([actor, prop])
        vp = cam.view_projection(640 / 480).astype(np.float64)
        px = G.project_points(vp, [(0, -1.0, 0.35), (0, 1.0, 0.35)], 640, 480)
        self.assertEqual(r.pick(cam, int(px[0][0]), int(px[0][1]), 640, 480), "pl:scenery:5")   # a click selects it (to hide it)
        self.assertEqual(r.pick(cam, int(px[1][0]), int(px[1][1]), 640, 480), "cs:x10:0")
        self.assertEqual(r.pick_rect(cam, 0, 0, 640, 480, 640, 480), {"cs:x10:0"})                 # a marquee leaves it out
        self.assertEqual(r.recs[1].id, 2)
        self.assertIn("pl:scenery:5", r.rec_by_key)                                  # but it is a drawn record
        bounds = r.entity_bounds()
        self.assertAlmostEqual(float(bounds[0][1]), 1.0, delta=0.5)                  # framing everything ignores the props
        boxes = r.screen_boxes(cam, 640, 480)
        self.assertIn("cs:x10:0", boxes)
        self.assertNotIn("pl:scenery:5", boxes)                                      # no label, no bounds ticks
        r.set_show(context=False)
        r._prepare()
        self.assertNotIn("pl:scenery:5", r.rec_by_key)
        r.dispose()

    def test_context_props_still_occlude_what_is_behind_them(self):
        cam = EditorCamera(position=(6.0, 0.0, 0.35), yaw=math.pi, pitch=0.0, fov=math.radians(60), aspect=640 / 480)
        actor = placed("cs:x10:0", MARINE, (0, 0, 0), source="cutscene")
        wall = placed("pl:scenery:5", 1441, (3.0, 0.0, 0.0))                          # a warthog between the camera and the marine
        wall.context = True
        r = make_renderer([actor])
        self.assertEqual(r.pick(cam, 320, 240, 640, 480), "cs:x10:0")                # sanity: the marine is on the sight line
        r.set_entities([actor, wall])
        self.assertEqual(r.pick(cam, 320, 240, 640, 480), "pl:scenery:5")            # the prop is nearer: it is what a click hits
        r.dispose()

    def render(self, r, cam, size=(480, 360)):
        return Snapshots.render(self, r, cam, size)

    def test_removed_things_are_translucent_ghosts_that_can_still_be_picked(self):
        cam = EditorCamera(position=(2.6, 0.0, 0.55), yaw=math.pi, pitch=0.0, fov=math.radians(60), aspect=480 / 360)
        shots = {}
        for name in ("empty", "kept", "removed"):
            e = placed("pl:scenery:0", MARINE, (0, 0, 0))
            e.disabled = name == "removed"
            r = make_renderer([] if name == "empty" else [e])
            shots[name] = self.render(r, cam)[:, :, :3].astype(float)
            if name == "removed":
                r._prepare()
                self.assertTrue(r.rec_by_key["pl:scenery:0"].ghost)
                self.assertEqual(r.pick(cam, 240, 180, 480, 360), "pl:scenery:0")     # still pickable: Put back needs it
            r.dispose()
        on_model = np.abs(shots["kept"] - shots["empty"]).max(axis=2) > 25
        self.assertGreater(on_model.sum(), 500)
        kept = np.abs(shots["kept"] - shots["empty"])[on_model].mean()
        ghost = np.abs(shots["removed"] - shots["empty"])[on_model].mean()
        self.assertLess(ghost, kept * 0.6)                                            # see-through, not hidden
        self.assertGreater(ghost, kept * 0.1)

    def test_always_low_draws_the_far_geometry_and_heroes_stay_high(self):
        two = next(t for t in CATALOG.models if CATALOG.lod_levels(t) == 2 and not CATALOG.model_name(t).startswith("sky"))
        e = placed("pl:scenery:0", two, (0, 0, 0))
        r = make_renderer([e])
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:scenery:0"].gkey[3], 0)
        e.lod = "low"
        r.set_entities([e])
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:scenery:0"].gkey[3], 1)
        self.assertNotEqual(CATALOG.model(two, 0, 1).triangle_count, CATALOG.model(two, 0, 0).triangle_count)
        e.full_detail = True                                                          # a hero or movie star: the game keeps it high
        r.set_entities([e])
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:scenery:0"].gkey[3], 0)
        e.full_detail, e.lod = False, None
        r.set_show(detail="low")                                                      # View > Detail preview > Always low
        r.set_entities([e])
        r._prepare()
        self.assertEqual(r.rec_by_key["pl:scenery:0"].gkey[3], 1)
        r.dispose()


class Picking(GLBase):
    SIZE = (640, 480)

    def setUp(self):
        super().setUp()
        self.cam = EditorCamera(position=(6.0, 0.0, 1.2), yaw=math.pi, pitch=-0.05, fov=math.radians(60),
                                aspect=self.SIZE[0] / self.SIZE[1])

    def screen(self, point):
        vp = self.cam.view_projection(self.SIZE[0] / self.SIZE[1]).astype(np.float64)
        p = G.project_points(vp, [point], *self.SIZE)[0]
        return int(round(p[0])), int(round(p[1]))

    def test_pick_returns_the_entity_under_the_pixel_and_none_on_the_sky(self):
        ents = [placed("pl:scenery:0", MARINE, (0, 1.0, 0)), placed("pl:scenery:1", MARINE, (0, -1.0, 0))]
        r = make_renderer(ents)
        w, h = self.SIZE
        a = self.screen((0, 1.0, 0.35))
        b = self.screen((0, -1.0, 0.35))
        self.assertEqual(r.pick(self.cam, a[0], a[1], w, h), "pl:scenery:0")
        self.assertEqual(r.pick(self.cam, b[0], b[1], w, h), "pl:scenery:1")
        self.assertIsNone(r.pick(self.cam, 320, 6, w, h))                       # sky
        self.assertIsNone(r.pick(self.cam, -5, 10, w, h))                       # outside
        r.dispose()

    def test_pick_sees_through_to_the_visible_surface_not_the_one_behind(self):
        # a marine behind and a warthog in front of it on the same sight line: the click selects what is IN FRONT
        front = placed("pl:vehicle:0", 1441, (3.0, 0.0, 0.0))
        back = placed("pl:scenery:0", MARINE, (0.0, 0.0, 0.0))
        r = make_renderer([back, front])
        w, h = self.SIZE
        x, y = self.screen((3.0, 0.0, 0.3))
        self.assertEqual(r.pick(self.cam, x, y, w, h), "pl:vehicle:0")
        r.dispose()
        # swap the order of the list: same answer (it is depth, not list order)
        r = make_renderer([front, back])
        self.assertEqual(r.pick(self.cam, x, y, w, h), "pl:vehicle:0")
        r.dispose()

    def test_pick_hits_a_card_and_ignores_its_transparent_corner(self):
        e = placed("pl:scenery:0", MARINE, (0, 0, 0), override="card")
        r = make_renderer([e])
        w, h = self.SIZE
        x, y = self.screen((0, 0, 0.35))
        self.assertEqual(r.pick(self.cam, x, y, w, h), "pl:scenery:0")
        far = self.screen((0, 0.45, 0.62))                       # inside the card quad, outside the marine's silhouette
        self.assertIsNone(r.pick(self.cam, far[0], far[1], w, h))
        r.dispose()

    def test_depth_point_is_the_world_point_under_the_pixel(self):
        # the pivot after a fly: the surface the screen centre looks at (marine at the origin seen from x = 6)
        e = placed("pl:scenery:0", MARINE, (0, 0, 0))
        r = make_renderer([e])
        w, h = self.SIZE
        cam = EditorCamera(position=(6.0, 0.0, 0.35), yaw=math.pi, pitch=0.0, fov=math.radians(60), aspect=w / h)
        p = r.depth_point(cam, w // 2, h // 2, w, h)
        self.assertIsNotNone(p)
        self.assertAlmostEqual(float(p[1]), 0.0, delta=0.15)
        self.assertAlmostEqual(float(p[2]), 0.35, delta=0.25)
        self.assertLess(float(p[0]), 0.6)                                           # on the marine, not on the camera side
        self.assertGreater(float(p[0]), -0.6)
        self.assertIsNone(r.depth_point(cam, w // 2, 4, w, h))                      # sky: nothing drawn
        self.assertIsNone(r.depth_point(cam, -3, 4, w, h))
        r.dispose()

    def test_marquee_collects_visible_entities_only(self):
        ents = [placed(f"pl:scenery:{i}", MARINE, (0, y, 0)) for i, y in enumerate((-2.0, -1.0, 0.0, 1.0, 2.0))]
        far = placed("pl:scenery:9", MARINE, (0, 30.0, 0))        # off screen to the left
        r = make_renderer(ents + [far])
        w, h = self.SIZE
        x0, y0 = self.screen((0, 1.5, 1.0))
        x1, y1 = self.screen((0, -1.5, -0.05))
        keys = r.pick_rect(self.cam, x0, y0, x1, y1, w, h)
        self.assertEqual(keys, {"pl:scenery:1", "pl:scenery:2", "pl:scenery:3"})
        self.assertEqual(r.pick_rect(self.cam, 0, 0, w, h, w, h), {e.key for e in ents})
        r.dispose()

    def test_hidden_entity_inside_a_wall_is_not_picked(self):
        # an entity placed inside solid BSP is hidden by it: the id buffer carries the wall (id 0), so nothing is picked
        bsp = CATALOG.bsp("x10hangar")
        s = bsp.start
        cam = EditorCamera((s[0], s[1], s[2] + 0.6), s[3], 0.0, math.radians(75), aspect=self.SIZE[0] / self.SIZE[1])
        ahead = np.array([s[0] + math.cos(s[3]) * 1.0, s[1] + math.sin(s[3]) * 1.0, s[2] + 0.3])
        e = placed("pl:scenery:0", MARINE, tuple(ahead - [0, 0, 0.3]))
        r = make_renderer([e], bsp)
        w, h = self.SIZE
        self.assertEqual(r.pick(cam, w // 2, h // 2, w, h), "pl:scenery:0")      # in the open: found
        wall_cam = EditorCamera((s[0], s[1], s[2] + 0.6), s[3] + math.pi, 0.0, math.radians(75), aspect=w / h)
        self.assertIsNone(r.pick(wall_cam, w // 2, h // 2, w, h))                # looking away, at the room's far wall
        r.dispose()


# ------------------------------------------------------------------------------------------------------ the widget
def _app():
    from PySide6.QtGui import QSurfaceFormat
    from PySide6.QtWidgets import QApplication
    from tools.mapeditor.render import make_surface_format
    app = QApplication.instance()
    if app is None:
        QSurfaceFormat.setDefaultFormat(make_surface_format())
        app = QApplication(sys.argv[:1])
    return app


class WidgetNavigation(unittest.TestCase):
    """Synthetic Qt events -> EditorCamera, exactly the UE5 table. No GL needed (the widget need not be valid)."""

    @classmethod
    def setUpClass(cls):
        try:
            cls.app = _app()
        except Exception as exc:  # noqa: BLE001
            raise unittest.SkipTest(f"no Qt application: {exc}")

    def setUp(self):
        from tools.mapeditor.viewport import ViewportWidget
        self.w = ViewportWidget()
        self.w.resize(800, 600)
        self.warps = []
        self.w._warp_cursor = lambda p: self.warps.append((p.x(), p.y()))
        self.w.camera.position = np.array([0.0, 0.0, 2.0])
        self.w.camera.yaw = 0.0
        self.w.camera.pitch = 0.0
        self.w.camera.set_pivot((10.0, 0.0, 2.0))
        self.center = self.w.mapToGlobal(self.w.rect().center())

    def tearDown(self):
        self.w.deleteLater()

    # -- event helpers --------------------------------------------------------------------------------------------
    def mouse(self, kind, button, buttons, pos, glob=None, mods=None):
        from PySide6.QtCore import QEvent, QPointF, Qt
        from PySide6.QtGui import QMouseEvent
        t = {"press": QEvent.MouseButtonPress, "release": QEvent.MouseButtonRelease, "move": QEvent.MouseMove}[kind]
        glob = glob if glob is not None else self.w.mapToGlobal(QPointF(*pos).toPoint())
        ev = QMouseEvent(t, QPointF(*pos), QPointF(glob.x(), glob.y()), button, buttons, mods or Qt.NoModifier)
        self.app.sendEvent(self.w, ev)

    def key(self, kind, key, mods=None):
        from PySide6.QtCore import QEvent, Qt
        from PySide6.QtGui import QKeyEvent
        ev = QKeyEvent(QEvent.KeyPress if kind == "press" else QEvent.KeyRelease, key, mods or Qt.NoModifier)
        self.app.sendEvent(self.w, ev)

    def wheel(self, notches, mods=None):
        from PySide6.QtCore import QPoint, QPointF, Qt
        from PySide6.QtGui import QWheelEvent
        ev = QWheelEvent(QPointF(400, 300), QPointF(self.center.x(), self.center.y()), QPoint(0, 0), QPoint(0, int(120 * notches)),
                         Qt.NoButton, mods or Qt.NoModifier, Qt.NoScrollPhase, False)
        self.app.sendEvent(self.w, ev)

    def fly_look(self, dx, dy):
        from PySide6.QtCore import QPoint, Qt
        g = QPoint(self.center.x() + dx, self.center.y() + dy)
        self.mouse("move", Qt.NoButton, Qt.RightButton, (400 + dx, 300 + dy), glob=g)

    # -- RMB fly --------------------------------------------------------------------------------------------------
    def test_rmb_starts_fly_hides_cursor_and_wraps(self):
        from PySide6.QtCore import Qt
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.assertTrue(self.w._flying and self.w.camera.flying)
        self.assertEqual(self.w.cursor().shape(), Qt.BlankCursor)
        self.assertEqual(self.warps[-1], (self.center.x(), self.center.y()))        # recentred
        yaw0, pitch0 = self.w.camera.yaw, self.w.camera.pitch
        self.fly_look(30, 0)                                                         # drag right: turn right
        self.assertLess(self.w.camera.yaw, yaw0)
        self.assertEqual(self.warps[-1], (self.center.x(), self.center.y()))        # wrapped again, no edge stop
        yaw1 = self.w.camera.yaw
        self.fly_look(0, 0)                                                          # the synthetic move of our own warp
        self.assertEqual(self.w.camera.yaw, yaw1)
        self.fly_look(0, -20)                                                        # drag up: look up
        self.assertGreater(self.w.camera.pitch, pitch0)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))
        self.assertFalse(self.w._flying or self.w.camera.flying)
        self.assertNotEqual(self.w.cursor().shape(), Qt.BlankCursor)

    def test_right_click_without_a_drag_asks_for_a_menu_and_a_drag_still_flies(self):
        # user decision B: right click (no drag) opens the context menu, right drag flies as in UE5
        from PySide6.QtCore import Qt
        got = []
        self.w.contextMenuRequested.connect(lambda pos, key: got.append((pos, key)))
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.fly_look(2, 1)                                                          # a jitter under the drag threshold
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))
        self.assertEqual(len(got), 1)
        self.assertFalse(self.w._flying)
        np.testing.assert_allclose(self.w.camera.position, [0, 0, 2.0])
        self.assertAlmostEqual(self.w.camera.yaw, 0.0)                               # the jitter's look was undone
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.fly_look(40, 0)                                                         # a real drag: fly, no menu
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))
        self.assertEqual(len(got), 1)
        self.assertNotAlmostEqual(self.w.camera.yaw, 0.0)
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.key("press", Qt.Key_W)                                                  # flying with a key: no menu either
        self.key("release", Qt.Key_W)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))
        self.assertEqual(len(got), 1)

    def test_wasd_qe_shift_fly(self):
        from PySide6.QtCore import Qt
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        cam = self.w.camera
        speed = cam.speed
        self.key("press", Qt.Key_W)
        self.w.advance(0.2)
        np.testing.assert_allclose(cam.position, [speed * 0.2, 0, 2.0], atol=1e-9)
        self.key("release", Qt.Key_W)
        p = cam.position.copy()
        self.key("press", Qt.Key_D)                                                  # strafe right = -Y (Halo +Y is left)
        self.w.advance(0.25)
        self.assertLess(cam.position[1], p[1] - 1e-6)
        self.key("release", Qt.Key_D)
        z = cam.position[2]
        self.key("press", Qt.Key_E)
        self.w.advance(0.25)
        self.assertGreater(cam.position[2], z)
        self.key("release", Qt.Key_E)
        z = cam.position[2]
        self.key("press", Qt.Key_Q)
        self.w.advance(0.25)
        self.assertLess(cam.position[2], z)
        self.key("release", Qt.Key_Q)
        before = cam.position.copy()
        self.key("press", Qt.Key_A)
        self.key("press", Qt.Key_Shift)
        self.w.advance(0.1)
        boosted = np.linalg.norm(cam.position - before)
        self.key("release", Qt.Key_Shift)
        before = cam.position.copy()
        self.w.advance(0.1)
        normal = np.linalg.norm(cam.position - before)
        self.assertAlmostEqual(boosted / normal, 4.0, places=3)
        self.key("release", Qt.Key_A)

    def test_keys_do_nothing_without_rmb(self):
        from PySide6.QtCore import Qt
        self.key("press", Qt.Key_W)
        self.w.advance(0.5)
        np.testing.assert_allclose(self.w.camera.position, [0, 0, 2.0])

    def test_wheel_while_flying_changes_speed_not_position(self):
        from PySide6.QtCore import Qt
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        level = self.w.camera.speed_level
        pos = self.w.camera.position.copy()
        self.wheel(+1)
        self.assertEqual(self.w.camera.speed_level, level + 1)
        self.wheel(-3)
        self.assertEqual(self.w.camera.speed_level, max(1, level + 1 - 3))
        for _ in range(12):
            self.wheel(+1)
        self.assertEqual(self.w.camera.speed_level, 8)
        np.testing.assert_allclose(self.w.camera.position, pos)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))

    def test_wheel_without_rmb_dollies_along_the_view(self):
        self.wheel(+1)
        self.assertGreater(self.w.camera.position[0], 0.1)
        self.assertAlmostEqual(self.w.camera.position[1], 0.0, places=9)
        x = self.w.camera.position[0]
        self.wheel(-1)
        self.assertLess(self.w.camera.position[0], x)

    def fly_far(self, seconds=3.0):
        from PySide6.QtCore import Qt
        self.w.camera.set_speed_level(8)
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.key("press", Qt.Key_W)
        self.w.advance(0.25)
        for _ in range(int(seconds / 0.25)):
            self.w.advance(0.25)
        self.key("release", Qt.Key_W)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))

    def test_end_of_a_fly_reseeds_a_stale_pivot(self):
        # finding: after a boosted fly the old pivot is 150+ wu away (or behind), so one wheel notch jumped 17 wu and pan moved
        # 0.17 wu per pixel. Releasing RMB now puts the pivot in front of the new view at a sane distance.
        cam = self.w.camera
        old = cam.pivot.copy()
        self.fly_far()
        self.assertGreater(np.linalg.norm(cam.position - [0, 0, 2.0]), 100.0)
        self.assertTrue(cam.pivot_valid())
        self.assertFalse(np.allclose(cam.pivot, old))
        self.assertLessEqual(cam.pivot_distance(), max(cam.pivot_limit, 1.0) + 1e-6)

    def test_wheel_step_after_a_fly_is_the_fixed_step(self):
        self.fly_far()
        before = self.w.camera.position.copy()
        step = self.w.camera.dolly_step()
        self.wheel(+1)
        self.assertAlmostEqual(float(np.linalg.norm(self.w.camera.position - before)), step, places=6)
        self.assertAlmostEqual(step, self.w.camera.speed * 0.4)                       # speed level and scalar only, never the pivot

    def test_alt_lmb_with_the_pivot_behind_reseeds_before_orbiting(self):
        from PySide6.QtCore import Qt
        cam = self.w.camera
        cam.set_pivot(cam.position + np.array([-3.0, 0.0, 0.0]))                      # behind the camera
        self.assertFalse(cam.pivot_valid())
        self.mouse("press", Qt.LeftButton, Qt.LeftButton, (400, 300), mods=Qt.AltModifier)
        self.assertTrue(cam.pivot_valid())
        self.mouse("release", Qt.LeftButton, Qt.NoButton, (400, 300))

    def test_middle_mouse_pan_with_the_pivot_behind_reseeds_first(self):
        from PySide6.QtCore import Qt
        cam = self.w.camera
        cam.set_pivot(cam.position + np.array([-3.0, 0.0, 0.0]))
        self.mouse("press", Qt.MiddleButton, Qt.MiddleButton, (400, 300))
        self.assertTrue(cam.pivot_valid())
        self.mouse("release", Qt.MiddleButton, Qt.NoButton, (400, 300))

    def test_escape_cancels_fly_to_the_start_pose(self):
        from PySide6.QtCore import Qt
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.key("press", Qt.Key_W)
        self.w.advance(0.4)
        self.fly_look(40, 10)
        self.assertGreater(self.w.camera.position[0], 0.5)
        self.key("press", Qt.Key_Escape)
        self.assertFalse(self.w._flying)
        np.testing.assert_allclose(self.w.camera.position, [0, 0, 2.0])
        self.assertAlmostEqual(self.w.camera.yaw, 0.0)

    # -- Alt orbit / dolly / pan, LMB drag, MMB pan -----------------------------------------------------------------
    def test_alt_lmb_orbits_about_the_pivot_keeping_its_distance(self):
        from PySide6.QtCore import Qt
        cam = self.w.camera
        d0 = cam.pivot_distance()
        self.mouse("press", Qt.LeftButton, Qt.LeftButton, (400, 300), mods=Qt.AltModifier)
        self.mouse("move", Qt.NoButton, Qt.LeftButton, (460, 320), mods=Qt.AltModifier)
        self.assertAlmostEqual(cam.pivot_distance(), d0, places=6)
        self.assertNotAlmostEqual(cam.position[1], 0.0, places=3)
        self.assertLess(cam.yaw, 0.0)                                                # dragged right: view turned right
        self.mouse("release", Qt.LeftButton, Qt.NoButton, (460, 320))
        self.assertIsNone(self.w._drag)

    def test_alt_rmb_dollies_toward_the_pivot(self):
        from PySide6.QtCore import Qt
        cam = self.w.camera
        d0 = cam.pivot_distance()
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300), mods=Qt.AltModifier)
        self.assertFalse(self.w._flying)                                             # Alt+RMB is not fly
        self.mouse("move", Qt.NoButton, Qt.RightButton, (400, 250), mods=Qt.AltModifier)
        self.assertLess(cam.pivot_distance(), d0)
        self.mouse("move", Qt.NoButton, Qt.RightButton, (400, 400), mods=Qt.AltModifier)
        self.assertGreater(cam.pivot_distance(), 0.0)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 400))

    def test_mmb_and_alt_mmb_pan(self):
        from PySide6.QtCore import Qt
        for mods in (Qt.NoModifier, Qt.AltModifier):
            self.w.camera.position = np.array([0.0, 0.0, 2.0])
            self.w.camera.set_pivot((10.0, 0.0, 2.0))
            self.mouse("press", Qt.MiddleButton, Qt.MiddleButton, (400, 300), mods=mods)
            self.mouse("move", Qt.NoButton, Qt.MiddleButton, (440, 300), mods=mods)
            self.assertGreater(self.w.camera.position[1], 0.0)                       # dragged right: camera moves left (+Y)
            self.assertAlmostEqual(self.w.camera.position[0], 0.0, places=9)
            self.mouse("move", Qt.NoButton, Qt.MiddleButton, (440, 340), mods=mods)
            self.assertGreater(self.w.camera.position[2], 2.0)                       # dragged down: the scene follows the cursor, camera rises
            self.mouse("release", Qt.MiddleButton, Qt.NoButton, (440, 340))

    def test_lmb_drag_yaws_and_moves_forward_without_selecting(self):
        from PySide6.QtCore import Qt
        got = []
        self.w.selectionChanged.connect(got.append)
        cam = self.w.camera
        self.mouse("press", Qt.LeftButton, Qt.LeftButton, (400, 300))
        self.mouse("move", Qt.NoButton, Qt.LeftButton, (400, 270))                   # past the threshold, drag up: forward
        self.assertGreater(cam.position[0], 0.0)
        yaw = cam.yaw
        self.mouse("move", Qt.NoButton, Qt.LeftButton, (430, 270))
        self.assertLess(cam.yaw, yaw)
        self.mouse("release", Qt.LeftButton, Qt.NoButton, (430, 270))
        self.assertEqual(got, [])                                                    # a drag is not a click

    # -- hotkeys ------------------------------------------------------------------------------------------------------
    def test_bookmarks_ctrl_store_digit_jump(self):
        from PySide6.QtCore import Qt
        self.w.camera.position = np.array([3.0, 4.0, 5.0])
        self.key("press", Qt.Key_3, Qt.ControlModifier)
        self.w.camera.position = np.array([0.0, 0.0, 0.0])
        self.key("press", Qt.Key_3)
        np.testing.assert_allclose(self.w.camera.position, [3, 4, 5])

    def test_g_b_toggle_and_f_frames_selection(self):
        from PySide6.QtCore import Qt
        self.assertFalse(self.w.game_view)
        self.key("press", Qt.Key_G)
        self.assertTrue(self.w.game_view)
        self.key("press", Qt.Key_G)
        self.assertFalse(self.w.game_view)
        self.key("press", Qt.Key_B)
        self.assertTrue(self.w.box_tool)
        self.key("press", Qt.Key_B)
        self.assertFalse(self.w.box_tool)
        if CATALOG is None:
            return
        self.w.set_catalog(CATALOG)
        self.w.set_entities([placed("pl:scenery:0", MARINE, (30, 10, 0)), placed("pl:scenery:1", MARINE, (-9, 2, 0))])
        self.w.camera.position = np.array([0.0, 0.0, 2.0])
        self.w.set_selection({"pl:scenery:0"})
        self.key("press", Qt.Key_F)
        for _ in range(40):
            self.w.advance(0.02)
        d = np.linalg.norm(self.w.camera.position - np.array([30, 10, 0.3]))
        self.assertLess(d, 6.0)                                                      # framed close to the marine
        np.testing.assert_allclose(self.w.camera.pivot[:2], [30, 10], atol=1.0)      # and it is the orbit pivot now
        self.key("press", Qt.Key_Home)
        for _ in range(40):
            self.w.advance(0.02)
        self.assertGreater(np.linalg.norm(self.w.camera.position - np.array([30, 10, 0.3])), 6.0)

    def test_hotkey_method_is_the_one_the_key_events_use(self):
        # the window forwards keys pressed in the outliner to Viewport.hotkey(): same command table, same signals
        from PySide6.QtCore import Qt
        seen = {"game": [], "labels": [], "box": [], "frame": 0}
        self.w.gameViewChanged.connect(seen["game"].append)
        self.w.labelsModeChanged.connect(seen["labels"].append)
        self.w.boxToolChanged.connect(seen["box"].append)
        self.w.frameFailed.connect(lambda: seen.__setitem__("frame", seen["frame"] + 1))
        self.assertTrue(self.w.hotkey(Qt.Key_G))
        self.assertTrue(self.w.hotkey(Qt.Key_G))
        self.assertEqual(seen["game"], [True, False])
        self.assertTrue(self.w.hotkey(Qt.Key_L))
        self.assertTrue(self.w.hotkey(Qt.Key_L))
        self.assertTrue(self.w.hotkey(Qt.Key_L))
        self.assertEqual(seen["labels"], ["all", "off", "selected"])                # selected -> all -> off -> selected
        self.assertTrue(self.w.hotkey(Qt.Key_B))
        self.assertEqual(seen["box"], [True])
        self.assertTrue(self.w.hotkey(Qt.Key_B))
        self.w.set_selection(set())
        self.assertTrue(self.w.hotkey(Qt.Key_F))                                     # nothing selected: F says so, does not move
        self.assertEqual(seen["frame"], 1)
        self.assertFalse(self.w.hotkey(Qt.Key_F, Qt.ControlModifier))                # Ctrl+F is not a viewport command
        self.assertFalse(self.w.hotkey(Qt.Key_Z))

    def test_set_game_view_is_one_switch_for_g_and_the_menu(self):
        from PySide6.QtCore import Qt
        got = []
        self.w.gameViewChanged.connect(got.append)
        self.key("press", Qt.Key_G)
        self.assertTrue(self.w.game_view)
        self.w.set_game_view(False)                                                  # what the View > Game view item calls
        self.assertFalse(self.w.game_view)
        self.w.set_game_view(False)                                                  # no change, no signal
        self.assertEqual(got, [True, False])

    def test_hotkeys_need_focus_not_just_events(self):
        # the widget takes focus on every mouse press and only has hotkeys while focused (ClickFocus policy)
        from PySide6.QtCore import Qt
        self.assertEqual(self.w.focusPolicy(), Qt.ClickFocus)
        self.assertTrue(self.w.hasMouseTracking())

    def test_focus_loss_ends_fly_and_clears_keys(self):
        from PySide6.QtCore import QEvent, Qt
        from PySide6.QtGui import QFocusEvent
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.key("press", Qt.Key_W)
        self.app.sendEvent(self.w, QFocusEvent(QEvent.FocusOut))
        self.assertFalse(self.w._flying)
        self.assertFalse(self.w._keys)

    def test_the_frame_timer_runs_only_while_flying_or_animating(self):
        from PySide6.QtCore import Qt
        self.assertFalse(self.w._timer.isActive())                                   # idle: redraw on demand only
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.assertTrue(self.w._timer.isActive())                                    # flying: ~60 Hz
        self.assertLessEqual(self.w._timer.interval(), 17)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))
        self.w.advance(0.016)
        self.assertFalse(self.w._timer.isActive())

    def test_second_button_while_flying_is_ignored(self):
        from PySide6.QtCore import Qt
        got = []
        self.w.selectionChanged.connect(got.append)
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.mouse("press", Qt.LeftButton, Qt.LeftButton | Qt.RightButton, (400, 300))
        self.mouse("release", Qt.LeftButton, Qt.RightButton, (400, 300))
        self.assertEqual(got, [])
        self.assertTrue(self.w._flying)
        self.mouse("release", Qt.RightButton, Qt.NoButton, (400, 300))

    def test_pilot_mode_ignores_navigation(self):
        from PySide6.QtCore import Qt
        from tools.mapeditor.timeline import CameraState
        st = CameraState((1.0, 2.0, 3.0), 0.5, 0.1, 0.0, math.radians(70), 0, 0)
        self.w.look_through(st)
        before = self.w.camera.position.copy()
        self.mouse("press", Qt.RightButton, Qt.RightButton, (400, 300))
        self.assertFalse(self.w._flying)
        self.wheel(+2)
        np.testing.assert_allclose(self.w.camera.position, before)
        np.testing.assert_allclose(self.w._pilot_cam.position, (1.0, 2.0, 3.0))
        self.w.look_through(None)

    def test_state_roundtrip_and_status_signals(self):
        msgs = []
        self.w.statusMessage.connect(msgs.append)
        self.w.camera.position = np.array([7.0, 8.0, 9.0])
        s = self.w.camera_state()
        self.w.camera.position = np.array([0.0, 0.0, 0.0])
        self.w.set_camera_state(s)
        np.testing.assert_allclose(self.w.camera.position, [7, 8, 9])


class WidgetPicking(unittest.TestCase):
    """The live widget with a real GL context: click, Ctrl/Shift, empty click, marquee, double click, hover signals."""

    @classmethod
    def setUpClass(cls):
        if CATALOG is None:
            raise unittest.SkipTest("assets_build/a10 not built")
        try:
            cls.app = _app()
        except Exception as exc:  # noqa: BLE001
            raise unittest.SkipTest(f"no Qt application: {exc}")
        from tools.mapeditor.viewport import ViewportWidget
        cls.w = ViewportWidget(catalog=CATALOG)
        cls.w.resize(640, 480)
        cls.w.move(40, 40)
        cls.w.show()
        end = time.time() + 3.0
        while time.time() < end and not cls.w.isValid():
            cls.app.processEvents()
        for _ in range(20):
            cls.app.processEvents()
        if not cls.w.isValid():
            cls.w.close()
            raise unittest.SkipTest("the OpenGL widget could not be created (no GL driver)")

    @classmethod
    def tearDownClass(cls):
        if hasattr(cls, "w"):
            cls.w.close()
            cls.w.deleteLater()

    def setUp(self):
        w = self.w
        ents = [placed("pl:scenery:0", MARINE, (0, 1.0, 0)), placed("pl:scenery:1", MARINE, (0, -1.0, 0)),
                placed("pl:scenery:2", MARINE, (0, 2.9, 0))]
        w.set_entities(ents)
        w.set_environment(None)
        w.set_selection(set())
        w.camera.position = np.array([6.0, 0.0, 1.2])
        w.camera.yaw, w.camera.pitch = math.pi, -0.05
        w.camera.fov = math.radians(60)
        w._warp_cursor = lambda p: None
        self.events = []
        w.selectionChanged.connect(self.events.append)
        self.app.processEvents()

    def tearDown(self):
        try:
            self.w.selectionChanged.disconnect()
        except Exception:  # noqa: BLE001
            pass

    def at(self, y, z=0.35):
        w = self.w
        vp = w.camera.view_projection(w.width() / w.height()).astype(np.float64) if False else None
        cam = w.camera
        cam.set_viewport(w.width() * w.devicePixelRatioF(), w.height() * w.devicePixelRatioF())
        vp = cam.view_projection(cam.aspect).astype(np.float64)
        p = G.project_points(vp, [(0, y, z)], w.width(), w.height())[0]
        return float(p[0]), float(p[1])

    def mouse(self, kind, pos, button, buttons, mods=None):
        from PySide6.QtCore import QEvent, QPointF, Qt
        from PySide6.QtGui import QMouseEvent
        t = {"press": QEvent.MouseButtonPress, "release": QEvent.MouseButtonRelease, "move": QEvent.MouseMove,
             "dbl": QEvent.MouseButtonDblClick}[kind]
        ev = QMouseEvent(t, QPointF(*pos), QPointF(*pos), button, buttons, mods or Qt.NoModifier)
        self.app.sendEvent(self.w, ev)

    def click(self, pos, mods=None):
        from PySide6.QtCore import Qt
        self.mouse("press", pos, Qt.LeftButton, Qt.LeftButton, mods)
        self.mouse("release", pos, Qt.LeftButton, Qt.NoButton, mods)

    def test_click_selects_replaces_toggles_adds_and_clears(self):
        from PySide6.QtCore import Qt
        a, b = self.at(1.0), self.at(-1.0)
        self.click(a)
        self.assertEqual(self.w.selection(), {"pl:scenery:0"})
        self.assertEqual(self.events[-1], {"pl:scenery:0"})
        self.click(b)
        self.assertEqual(self.w.selection(), {"pl:scenery:1"})                       # replace
        self.click(a, Qt.ShiftModifier)
        self.assertEqual(self.w.selection(), {"pl:scenery:0", "pl:scenery:1"})       # add
        self.click(a, Qt.ControlModifier)
        self.assertEqual(self.w.selection(), {"pl:scenery:1"})                       # toggle off
        self.click(a, Qt.ControlModifier)
        self.assertEqual(self.w.selection(), {"pl:scenery:0", "pl:scenery:1"})       # toggle on
        n = len(self.events)
        self.click((320, 8))                                                         # sky
        self.assertEqual(self.w.selection(), set())
        self.assertEqual(len(self.events), n + 1)
        self.click((320, 8))
        self.assertEqual(len(self.events), n + 1, "no signal when nothing changed")

    def test_set_selection_is_silent(self):
        self.w.set_selection({"pl:scenery:2"})
        self.assertEqual(self.events, [])
        self.assertEqual(self.w.selection(), {"pl:scenery:2"})

    def test_ctrl_alt_drag_marquee_and_shift_adds(self):
        from PySide6.QtCore import Qt
        x0, y0 = self.at(1.7, 1.2)
        x1, y1 = self.at(-1.7, -0.1)
        mods = Qt.ControlModifier | Qt.AltModifier
        self.mouse("press", (x0, y0), Qt.LeftButton, Qt.LeftButton, mods)
        self.mouse("move", (x1, y1), Qt.NoButton, Qt.LeftButton, mods)
        self.mouse("release", (x1, y1), Qt.LeftButton, Qt.NoButton, mods)
        self.assertEqual(self.w.selection(), {"pl:scenery:0", "pl:scenery:1"})
        # Shift adds the third one on top
        x2, y2 = self.at(3.3, 1.2)
        x3, y3 = self.at(2.3, -0.1)
        self.mouse("press", (x2, y2), Qt.LeftButton, Qt.LeftButton, mods | Qt.ShiftModifier)
        self.mouse("move", (x3, y3), Qt.NoButton, Qt.LeftButton, mods | Qt.ShiftModifier)
        self.mouse("release", (x3, y3), Qt.LeftButton, Qt.NoButton, mods | Qt.ShiftModifier)
        self.assertEqual(self.w.selection(), {"pl:scenery:0", "pl:scenery:1", "pl:scenery:2"})

    def test_box_tool_plain_drag_marquees(self):
        from PySide6.QtCore import Qt
        self.w._box_tool = True
        try:
            x0, y0 = self.at(1.7, 1.2)
            x1, y1 = self.at(0.2, -0.1)
            self.mouse("press", (x0, y0), Qt.LeftButton, Qt.LeftButton)
            self.mouse("move", (x1, y1), Qt.NoButton, Qt.LeftButton)
            self.mouse("release", (x1, y1), Qt.LeftButton, Qt.NoButton)
            self.assertEqual(self.w.selection(), {"pl:scenery:0"})
        finally:
            self.w._box_tool = False

    def test_double_click_frames_the_entity_and_signals(self):
        from PySide6.QtCore import Qt
        keys = []
        self.w.entityDoubleClicked.connect(keys.append)
        p = self.at(2.9)
        self.mouse("dbl", p, Qt.LeftButton, Qt.LeftButton)
        self.mouse("release", p, Qt.LeftButton, Qt.NoButton)
        self.assertEqual(keys, ["pl:scenery:2"])
        for _ in range(40):
            self.w.advance(0.02)
        self.assertLess(np.linalg.norm(self.w.camera.position - np.array([0, 2.9, 0.3])), 5.0)
        self.w.entityDoubleClicked.disconnect()

    def test_grab_png_writes_the_view(self):
        out = Path(OUT or os.environ.get("TEMP", ".")) / "widget_grab.png"
        self.assertTrue(self.w.grab_png(out))
        self.assertGreater(out.stat().st_size, 2000)

    def test_look_through_letterboxes(self):
        from tools.mapeditor.timeline import CameraState
        st = CameraState((6.0, 0.0, 1.2), 3.14159, 0.0, 0.0, math.radians(60), 0, 0)
        self.w.resize(800, 480)
        self.w.look_through(st)
        self.app.processEvents()
        img = self.w.grabFramebuffer()
        self.assertFalse(img.isNull())
        w, h = img.width(), img.height()
        # the bars left and right of the 4:3 picture are black
        self.assertEqual(img.pixelColor(2, h // 2).red(), 0)
        self.assertEqual(img.pixelColor(w - 3, h // 2).red(), 0)
        self.assertGreater(img.pixelColor(w // 2, h // 4).blue(), 0)
        self.w.look_through(None)
        self.w.resize(640, 480)


if __name__ == "__main__":
    unittest.main()
