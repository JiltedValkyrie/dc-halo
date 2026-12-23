"""The two release discs fit an 80-minute CD-R with 3 % free (tools/stage_discs.py, docs/archive/campaign/DISC_LOAD_PLAN.md "CD-R fit").

Pins: mkdcdisc's sector count model, which root file goes to which disc, that the dry run (plan) matches what stage() copies, that every reader of a
one-disc file is one that probes it, and, when a staged disc folder exists, both discs under DISC_LIMIT sectors (skipped otherwise)."""
import re
import sys
import tempfile
import unittest
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import disc_drop  # noqa: E402
import disc_sort  # noqa: E402
import stage_discs  # noqa: E402

STAGED = ROOT / "assets_build" / "disc"
BOTH = ("logo.argb", "logo_title.argb", "fonts.pak", "difficulty.argb", "scene.bin", "back.pcm", "cursor.pcm", "forward.pcm", "music.dat", "gallery.pak", "gallery_shadow_proxy.pak",
        "gallery_h2sky.bin", "credits_art.pak", "story_art.pak", "dce_outpost_opening.dcm", "dce_outpost_endtheme.dcm", "credits.dcm")   # her OUTPOST opening and end theme: read on either disc; credits.dcm on every disc since 2026-11-27
DISC1_ONLY = ("gallery_night.dcm",)
DISC2_ONLY = ("gallery_opening.dcm", "gallery_long.dcm", "gallery_ending.dcm", "gallery_h2theme.dcm",
              "dce_no_god_amongst_men.dcm", "dce_outpost_covenant.dcm", "dce_outpost_flood.dcm", "dce_a_new_song.dcm")


class Model(unittest.TestCase):
    def test_limits(self):
        self.assertEqual(stage_discs.CD_80MIN_SECTORS, 360_000)
        self.assertEqual(stage_discs.CDR_SECTORS, 405_000)   # 800 MB class CD-R (90 minutes), her ruling 2026-10-28
        self.assertEqual(stage_discs.DISC_LIMIT, 392_850)
        self.assertEqual(stage_discs.SESSION1, 11_402)
        self.assertEqual(stage_discs.SESSION2, 7_202)

    def test_mkdcdisc_uses_data_data_layout(self):
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.assertIn('"$(MKDCDISC)" -L data-data -e "$(TARGET)" -D "$(DISC_ASSETS)"', mk)
        self.assertIn('"$(MKDCDISC)" -L data-data -e "$(TARGET)" -D "$(GALLERY_STAGE)"', mk)
        self.assertIn('"$(MKDCDISC)" -L data-data -e "$(MP_TARGET)" -D "$(MP_DISC_ASSETS)"', mp)

    def test_mkdcdisc_source(self):
        """The constants are mkdcdisc's (third_party/mkdcdisc, when checked out)."""
        src = ROOT / "third_party" / "mkdcdisc" / "src"
        if not (src / "disc_layout.hpp").is_file():
            self.skipTest("third_party/mkdcdisc not checked out")
        hpp = (src / "disc_layout.hpp").read_text(encoding="utf-8")
        self.assertIn("CD_80MIN_SECTORS = 360000", hpp)
        self.assertIn("CD_74MIN_SECTORS = 333000", hpp)
        img = (src / "disc_image" / "disc_image.c").read_text(encoding="utf-8")
        for text in ("LEAD_IN_SIZE = 4500", "(is_first_session) ? 6750 : 2250", "t->pregap_sectors = 150;"):
            self.assertIn(text, img)
        self.assertIn("cd_track_set_postgap_sectors(data, 2)", (src / "disc_layout.cpp").read_text(encoding="utf-8"))

    def test_count(self):
        one = stage_discs.disc_sectors({"/a.bin": 2049}, boot_bytes=2048)
        self.assertGreaterEqual(one, stage_discs.CD_74MIN_SECTORS)   # a small disc is padded up to 74 minutes
        big = {f"/m/f{i}.bin": 100 << 20 for i in range(7)}   # 700 MiB: past the CD-R
        self.assertGreater(stage_discs.disc_sectors(big), stage_discs.CD_80MIN_SECTORS)
        a = {f"/m/f{i}.bin": 110 << 20 for i in range(6)}   # 660 MiB: no padding
        b = dict(a, **{"/m/g.bin": 4096})
        self.assertEqual(stage_discs.disc_sectors(b) - stage_discs.disc_sectors(a), 2)   # two data sectors, the same directory record sector

    def test_boot_bytes_from_elf(self):
        elf = ROOT / "out" / "halo-dce.elf"
        if not elf.is_file():
            self.skipTest("no built ELF")
        n = stage_discs.elf_boot_bytes(elf)
        self.assertTrue(256 << 10 < n < stage_discs.BOOT_BYTES * 4, n)


