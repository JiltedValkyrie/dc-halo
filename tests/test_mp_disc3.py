"""MULTIPLAYER S4 integration (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the MP map set's bake steps (build_map.steps), the mp-nav step's
--map paths (mp_nav_bake.map_paths), the staged files (build_map.stage_map) and disc 3 (tools/stage_discs.py). Synthetic folders only: no bake, no ISO."""
import inspect
import os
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


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
def tree(base, names):
    for n in names:
        (base / n).parent.mkdir(parents=True, exist_ok=True)
        (base / n).write_bytes(b"x" * 64)


@unittest.skipUnless(INVADER, invader_defs.REASON)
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
            self.assertGreater(order.index("mp-nav"), order.index("object-collision"), name)
            self.assertGreater(order.index("mp-nav"), order.index("placements"), name)
            self.assertGreater(order.index("mp-nav"), order.index("netgame"), name)
            t = build_map.steps(name)
            self.assertEqual(t["netgame"], ["tools/assets/export_netgame.py", name, f"assets_build/{name}/mpgame.bin"])
            self.assertEqual(t["mp-nav"], ["tools/assets/mp_nav_bake.py", "--map", name])

    def test_campaign_maps_have_no_mp_steps(self):
        for name in ("a30", "b30", "c10"):
            self.assertFalse(set(mp_maps.MP_STEPS) & set(build_map.steps(name)), name)

    def test_stage_map_copies_the_mp_files(self):
        self.assertIn("for f in staged_files():", inspect.getsource(build_map.stage_map))
        names = build_map.staged_files()
        for f in ("mpgame.bin", "mpnav.bin", "mpgame_midship.bin", "mpnav_midship.bin"):
            self.assertIn(f, names)
        for h2 in mp_maps.MP_VEHICLE_ARENAS:   # the arena's own weapons and hulls (map_mp_t arena)
            for f in (f"weapons_{h2}.bin", f"vehcoll_{h2}.pak", f"vehfeat_{h2}.pak"):
                self.assertIn(f, names)

    def test_hosted_h2_steps(self):   # S4b: MIDSHIP, LOCKOUT and IVORY TOWER in hangemhigh
        self.assertEqual(mp_maps.MP_H2_RETAIL, {"midship": "hangemhigh", "lockout": "hangemhigh", "cyclotron": "hangemhigh", "zanzibar": "bloodgulch",
                                                 "foundation": "hangemhigh", "colossus": "hangemhigh", "burial_mounds": "bloodgulch", "ascension": "hangemhigh"})
        self.assertEqual(list(mp_maps.MP_H2_HOSTED)[:len(mp_maps.MP_H2_RETAIL)], list(mp_maps.MP_H2_RETAIL))   # then the extracted Map Pack maps (#589)
        self.assertTrue(set(mp_maps.MP_H2_HOSTED) <= set(mp_maps.MP_H2_ALL))
        t = build_map.steps("hangemhigh")
        later = {**mp_maps.MP_H2_PACK, **mp_maps.MP_H2_RETAIL2}   # the Map Pack (#589) and #594 maps' steps come after the first retail ones
        order = [s for s in t if not any(s.endswith("-" + p) for p in later)]
        # after the host's own; the turret import last
        self.assertEqual(order[-8:], ["netgame-foundation", "mp-nav-foundation",
                                      "vehicles-foundation", "netgame-colossus", "mp-nav-colossus",
                                      "netgame-ascension", "mp-nav-ascension", "vehicle-imports"])
        for h2, host in mp_maps.MP_H2_HOSTED.items():
            ts = build_map.steps(host)
            self.assertEqual(ts[f"netgame-{h2}"], ["tools/assets/export_netgame_h2.py", h2, f"assets_build/{host}/mpgame_{h2}.bin"])
            self.assertEqual(ts[f"mp-nav-{h2}"], ["tools/assets/mp_nav_bake.py", "--map", host, "--arena", h2])
        self.assertNotIn("netgame-midship", build_map.steps("bloodgulch"))
        self.assertEqual(list(build_map.steps("bloodgulch"))[-1], "vehicle-imports")
        self.assertEqual([s for s in build_map.steps("bloodgulch") if not any(s.endswith("-" + p) for p in later)][-7:], ["netgame-zanzibar", "mp-nav-zanzibar", "vehicles-zanzibar", "netgame-burial_mounds", "mp-nav-burial_mounds", "vehicles-burial_mounds",
                                                                    "vehicle-imports"])   # Zanzibar (#52): the Halo 2 map hosted in Blood Gulch (vehicles.bin, vehicle audio); vehicle-imports last (mp_banshee.py, after every vehicles-<arena> step)


