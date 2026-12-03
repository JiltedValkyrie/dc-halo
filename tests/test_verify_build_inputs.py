"""tools/verify_build_inputs.py: the build's self-checks (docs/BUILD.md "Build self-checks"). A synthetic repo, assets_build and staged disc
in a temporary folder: the clean fixture passes, and each check refuses its own deliberately stale file with the map, the file and the fix.
Nothing here reads or writes the real assets_build."""
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import verify_build_inputs as vbi  # noqa: E402

OLD, NEW = time.time() - 7200, time.time() - 600   # sources made long ago, outputs after them
MAPS = ("a10", "b30", "c40")   # a10 + c40 hold Cortana, b30 + c40 copy the terminal, a10 has it natively; c40 is disc 2


def put(path: Path, data, t=None) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode())
    if t is not None:
        os.utime(path, (t, t))
    return path


def tagindex(rows) -> bytes:
    base = 8 + 12 * len(rows)
    table, names = bytearray(b"DCTI" + struct.pack("<I", len(rows))), bytearray()
    for cls, name in rows:
        table += struct.pack("<4sII", cls, base + len(names), 0)
        names += name.encode("latin-1") + b"\0"
    return bytes(table + names)


def simple_pak(magic: bytes, rows) -> bytes:
    head = 8 + 12 * len(rows)
    table, blobs = bytearray(magic + struct.pack("<I", len(rows))), bytearray()
    for key, blob in rows:
        table += struct.pack("<III", key, head + len(blobs), len(blob))
        blobs += blob
    return bytes(table + blobs)


def bitmaps_pak(tags) -> bytes:
    head = 8 + 32 * len(tags)
    table, blobs = bytearray(b"DCBM" + struct.pack("<I", len(tags))), bytearray()
    for t in tags:
        table += struct.pack("<IIIHHHBBBBH8x", t, head + len(blobs), 4, 2, 2, 2, 0, 0, 1, 0, 0)
        blobs += b"\1\2\3\4"
    return bytes(table + blobs)


def terminal_blob(shader_tag: int, bitmap_tag: int) -> bytes:
    """A DCMD blob as ff_terminal_model.tag_refs reads it: one shader (tag, base bitmap) at 96, no detail maps."""
    b = bytearray(128)
    b[:4] = b"DCMD"
    struct.pack_into("<H", b, 12, 1)    # header u16 #4: shader count
    struct.pack_into("<I", b, 52, 96)   # u32 #4 from 36: shader table offset
    struct.pack_into("<I", b, 96, shader_tag)
    struct.pack_into("<I", b, 104, bitmap_tag)
    return bytes(b)


def no_git_times():
    real = vbi.SourceTimes
    return lambda root, use_git=True: real(root, use_git=False)


class Fixture:
    """repo/ (sources), repo/assets_build (built maps), repo/assets_build/disc (staged, a copy) -- all current."""

    def __init__(self, tmp: Path):
        self.root = tmp / "repo"
        self.built = self.root / "assets_build"
        self.disc = self.built / "disc"
        r = self.root
        for rels in vbi.STEP_SOURCES.values():
            for rel in rels:
                put(r / rel, f"# {rel}\n", OLD)
        for rel in vbi.GALLERY_SOURCES:
            if rel != vbi.PACKAGE_REL:
                put(r / rel, f"# {rel}\n", OLD)
        put(r / "tools/assets/torch_bump.py", "MAPS = {}\n", OLD)   # the list torch_problems reads (an input of models and bitmaps): no listed map in the fixture
        put(r / "tools/assets/jiggle_weights.py", "VERSION = 1\n", OLD)
        put(self.disc / "devmode.bin", b"RELS" + b"\0" * 2044, OLD)   # the flag file every build carries: a release (tools/devmode.py)
        put(r / "tools/assets/body_weights.py", "VERSION = 2\n", OLD)
        put(r / "tools/assets/story_art.py", "# story\n", OLD)
        put(r / "tools/extract-menu-graphics.py", "# menu\n", OLD)
        self.write_package(b"PNG-1")
        for m in MAPS:
            put(r / f"tools/assets/outpost_arenas/{m}.bin", f"arenas {m}".encode(), OLD)
        for n in vbi.H2_SCENE_MAPS:
            put(r / "export/h2/maps" / n, b"h2", OLD)
        put(r / "docs/images/outpost/C01.png", b"pic", OLD)
        for m in MAPS:
            self.build_map(m)
        put(self.built / "story_art.pak", b"DCSA", NEW)
        put(self.built / "menu/difficulty.argb", b"DIF1", NEW)
        self.build_gallery()
        self.stage()

    def write_package(self, png: bytes, t=OLD):
        path = self.root / vbi.PACKAGE_REL
        path.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(path, "w") as z:
            for name, data in (("actor.json", json.dumps({"format": 1, "materials": {"cortana": {"texture": "textures/cortana.png", "kind": "alpha"}}})),
                               ("model.obj", "v 0 0 0\n"), ("skin.json", "{}"), ("textures/cortana.png", png)):
                z.writestr(zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0)), data)
        os.utime(path, (t, t))

    def build_map(self, m):
        d = self.built / m
        rows = [(b"edom", vbi.FF_TERMINAL_MODEL), (b"rdhs", "shader"), (b"mtib", "bitmap"), (b"edom", "characters\\cortana\\cortana")]
        put(d / "tagindex.bin", tagindex(rows), NEW)
        put(d / "models.pak", simple_pak(b"DCMP", [(0, terminal_blob(1, 2)), (3, b"x" * 32)]), NEW)
        put(d / "bitmaps.pak", bitmaps_pak([2]), NEW)
        put(d / "anims.pak", simple_pak(b"DCAP", []), NEW)
        put(d / "map.bin", b"MAP", NEW)
        put(d / "sfx/matfx.bin", b"MATFX", NEW)
        put(d / "sfx/vehsfx.bin", b"DCVF", NEW)
        if m == "b30":
            put(d / "vehcoll.pak", b"VC", NEW)
            put(d / "vehfeat.pak", b"VF", NEW)
        self.cortana_rows(m)
        for step in vbi.STEP_SOURCES:
            vbi.record_step(d, step, self.root)

    def cortana_rows(self, m, **override):
        if m not in vbi.CORTANA_MODELS:
            put(self.built / m / "models.json", "[]", NEW)
            return
        (rule, body), tex = vbi.package_signatures(self.root, vbi.CORTANA_MODELS[m])
        row = {"tag": 3, "name": vbi.CORTANA_MODELS[m], "preferred": vbi.PACKAGE, "preferred_skin": rule + body, "preferred_tex": tex}
        row.update(override)
        put(self.built / m / "models.json", json.dumps([row]), NEW)

    def build_gallery(self):
        g = self.built / "gallery" / "disc1"
        put(g / "gallery.pak", b"DCGP", NEW)
        put(g / "gallery_shadow_proxy.pak", b"DCSP", NEW)
        vbi.write_gallery_record(self.built / "gallery", vbi.gallery_input_hashes(self.root, self.built))

    def stage(self):
        for m in MAPS:
            for f in (self.built / m).rglob("*"):
                if f.is_file() and f.suffix != ".json":
                    dst = self.disc / m / f.relative_to(self.built / m)
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(f, dst)
            shutil.copy2(self.root / f"tools/assets/outpost_arenas/{m}.bin", self.disc / m / "arenas.bin")
        for src in (self.built / "gallery/disc1/gallery.pak", self.built / "gallery/disc1/gallery_shadow_proxy.pak", self.built / "story_art.pak",
                    self.built / "menu/difficulty.argb"):
            shutil.copy2(src, self.disc / src.name)
        put(self.disc / "fonts.pak", b"F", NEW)

    def check(self, release=False, gallery_only=False, disc=None):
        return vbi.check(disc or self.disc, self.built, self.root, release, gallery_only, vbi.SourceTimes(self.root, use_git=False))


