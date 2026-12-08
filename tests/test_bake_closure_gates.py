"""What a map's bake fingerprint and step stamps do NOT read: gate, check and staging scripts (step_stamps.NOT_INPUTS) and the staging half of tools/lang_strings.py
(step_stamps.PARTIAL_INPUTS). Editing one of them rebaked every map (a release_gate.py edit marked all 13 MULTIPLAYER maps stale; the DCE_LANG_ALL change rebaked the campaign).
The real producers stay strict: every script a step runs, and everything else the bakes import, is still hashed."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import bake_reuse as br   # noqa: E402
import build_map as bm   # noqa: E402
import mp_maps   # noqa: E402
import step_stamps as ss   # noqa: E402


class Closure(unittest.TestCase):
    def test_every_name_is_a_real_file(self):
        for rel in (*ss.NOT_INPUTS, *ss.PARTIAL_INPUTS):
            self.assertTrue((ROOT / rel).is_file(), rel)

    def test_gates_are_outside_the_whole_map_fingerprint(self):
        closure = br.script_closure(["tools/assets/build_map.py"], ROOT)
        for rel in ss.NOT_INPUTS:
            self.assertNotIn(rel, closure, rel)
        self.assertIn("tools/lang_strings.py", closure)   # partial: the ja subtitle names only
        self.assertIn("tools/assets/convert_subtitles.py", closure)
        self.assertIn("tools/assets/subtitle_blob.py", closure)

    def test_no_map_step_runs_a_non_input(self):
        names = [m for m in bm.MAPS if m != "a10"] + list(mp_maps.MP_MAPS)
        for n in names:
            for step, command in bm.steps(n).items():
                script = br._script_of(command)
                self.assertNotIn(script, ss.NOT_INPUTS, f"{n} {step}")
                self.assertNotIn(script, ss.PARTIAL_INPUTS, f"{n} {step}")

    def test_step_stamps_skip_them_too(self):
        for step, row in ss.STEPS.items():
            closure = ss.source_closure(row.get("sources", ()), leaf=row.get("leaf", ()))
            for rel in ss.NOT_INPUTS:
                self.assertNotIn(rel, closure, f"{step}: {rel}")

    def test_the_decision_code_still_runs_per_map(self):
        text = (ROOT / "tools" / "assets" / "bake_reuse.py").read_text(encoding="utf-8")
        self.assertIn("verify_build_inputs.stale_bake_steps", text)   # a gate's verdict still reaches the map's verdict


class Partial(unittest.TestCase):
    def sha(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tools").mkdir()
            (root / "tools" / "lang_strings.py").write_text(text, encoding="utf-8")
            return ss.source_sha("tools/lang_strings.py", root)

    BASE = "JA_NAME_CHARS = 'ab'\n\ndef ja_charset(t):\n    return list(JA_NAME_CHARS)\n\ndef ja_subtitle_text():\n    return []\n\ndef ja_level_text(m):\n    return []\n\ndef blob_of(r):\n    return 'M'\n\ndef encode_ja(t, c):\n    return b''\n"

    def test_staging_edits_do_not_move_it(self):
        base = self.sha(self.BASE)
        self.assertEqual(base, self.sha(self.BASE + "\ndef disabled_codes():\n    return {'ja'}\n"))   # the DCE_LANG_ALL gate
        self.assertEqual(base, self.sha("import os\n# staging\n" + self.BASE))

    def test_a_named_function_moves_it(self):
        base = self.sha(self.BASE)
        self.assertNotEqual(base, self.sha(self.BASE.replace("return b''", "return b'x'")))
        self.assertNotEqual(base, self.sha(self.BASE.replace("'ab'", "'abc'")))
        self.assertNotEqual(base, self.sha(self.BASE.replace("def blob_of(r):\n    return 'M'\n", "")))   # a missing name hashes as missing

    def test_whole_file_for_everything_else(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "x.py").write_text("a = 1\n", encoding="utf-8")
            one = ss.source_sha("x.py", root)
            (root / "x.py").write_text("a = 2\n", encoding="utf-8")
            self.assertNotEqual(one, ss.source_sha("x.py", root))


class Probes(unittest.TestCase):
    """The vehicle and plane probe sources (src/vehicle.c, collision.c, ...) are data of the maps whose table runs cinematics or vehicle-paths, hashed without comments and layout."""

    def test_only_the_maps_that_run_a_probe_step_carry_them(self):
        probes = {"src/vehicle.c", "src/vehicle.h", "src/collision.c", "tests/vehicle_bake_probe.c"}
        h = br.Hasher()
        for n in [m for m in bm.MAPS if m != "a10"] + list(mp_maps.MP_MAPS):
            table = bm.steps(n)
            data = br.data_files(n, h, ROOT, table)
            runs = any(s in table for s in br.PROBE_STEPS)
            self.assertEqual(probes <= set(data), runs, n)
            if not runs:
                self.assertFalse([k for k in data if k.startswith(("src/", "tests/", "third_party/SH4DER-PVR/third_party/sh4zam"))], n)
        for n in mp_maps.MP_MAPS:
            self.assertFalse(any(s in bm.steps(n) for s in br.PROBE_STEPS), n)   # the 13 MULTIPLAYER maps

    def test_comments_and_layout_move_nothing_code_does(self):
        n = ss.c_normal
        base = b"int f(int a) {\n    return a + 1;   /* one */\n}\n"
        self.assertEqual(n(base), n(b"// header\nint  f(int a)\n{\n\n\treturn a + 1;\n}\n/* tail */"))
        self.assertNotEqual(n(base), n(b"int f(int a) {\n    return a + 2;\n}\n"))
        self.assertNotEqual(n(b'const char *s = "a  b";'), n(b'const char *s = "a b";'))   # a literal is copied as written
        self.assertEqual(n(b'x = "//not a comment";'), n(b'x   =   "//not a comment"; // yes'))
        self.assertNotEqual(n(b"#define A 1\n#define B 2\n"), n(b"#define A 1 #define B 2\n"))   # a preprocessor line ends at its line break


class Text(unittest.TestCase):
    def test_what_c_normal_cannot_read_is_hashed_raw(self):
        n = ss.c_normal
        raw = b'asm volatile(R"(\n  fmov fr0, fr1   // not a comment\n)" ::: "fr1");\n'
        self.assertEqual(n(raw), raw)   # a raw string runs over lines: kept byte for byte
        self.assertNotEqual(n(raw), n(raw.replace(b"fr1   //", b"fr1 //")))
        self.assertEqual(n(b"%:define A 1\n"), b"%:define A 1\n")   # a digraph directive
        self.assertEqual(n(b"x = 1; ??= y\n"), b"x = 1; ??= y\n")   # a trigraph
        self.assertNotEqual(n(b"int R = 1; // r\n"), b"int R = 1; // r\n")   # a name ending in R is no raw string
        for rel in br.include_closure(br.PROBE_C, ROOT):   # every SH-4 asm header the probe closure reaches is hashed raw
            data = (ROOT / rel).read_bytes()
            if b'R"(' in data:
                self.assertEqual(n(data), data, rel)

    def test_level_digest_is_the_characters(self):
        text = (ROOT / "tools" / "assets" / "bake_reuse.py").read_text(encoding="utf-8")
        self.assertIn("sorted({ch for t in lang_strings.ja_level_text(name) for ch in t if ord(ch) > 126})", text)   # a new HUD row of known characters moves no map


if __name__ == "__main__":
    unittest.main()


class Rules(unittest.TestCase):
    """The rules of bake_reuse.py / step_stamps.py are a fingerprint part of their own: the two files are not inputs, their rules are."""

    def test_a_rule_edit_moves_it(self):
        base = br.rules_part()
        for module, name, value in ((br, "PROBE_STEPS", ("cinematics",)), (br, "DATA_DIRS", br.DATA_DIRS + ("x",)), (br, "INCLUDE_DIRS", ("src",)),
                                    (ss, "NOT_INPUTS", ss.NOT_INPUTS[1:]), (ss, "PARTIAL_INPUTS", {}), (br, "VERSION", br.VERSION + 1)):
            old = getattr(module, name)
            setattr(module, name, value)
            try:
                self.assertNotEqual(br.rules_part(), base, name)
            finally:
                setattr(module, name, old)
        steps = ss.STEPS["cinematics"]
        ss.STEPS["cinematics"] = dict(steps, data=steps["data"] + ("x.json",))
        try:
            self.assertNotEqual(br.rules_part(), base, "STEPS")
        finally:
            ss.STEPS["cinematics"] = steps
        self.assertEqual(br.rules_part(), base)

    def test_it_is_in_the_fingerprint(self):
        fp = br.fingerprint("b30", bm.steps("b30"), bm.reuse_flags(False), br.Hasher(), root=ROOT)
        self.assertEqual(fp["parts"]["rules"], br.rules_part())
        self.assertIn("rules", br._first_difference({"version": br.VERSION, "rules": "0"}, fp["parts"]))


class ProbeIncludes(unittest.TestCase):
    """Every #include line of every file the probe closure reaches is either followed or names a header that is not one of the repository's own
    (the C library's). A computed include (#include MACRO) or an own header found only through a folder the closure does not search fails here.
    Own headers: the ones git tracks, plus SH4ZAM (third_party/SH4DER-PVR/third_party/sh4zam, a git-ignored local fetch). The toolchain, OpenCE and the Python
    environment under tools/bin are ignored by git and carry their own copies of the C library's headers (stdint.h and the like); those are no
    bake input and are not counted."""

    FETCHED = ("third_party/SH4DER-PVR/third_party/sh4zam",)   # git-ignored, still the repository's own

    DIRECTIVE = __import__("re").compile(rb"^[ \t]*(?:#|%:)[ \t]*include\b(.*)$", __import__("re").M)

    def test_every_probe_include_is_followed(self):
        closure = set(br.include_closure(br.PROBE_C, ROOT))
        self.assertTrue({"src/vehicle.h", "src/collision.h", "third_party/SH4DER-PVR/third_party/sh4zam/include/sh4zam/shz_sh4zam.h"} <= closure)   # quoted and <...>
        repo_headers = {}
        tracked = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", "*.h"], capture_output=True, check=True).stdout.decode().split("\0")
        fetched = [p.relative_to(ROOT).as_posix() for top in self.FETCHED if (ROOT / top).is_dir() for p in (ROOT / top).rglob("*.h")]
        for rel in filter(None, tracked + fetched):
            repo_headers.setdefault(Path(rel).name, []).append(rel)
        for rel in sorted(closure):
            for line in self.DIRECTIVE.findall((ROOT / rel).read_bytes()):
                rest = line.strip()
                m = __import__("re").match(rb'"([^"]+)"|<([^>]+)>', rest)
                self.assertTrue(m, f"{rel}: #include {rest!r} is computed: the closure cannot follow it")
                inc = (m.group(1) or m.group(2)).decode()
                bases = ([Path(rel).parent.as_posix()] if m.group(1) else []) + list(br.INCLUDE_DIRS)
                hit = next((b for b in bases if (ROOT / b / inc).is_file()), None)
                if hit:
                    self.assertIn((ROOT / hit / inc).resolve().relative_to(ROOT.resolve()).as_posix(), closure, f"{rel}: {inc}")
                else:   # not found where the compiler looks: it must be no header of this repository (else a -I folder is missing)
                    same = [h for h in repo_headers.get(Path(inc).name, []) if h.endswith(inc)]
                    self.assertFalse(same, f"{rel}: #include {inc} is in the repository ({same}) but not followed")
