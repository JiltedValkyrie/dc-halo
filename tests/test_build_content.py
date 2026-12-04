"""F15.content build profiles (Lead 2026-11-03; docs/archive/multiplayer/MP_PORT_PLAN.md sec 14): BUILD_CONTENT = campaign | multiplayer | both next to
PLAY_MODE in the launcher (9 combinations), build-game.ps1 -Content, build_map.py --mp-all, tools/stage_discs.py's image marker and MULTIPLAYER stage,
the build counter's names, and the game's side of the marker (src/disc_swap.h / disc_prompt.c; the C rules are tests/disc_swap_test.c)."""
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import lang_strings  # noqa: E402
import build_number  # noqa: E402
import launcher  # noqa: E402
import mp_maps  # noqa: E402
import stage_discs  # noqa: E402

PS = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass"]


def cfg(mode, content=None, out="X:/out"):
    c = {"PLAY_MODE": mode, "DC_OUT": out}
    if content:
        c["BUILD_CONTENT"] = content
    return c


class LauncherProfiles(unittest.TestCase):
    def setUp(self):
        msys = patch.object(launcher, "msys2_missing_packages", return_value=[])   # #317's MSYS2 check reads this PC: test_first_run_317.py covers it
        msys.start()
        self.addCleanup(msys.stop)

    def test_unset_is_the_campaign_build_as_before(self):
        for mode in launcher.MODES:
            self.assertEqual(launcher.build_steps(cfg(mode)), launcher.build_steps(cfg(mode, "campaign")), mode)
            self.assertEqual(launcher.build_content(cfg(mode, "nonsense")), "campaign")
        steps = launcher.build_steps(cfg("emulator"))
        self.assertEqual(len(steps), 5)
        self.assertEqual(steps[4][1], PS + ["-File", str(ROOT / "tools" / "build-game.ps1")])   # #316: no -BakeEffort, build-game.ps1 bakes every map at once
        self.assertNotIn("-Content", steps[4][1])   # the campaign build's command line is the old one

    def test_nine_combinations(self):
        script = str(ROOT / "tools" / "build-game.ps1")
        for mode in launcher.MODES:
            for content in launcher.CONTENTS:
                steps = launcher.build_steps(cfg(mode, content))
                labels = [label for label, _ in steps]
                images = launcher.built_images(cfg(mode, content))
                self.assertEqual(labels[:4], ["Prepare the Halo 2 map for Cortana", "Extract and convert the Halo 2 maps", "Extract menu audio", "Extract menu graphics"], (mode, content))
                camp = "Compile the game and write the disc image" in labels
                mp = [s for s in steps if s[0].startswith("Bake multiplayer")]
                full = content == "both" and mode != "gdrom"   # F15.exec: ONE single image of both halves (build-game.ps1 -Content both)
                if full:
                    self.assertEqual(labels[4:], ["Check the tree and note what the bake must not change", "Bake both halves", "Check the bake",
                                                  "Compile the game and write the disc image"], mode)   # #316: the release path (tests/test_release_build.py)
                    self.assertEqual(steps[5][1], PS + ["-Command", f"Remove-Item Env:DCE_LANG_ALL -ErrorAction SilentlyContinue; & '{script}' -Content both -BakeOnly; exit $LASTEXITCODE"])   # #431
                    self.assertEqual([i.name for i in images], ["halo-dce-v*-b*-full-mp*.cdi"], mode)   # the TESTER name, no -PARITYTEST
                    continue
                self.assertEqual(camp, content in ("campaign", "both"), (mode, content))
                self.assertEqual(len(mp), int(content in ("multiplayer", "both")), (mode, content))
                if mp:
                    argv = mp[0][1]
                    text = " ".join(argv)
                    self.assertIn("-Content multiplayer", text)
                    self.assertIn(script, text)
                    self.assertEqual("-MpRelease" in text, mode == "gdrom", (mode, content))
                    self.assertEqual(steps[-1], mp[0], "the multiplayer half comes after the campaign half: its image takes the next number")
                if mode == "gdrom":
                    names = [i.name for i in images]
                    want = (["halo-dce-disc1.cdi", "halo-dce-disc2.cdi"] if content != "multiplayer" else []) + \
                           (["halo-dce-disc3-PARITYTEST.cdi"] if content != "campaign" else [])
                    self.assertEqual(names, want, content)
                    if mp:
                        self.assertIn("MP_CDI_OUT=X:/out/halo-dce-disc3-PARITYTEST.cdi", mp[0][1][-1])
                    self.assertEqual("Split the game into disc 1 and disc 2" in labels, content != "multiplayer")
                else:
                    pats = [i.name for i in images]
                    want = (["halo-dce-v*-b*.cdi"] if content != "multiplayer" else []) + (["halo-dce-v*-b*-mp*-PARITYTEST.cdi"] if content != "campaign" else [])
                    self.assertEqual(pats, want, (mode, content))
        self.assertEqual(launcher.build_steps(cfg("gdemu", "both")), launcher.build_steps(cfg("emulator", "both")))   # GDemu = the emulator image

    def test_image_names_follow_one_counter(self):
        old = ("halo-dce-v0.5.5-b4.cdi", "halo-dce-v0.5.5-b5-mp-PARITYTEST.cdi")   # earlier spellings: the triple, and the first MP names
        new = ("halo-dce-v0.55-b6.cdi", "halo-dce-v0.55-b7-mp0.15-PARITYTEST.cdi", "halo-dce-v0.55-b8-full-mp0.15-PARITYTEST.cdi", "halo-dce-v0.55-b3-PARITYTEST.cdi")
        with tempfile.TemporaryDirectory() as t:
            out = Path(t)
            for n, name in enumerate(old + new):
                (out / name).write_bytes(b"x")
                os.utime(out / name, (1000 + n, 1000 + n))   # the order listed = oldest first
            self.assertEqual(launcher.built_image(cfg("emulator", out=str(out))).name, "halo-dce-v0.55-b6.cdi")   # newest across both spellings, never the Parity test image
            self.assertEqual(launcher.built_image(cfg("emulator", "multiplayer", str(out))).name, "halo-dce-v0.55-b7-mp0.15-PARITYTEST.cdi")   # -full is not the MP-only image
            self.assertEqual([i.name for i in launcher.built_images(cfg("gdemu", "both", str(out)))],
                             ["halo-dce-v0.55-b8-full-mp0.15-PARITYTEST.cdi"])   # F15.exec: one image of both halves
            self.assertTrue(all((out / n).exists() for n in old))   # old images keep their names
        for n in ("halo-dce-v0.5.5-b4.cdi", "halo-dce-v0.55-b6.cdi"):   # an old image alone stays launchable, and so does a new one
            with tempfile.TemporaryDirectory() as t:
                (Path(t) / n).write_bytes(b"x")
                self.assertEqual(launcher.built_image(cfg("emulator", out=t)).name, n)
        text = "| 0.5.5 | 3 | abc | x.cdi | h | 2026-11-03 |\n"
        b = build_number.recorded_next("0.5.5", text)   # #411: the number Lead sets in src/version.h HALO_BUILD; the name takes it as given
        self.assertEqual(build_number.image_name("0.5.5", b), "halo-dce-v0.55-b4.cdi")   # the triple still counts, the name is the percent spelling
        self.assertEqual(build_number.image_name("0.55", b), "halo-dce-v0.55-b4.cdi")
        self.assertEqual(build_number.image_name("0.55", b, "multiplayer", "0.15"), "halo-dce-v0.55-b4-mp0.15-PARITYTEST.cdi")   # the MP version is a label: -PARITYTEST stays last
        self.assertEqual(build_number.image_name("0.55", b, "both", "0.1.5"), "halo-dce-v0.55-b4-full-mp0.15-PARITYTEST.cdi")
        self.assertEqual(build_number.image_name("0.55", b, "multiplayer", "0.20"), "halo-dce-v0.55-b4-mp0.20-PARITYTEST.cdi")   # a new MP version never moves the counter
        self.assertEqual(build_number.image_name("0.55", b, "campaign", "0.20"), "halo-dce-v0.55-b4.cdi")
        self.assertEqual(build_number.rows(text), [("0.55", 3)])   # the triple row is the key 0.55
        mixed = text + "| 0.55 | 4 | def | y.cdi | h | 2026-11-04 |\n"
        self.assertEqual(build_number.rows(mixed), [("0.55", 3), ("0.55", 4)])
        self.assertEqual(build_number.recorded_next("0.55", mixed), 5)   # old triple row + new percent row: ONE counter (Parity gate 2)
        self.assertEqual(build_number.recorded_next("0.5.5", mixed), 5)
        self.assertEqual(build_number.recorded_next("0.56", mixed), 1)
        self.assertEqual(build_number.image_name("0.55", build_number.recorded_next("0.55", mixed)), "halo-dce-v0.55-b5.cdi")
        self.assertEqual(build_number.image_name("0.55"), "halo-dce-v0.55-b%d.cdi" % build_number.committed_build())   # no number given: src/version.h HALO_BUILD, never BUILDS.md
        self.assertEqual((build_number.percent_of("0.5.5"), build_number.percent_of("0.55"), build_number.percent_of("1.0.0"), build_number.percent_of("1.00")), (55, 55, 100, 100))
        self.assertEqual((build_number.spell(55), build_number.spell(15), build_number.spell(100), build_number.spell(5)), ("0.55", "0.15", "1.00", "0.05"))
        self.assertEqual(build_number.version("#define HALO_VERSION_MAJOR 0\n#define HALO_VERSION_MINOR 5\n#define HALO_VERSION_PATCH 5\n"), "0.55")
        self.assertEqual(build_number.mp_version("#define HALO_MP_VERSION_MAJOR 0\n#define HALO_MP_VERSION_MINOR 1\n#define HALO_MP_VERSION_PATCH 5\n"), "0.15")
        self.assertRegex(build_number.mp_version(), r"^\d+\.\d\d$")   # src/version.h carries it
        self.assertRegex(build_number.version(), r"^\d+\.\d\d$")
        self.assertEqual(launcher.MP_APPROVED, build_number.MP_APPROVED)   # one switch, her MP approval
        self.assertIn("*-PARITYTEST.cdi) ;; *)", (ROOT / "mk/mp.mk").read_text(encoding="utf-8"))
        self.assertIn("build_number.py name --content multiplayer", (ROOT / "mk/mp.mk").read_text(encoding="utf-8"))

    def test_tester_name_drops_parity_test_only_when_asked(self):
        """build_number.py name --tester (Lead, on her word): the MP-carrying image for testers has no -PARITYTEST, and with it no SERIAL_VERBOSE 1 (the Makefile / mk/mp.mk read
        PARITYTEST from the name); the default stays a Parity test image and MP_APPROVED stays False."""
        self.assertEqual(build_number.image_name("0.55", 7, "both", "0.30", tester=True), "halo-dce-v0.55-b7-full-mp0.30.cdi")
        self.assertEqual(build_number.image_name("0.55", 7, "both", "0.30"), "halo-dce-v0.55-b7-full-mp0.30-PARITYTEST.cdi")
        self.assertEqual(build_number.image_name("0.55", 7, "multiplayer", "0.30", tester=True), "halo-dce-v0.55-b7-mp0.30.cdi")
        self.assertEqual(build_number.image_name("0.55", 7, "campaign", tester=True), "halo-dce-v0.55-b7.cdi")   # the campaign name never had it
        self.assertFalse(build_number.MP_APPROVED)
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        mp = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)", make)   # no PARITYTEST in the name: quiet campaign ELF ...
        self.assertIn("MP_SERIAL_VERBOSE = $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)", mp)   # ... and quiet MP ELF on the single image of both halves
        ps = (ROOT / "tools/build-game.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$Tester", ps)
        self.assertIn('@(if ($Tester) { "--tester" })', ps)
        for bad in (["name", "--tester", "--content", "both"], ["next", "--tester"]):
            r = subprocess.run([sys.executable, str(ROOT / "tools/build_number.py")] + bad, capture_output=True, text=True)
            self.assertEqual(r.returncode != 0, bad[0] != "name", bad)
        r = subprocess.run([sys.executable, str(ROOT / "tools/build_number.py"), "name", "--tester", "--content", "both"], capture_output=True, text=True)
        self.assertNotIn("PARITYTEST", r.stdout)
        self.assertRegex(r.stdout.strip(), r"^halo-dce-v\d+\.\d\d-b\d+-full-mp\d+\.\d\d\.cdi$")

    def test_build_problems_never_delete(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            kos = t / "kos"
            (kos / "lib" / "dreamcast").mkdir(parents=True)
            (kos / "lib" / "dreamcast" / "libkallisti.a").touch()
            iso = t / "x.iso"
            iso.touch()
            repo = t / "repo"
            (repo / "assets_build").mkdir(parents=True)
            base = {"HALO_XISO": str(iso), "HALO2_XISO": str(iso), "KOS_BASE": str(kos), "DC_OUT": str(t / "out")}
            with patch.object(launcher, "ROOT", repo):
                self.assertIsNone(launcher.build_problem({**base, "PLAY_MODE": "emulator", "BUILD_CONTENT": "multiplayer"}))
                self.assertIsNone(launcher.build_problem({**base, "PLAY_MODE": "gdrom", "BUILD_CONTENT": "multiplayer"}))   # no campaign stage needed
                self.assertIn("a10/map.bin", launcher.build_problem({**base, "PLAY_MODE": "gdrom", "BUILD_CONTENT": "both"}))
                (repo / "assets_build" / "disc_mp").mkdir()
                problem = launcher.build_problem({**base, "PLAY_MODE": "gdemu", "BUILD_CONTENT": "multiplayer"})
                self.assertIn("disc_mp", problem)
                self.assertIn("Recycle Bin", problem)
                self.assertIsNone(launcher.build_problem({**base, "PLAY_MODE": "gdemu", "BUILD_CONTENT": "both"}))   # F15.exec: both stages into assets_build/disc
                self.assertIsNone(launcher.build_problem({**base, "PLAY_MODE": "gdemu", "BUILD_CONTENT": "campaign"}))
                (repo / "assets_build" / "discs" / "disc3").mkdir(parents=True)
                problem = launcher.build_problem({**base, "PLAY_MODE": "gdrom", "BUILD_CONTENT": "multiplayer"})
                self.assertIn("disc3", problem)
                self.assertIn("never deletes", problem)

    def test_question_checklist_and_doctor(self):
        self.assertEqual(launcher.choose_content({}, lambda _: ""), "campaign")
        self.assertEqual(launcher.choose_content({}, lambda _: "2"), "multiplayer")
        self.assertEqual(launcher.choose_content({"BUILD_CONTENT": "both"}, lambda _: ""), "both")
        self.assertIn("Multiplayer: multiplayer only", launcher.content_menu())
        for text in launcher.CONTENT_TEXT.values():
            self.assertRegex(text, r"\d MB")   # player text: a size in MB
        self.assertIn("BUILD_CONTENT", launcher.KEYS)
        self.assertIn("BUILD_CONTENT", launcher.OPTIONAL)
        bad = [c for c in launcher.run_checks({"BUILD_CONTENT": "nope"}) if "BUILD_CONTENT" in c[1]]
        self.assertEqual(bad[0][0], "FAIL")


class Staging(unittest.TestCase):
    def test_marker_bytes_match_the_game(self):
        c = (ROOT / "tests" / "disc_swap_test.c").read_text(encoding="utf-8")
        for name, single, content, token in (("mp_single", 1, 2, "DISC_IMAGE_MP"), ("camp_single", 1, 1, "DISC_IMAGE_CAMPAIGN"), ("release", 0, 3, "DISC_IMAGE_ALL")):
            self.assertIn(f"{name}[16] = {{ 'D', 'C', 'E', 'I', 'M', 'G', 1, {single}, {token} }}", c)
            self.assertEqual(stage_discs.image_marker(single, content), b"DCEIMG" + bytes((1, single, content)) + bytes(7))
        h = (ROOT / "src" / "disc_swap.h").read_text(encoding="utf-8")
        self.assertIn("#define DISC_IMAGE_CAMPAIGN 1u", h)
        self.assertIn("#define DISC_IMAGE_MP 2u", h)
        self.assertEqual(stage_discs.CONTENTS, {"campaign": 1, "multiplayer": 2, "both": 3})
        with self.assertRaises(ValueError):
            stage_discs.image_marker(True, 0)

    def test_marker_refuses_a_mixed_stage(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "a10").mkdir()
            self.assertIsNone(stage_discs.content_problem(t, "campaign"))
            (t / "bloodgulch").mkdir()
            problem = stage_discs.content_problem(t, "campaign")
            self.assertIn("bloodgulch", problem)
            self.assertIn("Recycle Bin", problem)
            self.assertIn("a10", stage_discs.content_problem(t, "multiplayer"))
            self.assertIsNone(stage_discs.content_problem(t, "both"))
            with self.assertRaises(SystemExit):
                stage_discs.main(["--marker", str(t), "--content", "campaign"])
            self.assertFalse((t / "image.bin").exists())   # refused: nothing written
            (t / "bloodgulch").rmdir()

    def test_marker_single_only_over_a_whole_half(self):
        """Parity 11-03: a partly staged campaign disc keeps its INSERT DISC prompts (single 0, the old presence rule), a stale single 1 is replaced;
        single 1 only when all ten campaign maps have map.bin; a MULTIPLAYER / both marker over a part half is refused, nothing written."""
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "a10").mkdir()
            (t / "a10" / "map.bin").write_bytes(b"m")
            stage_discs.write_marker(t, True, 1)   # stale, from a whole stage before
            self.assertEqual(stage_discs.content_missing(t, "campaign"), [m for m in build_map.MAPS if m != "a10"])
            self.assertEqual(stage_discs.main(["--marker", str(t), "--content", "campaign"]), 0)
            self.assertEqual((t / "image.bin").read_bytes(), stage_discs.image_marker(False, 1))
            for m in build_map.MAPS:
                (t / m).mkdir(exist_ok=True)
                (t / m / "map.bin").write_bytes(b"m")
            self.assertEqual(stage_discs.content_missing(t, "campaign"), [])
            self.assertEqual(stage_discs.main(["--marker", str(t), "--content", "campaign"]), 0)
            self.assertEqual((t / "image.bin").read_bytes(), stage_discs.image_marker(True, 1))
            self.assertEqual(stage_discs.content_missing(t, "both"), list(mp_maps.MP_MAPS))
            with self.assertRaises(SystemExit):
                stage_discs.main(["--marker", str(t), "--content", "both"])
            self.assertEqual((t / "image.bin").read_bytes(), stage_discs.image_marker(True, 1))   # refused: unchanged

    def fake_build(self, t):
        build = t / "build"
        menu = build / "menu"
        menu.mkdir(parents=True)
        for n in ("music.dat", "fonts.pak", "dce_outpost_opening.dcm", "dce_outpost_endtheme.dcm", "dce_outpost_flood.dcm", "gallery_night.dcm",
                  "gallery_long.dcm", "dce_svet_sinteze.dcm", "audio-manifest.json"):
            (menu / n).write_bytes(b"x")
        (menu / "ffmusic").mkdir()
        (menu / "ffmusic" / "music.bin").write_bytes(b"x")
        (build / "gallery" / "disc1").mkdir(parents=True)
        (build / "gallery" / "disc1" / "gallery.pak").write_bytes(b"x")
        (build / "story_art.pak").write_bytes(b"x")
        (build / "d40").mkdir()
        (build / "d40" / "credits_art.pak").write_bytes(b"x")
        (build / "d40" / "audio").mkdir()
        (build / "d40" / "audio" / "credits.dcm").write_bytes(b"DCM1")
        return build

    def test_mp_root_files(self):
        with tempfile.TemporaryDirectory() as t:
            build = self.fake_build(Path(t))
            single = set(stage_discs.mp_root_files(True, build))
            release = set(stage_discs.mp_root_files(False, build))
            for n in stage_discs.MP_SINGLE_DROP:   # Lead 11-03 calls 4 + 5: OUTPOST's two songs + story art (the CREDITS files stay since her order 2026-11-27: one roll on every image)
                self.assertNotIn(n, single)
            self.assertTrue({"credits.dcm", "credits_art.pak"} <= single and {"credits.dcm", "credits_art.pak"} <= release)
            self.assertTrue({"music.dat", "fonts.pak", "gallery.pak", "dce_outpost_flood.dcm", "gallery_night.dcm"} <= single)
            self.assertNotIn("dce_svet_sinteze.dcm", single)   # retired
            self.assertNotIn("audio-manifest.json", single)    # PC only
            self.assertNotIn("ffmusic", single)                # FIREFIGHT's music is the campaign half's
            self.assertTrue({"dce_outpost_opening.dcm", "story_art.pak", "credits_art.pak"} <= release)   # disc 3 keeps today's root set
            self.assertNotIn("gallery_night.dcm", release)     # disc 1's song
            self.assertNotIn("dce_outpost_flood.dcm", release)  # disc 2's songs

    def test_stage_mp_single_and_release(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            build = self.fake_build(t)

            def fake_stage_map(name, disc):
                (disc / name).mkdir(parents=True)
                (disc / name / "map.bin").write_bytes(b"m")
                return 1
            with patch.object(build_map, "built", side_effect=lambda m: m != "wizard"), \
                    patch.object(build_map, "stage_map", side_effect=fake_stage_map), patch.object(build_map, "B", build):
                with self.assertRaisesRegex(ValueError, "wizard not built"):   # Parity 11-03: never a single 1 marker over a part MP half
                    stage_discs.stage_mp(t / "disc_mp", single=True)
                self.assertFalse((t / "disc_mp").exists())
            with patch.object(build_map, "built", return_value=True), \
                    patch.object(build_map, "stage_map", side_effect=fake_stage_map), patch.object(build_map, "B", build):
                got = stage_discs.stage_mp(t / "disc_mp", single=True)
                self.assertEqual(got["maps"], list(mp_maps.MP_MAPS))
                self.assertEqual((t / "disc_mp" / "image.bin").read_bytes(), stage_discs.image_marker(True, 2))
                self.assertFalse((t / "disc_mp" / "story_art.pak").exists())
                self.assertEqual(got["files"], sum(1 for p in (t / "disc_mp").rglob("*") if p.is_file()))
                with self.assertRaisesRegex(ValueError, "Recycle Bin"):   # never over an existing stage
                    stage_discs.stage_mp(t / "disc_mp", single=True)
                stage_discs.stage_mp(t / "disc3", single=False)
                self.assertEqual((t / "disc3" / "image.bin").read_bytes(), stage_discs.image_marker(False, 3))
                self.assertTrue((t / "disc3" / "story_art.pak").exists())
                for stage in ("disc_mp", "disc3"):   # #424 follow-up: the LANGUAGE row is on the MP menu, so each committed translation's menu + HUD table is staged (verify_build_inputs pairs them with the font paks), no OUTPOST story
                    for code in ("ru", "el"):
                        if code in lang_strings.disabled_codes():   # #431: Greek and Japanese are switched off for b6 (LANG_DISABLED_MASK): their tables stay off the disc
                            self.assertFalse((t / stage / f"lang_{code}.bin").exists(), f"{stage}/lang_{code}.bin")
                            continue
                        self.assertTrue((t / stage / f"lang_{code}.bin").is_file(), f"{stage}/lang_{code}.bin")
                        self.assertTrue((t / stage / f"lang_{code}_hud.bin").is_file(), f"{stage}/lang_{code}_hud.bin")
                        self.assertFalse((t / stage / f"lang_{code}_story.bin").exists())
            with patch.object(build_map, "built", return_value=False):
                with self.assertRaisesRegex(ValueError, "--mp-all"):
                    stage_discs.stage_mp(t / "none", single=True)
            self.assertFalse((t / "none").exists())

    def test_add_mp_into_the_campaign_stage(self):
        """F15.exec: the single image of both halves = the campaign stage + every MP map (stage_discs --add-mp), then the marker "both"."""
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            disc = t / "disc"

            def fake_stage_map(name, folder):
                (folder / name).mkdir(parents=True, exist_ok=True)
                (folder / name / "map.bin").write_bytes(b"m")
                (folder / name / "mpgame.bin").write_bytes(b"g")
                return 2
            with patch.object(build_map, "built", return_value=True), patch.object(build_map, "stage_map", side_effect=fake_stage_map):
                with self.assertRaisesRegex(ValueError, "a10/map.bin"):   # never into a folder with no campaign stage
                    stage_discs.add_mp(disc)
                for m in build_map.MAPS:
                    (disc / m).mkdir(parents=True, exist_ok=True)
                    (disc / m / "map.bin").write_bytes(b"c")
                got = stage_discs.add_mp(disc)
                self.assertEqual(got, {"maps": list(mp_maps.MP_MAPS), "bytes": 2 * len(mp_maps.MP_MAPS)})
                self.assertEqual(stage_discs.content_missing(disc, "both"), [])
                self.assertEqual(stage_discs.main(["--marker", str(disc), "--content", "both"]), 0)
                self.assertEqual((disc / "image.bin").read_bytes(), stage_discs.image_marker(True, 3))
            with patch.object(build_map, "built", side_effect=lambda m: m != "wizard"):
                with self.assertRaisesRegex(ValueError, "wizard not built"):
                    stage_discs.add_mp(disc)


class Wiring(unittest.TestCase):
    def text(self, rel):
        return (ROOT / rel).read_text(encoding="utf-8")

    def test_game_reads_the_marker_and_keeps_the_old_rule(self):
        prompt = self.text("src/disc_prompt.c")
        self.assertIn('fs_open("/cd/image.bin", O_RDONLY)', prompt)
        self.assertIn("single_image = disc_image_single(&image_marker, all_present, NULL);", prompt)
        self.assertIn("disc_swap_all_present(&io, MAP_COUNT)", prompt)   # no marker: the presence rule as before
        self.assertIn("unsigned disc_image_halves(void)", self.text("src/disc_prompt.h"))
        self.assertNotIn("DCE_MULTIPLAYER", prompt[prompt.index("static int single_image"):prompt.index("unsigned disc_image_halves(void) {")])

    def test_build_game_content_switch(self):
        ps = self.text("tools/build-game.ps1")
        self.assertIn('[ValidateSet("campaign", "multiplayer", "both")][string]$Content = "campaign"', ps)
        self.assertIn("--mp-all --effort $BakeEffort", ps)
        self.assertIn('"--mp-stage", $mpDest', ps)
        self.assertIn('$MakeArgs += @("MP_PADDING=0")', ps)
        self.assertIn('"--marker", (Join-Path $root "assets_build\\disc"), "--content", $(if ($Content -eq "both") { "both" } else { "campaign" })', ps)
        self.assertIn('"--add-mp", (Join-Path $root "assets_build\\disc")', ps)   # F15.exec: both = the MP maps into the campaign stage, before the marker
        self.assertLess(ps.index("& $py @addMp"), ps.index("& $py @markArgs"))
        self.assertIn('--all @(if ($Content -eq "both") { "--mp-all" })', ps)
        self.assertIn('name @(if ($Content -eq "both") { "--content", "both" })', ps)
        self.assertIn("name --content multiplayer", ps)
        # #249: both / multiplayer images carry crossplay + console online setup with no flag typed; the campaign image does not
        self.assertIn('if ($Content -ne "campaign") { foreach ($f in "MP_CHUPATHINGY", "DIRECTORY_CONSOLE_SETUP")', ps)
        self.assertIn('if (-not ($MakeArgs -match "^$f=")) { $MakeArgs += "$f=1" }', ps)
        self.assertLess(ps.index('$MakeArgs = @("mp-disc")'), ps.index('"MP_CHUPATHINGY", "DIRECTORY_CONSOLE_SETUP"'))   # after the mp-disc swap (its Count -eq 1 check)
        self.assertFalse([c for c in ps if ord(c) < 32 and c not in "\n\t"], "a control character in build-game.ps1")

    def test_build_map_mp_all(self):
        src = self.text("tools/assets/build_map.py")
        self.assertIn('parser.add_argument("--mp-all"', src)
        self.assertIn("names += [m for m in mp_maps.MP_MAPS if m not in names]", src)


if __name__ == "__main__":
    unittest.main()
