"""MULTIPLAYER S4 integration (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the MP map set's bake steps (build_map.steps), the mp-nav step's
--map paths (mp_nav_bake.map_paths), the staged files (build_map.stage_map) and disc 3 (tools/stage_discs.py). Synthetic folders only: no bake, no ISO."""
import inspect
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import mp_maps  # noqa: E402
import mp_nav_bake  # noqa: E402
import stage_discs  # noqa: E402


def tree(base, names):
    for n in names:
        (base / n).parent.mkdir(parents=True, exist_ok=True)
        (base / n).write_bytes(b"x" * 64)


class MpSteps(unittest.TestCase):
    def test_mp_maps_stay_out_of_the_campaign_set(self):
        # MAPS drives BUILDABLE, --all and the map.c agreement: the MP maps are their own set, on their own disc.
        self.assertFalse(set(mp_maps.MP_MAPS) & set(build_map.MAPS))
        self.assertFalse(set(mp_maps.MP_MAPS) & set(build_map.BUILDABLE))
        self.assertEqual(set(mp_maps.MP_MAPS.values()), {mp_maps.DISC_MP})
        self.assertNotIn(mp_maps.DISC_MP, set(build_map.MAPS.values()))

    def test_mp_steps_order(self):
        for name in mp_maps.MP_MAPS:
            order = list(build_map.steps(name))
            self.assertEqual(order.index("netgame"), order.index("map-info") + 1, name)
            self.assertGreater(order.index("mp-nav"), order.index("collision"), name)
            self.assertGreater(order.index("mp-nav"), order.index("netgame"), name)
            t = build_map.steps(name)
            self.assertEqual(t["netgame"], ["tools/assets/export_netgame.py", name, f"assets_build/{name}/mpgame.bin"])
            self.assertEqual(t["mp-nav"], ["tools/assets/mp_nav_bake.py", "--map", name])

    def test_campaign_maps_have_no_mp_steps(self):
        for name in ("a30", "b30", "c10"):
            self.assertFalse(set(mp_maps.MP_STEPS) & set(build_map.steps(name)), name)

    def test_stage_map_copies_the_mp_files(self):
        src = inspect.getsource(build_map.stage_map)
        for f in ("mpgame.bin", "mpnav.bin"):
            self.assertIn(f'"{f}"', src)
        self.assertIn('f"mp{k}_{h2}.bin" for h2 in mp_maps.MP_H2_HOSTED', src)   # a hosted Halo 2 map's rows (mpgame_midship.bin, mpnav_midship.bin)

    def test_hosted_h2_steps(self):   # S4b: MIDSHIP in hangemhigh
        self.assertEqual(mp_maps.MP_H2_HOSTED, {"midship": "hangemhigh"})
        t = build_map.steps("hangemhigh")
        order = list(t)
        self.assertEqual(order[-2:], ["netgame-midship", "mp-nav-midship"])   # after the host's own steps
        self.assertEqual(t["netgame-midship"], ["tools/assets/export_netgame_h2.py", "midship", "assets_build/hangemhigh/mpgame_midship.bin"])
        self.assertEqual(t["mp-nav-midship"], ["tools/assets/mp_nav_bake.py", "--map", "hangemhigh", "--arena", "midship"])
        self.assertNotIn("netgame-midship", build_map.steps("bloodgulch"))


