"""#102 F-MONITOR-EYE (her c10 report, Lead GO 2026-11-08): 343 Guilty Spark's eye. An additive eye sprite at his 'glow eye' marker (a steady white core, Gouache b9) and the Xbox
lens 'monitor eye lense flare' (flares_generic2, ONE reflection at offset 0, radius 0.25 -> 0.05 wu, brightness 1.0 -> 0.3, the ligh colour) drawn with the resident
flash sprite (VRAM 0). Runtime only (no rebake); Balanced and up (CHARACTER SHINE >= VIDEO_REFL_MEDIUM); cutscenes too (OpenCE render.c:418 has no cinematic gate);
nothing in a match; never on a10 (no monitor model there). The light scale is his mouth aperture (units.c:1159-1160); a facing fade stands in for the occlusion probe.
The pure part runs on the host (tests/monitor_eye_test.c)."""
import json
import re
import unittest
from pathlib import Path

from test_depth_cues import LEVEL, build_and_run, function

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / "src/monitor_eye.h").read_text(encoding="utf-8")
GAPS = (ROOT / "docs/plans/FEATURE_GAPS.md").read_text(encoding="utf-8")
MENU_C = (ROOT / "src/menu.c").read_text(encoding="utf-8")
MENU_H = (ROOT / "src/menu.h").read_text(encoding="utf-8")


class MonitorEyeHost(unittest.TestCase):
    def test_pure_part(self):
        self.assertIn("monitor_eye_test: ok", build_and_run("monitor_eye_test.c", []))


class MonitorEyeHeader(unittest.TestCase):
    def test_xbox_numbers(self):
        for needle in ('#define MONITOR_EYE_MODEL "characters\\\\monitor\\\\monitor"', '#define MONITOR_EYE_MARKER "glow eye"',
                       "#define MONITOR_FLARE_RADIUS_LO 0.25f", "#define MONITOR_FLARE_RADIUS_HI 0.05f",
                       "#define MONITOR_FLARE_BRIGHT_LO 1.0f", "#define MONITOR_FLARE_BRIGHT_HI 0.3f",
                       "monitor_light_lo[3] = { 0.0863f, 0.1255f, 0.3059f }", "monitor_light_hi[3] = { 0.1216f, 0.0235f, 1.0f }",
                       ):
            self.assertIn(needle, HEADER)
        for gone in ("MONITOR_EYE_PULSE_MS", "monitor_eye_cyan", "monitor_eye_pulse"):   # Gouache b9: no cyan, no 2 s pulse
            self.assertNotIn(gone, HEADER)

    def test_math_is_sh4zam(self):
        for needle in ("shz_lerpf(", "shz_saturatef(", "shz_clampf(", "shz_dot6f(", "shz_inv_sqrtf(", "shz_mag_sqr3f("):
            self.assertIn(needle, HEADER)
        bare = HEADER.replace("shz_inv_sqrtf(", "").replace("shz_", "")
        for hand in ("cosf(", "sinf(", "sqrtf(", "fminf(", "fmaxf("):
            self.assertNotIn(hand, bare.replace("sincosf(", ""))

    def test_departures_named(self):
        for needle in ("flares_generic2", "FX_SHEET_FLASH", "no occlusion query", "occlusion_fraction", "facing fade", "no z test", "render.c:341-418",
                       '"mouth aperture": CONFIRMED', "units.c:1159-1160", "reflection flags 0", "brightness scaled by", "corona_radius_scale", "as a card"):
            self.assertIn(needle, HEADER)
        self.assertNotIn("MONITOR_EYE_LIGHT_SCALE", HEADER)   # no guessed light scale: his mouth aperture