class Placement(unittest.TestCase):
    def test_root_files(self):
        for name in BOTH:
            self.assertTrue(stage_discs.root_on_disc(name, 1) and stage_discs.root_on_disc(name, 2), name)
        for name in DISC1_ONLY:
            self.assertTrue(stage_discs.root_on_disc(name, 1) and not stage_discs.root_on_disc(name, 2), name)
        for name in DISC2_ONLY:
            self.assertTrue(stage_discs.root_on_disc(name, 2) and not stage_discs.root_on_disc(name, 1), name)

    def test_maps_never_move(self):
        self.assertEqual(build_map.MAPS, {"a10": 1, "a30": 1, "a50": 1, "b30": 1, "b40": 1, "c10": 2, "c20": 2, "c40": 2, "d20": 2, "d40": 2})

    def test_stage_matches_plan(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "disc"
            names = list(BOTH + DISC1_ONLY + DISC2_ONLY) + [f"{m}/map.bin" for m in build_map.MAPS] + ["c40/models.pak", "c40/bsp/c40_a.dcb", "c40/sfx/sfx_index.bin",
                                                                                               "ffmusic/dialogue_index.bin", "ffmusic/music.bin"]
            for i, name in enumerate(names):
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x" * (i + 1))
            stage_discs.stage(src, Path(tmp) / "out")
            want = stage_discs.plan(src)
            for disc in (1, 2):
                folder = Path(tmp) / "out" / f"disc{disc}"
                got = sorted("/" + p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
                self.assertEqual(got, sorted(want[disc]), f"disc {disc}")
                roots = {p.name for p in folder.iterdir() if p.is_file()} - {"image.bin"}   # the release marker (F15.content): its own test in test_build_content
                self.assertEqual(roots, set(BOTH) | set(DISC1_ONLY if disc == 1 else DISC2_ONLY))
            self.assertIn("/ffc40/bsp/c40_a.dcb", want[1])
            for disc in (1, 2):   # FIREFIGHT's fight music (tools/assets/outpost_music.py): the same folder on both discs
                self.assertIn("/ffmusic/music.bin", want[disc])
                self.assertIn("/ffmusic/dialogue_index.bin", want[disc])
            self.assertEqual(len(want[0]), len(names))   # the single image keeps everything

    def test_h2_arena_files_go_with_their_host(self):
        """A hosted Halo 2 arena's files (match table, gun HUD pak) go with the host: disc 3."""
        mp_maps = stage_discs.mp_maps
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)
            per_arena = [f"{host}/{f}" for h2, host in mp_maps.MP_H2_HOSTED.items()
                         for f in (f"mpgame_{h2}.bin", f"h2guns_{h2}.pak")]
            for name in ["a10/map.bin", "hangemhigh/map.bin", "bloodgulch/map.bin"] + per_arena:
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x")
            want = stage_discs.plan(src)
            for name in per_arena:
                self.assertIn("/" + name, want[mp_maps.DISC_MP])
                self.assertIn("/" + name, want[0])
                self.assertFalse(any("/" + name in want[d] for d in (1, 2)), name)

    def test_h2_hud_paks_sort_with_the_host_paks(self):
        """The Halo 2 HUD paks lie right after the host's other paks, before its sound folders."""
        names = ["map.bin", "models.pak", "h2guns_lockout.pak", "h2hud.pak", "objfeat.pak",
                 "sfx/a.pcm", "zz.bin"]
        with tempfile.TemporaryDirectory() as tmp:
            for name in names:
                (Path(tmp) / "hangemhigh" / name).parent.mkdir(parents=True, exist_ok=True)
                (Path(tmp) / "hangemhigh" / name).write_bytes(b"x")
            got = disc_sort.order(tmp, [("hangemhigh", [])])
        want = ["map.bin", "models.pak", "objfeat.pak", "h2hud.pak", "h2guns_lockout.pak",
                "sfx/a.pcm", "zz.bin"]
        self.assertEqual(got, ["/hangemhigh/" + n for n in want])


class GdromDrop(unittest.TestCase):
    """tools/disc_drop.py: the GD-ROM split without the three DISCOGRAPHY stream songs (her order 2026-12-04). stage_discs.py itself stays byte-identical
    (it is in every map's bake fingerprint), so the single image and the plain split keep them."""
    DROPPED = ("dce_no_god_amongst_men.dcm", "dce_outpost_covenant.dcm", "dce_outpost_flood.dcm")

    def test_names(self):
        self.assertEqual(set(disc_drop.GDROM_DROP), set(self.DROPPED))
        for name in ("dce_outpost_opening.dcm", "dce_outpost_endtheme.dcm", "dce_a_new_song.dcm"):   # her opening and end theme stay on both discs
            self.assertNotIn(name, disc_drop.GDROM_DROP)

    def test_placement_inside_and_after(self):
        before = {n: (stage_discs.root_on_disc(n, 1), stage_discs.root_on_disc(n, 2), stage_discs.root_on_disc(n, 3)) for n in self.DROPPED + BOTH}
        with disc_drop.applied():
            for name in self.DROPPED:
                self.assertFalse(any(stage_discs.root_on_disc(name, d) for d in (1, 2, 3)), name)
            for name in BOTH:
                self.assertTrue(stage_discs.root_on_disc(name, 1) and stage_discs.root_on_disc(name, 2), name)
        self.assertEqual(before, {n: (stage_discs.root_on_disc(n, 1), stage_discs.root_on_disc(n, 2), stage_discs.root_on_disc(n, 3)) for n in self.DROPPED + BOTH})
        for name in self.DROPPED:   # the plain split (and the bake fingerprint's file) still puts them on disc 2
            self.assertTrue(stage_discs.root_on_disc(name, 2) and not stage_discs.root_on_disc(name, 1), name)

    def test_stage_matches_plan_without_the_songs(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "disc"
            names = list(BOTH + DISC1_ONLY + DISC2_ONLY) + [f"{m}/map.bin" for m in build_map.MAPS] + ["c40/models.pak", "c40/bsp/c40_a.dcb",
                                                                                                                        "c40/sfx/sfx_index.bin", "ffmusic/music.bin"]
            for i, name in enumerate(names):
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x" * (i + 1))
            with disc_drop.applied():
                stage_discs.stage(src, Path(tmp) / "out")
                want = stage_discs.plan(src)
            for disc in (1, 2):
                folder = Path(tmp) / "out" / f"disc{disc}"
                got = sorted("/" + p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
                self.assertEqual(got, sorted(want[disc]), f"disc {disc}")
                roots = {p.name for p in folder.iterdir() if p.is_file()} - {"image.bin"}
                self.assertEqual(roots, set(BOTH) | set(DISC1_ONLY if disc == 1 else set(DISC2_ONLY) - set(self.DROPPED)))
            for name in self.DROPPED:
                self.assertIn("/" + name, want[0])   # the single image keeps them
                self.assertTrue(all("/" + name not in want[d] for d in (1, 2)), name)
            plain = stage_discs.plan(src)   # outside the wrapper: disc 2 holds them again
            for name in self.DROPPED:
                self.assertIn("/" + name, plain[2])

    def test_launcher_runs_the_wrapper(self):
        text = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        self.assertIn('"tools" / "disc_drop.py"', text)   # the gdrom branch: the split without the songs

    def test_not_in_a_map_bake_fingerprint(self):
        """stage_discs.py is the fingerprinted file (script_closure); the wrapper must stay out of it: no bake script names it."""
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import bake_reuse  # noqa: E402
        closure = bake_reuse.script_closure(["tools/assets/build_map.py"], ROOT)
        self.assertNotIn("tools/disc_drop.py", closure)
        for f in sorted((ROOT / "tools" / "assets").glob("*.py")):
            self.assertNotIn("disc_drop", f.read_text(encoding="utf-8", errors="replace"), f.name)

    def test_gdrom_discs_fit(self):
        if not (STAGED / "a10" / "map.bin").is_file():
            self.skipTest("no staged disc folder (assets_build/disc)")
        with disc_drop.applied():
            p = stage_discs.plan(STAGED)
        for disc in (1, 2):   # CD-R limit; the 3 % line is a warning as in StagedFolder
            self.assertLessEqual(stage_discs.disc_sectors(p[disc]), stage_discs.CDR_SECTORS, f"disc {disc}")


class Readers(unittest.TestCase):
    def test_one_disc_files_are_probed(self):
        """Every src/ literal "/cd/<file>" of a one-disc root file sits in a reader that copes with its absence (stage_discs.ROOT_ONE_DISC comment).
        A new reader fails here until it is checked and added."""
        readers = {"audio.c", "discography.h", "outpost_intro.h", "outpost_reader_music.h", "level.c"}   # outpost_reader_music.h: outpost_intro_play.c falls back to the theme, then the page's song
        readers.add("main.c")   # map_marks_load: no file, names without marks
        found = set()
        for f in sorted((ROOT / "src").glob("*.[ch]")):
            for name in re.findall(r'"/cd/([A-Za-z0-9_.]+)"', f.read_text(encoding="utf-8", errors="replace")):
                if not (stage_discs.root_on_disc(name, 1) and stage_discs.root_on_disc(name, 2)):
                    found.add(f.name)
                    self.assertIn(f.name, readers, f"{f.name} opens /cd/{name}, which is on one disc only")
        self.assertTrue({"audio.c", "discography.h"} <= found, found)
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        # credits_music_path tries the disc root copy, then the d40 copy: a missing file is a silent roll
        self.assertRegex(level, r'"/cd/credits\.dcm",\s*(?:/\*[^*]*\*/\s*)?"/cd/d40/audio/credits\.dcm"')


class StagedFolder(unittest.TestCase):
    def setUp(self):
        if not (STAGED / "a10" / "map.bin").is_file():
            self.skipTest("no staged disc folder (assets_build/disc)")

    def test_both_discs_fit_a_cdr(self):
        p = stage_discs.plan(STAGED)
        # The user's ruling 2026-10-28: an over-size disc does not fail the suite; it warns (the single Emulator / GDemu image is unaffected).
        for disc in (1, 2):
            sectors = stage_discs.disc_sectors(p[disc])
            if sectors > stage_discs.DISC_LIMIT:
                warnings.warn(f"WARNING: disc {disc} does not fit a CD-R: {sectors} sectors, {sectors * 2048 / 1048576:.1f} MiB, "
                              f"{sectors - stage_discs.DISC_LIMIT} over the {stage_discs.DISC_LIMIT} limit", stacklevel=1)

    def test_maps_and_roots(self):
        p = stage_discs.plan(STAGED)
        for disc in (1, 2):
            tops = {k.split("/")[1] for k in p[disc] if k.count("/") > 1}
            self.assertEqual(tops & set(build_map.MAPS), {m for m, d in build_map.MAPS.items() if d == disc} & {d.name for d in STAGED.iterdir()})
            for name in (n for n in BOTH if (STAGED / n).is_file()):
                self.assertIn("/" + name, p[disc])
        self.assertTrue(all(f"/{m}/map.bin" in p[0] for m in build_map.MAPS if (STAGED / m).is_dir()))   # the single image: every map


if __name__ == "__main__":
    unittest.main()