@unittest.skipUnless(INVADER, invader_defs.REASON)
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
        self.assertEqual((dcc, game, out), (Path("X/h2/midship/midship.objects.dcc"), Path("X/hangemhigh/mpgame_midship.bin"), Path("X/hangemhigh/mpnav_midship.bin")))   # #499: the staged collision (the objects variant's)
        self.assertEqual(mp_nav_bake.map_paths("hangemhigh", "X", arena="lockout")[0], Path("X/h2/lockout/lockout.objects.dcc"))   # every arena stages its objects variant (2026-12-10)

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


@unittest.skipUnless(INVADER, invader_defs.REASON)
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
            want3 = {"/" + n for n in mp} | {"/" + n for n in ROOT_FILES if stage_discs.root_on_disc(n, 3)} | {"/image.bin"}   # the release marker (F15.content)
            self.assertEqual(set(p[3]), want3)
            self.assertNotIn("/gallery_night.dcm", p[3])      # disc 1's song
            self.assertIn("/credits.dcm", p[3])               # the roll plays the same song on every disc (her order 2026-11-27)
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


@unittest.skipUnless(INVADER, invader_defs.REASON)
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
        self.assertEqual(v[23], ew.NO_DEF)   # ai_trigger NONE: no campaign actor fire
        f = struct.unpack(ew.AIFIRE, aifire)
        self.assertEqual((f[0], f[1], f[3]), (0, 1, actor_kinds.GP_MARINE))   # firing tag 0, body cyborg_mp, marine kind
        self.assertEqual((f[7], f[8]), (75.0, 75.0))
        self.assertEqual(f[-4], 0xFF)   # no defense row
        self.assertEqual(info["path"], "(multiplayer bot)")

    def test_gate_is_mp_body(self):
        import export_weapons as ew
        src = inspect.getsource(ew.build)
        self.assertIn("if mp_body != NO_DEF:   # MULTIPLAYER: the bots' variant row first", src)   # a solo scenario: no row (weapons.bin byte for byte, a30 checked 2026-11-03)


class _Ref:   # a halotags dependency stand-in: .tag.index / .tag.node
    def __init__(self, index, node=None):
        self.tag = type("T", (), {"index": index, "node": node})()