class MonitorEyeCarrier(unittest.TestCase):
    def test_capture_hook_and_gate(self):
        self.assertIn("if (MONITOR_EYE_ON && m->monitor && (!translucent || fade < 1.0f) && !pose_skip && armour_refl >= VIDEO_REFL_MEDIUM)\n"
                      "            monitor_eye_capture(m, pl, fade);", function("draw_models"))
        self.assertIn("monitor_eyes.count = 0;", function("draw_models"))
        # its own switch, never inside the chest light's: -DCHEST_LIGHT_ON=0 keeps the eye, -DMONITOR_EYE_ON=0 drops only the eye
        self.assertRegex(LEVEL, r"\n#ifndef MONITOR_EYE_ON\n#define MONITOR_EYE_ON \(!DCE_MULTIPLAYER\)[^\n]*\n#endif\n#ifndef CHEST_LIGHT_ON\n")

    def test_gate_is_balanced_and_up(self):
        # CHARACTER SHINE (reflection_armour, field 10 of video_preset_t) >= VIDEO_REFL_MEDIUM: Performance off, Balanced / Fidelity / Xtreme on
        fields = re.search(r"typedef struct \{([^}]*)\} video_preset_t;", MENU_H).group(1)
        names = [f.strip() for f in fields.replace("int ", "").split(",")]
        at = names.index("reflection_armour")
        enum = {k: int(v) for k, v in re.findall(r"#define (VIDEO_REFL_[A-Z]+) (\d+)", MENU_H)}
        enum["VIDEO_SHINE_LOCK_ARMOUR"] = enum["VIDEO_REFL_MEDIUM"]   # her spec 2026-11-12: CHARACTER SHINE locked to FINER (MEDIUM) at every preset but Performance
        enum["VIDEO_SHINE_LOCK_WALL"] = enum["VIDEO_SHINE_LOCK_VEHICLE"] = 0
        table = MENU_C[MENU_C.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
        rows = re.findall(r"\{([^{}]*)\}", table[:table.index("};")])
        self.assertEqual(len(rows), 4)
        armour = [enum[r.split(",")[at].strip()] for r in rows]
        self.assertLess(armour[0], enum["VIDEO_REFL_MEDIUM"])                 # Performance: no eye
        for level in armour[1:]:
            self.assertGreaterEqual(level, enum["VIDEO_REFL_MEDIUM"])         # Balanced, Fidelity, Xtreme
        self.assertIn("armour_refl = video_option(video ? video->reflection_armour : -1,", LEVEL)

    def test_capture_reads_the_marker_through_the_drawn_pose(self):
        body = function("monitor_eye_capture")
        self.assertIn("model_marker(m, MONITOR_EYE_MARKER, pl->variant, &node, &local)", body)
        self.assertIn("model_node_bind(m, node, &bind);", body)
        self.assertIn("draw_ctx.row[draw_ctx.skinned && node < m->nodes ? node : 0]", body)
        self.assertIn("monitor_eyes.count >= MONITOR_EYES_MAX", body)
        self.assertIn("monitor_eyes.s[i] = pl->mouth_aperture;", body)   # the light scale: his mouth (units.c:1159-1160)
        self.assertIn("shz_vec4_init(out.x, out.y, out.z, 0.0f)", body)    # the facing direction, rotated only
        self.assertIn("static void monitor_eye_capture(const model_t *m, const placement_t *pl, float fade) __attribute__((noinline));", LEVEL)

    def test_draw_resident_sprite_no_cinema_gate(self):
        body = function("monitor_eyes_draw")
        self.assertIn("!fx_sheet_ready(FX_SHEET_FLASH)", body)
        self.assertEqual(body.count("emit_glow_quad(FX_SHEET_FLASH, 1,"), 2)   # the flare and the eye: 8 vertices
        self.assertIn("monitor_eye_rgb(eye_rgb);", body)                           # a steady white core
        self.assertIn("monitor_flare_eval(monitor_eyes.s[i], &fl);", body)
        self.assertIn("monitor_eye_facing(monitor_eyes.d[i], c0)", body)          # the occlusion stand-in
        self.assertIn("monitor_eyes.fade[i] * face", body)
        self.assertIn("shz_vec3_scale(", body)
        for gate in ("cinema_mode", "walk_mode", "campaign_mode"):                  # OpenCE draws lens flares in cutscenes too
            self.assertNotIn(gate, body)
        self.assertNotIn("flares_generic", body)                                    # no per-map flare texture (VRAM 0)
        self.assertRegex(LEVEL, r"draw_lens_flares\(\)\)\);[^\n]*\n(?:#if !DCE_MULTIPLAYER\n\s*PROFILE_JOB\(FP_FX, FX_TIMED\(2, beam_core_draw\(\)\)\);[^\n]*\n#endif\n)?#if MONITOR_EYE_ON\n\s*PROFILE_JOB\(FP_FX, FX_TIMED\(2, monitor_eyes_draw\(\)\)\);[^\n]*\n#endif\n")   # #194c: the a30 beam's core between them (campaign)

    def test_model_flag_by_name(self):
        # a model flag (as holo_planet), set on load and on the KEEP ACROSS BSP copy: a filled hole never leaves a stale index
        self.assertEqual(LEVEL.count("m->monitor = MONITOR_EYE_ON && name && !strcmp(name, MONITOR_EYE_MODEL);"), 1)
        self.assertEqual(LEVEL.count("nm->monitor = MONITOR_EYE_ON && tn && !strcmp(tn, MONITOR_EYE_MODEL);"), 1)
        self.assertNotIn("monitor_model_find", LEVEL)

    def test_glow_vertices_untouched(self):
        # the #102 vertex glow stays a load-time mask: no per-frame colour write
        self.assertNotIn("monitor_eye", function("glow_part_vertices"))


class MonitorEyeNotOnA10(unittest.TestCase):
    def test_no_monitor_model_on_a10(self):
        models = ROOT / "assets_build/a10/models.json"
        if not models.exists():
            raise unittest.SkipTest("assets_build/a10 not here")
        names = {m["name"] for m in json.loads(models.read_text(encoding="utf-8"))}
        self.assertNotIn("characters\\monitor\\monitor", names)   # monitor_model_find is -1 on a10: the F78 / F82 displays see no change


class MonitorEyeTracker(unittest.TestCase):
    def test_tracker_row(self):
        row = next(l for l in GAPS.splitlines() if l.startswith("| F-MONITOR-EYE (#102) |"))
        for needle in ("CODED 2026-11-08", "not booted", "glow_part_vertices", "monitor_eyes_draw", "flares_generic2", "FX_SHEET_FLASH",
                       "render.c", "VIDEO_REFL_MEDIUM", "tests/test_monitor_eye.py", "BOTH",
                       "mouth aperture", "facing fade", "card"):
            self.assertIn(needle, row)
        self.assertTrue(re.search(r"VRAM 0", row))


if __name__ == "__main__":
    unittest.main()
