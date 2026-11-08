"""SH4ZAM sweep gate (her order 2026-11-08: "ALL hand-written maths must be changed to SH4ZAM"; AGENTS.md: SH4ZAM first for all math).

tools/sh4zam_scan.py lists libm calls and typical hand-written vector / scalar patterns in src/*.c and src/*.h. This test pins the scanner and ratchets the result:
every src file may hold at most the number of open hits pinned in tests/sh4zam_pending.json (a count can only go DOWN as the sweep converts code; a file that is not pinned
holds none, so new hand-written math fails here), and each leftover a human keeps is listed in tests/sh4zam_allowed.json with a reason ('no SH4ZAM equivalent' or a stricter one)
and must still match a hit. Read only, no window."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import sh4zam_scan as scan  # noqa: E402


def kinds(text, name="x.c"):
    return sorted({h["kind"] for h in scan.scan_text(text, name)})


class Detection(unittest.TestCase):
    def test_libm_calls_name_their_sh4zam_replacement(self):
        hits = scan.scan_text("float f(float x){ return sqrtf(x) + fabsf(x) + floorf(x) + atan2f(x, 1.0f) + powf(x, 2.0f); }")
        self.assertEqual({h["kind"]: h["sh4zam"] for h in hits}, {"libm:sqrtf": "shz_sqrtf", "libm:fabsf": "shz_fabsf", "libm:floorf": "shz_floorf",
                                                               "libm:atan2f": "shz_atan2f", "libm:powf": "shz_powf"})
        self.assertEqual(kinds("float f(float x){ return shz_sqrtf(x) + my_sqrtf(x) + p->sinf(x); }"), [])   # the SH4ZAM call, a longer name, a member: not libm

    def test_vector_and_scalar_patterns(self):
        self.assertIn("dot", kinds("float d = a.x * b.x + a.y * b.y + a.z * b.z;"))
        self.assertIn("dot", kinds("float d = a[0] * b[0] + a[1] * b[1];"))
        self.assertIn("cross", kinds("out[0] = a[1] * b[2] - a[2] * b[1];"))
        self.assertIn("length_sq", kinds("float l = dx * dx + dy * dy;"))
        self.assertIn("lerp", kinds("float v = a + (b - a) * t;"))
        self.assertIn("lerp", kinds("float v = a * (1.0f - t) + b * t;"))
        self.assertIn("clamp", kinds("x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;"))
        self.assertIn("clamp", kinds("v = v > hi ? hi : (v < lo ? lo : v);"))
        self.assertIn("abs", kinds("float a = x < 0.0f ? -x : x;"))
        self.assertIn("inv_sqrt", kinds("float r = 1.0f / sqrtf(x);"))
        self.assertIn("smoothstep", kinds("float s = t * t * (3.0f - 2.0f * t);"))
        self.assertIn("matmul", kinds("for (int k = 0; k < 4; k++) c[i][j] += a[i][k] * b[k][j];"))

    def test_mirrored_lerp_weights(self):
        """x * w + y * (1 - w) and (1 - t) * a + t * b in either order of the terms and of the factors (the fx.c / dynlight.c forms): one lerp hit each."""
        for text in ("now.rate = s->rate * w + n2->rate * (1.0f - w);",                                   # fx.c:862
                     "now.argb[c] = s->argb[c] * w + n2->argb[c] * (1.0f - w);",                          # fx.c:866
                     "p->alpha = (1.0f - a) * g->tint_lo[0] + g->tint_hi[0] * a;",                        # fx.c:951
                     "for (int k = 0; k < 3; k++) out[k] = (1.0f - t) * a[k] + t * b[k];",                # dynlight.c:230
                     "const float a = (1.0f - i) * L->col_lo[0] + i * L->col_hi[0];",                     # dynlight.c:237
                     "for (int k = 0; k < 3; k++) colour[k] = a * colour[k] + (1.0f - a) * cc[k];",       # dynlight.c:238
                     "x = t * b + (1.0f - t) * a;", "x = b * t + a * (1.0f - t);", "x = (1 - w) * a + b * w;", "x = w * a + (1 - w) * b;"):
            self.assertEqual(kinds(text), ["lerp"], text)
            self.assertEqual(len([h for h in scan.scan_text(text + chr(10)) if h["kind"] == "lerp"]), 1, text)   # one hit per site, not one per matching form

    def test_weights_that_are_not_complementary_are_refused(self):
        for text in ("x = a * w + b * (1.0f - v);",      # another weight
                     "x = a * w + b * (1.0f - w2);",     # a longer name is another weight
                     "x = a * w + b * (2.0f - w);",      # not 1 - w
                     "x = a * w + b * (1.0f + w);",
                     "x = a * w + b * v;",
                     "x = (1.0f - t) * a + u * b;"):
            self.assertEqual(kinds(text), [], text)

    def test_comments_strings_and_the_sh4zam_calls_are_not_hits(self):
        text = '// a.x * b.x + a.y * b.y\n/* sqrtf(x) */ const char *s = "sqrtf(x) fabsf(x)";\nfloat d = shz_vec3_dot(a, b) + shz_lerpf(a, b, t);\n'
        self.assertEqual(scan.scan_text(text), [])

    def test_line_numbers_survive_blanked_comments(self):
        text = "/* one\ntwo\nthree */\nfloat v = sqrtf(x);\n"
        self.assertEqual([h["line"] for h in scan.scan_text(text)], [4])

    def test_owner_groups(self):
        self.assertEqual((scan.owner_of("src/level.c"), scan.owner_of("src/cam_observer.c"), scan.owner_of("src/hud_game.c")), ("senior", "cortana", "junior"))


class Ratchet(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.allowed = scan.load_allowed(ROOT)
        cls.hits = scan.scan_tree(ROOT)
        for h in cls.hits:
            h["allowed"] = scan.is_allowed(h, cls.allowed)
        cls.pins = scan.load_pins(ROOT)

    def test_no_file_has_more_open_hits_than_pinned_so_new_hand_written_math_fails(self):
        over = [f"{f}: {n} open hits, pinned {self.pins.get(f, 0)}" for f, n in scan.open_counts(self.hits).items() if n > self.pins.get(f, 0)]
        self.assertEqual(over, [], "convert it to SH4ZAM (name in tools/sh4zam_scan.py output), or list a leftover with its reason in tests/sh4zam_allowed.json")

    def test_every_allowance_has_a_reason_and_still_matches_a_hit(self):
        for a in self.allowed:
            self.assertTrue(a.get("reason"), a)
            self.assertTrue(any(h["file"] == a["file"] and h["kind"] == a["kind"] and a["contains"] in h["text"] for h in self.hits), f"stale allowance {a}")

    def test_pins_name_real_files_and_are_positive(self):
        for f, n in self.pins.items():
            self.assertTrue((ROOT / f).is_file(), f)
            self.assertGreater(n, 0, f)


if __name__ == "__main__":
    unittest.main()