class _Map:
    def __init__(self, info):
        self.info = info

    def find(self, cls):
        return [type("N", (), {"node": {"multiplayer information": self.info}})()] if cls == "matg" else []


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MpPlayerUnitPairs(unittest.TestCase):
    """mp_anims.mp_player_unit_pairs (MP bake 2026-11-03: Hang 'Em High's empty biped palette left the cyborg model without its rig map)."""

    def setUp(self):
        import mp_anims
        self.pairs = mp_anims.mp_player_unit_pairs
        unit = {"model": _Ref(1176), "animation graph": _Ref(1185)}
        self.map = _Map([{"unit": _Ref(1175, unit)}])

    def test_multiplayer_scenario_pairs_the_unit(self):
        self.assertEqual(self.pairs(self.map, {"type": 1}), {1176: 1185})

    def test_solo_scenario_adds_nothing(self):
        self.assertEqual(self.pairs(self.map, {"type": 0}), {})   # every campaign anims.pak byte for byte

    def test_no_unit_no_pair(self):
        self.assertEqual(self.pairs(_Map([]), {"type": 1}), {})
        self.assertEqual(self.pairs(_Map([{"unit": None}]), {"type": 1}), {})

    def test_palette_pair_wins(self):
        import mp_anims
        placed = mp_anims.with_pairs({151: 999, 1176: 1185}, lambda scn: {151: 160})
        self.assertEqual(placed(None), {151: 160, 1176: 1185})   # setdefault: Blood Gulch's palette pair kept

    def test_mp_maps_only_run_it_and_convert_anims_is_untouched(self):
        for name in mp_maps.MP_MAPS:
            self.assertEqual(build_map.steps(name)["anims"][0], "tools/assets/mp_anims.py")
        for name in build_map.BUILDABLE:
            self.assertEqual(build_map.steps(name)["anims"][0], "tools/assets/convert_anims.py", name)
        import convert_anims
        self.assertNotIn("mp_player_unit_pairs", inspect.getsource(convert_anims))   # a gallery input (GALLERY_SOURCES): byte-untouched
        import verify_build_inputs as vbi
        self.assertNotIn("tools/assets/mp_anims.py", vbi.GALLERY_SOURCES)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MpPlayerUnitPairsRetail(unittest.TestCase):
    """mp_anims.mp_player_unit_pairs on her retail maps (HALO_XISO in config/config.local; skipped without it or the invader defs). Solo scenarios give {} (and the
    campaign maps never run mp_anims: their anims step is convert_anims.py, untouched). Blood Gulch's pair is
    already in its biped palette (its anims.pak unchanged); Hang 'Em High's is the missing rig map (OpenCE game/players.c:1448-1454 player_spawn, the game engine unit pick)."""

    def setUp(self):
        cfg = ROOT / "config/config.local"
        xiso = next((l.split("=", 1)[1].strip() for l in cfg.read_text(encoding="utf-8").splitlines() if l.startswith("HALO_XISO=")), "") if cfg.exists() else ""
        xiso = os.environ.get("HALO_XISO") or xiso
        if not xiso or not Path(xiso).exists():
            self.skipTest("needs HALO_XISO (config/config.local)")
        os.environ["HALO_XISO"] = xiso
        import halotags
        if not Path(halotags.DEFS).exists():
            self.skipTest("needs the invader tag definitions (third_party/invader)")
        import convert_anims
        import mp_anims
        self.ht, self.ca, self.ma = halotags, convert_anims, mp_anims

    def pairs(self, name):
        m = self.ht.load_map(name)
        scn = m.find("scnr")[0].node
        return self.ma.mp_player_unit_pairs(m, scn), self.ca.placed_biped_graphs(scn)

    def test_solo_maps_add_nothing(self):
        for name in ("a10", "a30", "c10"):
            with self.subTest(map=name):
                self.assertEqual(self.pairs(name)[0], {})

    def test_blood_gulch_already_paired(self):
        got, palette = self.pairs("bloodgulch")
        self.assertEqual(got, {151: 160})
        self.assertEqual(palette.get(151), 160)   # setdefault keeps it: Blood Gulch's anims.pak as before

    def test_hang_em_high_gets_the_rig_map(self):
        got, palette = self.pairs("hangemhigh")
        self.assertEqual(got, {1176: 1185})
        self.assertNotIn(1176, palette)   # the empty biped palette: before the fix no model map for the cyborg


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MpHostedArenaStage(unittest.TestCase):
    """MIDSHIP in hangemhigh (MP bake 2026-11-03): stage_map's bsp copy left midship.h2bm off the disc and level.c loaded a Halo 2 arena's textures in FIREFIGHT only."""

    def test_stage_map_stages_the_hosted_maps(self):
        self.assertIn("stage_mp_hosted(name, dst)", inspect.getsource(build_map.stage_map))

    def test_campaign_host_stages_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name in build_map.MAPS:
                self.assertEqual(build_map.stage_mp_hosted(name, Path(tmp)), [], name)

    def test_host_without_its_hosted_map_fails_the_stage(self):   # Senior 2026-11-03: raise, never print and go on
        old = build_map.B
        try:
            with tempfile.TemporaryDirectory() as tmp:
                build_map.B = Path(tmp)
                (Path(tmp) / "dst").mkdir()
                with self.assertRaises(SystemExit) as no_conversion:
                    build_map.stage_mp_hosted("hangemhigh", Path(tmp) / "dst")
                self.assertIn("not converted", str(no_conversion.exception))
                tree(Path(tmp), ["h2/midship/midship.dcb"])   # converted plain, no objects variant (#499: Midship stages its objects): refused with the command to run
                with self.assertRaises(SystemExit) as no_objects:
                    build_map.stage_mp_hosted("hangemhigh", Path(tmp) / "dst")
                self.assertIn("midship.objects.dcb is not converted", str(no_objects.exception))
                tree(Path(tmp), ["h2/midship/midship.objects.dcb"])   # converted, but no .dcc / .dcm / host bitmaps.pak: stage_h2_arena refuses
                with self.assertRaises(SystemExit) as bad_stage:
                    build_map.stage_mp_hosted("hangemhigh", Path(tmp) / "dst")
                self.assertIn("did not stage", str(bad_stage.exception))
        finally:
            build_map.B = old

    def test_hosted_map_gets_an_empty_placements_file(self):   # her b3 boot 2026-11-03: "Opening object placements /cd/hangemhigh/bsp/midship.pl" failed the load
        import stage_h2_arena
        old_b, old_stage = build_map.B, stage_h2_arena.stage
        try:
            with tempfile.TemporaryDirectory() as tmp:
                build_map.B = Path(tmp)
                tree(Path(tmp), [f"h2/{h2}/{h2}.dcb" for h2 in mp_maps.MP_H2_HOSTED] + [f"h2/{h2}/{h2}.objects.dcb" for h2 in mp_maps.MP_H2_OBJECTS])
                (Path(tmp) / "dst" / "bsp").mkdir(parents=True)
                staged = {}
                def fake_stage(src, host, name, force=False, objects=False):   # the arena's own files: stage_h2_arena's tests
                    staged[name] = objects
                    return {}
                stage_h2_arena.stage = fake_stage
                pack = [h2 for h2, host in mp_maps.MP_H2_PACK.items()
                        if host == "hangemhigh" and h2 in mp_maps.MP_H2_HOSTED]   # installed pack maps only
                hosted = ["midship", "lockout", "cyclotron", "foundation", "colossus", "ascension"]
                hosted += pack + ["h2_beavercreek"]
                self.assertEqual(build_map.stage_mp_hosted("hangemhigh", Path(tmp) / "dst"), hosted)
                self.assertEqual(staged, {h2: True for h2 in hosted})   # every arena stages its placed objects (2026-12-10)
                for h2 in hosted:   # hangemhigh's; Zanzibar and Burial Mounds are bloodgulch's
                    pl = (Path(tmp) / "dst" / "bsp" / f"{h2}.pl").read_bytes()
                    self.assertEqual(pl, b"DCPL\0\0\0\0", h2)   # level.c load_models: 'DCPL', 0 rows, size 8 + 0 x PL_ROW_BYTES
        finally:
            build_map.B, stage_h2_arena.stage = old_b, old_stage

    def test_level_needs_the_pl_outside_firefight(self):   # why the stage writes it: FIREFIGHT's arenas skip the .pl, a match opens it
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = src[src.index("static int load_models(const char *name) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if (firefight_mode) {   /* no .pl", body)
        self.assertIn('snprintf(path, sizeof(path), "%s/bsp/%s.pl", map_root(), name);', body)

    def test_verify_mirror_and_disc_check(self):
        import verify_build_inputs as v
        self.assertEqual(v.MP_H2_HOSTED, mp_maps.MP_H2_HOSTED)
        self.assertEqual(v.MP_H2_OBJECTS, mp_maps.MP_H2_OBJECTS)
        import stage_h2_arena
        self.assertEqual(set(v.MP_HOSTED_BSP_FILES), set(stage_h2_arena.BSP_SUFFIXES) | {".dcm", ".h2bm", ".pl"})
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp)
            tree(disc, ["hangemhigh/mpgame.bin"] + [f"hangemhigh/bsp/{h2}{s}" for h2 in v.MP_H2_HOSTED for s in v.MP_HOSTED_BSP_FILES if s != ".pl"])
            tree(disc, [f"hangemhigh/mp{k}_{h2}.bin" for h2 in v.MP_H2_HOSTED if v.MP_H2_HOSTED[h2] == "hangemhigh" for k in ("game", "nav")])
            tree(disc, [f"hangemhigh/vehicles_{h2}.bin" for h2 in v.MP_H2_VEHICLES
                        if v.MP_H2_HOSTED.get(h2) == "hangemhigh"])
            tree(disc, [f"hangemhigh/h2guns_{h2}.pak"
                        for h2, host in v.MP_H2_HOSTED.items() if host == "hangemhigh"])
            for h2 in [h for h, host in v.MP_H2_HOSTED.items() if host == "hangemhigh" and h != "midship"]:   # staged whole: only MIDSHIP's .pl is missing
                (disc / "hangemhigh" / "bsp" / f"{h2}.pl").write_bytes(b"DCPL\0\0\0\0")
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertTrue(any("midship.pl" in b and b.startswith("multiplayer:") for b in bad), bad)
            (disc / "hangemhigh" / "bsp" / "midship.pl").write_bytes(b"DCPL\0\0\0\0")
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertFalse([b for b in bad if b.startswith("multiplayer:")], bad)
            (disc / "hangemhigh" / "bsp" / "midship.pl").write_bytes(b"DCPL\1\0\0\0" + bytes(5))
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertTrue(any("48-byte rows" in b for b in bad), bad)
            (disc / "hangemhigh" / "bsp" / "midship.pl").write_bytes(b"DCPL\0\0\0\0")
            (disc / "hangemhigh" / "mpnav_lockout.bin").unlink()   # a hosted map without its bot graph does not ship (Zanzibar, #52)
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertTrue(any("mpnav_lockout.bin" in b and b.startswith("multiplayer:") for b in bad), bad)
            (disc / "hangemhigh" / "h2guns_cyclotron.pak").unlink()   # guns on: no pak, no ship
            from unittest import mock
            with mock.patch.object(v, "h2_guns_on", return_value=True):
                bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertTrue(any("h2guns_cyclotron.pak" in b for b in bad), bad)
            with mock.patch.object(v, "h2_guns_on", return_value=False):   # guns off: no pak wanted
                bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertFalse([b for b in bad if "h2guns_" in b], bad)

    def test_level_loads_the_h2_textures_in_a_match(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = src[src.index("static void h2_arena_textures_prepare(const char *name) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("#if DCE_MULTIPLAYER\n", body)   # the campaign ELF keeps its line (level.o byte-identical)
        self.assertIn("if (!((firefight_mode && ff_world.bsp) || mp_mode) || h2_pak_file) return;", body)
        self.assertIn("#else\n    if (!firefight_mode || !ff_world.bsp || h2_pak_file) return;\n#endif", body)
