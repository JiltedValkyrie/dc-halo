"""#316 (her order 2026-11-12): the launcher builds EXACTLY like Lead's full release (TESTER) image: tools/release_build.py holds the image arguments and
the gates (Parity's release list, the b13 batch moved into the repo), tools/audio_consistency.py the audio gate, launcher.build_steps runs them in order."""
import ast
import hashlib
import json
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "launcher"), str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import audio_consistency  # noqa: E402
import launcher  # noqa: E402
import release_build as rb  # noqa: E402

PS = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass"]


# Readers of a keep kind's file name that are NOT writers, reviewed by hand (Parity 316d): (kind, tool) -> why it is not in KEEP_WRITERS.
DROPPED = {
    ("dcc", "tools/assets/cinematic_vehicles.py"): "reads the .dcc (the vehicle ground probe, GroundProbe / PlaneProbe); writes nothing",
    ("dcb", "tools/assets/ambient_bank.py"): "reads the .dcb; its writes are ambient.bin (listed under ambient) and loops, details, report",
    ("dcb", "tools/assets/arena_bake.py"): "reads the .dcb (collision); writes its report text and <map>.bin rows, no keep name",
    ("dcb", "tools/assets/arena_census.py"): "reads the .dcb; writes census.json",
    ("dcb", "tools/assets/static_bakes.py"): "reads the .dcb (the visibility key, #310); its writes are bsp/<name>.vis (listed under vis)",
    ("dcb", "tools/assets/build_map.py"): "copies the BSPs into disc/ only (stage_map, stage_a10_disc, stage_mp_hosted): KEEP_SKIP",
    ("dcb", "tools/assets/convert_campaign.py"): "writes .dccp packages, not a .dcb",
    ("dcb", "tools/assets/convert_placements.py"): "reads the .dcb and .dcc; writes bsp/<short>.pl and placements.json",
    ("dcb", "tools/assets/export_chunk_vis.py"): "reads the .dcb; the file it writes is the .vis (listed under vis)",
    ("dcb", "tools/assets/h2_ambience.py"): "mark_staged writes the staged disc copy only (KEEP_SKIP); build writes ambient.bin (listed under ambient)",
    ("dcb", "tools/assets/sfx_areas.py"): "reads the .dcb; writes sfx_<group>.bin and json, no keep name",
    ("dcb", "tools/assets/stage_h2_arena.py"): "writes the host's staged folder (disc/<host>): KEEP_SKIP",
    ("dcb", "tools/assets/vehicle_audio.py"): "writes vehsfx.bin and loops.bin, no keep name",
    ("dcc", "tools/assets/arena_bake.py"): "reads the .dcc (collision) for the arena centres; writes its report and rows",
    ("dcc", "tools/assets/build_map.py"): "copies into disc/ only (KEEP_SKIP)",
    ("dcc", "tools/assets/convert_placements.py"): "reads the .dcc; writes .pl and placements.json",
    ("dcc", "tools/assets/recorded_paths.py"): "reads the .dcc through PlaneProbe; writes paths and reports",
    ("dialogue_index", "tools/assets/build_map.py"): "reads the index; copies it into disc/ only (KEEP_SKIP)",
    ("dialogue_index", "tools/assets/convert_subtitles.py"): "reads dialogue_index.bin (the permutation rank); writes only subtitles_<code>.bin",
    ("vis", "tools/assets/build_map.py"): "copies the .vis into disc/ only (KEEP_SKIP)",
}
FILE_NAME = re.compile(r"[\w.{}*-]*\.\w+")   # a file-name-like string constant (f-string parts and glob patterns included)


def scan_writers(base, prefix="tools"):
    """(kind, '<prefix>/<path>') for every function under base that writes (open in a write mode, write_bytes, write_text, copy, replace, any call with
    write in its name: a tool's own helper such as static_bakes.write_atomic, ...) and names a keep file of that kind in a string constant of its code
    (docstrings and comments do not count). A reader is not reported."""
    return scan_sources(((f"{prefix}/{p.relative_to(base).as_posix()}", p.read_text(encoding="utf-8", errors="replace"))
                         for p in sorted(Path(base).rglob("*.py"))))


def scan_sources(sources):
    """scan_writers over (repo-relative path, source text) pairs: the same scan for another commit's tools/ read from git (no checkout)."""
    found = set()
    for rel, text in sources:
        try:
            tree = ast.parse(text)
        except SyntaxError:
            continue
        for fn in ast.walk(tree):
            if not isinstance(fn, (ast.FunctionDef, ast.AsyncFunctionDef)):
                continue
            body = fn.body[1:] if fn.body and isinstance(fn.body[0], ast.Expr) and isinstance(fn.body[0].value, ast.Constant) else fn.body
            code = ast.Module(body=body, type_ignores=[])
            if not any(isinstance(c, ast.Call) and is_write_call(c) for c in ast.walk(code)):
                continue
            kinds = set()
            for node in ast.walk(code):
                if isinstance(node, ast.Constant) and isinstance(node.value, str):
                    for token in re.split(r"[/\\]", node.value):
                        if FILE_NAME.fullmatch(token):
                            kinds |= {kind for pattern, kind in rb.KEEP_KINDS if pattern.search(token)}
            found |= {(kind, rel) for kind in kinds}
    return found


