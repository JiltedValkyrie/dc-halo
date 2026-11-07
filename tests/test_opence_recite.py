"""tools/opence_recite.py: the OpenCE cite re-numberer, over a throwaway git repository (no OPENCE_SOURCE needed)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import opence_recite as rc   # noqa: E402

V1 = ["// header", "int alpha_function_one(void) { return 1; }", "int beta_function_two(void) { return 2; }", "int gamma_function_three(void) { return 3; }",
      "int delta_function_four(void) { return 4; }", "int dup_line_for_ambiguity(void) { return 9; }", "int dup_line_for_ambiguity(void) { return 9; }",
      "}", "int tail_function_last(void) { return 5; }"]
# v2: two lines inserted at the top (shift 2), gamma rewritten (gone), delta edited in place but kept as text elsewhere, one dup removed
V2 = ["// header", "// new line one", "// new line two", "int alpha_function_one(void) { return 1; }", "int beta_function_two(void) { return 2; }",
      "int gamma_function_changed(void) { return 33; }", "int delta_function_four(void) { return 4; }", "int dup_line_for_ambiguity(void) { return 9; }",
      "int dup_line_for_ambiguity(void) { return 9; }", "}", "int tail_function_last(void) { return 5; }"]


def run(cwd, *args):
    subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True)


class Recite(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        base = Path(cls.tmp.name)
        cls.oce = base / "oce"
        (cls.oce / "source/ai").mkdir(parents=True)
        (cls.oce / "source/other").mkdir(parents=True)
        run(cls.oce, "init", "-q")
        run(cls.oce, "config", "user.email", "t@t")
        run(cls.oce, "config", "user.name", "t")
        (cls.oce / "source/ai/actions.c").write_text("\n".join(V1) + "\n", encoding="utf-8")
        (cls.oce / "source/ai/same.c").write_text("one unchanged line\nsecond unchanged line\n", encoding="utf-8")
        (cls.oce / "source/other/actions.c").write_text("a clone of the base name\n", encoding="utf-8")
        run(cls.oce, "add", "-A")
        run(cls.oce, "commit", "-qm", "v1")
        run(cls.oce, "tag", "v1")
        (cls.oce / "source/ai/actions.c").write_text("\n".join(V2) + "\n", encoding="utf-8")
        run(cls.oce, "commit", "-qam", "v2")
        run(cls.oce, "tag", "v2")
        cls.src = cls.oce / "source"
        cls.docs = base / "docs"
        cls.docs.mkdir()
        cls.note = cls.docs / "n.md"
        cls.text = ("moved ai/actions.c:3 and the range ai/actions.c:2-4\n"
                    "same ai/same.c:2\n"
                    "gone ai/actions.c:4\n"
                    "dup ai/actions.c:6\n"
                    "bare actions.c:3 is not unique\n"
                    "foreign other.c:7 is not OpenCE\n"
                    "trivial ai/actions.c:8 brace\n")
        cls.note.write_text(cls.text, encoding="utf-8")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def tree(self):
        return rc.Tree(str(self.src), "v1", "v2")

    def test_line_map(self):
        t = self.tree()
        self.assertEqual(t.map_line("ai/actions.c", 3), ("moved", 5))        # shifted past the two inserted lines
        self.assertEqual(t.map_line("ai/actions.c", 1), ("same", 1))
        self.assertEqual(t.map_line("ai/actions.c", 4)[0], "gone")           # the line text no longer exists
        self.assertEqual(t.map_line("ai/actions.c", 5), ("moved", 7))
        self.assertEqual(t.map_line("ai/actions.c", 8), ("moved", 10))       # past every hunk: an exact shift needs no text
        self.assertEqual(t.map_line("ai/same.c", 2), ("same", 2))            # file untouched

    def test_resolve(self):
        t = self.tree()
        self.assertEqual(t.resolve("ai/actions.c"), ("ai/actions.c", None))
        self.assertEqual(t.resolve("source/ai/same.c"), ("ai/same.c", None))
        self.assertEqual(t.resolve("actions.c"), (None, "ambiguous"))
        self.assertEqual(t.resolve("other.c"), (None, "nofile"))

    def test_dry_run_changes_nothing_and_counts(self):
        report = []
        counts = rc.recite(self.tree(), ["docs/n.md"], set(), root=self.docs.parent, apply=False, report=report)
        self.assertEqual(self.note.read_text(encoding="utf-8"), self.text)
        self.assertEqual(counts["moved"], 3)       # :3 -> 5, dup :6 -> 8, brace :8 -> 10
        self.assertEqual(counts["same"], 1)
        self.assertEqual(counts["gone"], 2)        # :4 and the range 2-4 (its end is the rewritten line)
        self.assertEqual(counts["ambiguous"], 1)   # the bare name actions.c is in two folders
        self.assertEqual(counts["nofile"], 1)
        self.assertTrue(any("ambiguous" in r for r in report) and any(r.startswith("gone") for r in report))

    def test_apply_rewrites_only_moved(self):
        copy = Path(self.tmp.name) / "apply"
        (copy / "docs").mkdir(parents=True, exist_ok=True)
        (copy / "docs/n.md").write_text(self.text, encoding="utf-8")
        rc.recite(self.tree(), ["docs/n.md"], set(), root=copy, apply=True, report=[])
        out = (copy / "docs/n.md").read_text(encoding="utf-8").split("\n")
        self.assertIn("ai/actions.c:5", out[0])
        self.assertIn("the range ai/actions.c:2-4", out[0])   # one end gone: the whole range stays and is reported
        self.assertIn("dup ai/actions.c:8", out[3])
        self.assertEqual(out[1], "same ai/same.c:2")
        self.assertEqual(out[2], "gone ai/actions.c:4")        # gone stays, reported
        self.assertEqual(out[4], "bare actions.c:3 is not unique")
        self.assertEqual(out[5], "foreign other.c:7 is not OpenCE")
        self.assertEqual(out[6], "trivial ai/actions.c:10 brace")

    def test_skip_patterns_keep_the_pr_files_out(self):
        for rel in ("src/net/opence_codec.c", "src/net_proto.h", "src/net_snap.h", "src/mp_motion.h", "docs/multiplayer/INDEX.md", "tests/test_opence_wire.py"):
            self.assertTrue(rc.skipped(rel, rc.DEFAULT_SKIP), rel)
        for rel in ("src/level.c", "docs/PERF_NOTES.md", "src/mp_markers.h", "tests/test_mp_engine.py"):
            self.assertFalse(rc.skipped(rel, rc.DEFAULT_SKIP), rel)
        listed = set(rc.scan_files())
        self.assertNotIn("src/net_proto.h", listed)
        self.assertNotIn("tools/opence_recite.py", listed)

    def test_hand_list_ours_list_and_bare_names(self):
        copy = Path(self.tmp.name) / "hand"
        (copy / "docs").mkdir(parents=True, exist_ok=True)
        (copy / "docs/h.md").write_text("\n".join(("gone ai/actions.c:4 hand", "ours main.c:3 ours", "bare main.c:3 mine", "")), encoding="utf-8")
        counts = rc.recite(self.tree(), ["docs/h.md"], {"actions.c"}, root=copy, apply=True, report=[], hand={"ai/actions.c:4": "6-7"},
                           bare_opence=True, ours={"docs/h.md:2"})
        out = (copy / "docs/h.md").read_text(encoding="utf-8").split("\n")
        self.assertEqual(out[0], "gone ai/actions.c:6-7 hand")   # the hand list answers what the text search cannot
        self.assertEqual(counts["gone"], 0)
        self.assertEqual(counts["nofile"], 2)                    # main.c is no OpenCE file in the throwaway tree: untouched
        self.assertEqual(out[1:3], ["ours main.c:3 ours", "bare main.c:3 mine"])
        (copy / "docs/k.md").write_text(chr(10).join(("a line above", "ours main.c:3 ours", "")), encoding="utf-8")   # by file|cite text: a row added above does not unprotect it
        rc.recite(self.tree(), ["docs/k.md"], {"actions.c"}, root=copy, apply=True, report=[], bare_opence=True, ours={"docs/k.md|main.c:3"})
        self.assertEqual((copy / "docs/k.md").read_text(encoding="utf-8").split(chr(10))[1], "ours main.c:3 ours")
        shipped = rc.ROOT / "tools/opence_recite_hand.txt"
        self.assertTrue(shipped.exists() and "=>" in shipped.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