class MpNavMapPaths(unittest.TestCase):
    def test_one_bsp(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            tree(t, ["bloodgulch/bsp/bloodgulch.dcc", "bloodgulch/bsp/bloodgulch.dcb", "bloodgulch/mpgame.bin"])
            dcc, game, out = mp_nav_bake.map_paths("bloodgulch", t)
            self.assertEqual((dcc.name, game.name, out.name), ("bloodgulch.dcc", "mpgame.bin", "mpnav.bin"))
            self.assertEqual(out.parent, t / "bloodgulch")

    def test_hosted_arena(self):
        dcc, game, out = mp_nav_bake.map_paths("hangemhigh", "X", arena="midship")
        self.assertEqual((dcc, game, out), (Path("X/h2/midship/midship.dcc"), Path("X/hangemhigh/mpgame_midship.bin"), Path("X/hangemhigh/mpnav_midship.bin")))

    def test_not_one_bsp_is_an_error(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "hangemhigh" / "bsp").mkdir(parents=True)
            with self.assertRaises(SystemExit):
                mp_nav_bake.map_paths("hangemhigh", t)
            tree(t, ["hangemhigh/bsp/a.dcc", "hangemhigh/bsp/b.dcc"])
            with self.assertRaises(SystemExit):
                mp_nav_bake.map_paths("hangemhigh", t)


ROOT_FILES = ["music.dat", "scene.bin", "gallery.pak", "gallery_night.dcm", "credits.dcm", "dce_outpost_opening.dcm", "dce_05_song.dcm"]
CAMPAIGN = ["a10/map.bin", "b30/map.bin", "c10/map.bin", "ffmusic/music.bin"]


class Disc3(unittest.TestCase):
    def test_no_mp_map_no_disc3(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "disc"
            tree(src, ROOT_FILES + CAMPAIGN)
            self.assertEqual(stage_discs.release_discs(src), (1, 2))
            self.assertEqual(set(stage_discs.plan(src)), {0, 1, 2})
            made = stage_discs.stage(src, Path(t) / "out")
            self.assertEqual(set(made), {1, 2})
            self.assertFalse((Path(t) / "out" / "disc3").exists())

    def test_disc3_holds_the_mp_maps_and_the_shared_root_files(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "disc"
            mp = ["bloodgulch/map.bin", "bloodgulch/mpgame.bin", "bloodgulch/mpnav.bin", "bloodgulch/bsp/bloodgulch.dcc", "hangemhigh/map.bin"]
            tree(src, ROOT_FILES + CAMPAIGN + mp)
            p = stage_discs.plan(src)
            self.assertEqual(set(p), {0, 1, 2, 3})
            want3 = {"/" + n for n in mp} | {"/" + n for n in ROOT_FILES if stage_discs.root_on_disc(n, 3)}
            self.assertEqual(set(p[3]), want3)
            self.assertNotIn("/gallery_night.dcm", p[3])      # disc 1's song
            self.assertNotIn("/credits.dcm", p[3])            # disc 2's songs
            self.assertIn("/dce_outpost_opening.dcm", p[3])   # 0 = every disc
            for disc in (1, 2):
                self.assertFalse({k for k in p[disc] if k.startswith(("/bloodgulch/", "/hangemhigh/"))}, disc)
            self.assertTrue(set(p[0]) >= {"/" + n for n in mp})   # the single image holds every map
            made = stage_discs.stage(src, Path(t) / "out")
            self.assertEqual(set(made), {1, 2, 3})
            folder = Path(t) / "out" / "disc3"
            got = {"/" + q.relative_to(folder).as_posix() for q in folder.rglob("*") if q.is_file()}
            self.assertEqual(got, want3)
            self.assertFalse((folder / "ffmusic").exists())
            self.assertFalse((folder / "a10").exists())

    def test_existing_disc3_is_refused(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "disc"
            tree(src, ROOT_FILES + CAMPAIGN + ["bloodgulch/map.bin"])
            (Path(t) / "out" / "disc3").mkdir(parents=True)
            with self.assertRaises(ValueError):
                stage_discs.stage(src, Path(t) / "out")
            self.assertFalse((Path(t) / "out" / "disc1").exists())   # refused before any copy

    def test_stage_exec_image(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            with self.assertRaises(ValueError):
                stage_discs.stage_exec_image(t, "MP.BIN", b"\0" * 33)   # arch_exec copies words: a 32 B multiple only
            with self.assertRaises(ValueError):
                stage_discs.stage_exec_image(t, "MP.BIN", b"")
            self.assertFalse((t / "MP.BIN").exists())
            self.assertEqual(stage_discs.stage_exec_image(t, "MP.BIN", b"\1" * 64), 64)
            with self.assertRaises(ValueError):
                stage_discs.stage_exec_image(t, "MP.BIN", b"\2" * 64)   # nothing is overwritten
            self.assertEqual((t / "MP.BIN").read_bytes(), b"\1" * 64)


if __name__ == "__main__":
    unittest.main()


class MpBotRows(unittest.TestCase):
    """S5b bot actor as DATA (Lead ruling 2026-11-03 A1): export_weapons.mp_bot_rows, one synthetic variant row per MP weapons.bin, gameplay.c untouched.
    The loader side runs in tests/mp_bot_actor_test.c on a built MP weapons.bin (test_mp_engine.MpEngineHost.test_bot_actor)."""

    def test_rows(self):
        import struct
        import export_weapons as ew
        import actor_kinds

        class FakeBodies:
            infos = [dict(index=0, max_body=75.0, max_shield=75.0), dict(index=1, max_body=75.0, max_shield=75.0)]
        rows, info = ew.mp_bot_rows(1, FakeBodies())
        variant, aifire, appear, pick, percep = rows
        self.assertEqual([len(r) for r in rows], [struct.calcsize(f) for f in (ew.VARIANT, ew.AIFIRE, ew.APPEAR, ew.CCPICK, ew.PERCEP)])
        v = struct.unpack(ew.VARIANT, variant)
        self.assertEqual(v[0], ew.MP_BOT_VARIANT_TAG)
        self.assertEqual(v[0], 0)   # sorts first: variant index 0 (level: gameplay_set_actor_variant(slot, 0))
        self.assertEqual(v[1:6], (ew.NONE,) * 5)   # no actv, unit, weapon, grenade tag
        self.assertEqual((v[13], v[14]), (75.0, 75.0))
        self.assertEqual(v[22], ew.NO_DEF)   # ai_trigger NONE: no campaign actor fire
        f = struct.unpack(ew.AIFIRE, aifire)
        self.assertEqual((f[0], f[1], f[3]), (0, 1, actor_kinds.GP_MARINE))   # firing tag 0, body cyborg_mp, marine kind
        self.assertEqual((f[7], f[8]), (75.0, 75.0))
        self.assertEqual(f[-4], 0xFF)   # no defense row
        self.assertEqual(info["path"], "(multiplayer bot)")

    def test_gate_is_mp_body(self):
        import export_weapons as ew
        src = inspect.getsource(ew.build)
        self.assertIn("if mp_body != NO_DEF:   # MULTIPLAYER: the bots' variant row first", src)   # a solo scenario: no row (weapons.bin byte for byte, a30 checked 2026-11-03)