def is_write_call(call):
    func = call.func
    name = func.attr if isinstance(func, ast.Attribute) else func.id if isinstance(func, ast.Name) else ""
    if "write" in name.lower() and not name.startswith(("can_", "is_", "has_")):   # write_bytes, f.write, a tool's own helper (write_atomic, ...);
        return True                                                                  # a can_write predicate is a question, not a write
    if name in ("savez", "savez_compressed", "tofile", "rename", "replace", "copy", "copy2", "copyfile", "move", "copytree"):
        return True
    if name == "open":
        mode = call.args[1] if len(call.args) > 1 else next((k.value for k in call.keywords if k.arg == "mode"), None)
        return isinstance(mode, ast.Constant) and isinstance(mode.value, str) and bool(re.search(r"[wax]", mode.value))
    return False


class FakeGit:
    def __init__(self, head="a" * 40, dirty="", diff="", diff_code=0):
        self.head, self.dirty, self.diff, self.diff_code = head, dirty, diff, diff_code

    def __call__(self, argv, **kw):
        if "diff" in argv:
            return subprocess.CompletedProcess(argv, self.diff_code, self.diff, "")
        out = self.head if "rev-parse" in argv else self.dirty if "status" in argv else ""
        return subprocess.CompletedProcess(argv, 0, out, "")