class VerifyBuildInputsTests(unittest.TestCase):
    def setUp(self):
        # Ambient developer maps must not satisfy this synthetic fixture.
        env = mock.patch.dict(os.environ, {"DCE_H2_MAPS": ""})
        env.start()
        self.addCleanup(env.stop)
        self.tmpdir = tempfile.TemporaryDirectory()
        self.fx = Fixture(Path(self.tmpdir.name))

    def tearDown(self):
        self.tmpdir.cleanup()

    def assertRefused(self, needle, release=False, **kw):
        bad, _warn = self.fx.check(release=release, **kw)
        self.assertTrue(any(needle in line for line in bad), f"{needle!r} not in {bad}")
        for line in bad:   # every failure says how to fix it
            self.assertIn("Fix: ", line)
        return bad

    def test_devmode_flag_is_required_and_must_be_release(self):
        (self.fx.disc / "devmode.bin").unlink()
        self.assertRefused("devmode.bin")
        (self.fx.disc / "devmode.bin").write_bytes(b"DEVM" + b"\0" * 2044)   # there are no dev builds: a DEVM flag never comes out of a build
        self.assertRefused("devmode.bin")

    def test_h2_arena_converted_before_its_converter_changed_is_refused_for_a_release(self):   # #163: zanzibar / cyclotron staged the 2026-10-27 conversion
        for name in ("zanzibar.dcb", "zanzibar.h2bm"):
            put(self.fx.built / "h2/zanzibar" / name, b"old", OLD)
        put(self.fx.root / "tools/assets/convert_h2bsp.py", "# the palm cut-out\n", NEW)   # the converter changed after the conversion
        bad, warn = self.fx.check(release=True)
        line = next(line for line in bad if "assets_build/h2/zanzibar" in line)
        self.assertIn("tools/assets/convert_h2bsp.py", line)
        self.assertIn("Fix: python tools/assets/convert_h2bsp.py zanzibar.map --out assets_build/h2/zanzibar", line)
        bad, warn = self.fx.check(release=False)   # an ordinary build: a loud warning, not a refusal
        self.assertFalse([line for line in bad if "assets_build/h2" in line])
        self.assertTrue([line for line in warn if "assets_build/h2/zanzibar" in line])
        for name in ("zanzibar.dcb", "zanzibar.h2bm"):   # reconverted after the change: clean
            put(self.fx.built / "h2/zanzibar" / name, b"new", NEW + 60)
        bad, warn = self.fx.check(release=True)
        self.assertFalse([line for line in bad + warn if "assets_build/h2" in line])

    def test_no_h2_conversion_in_the_tree_is_not_this_checks_business(self):
        put(self.fx.root / "tools/assets/convert_h2bsp.py", "# changed\n", NEW)
        bad, warn = self.fx.check(release=True)
        self.assertFalse([line for line in bad + warn if "assets_build/h2" in line])   # stage_mp_hosted raises on a missing conversion itself

    def test_clean_fixture_passes_fast_with_no_warning(self):
        t = time.time()
        bad, warn = self.fx.check(release=True)
        self.assertEqual(bad, [])
        self.assertEqual(warn, [])
        self.assertLess(time.time() - t, 10)

    # 1. Cortana
    def test_cortana_package_path_accepts_windows_and_posix_separators(self):
        for path in (vbi.PACKAGE, vbi.PACKAGE_REL, vbi.PACKAGE.replace("\\prefer\\", "/prefer/")):
            with self.subTest(path=path):
                for m in ("a10", "c40"):
                    self.fx.cortana_rows(m, preferred=path)
                self.assertEqual(self.fx.check(release=True), ([], []))

    def test_cortana_package_path_refuses_alternate_or_nonrelative_values(self):
        for path in (None, 42, {}, "other.dcactor", "/" + vbi.PACKAGE_REL,
                     "../" + vbi.PACKAGE_REL, "import/prefer/../prefer/characters/cortana/cortana.dcactor",
                     vbi.PACKAGE_REL + ".other", "X:/" + vbi.PACKAGE_REL):
            with self.subTest(path=path):
                self.fx.cortana_rows("a10", preferred=path)
                self.assertRefused("a10: models.pak: characters\\cortana\\cortana is the HALO CE Cortana")

    def test_halo_ce_cortana_is_refused(self):
        self.fx.cortana_rows("c40", preferred=None)
        self.assertRefused("c40: models.pak: characters\\cortana\\halo_enhanced\\halo_enhanced is the HALO CE Cortana")

    def test_model_built_from_an_older_package_is_refused(self):
        self.fx.cortana_rows("a10", preferred_skin="explicit:0123456789ab+jig1+body2")
        bad = self.assertRefused("a10: models.pak: her model was built from another Cortana package")
        self.assertTrue(any("apply_preferred_models.py --map a10" in line for line in bad))

    def test_package_change_makes_every_cortana_map_stale(self):
        self.fx.write_package(b"PNG-2 the face feather")
        bad, _ = self.fx.check()
        for m in ("a10", "c40"):
            self.assertTrue(any(line.startswith(f"{m}: models.pak: her model") for line in bad), bad)
        self.assertTrue(any("gallery.pak" in line and vbi.PACKAGE_REL in line for line in bad), bad)

    def test_texture_only_change_is_refused_by_preferred_tex(self):
        self.fx.cortana_rows("a10", preferred_tex="000000000000")
        self.assertRefused("a10: bitmaps.pak: her textures were built from another package")

    def test_signature_matches_apply_preferred_models(self):
        """The stdlib copy computes what apply_preferred_models.signature / texture_signature write (they import numpy: skipped without it)."""
        try:
            sys.path.insert(0, str(ROOT / "tools/assets"))
            import apply_preferred_models as apm
            import custom_models as cu
        except ImportError as error:
            self.skipTest(f"apply_preferred_models needs {error}")
        package = self.fx.root / vbi.PACKAGE_REL
        (rule, body), tex = vbi.package_signatures(self.fx.root)
        real_root = Path(apm.__file__).resolve().parents[2]
        if (real_root / "tools/assets/jiggle_weights.py").read_text() != (self.fx.root / "tools/assets/jiggle_weights.py").read_text():
            shutil.copy(real_root / "tools/assets/jiggle_weights.py", self.fx.root / "tools/assets/jiggle_weights.py")
            shutil.copy(real_root / "tools/assets/body_weights.py", self.fx.root / "tools/assets/body_weights.py")
            (rule, body), tex = vbi.package_signatures(self.fx.root)
        self.assertEqual(rule + body, apm.signature(package, "explicit", True))
        self.assertEqual(tex, apm.texture_signature(cu.read_package(package)))
        shutil.copy(real_root / "tools/assets/apply_preferred_models.py", self.fx.root / "tools/assets/apply_preferred_models.py")   # #106 HE_GREEN
        for m in ("a10", "b40", "c40", "d40"):
            model = vbi.CORTANA_MODELS[m]
            self.assertEqual(vbi.package_signatures(self.fx.root, model)[1], apm.texture_signature(cu.read_package(package), model), m)

    def test_green_targets_take_their_own_texture_signature(self):
        """#106: b40 / c40 (halo_enhanced, HE_GREEN) built green pass; a b40 row with the plain package signature is refused; a10 / d40 unchanged."""
        put(self.fx.root / "tools/assets/apply_preferred_models.py",
            f"HE_GREEN = {{{vbi.CORTANA_MODELS['b40']!r}: {{'cortana': (-141, 0.42, True)}}}}\nHE_GREEN_VERSION = 1\nHE_AMBER = (0.62, 0.40, 0.10)\n", OLD)
        plain = vbi.package_signatures(self.fx.root)[1]
        self.assertEqual(vbi.package_signatures(self.fx.root, vbi.CORTANA_MODELS["a10"])[1], plain)
        self.assertNotEqual(vbi.package_signatures(self.fx.root, vbi.CORTANA_MODELS["b40"])[1], plain)
        for m in vbi.CORTANA_MODELS:
            self.fx.cortana_rows(m)
        bad, _ = self.fx.check()
        self.assertFalse([line for line in bad if "her textures" in line], bad)
        self.fx.cortana_rows("b40", preferred_tex=plain)
        self.assertRefused("b40: bitmaps.pak: her textures were built from another package")

    # 2. the stage
    def test_stale_staged_models_pak_is_refused(self):
        put(self.fx.built / "b30/models.pak", simple_pak(b"DCMP", [(0, terminal_blob(1, 2)), (3, b"y" * 32)]), NEW)
        self.assertRefused("b30: staged models.pak differs from assets_build/b30/models.pak")

    def test_unstaged_built_map_is_refused_but_only_for_its_release_disc(self):
        disc1 = Path(self.tmpdir.name) / "disc1"   # a release disc 1 folder (tools/stage_discs.py): c40 (disc 2) is not required there
        shutil.copytree(self.fx.disc, disc1)
        shutil.rmtree(disc1 / "c40")
        self.assertEqual(self.fx.check(disc=disc1)[0], [])
        shutil.rmtree(self.fx.disc / "b30")
        self.assertRefused("b30: the map is built but not staged")

    def test_stale_arenas_bin_is_refused(self):
        put(self.fx.root / "tools/assets/outpost_arenas/c40.bin", b"arenas c40, contract 3 added", time.time())
        self.assertRefused("c40: staged arenas.bin is older than tools/assets/outpost_arenas/c40.bin")

    def test_ffc40_copy_arenas_checked(self):
        shutil.copytree(self.fx.disc / "c40", self.fx.disc / "ffc40")
        put(self.fx.disc / "ffc40/arenas.bin", b"an old copy", NEW)
        self.assertRefused("ffc40: staged arenas.bin")

    # 3. stale bakes
    def test_converter_change_after_the_bake_record_is_refused(self):
        put(self.fx.root / "tools/assets/convert_models.py", "# convert_models, the weapon far tier\n", OLD)
        bad = self.assertRefused("b30: models.pak was baked with another tools/assets/convert_models.py")
        line = next(line for line in bad if line.startswith("b30: models.pak"))
        # b30 keeps cutscene card rows (its map pin, convert_placements.CARD_PIN_MAPS): once cutscene_cards.pak is built the refusal names those steps too
        self.assertRegex(line, r"python tools/assets/build_map\.py --map b30 --only models,(impostors,cutscene-cards,)?ff-terminal")
        a10 = next(line for line in bad if line.startswith("a10: models.pak"))
        # a10's model change rebakes the scenes' card atlases too (her ruling 2026-10-30: cutscene card rows, cutscene_cards.py)
        self.assertIn("python tools/assets/build_map.py --map a10 --only models,impostors,custom-models,preferred-models,skull-model,campaign-runtime,placements,cinematics,scripted-impostors,cutscene-cards", a10)

    def test_stale_bake_steps_finds_what_the_refusal_names_so_the_build_can_repair_it(self):
        # build_map.py --refresh-stale rebakes these before the compile (build-game.ps1), so make disc never refuses a stale bake
        built = self.fx.built
        self.assertEqual(vbi.stale_bake_steps(built, "a10", self.fx.root), [])
        put(self.fx.root / "tools/assets/shadow_proxy/crewman_shadow_proxy.json", "{\"v\": 2}\n", OLD)   # her proxy edit: models rebake (F-SHADOW-PROXY-GUARD)
        self.assertEqual(vbi.stale_bake_steps(built, "a10", self.fx.root), ["models"])
        put(self.fx.root / "tools/assets/convert_models.py", "# convert_models, the weapon far tier\n", OLD)
        put(self.fx.root / "tools/assets/convert_bitmaps.py", "# v2\n", OLD)
        self.assertEqual(sorted(vbi.stale_bake_steps(built, "a10", self.fx.root)), ["bitmaps", "models"])
        self.assertEqual(vbi.stale_bake_steps(built, "no_such_map", self.fx.root), [])   # nothing built: nothing stale
        os.remove(built / "b30" / vbi.RECORD)   # no record at all: rebaking records it
        self.assertIn("models", vbi.stale_bake_steps(built, "b30", self.fx.root))

    def test_a10_anims_without_a_record_or_with_a_changed_converter_is_stale_and_other_maps_are_not(self):
        # #334 (her b6: a10's ffbody.bin of 2026-11-06 stayed, the contract bodies played idle only): a10 is never part of --all, so its anims step is a recorded step the refresh rebakes
        built = self.fx.built
        self.assertEqual(vbi.stale_bake_steps(built, "a10", self.fx.root), [])
        put(self.fx.root / "tools/assets/convert_anims.py", "# ffbody stand moves\n", OLD)
        self.assertEqual(vbi.stale_bake_steps(built, "a10", self.fx.root), ["anims"])
        self.assertEqual(vbi.stale_bake_steps(built, "b30", self.fx.root), [])   # --all rebakes the Alpha maps' anims in every build
        rec = json.loads((built / "a10" / vbi.RECORD).read_text())
        del rec["steps"]["anims"]
        (built / "a10" / vbi.RECORD).write_text(json.dumps(rec))
        self.assertEqual(vbi.stale_bake_steps(built, "a10", self.fx.root), ["anims"])   # a bake from before the step was recorded

    def test_rebake_steps_for_a10_anims_runs_anims_before_custom_models_and_restores_the_fanfare(self):
        want = vbi.rebake_steps("a10", ["anims"])
        self.assertEqual(want[:4], ["anims", "custom-models", "preferred-models", "skull-model"])
        self.assertIn("audio", want)   # custom_models.apply slices the tagindex back: the fanfare row comes back with the audio chain
        both = vbi.rebake_steps("a10", ["models", "anims"])
        self.assertLess(both.index("anims"), both.index("custom-models"))
        self.assertLess(both.index("custom-models"), both.index("preferred-models"))
        self.assertIn("--only " + ",".join(want), vbi.rebake_cmd("a10", ["anims"]))
        self.assertEqual(vbi.rebake_steps("b30", ["anims"])[0], "anims")

    def test_rebake_steps_is_the_list_inside_the_printed_command(self):
        for name, steps in (("a10", ["models"]), ("a10", ["bitmaps"]), ("a10", ["matfx"]), ("b30", ["models"]), ("c40", ["bitmaps", "vehicle-collision"])):
            want = vbi.rebake_steps(name, steps)
            self.assertEqual(len(want), len(set(want)))
            self.assertIn("--only " + ",".join(want), vbi.rebake_cmd(name, steps))
        self.assertEqual(vbi.rebake_steps("a10", ["bitmaps"])[:2], ["bitmaps", "hud-sprites"])
        a10 = vbi.rebake_steps("a10", ["bitmaps"])
        self.assertLess(a10.index("custom-models"), a10.index("preferred-models"))   # custom-models drops every tag from its first up: preferred goes after it
        ff = vbi.rebake_steps("b40", ["bitmaps"])
        self.assertEqual(ff[-2:], ["ff-terminal", "skull-model"])                  # ff-terminal appends to the finished bitmaps / models; the skull model (every campaign map since #474) follows it, as in build_map.steps
        self.assertLess(ff.index("bitmaps"), ff.index("preferred-models"))

    def test_vehicle_audio_is_a_recorded_step_and_a_stale_vehsfx_is_refused(self):
        """F-CINE-BANSHEE-AUDIO: the d40 Banshee rule changes vehsfx.bin and the vehl loop blocks; a vehsfx baked by an older vehicle_audio.py / ambient_bank.py is stale."""
        self.assertEqual(vbi.STEP_SOURCES["vehicle-audio"], ("tools/assets/vehicle_audio.py", "tools/assets/ambient_bank.py"))
        self.assertIn(("sfx/vehsfx.bin", "vehicle-audio"), vbi.STEP_OUTPUTS)
        for name in ("a10", "d40"):
            self.assertEqual(vbi.rebake_steps(name, ["vehicle-audio"]), ["vehicle-audio", "sfx"])   # the planner follows the new play blocks
            self.assertIn("--only vehicle-audio,sfx", vbi.rebake_cmd(name, ["vehicle-audio"]))
        bad, warn = self.fx.check(release=True)
        self.assertEqual(bad, [])
        put(self.fx.root / "tools/assets/ambient_bank.py", "# loop rate cap\n", NEW)
        bad = self.assertRefused("c40: sfx/vehsfx.bin was baked with another tools/assets/ambient_bank.py")
        self.assertTrue(any("c40:" in line and "--only vehicle-audio,sfx" in line for line in bad), bad)
        self.assertEqual(vbi.stale_bake_steps(self.fx.built, "c40", self.fx.root), ["vehicle-audio"])

    def test_placements_and_campaign_runtime_go_stale_with_their_generators_and_their_own_map_profile(self):
        # a30's pod rebake (F-A30A-POD-HIDE, her 2026-11-22 save): build_map.py --refresh-stale said "nothing stale" for a map whose placements / bodies.bin were baked before cutscene_profiles.py changed
        built, r = self.fx.built, self.fx.root
        for m in ("a10", "b30"):
            put(built / m / "placements.json", "[]", NEW)
            put(built / m / "campaign/runtime_audit.json", "{}", NEW)
            put(r / vbi.PROFILE_DIR / f"{m}.json", "{}\n", OLD)
            for step in vbi.PROFILE_STEPS:
                self.assertTrue(vbi.record_step(built / m, step, r, OLD))
        self.assertEqual(vbi.stale_bake_steps(built, "a10", r), [])
        self.assertEqual(vbi.stale_bake_steps(built, "b30", r), [])
        put(r / "tools/assets/cutscene_profiles.py", "# HIDDEN_BODY_NAMES + pilot_intro\n", OLD)   # shared by both steps: map_pin, hidden_bodies
        for m in ("a10", "b30"):
            self.assertEqual(sorted(vbi.stale_bake_steps(built, m, r)), ["campaign-runtime", "placements"], m)
        for m in ("a10", "b30"):
            for step in vbi.PROFILE_STEPS:
                vbi.record_step(built / m, step, r, OLD)
        put(r / "tools/assets/placed_bodies.py", "# body_table\n", OLD)
        self.assertEqual(vbi.stale_bake_steps(built, "b30", r), ["campaign-runtime"])
        for m in ("a10", "b30"):
            vbi.record_step(built / m, "campaign-runtime", r, OLD)
        put(r / "tools/assets/convert_placements.py", "# draw_off\n", OLD)
        self.assertEqual(vbi.stale_bake_steps(built, "a10", r), ["placements"])
        vbi.record_step(built / "a10", "placements", r, OLD)
        put(r / vbi.PROFILE_DIR / "a10.json", "{\"placements\": []}\n", OLD)   # her Recommended Settings of a10 only
        self.assertEqual(sorted(vbi.stale_bake_steps(built, "a10", r)), ["campaign-runtime", "placements"])
        self.assertEqual(vbi.stale_bake_steps(built, "b30", r), ["placements"])   # b30's placements record is from before convert_placements.py changed; a10's profile edit adds nothing to it
        self.assertNotIn("tools/assets/audit_a30_spawns.py", vbi.STEP_SOURCES["placements"] + vbi.STEP_SOURCES["campaign-runtime"])   # a read-only check, not a generator
        # a bake from before the two steps were recorded is not rebaked blind (a10's cinematics follow it): the next build_map run records it
        rec = json.loads((built / "a10" / vbi.RECORD).read_text())
        for step in vbi.PROFILE_STEPS:
            rec["steps"].pop(step)
        (built / "a10" / vbi.RECORD).write_text(json.dumps(rec))
        self.assertEqual(vbi.stale_bake_steps(built, "a10", r), [])
        # an output that was never written (a scriptless Alpha map has no runtime_audit.json) is nothing to refresh
        (built / "b30" / "campaign/runtime_audit.json").rename(built / "b30" / "campaign/runtime_audit.off")
        self.assertNotIn("campaign-runtime", vbi.stale_bake_steps(built, "b30", r))
        bad, _ = self.fx.check()   # make disc never judges them: not staged
        self.assertEqual([b for b in bad if "placements" in b or "runtime_audit" in b or "campaign-runtime" in b], [])

    def test_rebake_steps_of_placements_and_campaign_runtime_follow_the_maps_own_order(self):
        self.assertEqual(vbi.rebake_steps("a10", ["placements"]), ["campaign-runtime", "placements", "cinematics", "scripted-impostors", "cutscene-cards"])   # build_map.A10_GROUPS profile-bake
        b30 = vbi.rebake_steps("b30", ["campaign-runtime"])
        self.assertLess(b30.index("placements"), b30.index("campaign-runtime"))
        self.assertTrue(set(b30) <= set(vbi.PLACEMENT_CHAIN), b30)
        self.assertIn("--only " + ",".join(b30), vbi.rebake_cmd("b30", ["campaign-runtime"]))
        self.assertEqual(vbi.rebake_steps("b30", ["vehicle-collision"]), ["vehicle-collision"])   # the other steps are as before

    def test_build_game_repairs_and_preflights_before_the_compile(self):
        ps1 = (ROOT / "tools/build-game.ps1").read_text()
        refresh, preferred = ps1.index("--refresh-stale"), ps1.index("apply_preferred_models.py")
        self.assertLess(refresh, preferred)   # stale packs are rebaked before anything is applied to them
        pre = ps1.index("verify_build_inputs.py")
        self.assertLess(pre, ps1.index("$bash -lc \"bash '$script'"))   # the input check runs before make (the compile)

    def test_crlf_checkout_is_the_same_source(self):
        p = self.fx.root / "tools/assets/convert_models.py"
        p.write_bytes(p.read_bytes().replace(b"\n", b"\r\n"))
        bad, _ = self.fx.check()
        self.assertEqual([line for line in bad if "convert_models" in line], [])

    def test_no_record_older_than_its_converter_is_refused(self):
        os.remove(self.fx.built / "c40" / vbi.RECORD)
        put(self.fx.root / "tools/assets/export_matfx.py", "# matfx v2\n", time.time())
        self.assertRefused("c40: sfx/matfx.bin")
        bad, _ = self.fx.check()
        self.assertTrue(any("is older than tools/assets/export_matfx.py" in line and "--only matfx" in line for line in bad), bad)

    def test_no_record_but_newer_models_pak_is_a_warning_with_the_rebake(self):
        os.remove(self.fx.built / "b30" / vbi.RECORD)
        bad, warn = self.fx.check()
        self.assertEqual(bad, [])
        self.assertTrue(any(w.startswith("b30: models.pak has no bake record") and "build_map.py --map b30" in w for w in warn), warn)

    def test_vehicle_collision_bitmaps_stale_by_record(self):
        put(self.fx.root / "tools/assets/convert_vehicle_collision.py", "# v2\n", OLD)
        self.assertRefused("b30: vehcoll.pak was baked with another tools/assets/convert_vehicle_collision.py")
        put(self.fx.root / "tools/assets/convert_bitmaps.py", "# v2\n", OLD)
        bad = self.assertRefused("a10: bitmaps.pak was baked with another")
        self.assertTrue(any("--only bitmaps,hud-sprites" in line for line in bad))

    def test_a_staged_match_map_with_stale_hulls_is_refused_only_for_them(self):   # #100: Blood Gulch's pre-MP_VEHICLE_HULLS vehcoll.pak shipped
        d, s = self.fx.built / "bloodgulch", self.fx.disc / "bloodgulch"
        for rel, data in (("vehcoll.pak", b"VC"), ("vehfeat.pak", b"VF"), ("models.pak", b"DCMP"), ("mpgame.bin", b"MPG1")):
            put(d / rel, data, NEW)
            put(s / rel, data, NEW)
        for step in vbi.STEP_SOURCES:
            vbi.record_step(d, step, self.fx.root)
        bad, _ = self.fx.check()
        self.assertFalse([b for b in bad if b.startswith("bloodgulch:")], bad)
        put(self.fx.root / "tools/assets/convert_models.py", "# v2\n", OLD)   # a match map's other bakes are not gated here
        bad, _ = self.fx.check()
        self.assertFalse([b for b in bad if b.startswith("bloodgulch:")], bad)
        put(self.fx.root / "tools/assets/convert_vehicle_collision.py", "# v2\n", OLD)
        bad = self.assertRefused("bloodgulch: vehcoll.pak was baked with another tools/assets/convert_vehicle_collision.py")
        self.assertTrue(any(b.startswith("bloodgulch:") and "--map bloodgulch --only vehicle-collision" in b for b in bad), bad)

    def stage_hulls(self, parts):
        """A staged Blood Gulch with vehicles: a vehcoll.pak of three types holding `parts` hull parts each (0: the 48 B pre-hull bake of issue #100)."""
        pak = struct.pack("<4s3I", b"DCVC", 1, 3, 0) + b"".join(struct.pack("<II", parts * i, parts) for i in range(3)) + b"\0" * (8 + 88 * 3 * parts)
        s = self.fx.disc / "bloodgulch"
        put(s / "vehcoll.pak", pak, NEW)
        put(s / "vehfeat.pak", b"VF", NEW)
        put(s / "vehicles.bin", b"DCVH", NEW)
        return pak

    def test_match_map_with_hull_parts_passes(self):
        self.stage_hulls(9)
        bad, _ = self.fx.check()
        self.assertFalse([b for b in bad if b.startswith("bloodgulch:")], bad)

    def test_match_map_48_byte_vehcoll_without_hulls_is_refused(self):
        self.assertEqual(len(self.stage_hulls(0)), 48)
        bad = self.assertRefused("bloodgulch: vehcoll.pak (48 B) has no hull parts")
        self.assertTrue(any("--map bloodgulch --only vehicle-collision" in line for line in bad), bad)

    def test_match_map_missing_vehfeat_is_refused(self):
        self.stage_hulls(9)
        os.remove(self.fx.disc / "bloodgulch" / "vehfeat.pak")
        self.assertRefused("bloodgulch: vehicles.bin is staged but vehfeat.pak is not")

    def test_record_step_needs_a_fresh_output(self):
        d = self.fx.built / "a10"
        os.remove(d / vbi.RECORD)
        started = time.time()
        self.assertFalse(vbi.record_step(d, "models", self.fx.root, since=started + 60))   # models.pak not written by this step: a stub or a no-op
        self.assertFalse((d / vbi.RECORD).exists())
        self.assertTrue(vbi.record_step(d, "models", self.fx.root, since=NEW))
        rec = json.loads((d / vbi.RECORD).read_text())
        self.assertEqual(set(rec["steps"]["models"]["files"]), set(vbi.STEP_SOURCES["models"]))
        self.assertFalse(vbi.record_step(d, "impostors", self.fx.root))   # not a recorded step

    # 4. the buy terminal
    def test_terminal_missing_from_a_host_map_is_refused(self):
        put(self.fx.disc / "b30/tagindex.bin", tagindex([(b"edom", "other"), (b"rdhs", "shader"), (b"mtib", "bitmap")]), NEW)
        put(self.fx.built / "b30/tagindex.bin", (self.fx.disc / "b30/tagindex.bin").read_bytes(), NEW)
        bad = self.assertRefused("b30: models.pak / tagindex.bin / bitmaps.pak: the FIREFIGHT buy terminal")
        self.assertTrue(any("build_map.py --map b30 --only ff-terminal" in line for line in bad))

    def test_terminal_without_its_bitmap_is_refused(self):
        for base in (self.fx.disc, self.fx.built):
            put(base / "c40/bitmaps.pak", bitmaps_pak([]), NEW)
        self.assertRefused("c40: models.pak / tagindex.bin / bitmaps.pak: the FIREFIGHT buy terminal (levels\\a10\\devices\\h computer bank\\h computer bank): bitmaps.pak lacks")

    # 5. the disc root
    def test_missing_difficulty_icons_are_refused(self):
        os.remove(self.fx.disc / "difficulty.argb")
        self.assertRefused("menu: difficulty.argb (the difficulty skull icons) is not in")

    def test_gallery_record_change_and_stale_stage(self):
        put(self.fx.root / "tools/assets/build_gallery.py", "# gallery v2\n", OLD)
        self.assertRefused("gallery: gallery.pak: tools/assets/build_gallery.py changed since gallery.pak was built")
        self.fx.build_gallery()
        put(self.fx.built / "gallery/disc1/gallery.pak", b"DCGP rebuilt", NEW)
        self.fx.build_gallery()   # the record of a fresh build
        put(self.fx.built / "gallery/disc1/gallery.pak", b"DCGP rebuilt again", NEW)
        bad = self.assertRefused("gallery: staged gallery.pak differs from assets_build/gallery/disc1/gallery.pak")
        self.assertEqual(bad, self.fx.check(gallery_only=True)[0])

    def test_gallery_without_record_uses_times(self):
        os.remove(self.fx.built / "gallery" / vbi.GALLERY_RECORD)
        bad, _ = self.fx.check()
        self.assertEqual(bad, [])
        put(self.fx.built / "a10/anims.pak", simple_pak(b"DCAP", [(1, b"clip")]), time.time())
        shutil.copy2(self.fx.built / "a10/anims.pak", self.fx.disc / "a10/anims.pak")
        self.assertRefused("assets_build/a10/anims.pak")

    def test_gallery_status_exit_codes(self):
        argv = ["vbi", "--gallery-status", "--root", str(self.fx.root)]
        with redirect_stdout(io.StringIO()), mock.patch.object(vbi, "SourceTimes", no_git_times()):
            self.assertEqual(vbi.main(argv), 0)
            put(self.fx.built / "a10/models.pak", simple_pak(b"DCMP", [(0, terminal_blob(1, 2)), (3, b"cortana v2" * 4)]), NEW)
            self.assertEqual(vbi.main(argv), 3)
            os.remove(self.fx.root / "export/h2/maps/07b_forerunnership.map")
            self.assertEqual(vbi.main(argv), 3)   # a dev build: a warning, the gallery is still rebuilt
            self.assertEqual(vbi.main(argv + ["--cdi", "out/halo-dce-v0.3.8-b4.cdi"]), 1)

    def test_story_art_older_than_a_picture_is_refused_and_absent_folder_warns(self):
        put(self.fx.root / "docs/images/outpost/C02.png", b"new pic", time.time())
        self.assertRefused("story art: story_art.pak")
        shutil.rmtree(self.fx.root / "docs/images")
        bad, warn = self.fx.check()
        self.assertEqual(bad, [])
        self.assertTrue(any("docs/images/outpost is absent" in w for w in warn))

    def test_story_art_not_staged_is_refused(self):
        os.remove(self.fx.disc / "story_art.pak")
        self.assertRefused("story art: story_art.pak is built but not staged")

    # 6. the Halo 2 scene maps
    def test_missing_h2_scene_map_is_a_release_error_and_a_dev_warning(self):
        os.remove(self.fx.root / "export/h2/maps/08b_deltacontrol.map")
        bad = self.assertRefused("Halo 2 map 08b_deltacontrol.map", release=True)
        line = next(line for line in bad if "Halo 2 map 08b" in line)
        self.assertIn("python tools/audio/xiso.py extract", line)
        self.assertIn("maps/08b_deltacontrol.map export/h2/maps/08b_deltacontrol.map", line)
        bad, warn = self.fx.check(release=False)
        self.assertFalse([line for line in bad if "08b" in line])
        self.assertTrue([w for w in warn if "08b" in w])

    def test_dce_h2_maps_folder_counts(self):
        other = Path(self.tmpdir.name) / "h2maps"
        shutil.move(str(self.fx.root / "export/h2/maps"), str(other))
        with mock.patch.dict(os.environ, {"DCE_H2_MAPS": str(other)}):
            self.assertEqual(vbi.missing_h2_scene_maps(self.fx.root), [])
        with mock.patch.dict(os.environ, {"DCE_H2_MAPS": ""}):
            self.assertEqual(len(vbi.missing_h2_scene_maps(self.fx.root)), 3)

    def test_release_names(self):
        for name in ("halo-dce-v0.3.8-b4.cdi", "out/halo-dce-v0.3.8-b3-majorissues.cdi", "halo-dce-v1.0.0-b12.cdi",
                     "out/halo-dce-v0.5.5-b4-mp0.1.5.cdi", "halo-dce-v0.5.5-b4-mp0.1.5-PARITYTEST.cdi", "out/halo-dce-v0.5.5-b4-full-mp0.1.5-PARITYTEST.cdi",
                     "halo-dce-v0.55-b4.cdi", "out/halo-dce-v0.55-b4-mp0.15-PARITYTEST.cdi", "halo-dce-v0.55-b4-full-mp0.15-PARITYTEST.cdi", "halo-dce-v1.00-b1.cdi"):   # the percent spelling too (v0.55), the old triple stays a release name   # MP / full: a numbered release image too (never skipped silently)
            self.assertTrue(vbi.is_release(name), name)
        with mock.patch.dict(os.environ, {"DCE_RELEASE": ""}):
            for name in ("halo-dce-v0.3.8.cdi", "out/gallery.cdi", "halo-dce.cdi", None):
                self.assertFalse(vbi.is_release(name), name)

    def test_main_refuses_with_exit_1_and_names_the_count(self):
        os.remove(self.fx.disc / "difficulty.argb")
        out = io.StringIO()
        with redirect_stdout(out), mock.patch.object(vbi, "SourceTimes", no_git_times()):
            code = vbi.main(["vbi", str(self.fx.disc), str(self.fx.built), "--root", str(self.fx.root), "--cdi", "x/halo-dce-v0.3.8-b4.cdi"])
        self.assertEqual(code, 1)
        self.assertIn("REFUSING TO BUILD (1 problem(s), release build)", out.getvalue())


class SourceTimesGitTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("git"), "git unavailable")
    def test_clean_tracked_file_counts_from_its_commit_not_the_clone_time(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            env = dict(os.environ, GIT_AUTHOR_DATE="2026-01-01T00:00:00", GIT_COMMITTER_DATE="2026-01-01T00:00:00",
                       GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t")
            put(repo / "tools/assets/convert_models.py", "# v1\n")
            for cmd in (["init", "-q"], ["add", "-A"], ["commit", "-qm", "v1"]):
                subprocess.run(["git", "-C", str(repo), *cmd], check=True, env=env, capture_output=True)
            times = vbi.SourceTimes(repo)
            t = times("tools/assets/convert_models.py")
            self.assertLess(t, time.time() - 86400)   # the commit time, not the checkout time
            put(repo / "tools/assets/convert_models.py", "# v2, not committed\n")
            self.assertGreater(vbi.SourceTimes(repo)("tools/assets/convert_models.py"), time.time() - 3600)   # a dirty file: its own time


class BuildWiringTests(unittest.TestCase):
    def test_bsp_shader_rules_mark_models_and_bitmaps_stale(self):
        """convert_bsp.base_map (shader -> base bitmap + blend kind) feeds convert_models.py and convert_bitmaps.py: a change to it (the bridge
        additive flow fix) must make both bakes stale."""
        for step in ("models", "bitmaps"):
            self.assertIn("tools/assets/convert_bsp.py", vbi.STEP_SOURCES[step])
        self.assertIn("import convert_bsp as cb", (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8"))
        self.assertIn("import convert_bsp as cbsp", (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8"))

    def test_shadow_proxy_marks_models_stale(self):
        """F-SHADOW-PROXY-GUARD: convert_models writes shadow_proxy.pak inside the models step from shadow_proxy.py and its JSON (her Blender proxy, the
        reference boxes): a change to any of them must make models stale, or --refresh-stale keeps an old proxy on the disc."""
        models = vbi.STEP_SOURCES["models"]
        self.assertIn("tools/assets/shadow_proxy.py", models)
        self.assertIn("import shadow_proxy as sproxy", (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8"))
        on_disk = sorted("tools/assets/shadow_proxy/" + p.name for p in (ROOT / "tools/assets/shadow_proxy").glob("*.json"))
        self.assertTrue(on_disk)
        self.assertEqual([rel for rel in on_disk if rel not in models], [])   # a new proxy JSON goes into STEP_SOURCES too
        self.assertEqual([rel for rel in on_disk if rel not in vbi.GALLERY_SOURCES], [])   # and gallery.pak's inputs (Parity: the gallery carries the proxy shells)
        self.assertIn("tools/assets/shadow_proxy.py", vbi.GALLERY_SOURCES)
        sp = (ROOT / "tools/assets/shadow_proxy.py").read_text(encoding="utf-8")
        for rel in on_disk:
            self.assertIn('"%s"' % rel.rsplit("/", 1)[1], sp)   # each listed JSON is one the module reads

    def test_make_disc_passes_the_image_name(self):
        text = (ROOT / "Makefile").read_text()
        rule = text[text.index("\ndisc:"):text.index("\ngallery:")]
        self.assertIn('tools/verify_build_inputs.py "$(DISC_ASSETS)" --cdi "$(CDI_OUT)"', rule)
        gallery = text[text.index("\ngallery-disc:"):]
        self.assertLess(gallery.index("verify_build_inputs.py"), gallery.index("stage_gallery.py"))

    def test_build_game_rebuilds_and_stages_the_gallery_after_the_restage_and_bake(self):
        ps1 = (ROOT / "tools/build-game.ps1").read_text(encoding="utf-8")
        restage = ps1.index("build_map.py\") --map a10 --stage-only")
        bake = ps1.index("profile-bake")
        status = ps1.index('"--gallery-status"')
        build = ps1.index('tools\\assets\\build_gallery.py") --all')
        copy = ps1.index('assets_build\\gallery\\disc1\\$f')
        make = ps1.index("$buildStart = Get-Date")
        self.assertLess(restage, status)
        self.assertLess(bake, status)
        self.assertLess(status, build)
        self.assertLess(build, copy)
        self.assertLess(copy, make)

    def test_build_steps_record_their_bakes(self):
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn("record_bake(name, step, t)", bm)
        self.assertIn('record_bake("a10", step, t)', bm[bm.index("def run_a10_step("):])
        bg = (ROOT / "tools/assets/build_gallery.py").read_text(encoding="utf-8")
        self.assertIn("vbi.write_gallery_record(out, inputs)", bg)
        self.assertIn("vbi.gallery_input_hashes(ROOT, assets) if not only else None", bg)

    def test_verifier_uses_the_standard_library_only(self):
        """make disc may run it under the MSYS2 python (no numpy, no Pillow)."""
        src = (ROOT / "tools/verify_build_inputs.py").read_text(encoding="utf-8")
        imports = {line.split()[1].split(".")[0] for line in src.splitlines() if line.startswith(("import ", "from "))}
        self.assertLessEqual(imports, {"ast", "hashlib", "json", "os", "re", "struct", "subprocess", "sys", "time", "zipfile", "pathlib", "devmode", "disc_profile", "static_bakes"})   # disc_profile: tools/assets/disc_profile.py, standard library only (test_disc_profile pins it); static_bakes: #310 lock (test_static_bakes pins it)


if __name__ == "__main__":
    unittest.main()