class ReleaseArguments(unittest.TestCase):
    def test_launcher_release_steps_pin_the_build_game_arguments(self):
        steps = launcher.build_steps({"PLAY_MODE": "emulator", "BUILD_CONTENT": "both", "BAKE_RESERVE_THREADS": "4"})
        labels = [label for label, _ in steps]
        self.assertEqual(labels[4:], ["Check the tree and note what the bake must not change", "Bake both halves", "Check the bake",
                                      "Compile the game and write the disc image"])
        script = str(ROOT / "tools" / "build-game.ps1")
        self.assertEqual(steps[4][1][1:], [str(rb.ROOT / "tools" / "release_build.py"), "preflight"])
        no_lang_all = "Remove-Item Env:DCE_LANG_ALL -ErrorAction SilentlyContinue; "   # #431 (Parity): the release path never takes the Greek / Japanese test flag
        self.assertEqual(steps[5][1], PS + ["-Command", f"{no_lang_all}& '{script}' -Content both -BakeOnly; exit $LASTEXITCODE"])
        self.assertEqual(steps[6][1][1:], [str(rb.ROOT / "tools" / "release_build.py"), "gates"])
        budget = launcher.bake_limits().budget(reserve="4")
        self.assertEqual(steps[7][1][:5], PS + ["-Command"])
        self.assertEqual(steps[7][1][5], f"{no_lang_all}& '{script}' -Content both -SkipProfileBake -Tester -MakeArgs @('disc','-j{budget}','LANG_ALL=0'); exit $LASTEXITCODE")
        self.assertEqual(launcher.build_steps({"PLAY_MODE": "gdemu", "BUILD_CONTENT": "both", "BAKE_RESERVE_THREADS": "4"}), steps)   # GDemu = emulator image

    def test_launcher_image_is_the_tester_path(self):
        # Lead's TESTER image (bake_b13 Build-Image 'tester', now release_build.images): build-game.ps1 -Content both -SkipProfileBake -Tester -MakeArgs disc,-jN
        self.assertEqual(rb.RELEASE_IMAGE_ARGS, rb.PARITYTEST_IMAGE_ARGS + ("-Tester",))
        self.assertEqual(rb.PARITYTEST_IMAGE_ARGS, ("-Content", "both", "-SkipProfileBake"))
        self.assertEqual(rb.make_args(28), ["disc", "-j28", "LANG_ALL=0"])   # #431: an RC never takes DCE_LANG_ALL
        src = (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8")
        self.assertIn('("tester", RELEASE_IMAGE_ARGS, tester)', src)   # Lead's batch and the launcher take the same tuple
        ps = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertIn('@(if ($Tester) { "--tester" })', ps)   # -Tester = build_number.py name --tester: no -PARITYTEST, SERIAL_VERBOSE 0 from the name
        self.assertIn("[ValidateSet(0, 1, 3)][int]$BakeEffort = 0", ps)   # -BakeOnly with no -BakeEffort = every map at once
        doc = (ROOT / "docs" / "BUILD.md").read_text(encoding="utf-8")
        self.assertIn("build-game.ps1 -Content both -SkipProfileBake -Tester -MakeArgs disc,-j<cores>", doc)

    def test_tester_name_and_mp_approval(self):
        import build_number
        self.assertFalse(build_number.MP_APPROVED)
        self.assertFalse(launcher.MP_APPROVED)
        name = build_number.image_name(content="both", tester=True)
        self.assertRegex(name, launcher.IMAGE_NAMES["both"])
        self.assertNotIn("PARITYTEST", name)
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(launcher.built_image({"DC_OUT": tmp, "BUILD_CONTENT": "both"}).name, "halo-dce-v*-b*-full-mp*.cdi")
            self.assertEqual(launcher.built_image({"DC_OUT": tmp, "BUILD_CONTENT": "multiplayer"}).name, "halo-dce-v*-b*-mp*-PARITYTEST.cdi")

    def test_cli_prints_the_image_arguments(self):
        result = subprocess.run([sys.executable, "-B", str(ROOT / "tools" / "release_build.py"), "image-args"], capture_output=True, text=True)
        self.assertEqual(result.stdout.split(), list(rb.RELEASE_IMAGE_ARGS))


class KeepIdentical(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.built = self.tmp / "assets_build"
        for rel in ("a30/bsp/a30_a.dcb", "a30/bsp/a30_a.vis", "a30/collision.pak", "a30/audio/dialogue_index.bin", "a30/models.pak",
                    "disc/a30/bsp/a30_a.dcb", "a30/static_bakes_candidate/a30_a.vis"):
            (self.built / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.built / rel).write_bytes(rel.encode())
        self.keep, self.last = self.tmp / "keep.txt", self.tmp / "last_bake.json"
        self.lines = []

    def save(self, run, built=None):
        rb.keep_save(self.keep, built or self.built, run, self.last)

    def compare(self, run):
        with patch.object(rb, "LOGS", self.tmp):
            return rb.keep_compare(self.keep, self.built, run, self.lines.append, self.last)

    def made_by(self, run):
        rb.record_bake(run, self.last)

    def test_selection_has_the_chunk_visibility_and_leaves_out_the_staged_disc_and_the_candidates(self):
        self.assertEqual([p.relative_to(self.built).as_posix() for p in rb.keep_files(self.built)],
                         ["a30/audio/dialogue_index.bin", "a30/bsp/a30_a.dcb", "a30/bsp/a30_a.vis", "a30/collision.pak"])   # Parity 2: bsp/*.vis

    def test_same_bytes_passes(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        self.assertEqual("", self.compare(FakeGit()))
        self.assertIn("4 file(s) compared, 0 changed", self.lines[-1])

    def test_changed_file_with_no_producer_change_stops(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"other")
        line = self.compare(FakeGit())
        self.assertIn("1 file(s) a bake must never change did change while their producers did not", line)
        self.assertIn("a30/bsp/a30_a.vis", line)
        # a newer commit that changed no generator (docs, src/, tests) is the same rule
        self.save(FakeGit(head="b" * 40))
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"third")
        self.assertIn("while their producers did not", self.compare(FakeGit(head="b" * 40, diff="")))

    def test_a_change_passes_only_when_its_own_producer_changed(self):
        # Parity 2026-11-12 (316b): per keep file, its producer; any other change stops naming the file
        self.made_by(FakeGit())
        self.save(FakeGit(head="b" * 40))
        (self.built / "a30" / "bsp" / "a30_a.dcb").write_bytes(b"other")
        self.assertEqual("", self.compare(FakeGit(head="b" * 40, diff="tools/assets/convert_bsp.py\n")))
        self.assertIn("1 change(s), each with its producer changed since aaaaaaaa", self.lines[-1])
        self.assertEqual("a30/bsp/a30_a.dcb: tools/assets/convert_bsp.py\n", (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))
        (self.built / "a30" / "bsp" / "a30_a.vis").write_bytes(b"other")   # the .vis writer (export_chunk_vis) did not change
        line = self.compare(FakeGit(head="b" * 40, diff="tools/assets/convert_bsp.py\nsrc/level.c\n"))
        self.assertIn("1 file(s) a bake must never change did change while their producers did not (first: a30/bsp/a30_a.vis)", line)
        self.assertIn("a30/bsp/a30_a.vis: NO producer changed", (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))
        self.assertIn("not in this clone's history", self.compare(FakeGit(head="b" * 40, diff_code=128)))

    def test_producers_are_the_writers_that_can_write_the_path_and_their_module_imports(self):
        self.assertIn("tools/assets/convert_bsp.py", rb.producer_files(rb.writers_for("a30/bsp/a30_a.dcb", "dcb")))
        self.assertIn("tools/assets/convert_collision.py", rb.producer_files(rb.writers_for("a30/bsp/a30_a.dcc", "dcc")))
        self.assertIn("tools/assets/build_dialogue.py", rb.producer_files(rb.writers_for("a30/audio/dialogue_index.bin", "dialogue_index")))
        self.assertIn("tools/assets/ambient_bank.py", rb.producer_files(rb.writers_for("a30/sfx/ambient.bin", "ambient")))
        for rel, kind in (("a.dcb", "dcb"), ("a.dcc", "dcc"), ("a.vis", "vis"), ("ambient.bin", "ambient"), ("dialogue_index.bin", "dialogue_index")):
            self.assertLess(len(rb.producer_files(rb.writers_for(rel, kind))), 30, rel)   # never the whole bake (a transitive closure is about 92)

    def test_writers_are_narrowed_by_the_path_of_the_file(self):
        cases = {
            ("a30/bsp/a30_a.dcb", "dcb"): ("tools/assets/convert_bsp.py", "tools/assets/refresh_materials.py"),
            # F-BSP-CHUNKS: a half is cut from the baked base, so a change to the base's writers explains it too, and only cut_bsp_chunks cuts it
            ("a30/bsp/a30_a_out.dcb", "dcb"): ("tools/assets/convert_bsp.py", "tools/assets/refresh_materials.py", "tools/assets/cut_bsp_chunks.py"),
            ("a30/bsp/a30_a_cave.dcb", "dcb"): ("tools/assets/convert_bsp.py", "tools/assets/refresh_materials.py", "tools/assets/cut_bsp_chunks.py"),
            ("h2/midship/midship.dcb", "dcb"): ("tools/assets/convert_h2bsp.py",),
            ("h2/midship/midship.dcc", "dcc"): ("tools/assets/convert_h2bsp.py",),
            ("a30/bsp/a30_a.dcc", "dcc"): ("tools/assets/convert_collision.py",),
            ("a30/bsp/a30_b.vis", "vis"): ("tools/assets/export_chunk_vis.py", "tools/assets/static_bakes.py"),
            ("h2/midship/midship.vis", "vis"): (),   # no vis writer writes into h2/
            ("a30/sfx/ambient.bin", "ambient"): ("tools/assets/ambient_bank.py",),
            ("hangemhigh/sfx/ambient.bin", "ambient"): ("tools/assets/ambient_bank.py", "tools/assets/h2_ambience.py"),
            ("a30/audio/dialogue_index.bin", "dialogue_index"): ("tools/assets/build_dialogue.py", "tools/assets/discography_pack.py"),
            ("audio/dialogue_index.bin", "dialogue_index"): ("tools/assets/build_dialogue.py", "tools/assets/discography_pack.py"),
            ("menu/dialogue_index.bin", "dialogue_index"): ("tools/assets/outpost_music.py",),
            ("a30/vis/x.dcb", "dcb"): (),   # no writer puts a .dcb in that folder: a change there cannot be explained
        }
        for (rel, kind), want in cases.items():
            self.assertEqual(rb.writers_for(rel, kind), want, rel)
        self.assertEqual(rb.writers_for("a.dcb", "dcb"), rb.KEEP_WRITERS["dcb"])   # no folder above the file: the whole list of its kind

    def test_no_silent_skip(self):
        # Parity 1: a dirty tree after the bake, a source change during the build, or no hashes from before all STOP
        self.made_by(FakeGit())
        self.save(FakeGit())
        self.assertIn("the bake changed a tracked file (src/level.c)", self.compare(FakeGit(dirty=" M src/level.c")))
        self.assertIn("changed while this build ran", self.compare(FakeGit(head="b" * 40)))
        self.keep.unlink()
        self.assertIn("run python tools/release_build.py preflight", self.compare(FakeGit()))

    def test_first_bake_has_nothing_to_protect(self):
        self.save(FakeGit(), built=self.tmp / "empty")
        self.assertEqual("", self.compare(FakeGit()))
        self.assertIn("first bake", self.lines[-1])

    def test_the_settings_hash_never_writes_the_disc_paths(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        head = json.loads(self.keep.read_text(encoding="utf-8").splitlines()[0])
        self.assertEqual(set(head), {"now", "made_by"})
        self.assertEqual(set(head["now"]), {"head", "clean", "settings"})
        self.assertRegex(head["now"]["settings"], r"^[0-9a-f]{16}$")

    def test_a_writer_of_another_path_does_not_explain_a_file(self):
        # Parity 316d, per file: refresh_materials.py writes a campaign BSP, so it explains a30's .dcb and cannot explain a Halo 2 arena's; the
        # arena's writer is convert_h2bsp.py (and the modules it imports at module level: convert_bsp among them, not refresh_materials)
        (self.built / "h2" / "midship").mkdir(parents=True)
        (self.built / "h2" / "midship" / "midship.dcb").write_bytes(b"h2")
        self.made_by(FakeGit())
        self.save(FakeGit(head="b" * 40))
        (self.built / "a30" / "bsp" / "a30_a.dcb").write_bytes(b"other")
        (self.built / "h2" / "midship" / "midship.dcb").write_bytes(b"other")
        line = self.compare(FakeGit(head="b" * 40, diff="tools/assets/refresh_materials.py\n"))
        self.assertIn("1 file(s) a bake must never change did change while their producers did not (first: h2/midship/midship.dcb)", line)
        self.assertEqual("h2/midship/midship.dcb: NO producer changed\na30/bsp/a30_a.dcb: tools/assets/refresh_materials.py\n",
                         (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))

    def test_a_hosted_ambient_bed_is_explained_only_by_its_own_writers(self):
        (self.built / "hangemhigh" / "sfx").mkdir(parents=True)
        (self.built / "hangemhigh" / "sfx" / "ambient.bin").write_bytes(b"host")
        (self.built / "a30" / "sfx").mkdir(parents=True)
        (self.built / "a30" / "sfx" / "ambient.bin").write_bytes(b"a30")
        self.made_by(FakeGit())
        self.save(FakeGit(head="b" * 40))
        (self.built / "hangemhigh" / "sfx" / "ambient.bin").write_bytes(b"new host")
        (self.built / "a30" / "sfx" / "ambient.bin").write_bytes(b"new a30")
        line = self.compare(FakeGit(head="b" * 40, diff="tools/assets/h2_ambience.py\n"))   # h2_ambience writes the MP hosts only
        self.assertIn("(first: a30/sfx/ambient.bin)", line)
        self.assertEqual("a30/sfx/ambient.bin: NO producer changed\nhangemhigh/sfx/ambient.bin: tools/assets/h2_ambience.py\n",
                         (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))

    def test_the_approved_vis_store_explains_a_campaign_vis_only(self):
        # #310: static_bakes.py writes bsp/<name>.vis from tools/assets/static_bakes/ (manifest + store), so a store change explains a .vis change
        (self.built / "a50" / "bsp").mkdir(parents=True)
        (self.built / "a50" / "bsp" / "a50_exterior.vis").write_bytes(b"old")
        (self.built / "h2" / "midship").mkdir(parents=True)
        (self.built / "h2" / "midship" / "midship.vis").write_bytes(b"h2")
        self.made_by(FakeGit())
        self.save(FakeGit(head="b" * 40))
        (self.built / "a50" / "bsp" / "a50_exterior.vis").write_bytes(b"approved")
        (self.built / "h2" / "midship" / "midship.vis").write_bytes(b"other")
        line = self.compare(FakeGit(head="b" * 40, diff="tools/assets/static_bakes/chunkvis.json\n"))
        self.assertIn("(first: h2/midship/midship.vis)", line)   # no vis writer writes into h2/
        self.assertEqual("h2/midship/midship.vis: NO producer changed\na50/bsp/a50_exterior.vis: tools/assets/static_bakes/chunkvis.json\n",
                         (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))

    def test_the_migration_allowance_is_used_once_and_its_marker_outlives_the_record(self):
        self.save(FakeGit())   # no record yet: the first bake of this tree
        (self.built / "a30" / "bsp" / "a30_a.dcb").write_bytes(b"other")
        verdict = {}
        with patch.object(rb, "LOGS", self.tmp):
            self.assertEqual("", rb.keep_compare(self.keep, self.built, FakeGit(), self.lines.append, self.last, verdict))
        self.assertTrue(verdict["migrated"])
        self.assertIn("a30/bsp/a30_a.dcb: migration, the bake had no record", (self.tmp / "keep_changed.txt").read_text(encoding="utf-8"))
        rb.record_bake(FakeGit(), self.last, migrated=verdict["migrated"])
        self.assertTrue((self.tmp / "migrated.json").is_file())
        self.last.unlink()   # deleting the record must not reopen the allowance
        self.assertIn("the migration already ran", self.compare(FakeGit()))

    def test_the_first_record_writes_the_marker_even_with_no_change(self):
        self.save(FakeGit())
        verdict = {}
        with patch.object(rb, "LOGS", self.tmp):
            self.assertEqual("", rb.keep_compare(self.keep, self.built, FakeGit(), self.lines.append, self.last, verdict))
        self.assertTrue(verdict["migrated"])
        rb.record_bake(FakeGit(), self.last, migrated=True)
        marker = json.loads((self.tmp / "migrated.json").read_text(encoding="utf-8"))
        self.assertEqual(marker["head"], "a" * 40)   # HEAD of the bake that made the first record
        self.assertRegex(marker["date"], r"^\d{4}-\d{2}-\d{2}$")
        self.last.unlink()   # Parity 316e: marker + no record stops even when no keep file changed
        self.assertIn("the migration already ran", self.compare(FakeGit()))
        self.save(FakeGit(), built=self.tmp / "empty")   # and before the first-bake pass
        self.assertIn("the migration already ran", self.compare(FakeGit()))

    def test_a_record_with_a_made_by_writes_no_marker(self):
        self.made_by(FakeGit())
        self.save(FakeGit())
        verdict = {}
        with patch.object(rb, "LOGS", self.tmp):
            self.assertEqual("", rb.keep_compare(self.keep, self.built, FakeGit(), self.lines.append, self.last, verdict))
        self.assertNotIn("migrated", verdict)
        rb.record_bake(FakeGit(), self.last, migrated=False)
        self.assertFalse((self.tmp / "migrated.json").exists())


class Preflight(unittest.TestCase):
    def run_preflight(self, content, git, pins, said=None):
        with patch.object(rb, "keep_save", lambda run: 0), patch.object(rb, "config_value", lambda key: pins if key == "XP_OFFICIAL_PINS_FILE" else ""):
            return rb.preflight(content, git, (said if said is not None else []).append)

    def test_a_dirty_tree_stops_before_the_bake(self):
        self.assertIn("tracked tree has changes (src/level.c)", self.run_preflight("both", FakeGit(dirty=" M src/level.c"), ""))

    def test_pins_set_but_missing_or_invalid_stops_and_unset_warns(self):
        # Lead's ruling 2026-11-12 (as mk/mp.mk): a release build that names a pins file needs it valid; a player's clone has none: one warning
        said = []
        with tempfile.TemporaryDirectory() as empty, patch.object(rb, "ROOT", Path(empty)):   # no config/xppins.cfg in this tree: the repo default (her ruling 2026-11-13) is absent
            self.assertEqual("", self.run_preflight("both", FakeGit(), "", said))
        self.assertIn("warning: no official crossplay server on this disc", said[0])
        self.assertIn("broadband still lists v42 servers", said[0])
        said = []
        self.assertEqual("", self.run_preflight("both", FakeGit(), "", said))   # the repo's own config/xppins.cfg is used
        self.assertEqual("crossplay pins file: valid", said[0])
        line = self.run_preflight("both", FakeGit(), "Z:/no/such/file.cfg")
        self.assertIn("XP_OFFICIAL_PINS_FILE is set but that file is not there", line)
        self.assertNotIn("Z:/no", line)   # the value is never printed
        with tempfile.TemporaryDirectory() as tmp:
            good, bad = Path(tmp) / "good.cfg", Path(tmp) / "bad.cfg"
            good.write_bytes(b"a" * 32 + b"0" * 32 + b"\tExample 1\n")
            bad.write_bytes(b"not a pins line\n")
            self.assertEqual("", self.run_preflight("both", FakeGit(), str(good)))
            self.assertIn("crossplay pins file is not valid", self.run_preflight("both", FakeGit(), str(bad)))
        said.clear()
        self.assertEqual("", self.run_preflight("campaign", FakeGit(), "", said))
        self.assertFalse(any("crossplay" in t for t in said))


class Gates(unittest.TestCase):
    def test_order_and_first_stop(self):
        seen = []
        def gate(name, line=""):
            return lambda *a, **k: (seen.append(name), line)[1]
        with patch.object(rb, "keep_compare", gate("keep")), patch.object(rb, "stale_problem", gate("stale")), \
             patch.object(rb, "audio_problem", gate("audio", "audio consistency: 2 problem(s)")), patch.object(rb, "unit_problem", gate("unit")), \
             patch.object(rb, "record_bake", gate("record")):
            self.assertEqual("audio consistency: 2 problem(s)", rb.gates(say=lambda t: None))
        self.assertEqual(seen, ["stale", "keep", "audio"])   # #329: the stale refresh before the keep check; no record of a bake whose gates stopped
        seen.clear()
        names = []
        with patch.object(rb, "keep_compare", gate("keep")), patch.object(rb, "stale_problem", gate("stale")), \
             patch.object(rb, "audio_problem", gate("audio")), patch.object(rb, "unit_problem", lambda n, run, say: (names.append(n), "")[1]), \
             patch.object(rb, "record_bake", gate("record")):
            self.assertEqual("", rb.gates(say=lambda t: None))
        self.assertEqual(names, list(rb.LOCK_TESTS + rb.CENSUS_TESTS + rb.OPTIONAL_CENSUS))
        self.assertEqual(seen[-1], "record")
        self.assertEqual(rb.LOCK_TESTS, ("test_a10_displays_locked.py", "test_a10_frozen_golden.py", "test_a10_bridge_isolation.py"))   # Parity step 7 order
        self.assertIn("ratrace MP census", (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8"))   # Parity 5: named dropped

    def test_unit_gate_fails_on_failure_on_all_skipped_and_on_a_missing_lock(self):
        def run_with(code, text):
            return lambda argv, **kw: subprocess.CompletedProcess(argv, code, "", text)
        with tempfile.TemporaryDirectory() as tmp, patch.object(rb, "LOGS", Path(tmp)):
            name = "test_a10_displays_locked.py"
            self.assertIn("never re-pin", rb.unit_problem(name, run_with(1, "Ran 4 tests\nFAILED (failures=1)"), lambda t: None))
            self.assertIn("did not run", rb.unit_problem(name, run_with(0, "Ran 3 tests\nOK (skipped=3)"), lambda t: None))
            self.assertEqual("", rb.unit_problem(name, run_with(0, "Ran 3 tests\nOK (skipped=1)"), lambda t: None))
            self.assertIn("is missing", rb.unit_problem("test_not_in_this_repo.py", run_with(0, ""), lambda t: None))
            with patch.object(rb, "OPTIONAL_CENSUS", ("test_not_in_this_repo.py",)):
                self.assertEqual("", rb.unit_problem("test_not_in_this_repo.py", run_with(1, ""), lambda t: None))

    def test_stale_stops_on_every_step_but_the_mp_audio_record(self):
        # Parity 3: any stale step fails, except exactly `audio` on the 13 MP maps
        import build_map
        import verify_build_inputs as vbi
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("a30", "ratrace"):
                (Path(tmp) / name).mkdir()
                (Path(tmp) / name / "models.pak").write_bytes(b"x")
            table = {"a30": [], "ratrace": ["audio"]}
            lines = []
            with patch.object(build_map, "B", Path(tmp)), patch.object(vbi, "stale_bake_steps", lambda b, n, r: table.get(n, [])):
                self.assertEqual("", rb.stale_problem(lines.append))
                self.assertTrue(any("known false positive" in t and "ratrace: audio" in t for t in lines))
                table["a30"] = ["sfx"]
                self.assertIn("first: a30: sfx", rb.stale_problem(lines.append))
                table["a30"], table["ratrace"] = [], ["audio", "matfx"]
                line = rb.stale_problem(lines.append)
            self.assertIn("first: ratrace: matfx", line)
            self.assertIn("--refresh-stale", line)
        self.assertFalse(rb.stale_allowed("a30", "audio"))

    def test_a_refreshable_stale_is_refreshed_once_and_checked_again(self):
        # #329: the launcher never asks for a hand command
        seen, said = [], []
        lines = iter(["stale bake on 1 map(s) (first: a10: audio)", ""])
        with patch.object(rb, "stale_problem", lambda say=print, advice=True: (seen.append(advice), next(lines))[1]):
            calls = []
            self.assertEqual("", rb.stale_gate(said.append, refresh=lambda: (calls.append(1), 0)[1]))
        self.assertEqual(calls, [1])
        self.assertEqual(seen, [False, False])
        self.assertTrue(any("refreshing it now" in t for t in said))

    def test_still_stale_after_the_refresh_stops_with_a_plain_reason_and_never_refreshes_twice(self):
        calls = []
        with patch.object(rb, "stale_problem", lambda say=print, advice=True: "stale bake on 1 map(s) (first: a30: sfx)"):
            line = rb.stale_gate(lambda t: None, refresh=lambda: (calls.append(1), 0)[1])
        self.assertEqual(calls, [1])
        self.assertIn("a30: sfx", line)
        self.assertIn("even after the automatic refresh", line)
        self.assertNotIn("run python", line)

    def test_a_failed_refresh_stops_and_names_its_log(self):
        with patch.object(rb, "stale_problem", lambda say=print, advice=True: "stale bake on 1 map(s) (first: a10: audio)"):
            line = rb.stale_gate(lambda t: None, refresh=lambda: 3)
        self.assertIn("exit 3", line)
        self.assertIn("refresh_stale.log", line)

    def keep_case(self, tmp, bake_changes_ambient):
        """a built tree with a10 keep files, a baseline, and the sources unchanged; -> (built, logs, keep_before, last, ident)."""
        ident = {"head": "h1", "settings": "s1"}
        built, logs = Path(tmp) / "assets_build", Path(tmp) / "logs"
        (built / "a10").mkdir(parents=True)
        logs.mkdir()
        (built / "a10" / "dialogue_index.bin").write_bytes(b"old dialogue")
        (built / "a10" / "ambient_a.bin").write_bytes(b"old ambient")
        keep_before = logs / "keep_before.txt"
        rows = [f"{hashlib.sha256(p.read_bytes()).hexdigest()[:16]} {p.relative_to(built).as_posix()}" for p in rb.keep_files(built)]
        keep_before.write_text(json.dumps({"now": ident, "made_by": ident}) + "\n" + "\n".join(rows) + "\n", encoding="utf-8")
        if bake_changes_ambient:
            (built / "a10" / "ambient_a.bin").write_bytes(b"changed by the bake, before the refresh")
        last = logs / "last_bake.json"
        last.write_text(json.dumps(ident), encoding="utf-8")
        return built, logs, keep_before, last, ident

    def run_gate_then_keep(self, bake_changes_ambient):
        with tempfile.TemporaryDirectory() as tmp:
            built, logs, keep_before, last, ident = self.keep_case(tmp, bake_changes_ambient)
            stale = iter(["stale bake on 1 map(s) (first: a10: audio)", ""])

            def refresh():   # the refresh rebakes dialogue_index.bin from the new models / tagindex
                (built / "a10" / "dialogue_index.bin").write_bytes(b"new dialogue from the new models")
                return 0
            with patch.object(rb, "stale_problem", lambda say=print, advice=True: next(stale)), patch.object(rb, "LOGS", logs), \
                 patch.object(rb, "source_identity", lambda run=None: ident), patch.object(rb, "dirty_files", lambda run=None: []):
                self.assertEqual("", rb.stale_gate(lambda t: None, refresh=refresh, keep_path=keep_before, built=built))
                line = rb.keep_compare(path=keep_before, built=built, run=None, say=lambda t: None, last=last)
            return line, (logs / "keep_refreshed.txt").read_text(encoding="utf-8")

    def test_the_refresh_outputs_pass_the_keep_check(self):
        # #329, her a10 case: a models rebake -> stale -> refresh -> dialogue_index.bin changed (build_dialogue did not) -> the build goes on
        line, refreshed = self.run_gate_then_keep(False)
        self.assertEqual("", line)
        self.assertIn("a10/dialogue_index.bin: rewritten by the stale refresh", refreshed)

    def test_a_file_the_refresh_did_not_write_still_stops_the_keep_check(self):
        # the bake changed ambient_a.bin and no producer changed: stopped even though a refresh ran; the dialogue index (the refresh's) is not named
        line, _ = self.run_gate_then_keep(True)
        self.assertIn("1 file(s) a bake must never change", line)
        self.assertIn("a10/ambient_a.bin", line)
        self.assertNotIn("dialogue_index", line)

    def test_a_file_the_bake_changed_and_the_refresh_changed_again_keeps_its_old_baseline(self):
        pre, post = {"a10/x.bin": "old"}, {"a10/x.bin": "again"}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "keep_before.txt"
            path.write_text("{}\n" + "orig a10/x.bin\n", encoding="utf-8")
            self.assertEqual(rb.keep_rebaseline(pre, post, path, lambda t: None), [])   # it did not equal the baseline before the refresh
            self.assertIn("orig a10/x.bin", path.read_text(encoding="utf-8"))

    def test_nothing_stale_never_starts_the_refresh(self):
        with patch.object(rb, "stale_problem", lambda say=print, advice=True: ""):
            self.assertEqual("", rb.stale_gate(lambda t: None, refresh=lambda: self.fail("the refresh must not run")))

    def test_the_refresh_is_hidden_and_logged(self):
        text = (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8")
        body = text[text.index("def refresh_stale_hidden"):text.index("def stale_gate")]
        self.assertIn('"--refresh-stale"', body)
        self.assertIn("hidden(", body)
        self.assertIn("refresh_stale.log", body)

    def test_build_game_refreshes_again_after_the_preferred_models(self):
        ps = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        first, second = ps.index("--refresh-stale"), ps.rindex("--refresh-stale")
        self.assertGreater(second, first)
        self.assertGreater(second, ps.index("Preferred model application failed"))   # a10 audio chain after models / custom-models / preferred models (#329)
        self.assertLess(second, ps.index('"--stage-only"', second))

    def test_plan_check_names_a_step_outside_the_table(self):
        self.assertEqual(rb.plan_problems({"a10": "bitmaps,models", "a30": "bitmaps"}), [])
        self.assertEqual(rb.plan_problems({"a30": "bitmaps,not-a-step"}), ["a30: not-a-step not in its step table"])

    def test_standard_library_at_the_top(self):
        src = (ROOT / "tools" / "release_build.py").read_text(encoding="utf-8")
        top = [line for line in src.splitlines() if line.startswith(("import ", "from "))]
        self.assertEqual(top, ["from __future__ import annotations", "import argparse", "import hashlib", "import json", "import os", "import re",
                               "import subprocess", "import sys", "import time", "from pathlib import Path"])


class AudioConsistency(unittest.TestCase):
    def sfx_tree(self, pak_size):
        tmp = Path(tempfile.mkdtemp())
        sfx = tmp / "a30" / "sfx"
        sfx.mkdir(parents=True)
        name = b"main".ljust(24, b"\0")
        row = struct.pack("<IIIIHBBHH", 7, 0, 10, 0, 0, 0, 0, 0, 0)
        (sfx / "sfx_index.bin").write_bytes(struct.pack("<4s6I", b"DCSX", 1, 1, 1, 0, 0, 0) + name + row)
        (sfx / "sfx_main.bin").write_bytes(b"\0" * pak_size)
        return tmp

    def test_sfx_row_inside_its_group_passes_and_outside_fails(self):
        lines = []
        self.assertEqual(0, audio_consistency.check(ROOT, lines.append, self.sfx_tree(20)))
        self.assertIn("audio_consistency: all consistent (0 problem(s))", lines)
        lines.clear()
        self.assertEqual(1, audio_consistency.check(ROOT, lines.append, self.sfx_tree(5)))
        self.assertIn("FAIL a30: SFX tag 7 outside pak group 0", lines)

    def test_no_bake_is_a_problem(self):
        self.assertEqual(1, audio_consistency.check(ROOT, lambda t: None, Path(tempfile.mkdtemp()) / "none"))


class WriterTable(unittest.TestCase):
    """Parity 316d: every tool that writes a keep kind's file is in KEEP_WRITERS, or a reviewed reader in DROPPED; a new writer cannot be forgotten."""

    def test_every_writer_of_a_keep_kind_is_listed_or_dropped_with_a_reason(self):
        found = scan_writers(ROOT / "tools")
        self.assertEqual([], sorted(k for k in found if k[1] not in rb.KEEP_WRITERS[k[0]] and k not in DROPPED),
                         "a writer not in KEEP_WRITERS (or a reader to add to DROPPED with its reason)")
        self.assertEqual([], sorted(k for k in DROPPED if k not in found), "a DROPPED entry that no longer matches a writing function")
        self.assertEqual([], sorted((kind, s) for kind, scripts in rb.KEEP_WRITERS.items() for s in scripts if (kind, s) not in found),
                         "a listed writer that does not write that kind")

    def test_the_scan_finds_a_new_writer_and_not_a_reader_or_a_docstring(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "new_writer.py").write_text('def go(out):\n    (out / "a30" / "bsp" / "a30.dcc").write_bytes(b"")\n', encoding="utf-8")
            Path(tmp, "reader.py").write_text('def read(p):\n    return (p / "a.dcc").read_bytes()\n', encoding="utf-8")
            Path(tmp, "docs.py").write_text('def doc():\n    """writes a.dcc"""\n    return 1\n', encoding="utf-8")
            Path(tmp, "glob.py").write_text('def scan(p):\n    for f in p.glob("*.dcb"):\n        f.write_bytes(b"")\n', encoding="utf-8")
            # Parity 316e: a write through the tool's own helper (static_bakes.apply -> write_atomic) is a write; a can_write predicate is not
            Path(tmp, "helper.py").write_text('def go(d, data):\n    write_atomic(d / f"{d.name}.vis", data)\n', encoding="utf-8")
            Path(tmp, "question.py").write_text('def ask(s):\n    return can_write("a/bsp/a.vis")\n', encoding="utf-8")
            self.assertEqual({("dcc", "tools/new_writer.py"), ("dcb", "tools/glob.py"), ("vis", "tools/helper.py")}, scan_writers(Path(tmp)))


if __name__ == "__main__":
    unittest.main()
