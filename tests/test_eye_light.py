"""#217 LIGHT HALOS and #218 EYE ADAPT (her ideas 2026-11-09; Gouache's picks; Lead GO b7; Halo: DCE DEPARTURES, campaign look only): src/eye_light.h maths host tested,
level.c / menu wiring pinned. Lead's condition (her MP rule): CAMPAIGN ONLY, both compiled out of the MULTIPLAYER image and gated to campaign play."""
import re
import unittest

from test_depth_cues import LEVEL, ROOT, build_and_run, function

SRC = ROOT / "src"


def text(name):
    return (SRC / name).read_text(encoding="utf-8")


def mp_arm_removed(src):
    """The source as the MULTIPLAYER ELF sees it for `#if !DCE_MULTIPLAYER ... #else ... #endif` blocks: drop the campaign arms."""
    out, stack = [], []
    for line in src.split("\n"):
        s = line.strip()
        if s.startswith("#if"):
            stack.append("!DCE_MULTIPLAYER" in s.replace(" ", "") and "defined" not in s)
            if stack[-1]:
                continue
        elif s.startswith("#else") and stack and stack[-1]:
            stack[-1] = None
            continue
        elif s.startswith("#endif") and stack:
            top = stack.pop()
            if top is not False:
                continue
        if any(x is True for x in stack):
            continue
        out.append(line)
    return "\n".join(out)


class HostTests(unittest.TestCase):
    def test_maths(self):
        self.assertIn("eye_light_test: ok", build_and_run("eye_light_test.c", []))


class CampaignOnly(unittest.TestCase):
    """Lead 2026-11-09: nothing of #217 / #218 in a match."""

    def test_compiled_out_of_multiplayer(self):
        mp = mp_arm_removed(LEVEL)
        self.assertIn("static void draw_lens_flares(void)", mp)   # the filter keeps the shared code
        self.assertIn("lh_halo(", LEVEL)
        for name in ("lh_halo(", "lh_head_halo(", "lh_frame_end(", "lh_ring_ready("):
            self.assertNotIn(name, mp, name)
        self.assertIn("#define lh_ring_forget() ((void)0)", LEVEL)

    def test_gated_to_campaign_play(self):
        live = function("lh_live")
        for gate in ("campaign_mode", "walk_mode", "!cinema_mode"):   # a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
            self.assertIn(gate, live)
        self.assertIn("lh_live()", function("lh_halo"))
        self.assertIn("lh_live()", function("lh_head_halo"))
        for gone in ("expo_draw", "expo_add(", "expo_core(", "expo_live", "EXPO_", "eye_adapt_on"):   # #218 darkening removed 2026-12-02 (removal (B))
            self.assertNotIn(gone, LEVEL + text("eye_light.h"), gone)

    def test_row_only_in_the_campaign_tables(self):
        menu = text("menu.c")
        mp_block = menu[menu.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n/* The MULTIPLAYER ELF"):]
        mp_block = mp_block[:mp_block.index("#else")]
        self.assertNotIn("VROW_EYE_ADAPT", mp_block)
        self.assertIn("{ VROW_CAMPAIGN_FOV PVR_FX_CAMERA_ROWS },", menu)   # CAMERA since her spec 2026-11-12 (was EFFECTS' last row); #510: BRIGHTNESS / CONTRAST gone


class Halos217(unittest.TestCase):
    def test_sources(self):
        self.assertIn("lh_halo(sx, sy, inv, r, fr.rgb, bs, 1);", function("draw_lens_flares"))
        self.assertIn("lh_halo(sx, sy, inv, r_flare, fl.rgb, fl.brightness * fade, 1);", LEVEL)
        self.assertIn("lh_head_halo(v, vp, (int)i, power, gain, rgb);", function("vlight_glow"))
        self.assertNotIn("lh_halo(", function("draw_sun_flare"))   # the sun keeps its 14
        self.assertNotIn("lh_halo(", function("beam_core_draw"))   # the beam keeps its #194c flare

    def test_headlight_rules(self):
        h = function("lh_head_halo")
        self.assertIn("lh_head_level(gain)", h)   # never under LH_HEAD_FLOOR
        self.assertIn("gain > LH_HEAD_RING_GAIN", h)   # turned away: the soft disc only
        self.assertIn("lh_head_white(dot)", h)
        self.assertIn("coll_trace_vision(w, view_eye, &t)", h)   # a wall still hides it

    def test_ring_texture_and_budget(self):
        self.assertIn("#define LH_RING_TEX 32", text("eye_light.h"))
        ring = function("lh_ring_ready")
        self.assertIn("PVR_TXRFMT_RGB565", ring)
        self.assertIn("PVR_BLEND_ONE", ring)
        self.assertIn("pvr_mem_available() >= LH_RING_RESERVE &&", ring)   # the gameplay reserve kept (Parity)
        self.assertIn("#define LH_RING_RESERVE (448u * 1024u + LH_RING_TEX * LH_RING_TEX * 2u)", LEVEL)
        self.assertIn("lh_frame_n >= LH_FRAME_MAX", function("lh_halo"))
        self.assertEqual(LEVEL.count("    lh_ring_forget();   /* #217 */"), 2)   # both PVR starts


class EyeAdapt218(unittest.TestCase):

    def test_called_after_the_translucent_world(self):
        # #275: the torch carve after the translucent world; the halo count's frame end where expo_draw was
        self.assertRegex(LEVEL, r"draw_list\(1\);\n#if !DCE_MULTIPLAYER\n    torch_draw\(\);[^\n]*\n    lh_frame_end\(\);")

    def test_cap_and_preset(self):
        menu = text("menu.c")
        rows = menu[menu.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
        rows = rows[:rows.index("};")]
        ends = re.findall(r", (\d)(?: PVR_FX_PRESET(?:\(\d\)|_QUIET|_FIDELITY))? \},", rows)   # #333: Balanced's BLOOM / GODRAYS OFF (PVR_FX_PRESET_QUIET); her spec 2026-11-20: Fidelity (PVR_FX_PRESET_FIDELITY)
        self.assertEqual(ends, ["0", "0", "0", "0"])   # her order 2026-11-20: EYE ADAPT left the menu, every preset's eye_adapt is OFF

    def test_save_bits(self):
        s = text("settings.c")
        self.assertNotIn("(m->video.eye_adapt ? 8 : 0)", s)   # her order 2026-11-20: EYE ADAPT left the menu, its bits are not written
        self.assertIn("video_preset_of(&m->video) != VIDEO_PRESET_PERFORMANCE", s)

    def test_note(self):
        d = text("menu_draw.c")
        for note in ("A bright light dims what is around it a little.", "Bright lights leave the rest of the view as it is."):
            self.assertNotIn(note, d)   # her order 2026-11-20: the EYE ADAPT row and its notes left the menu


if __name__ == "__main__":
    unittest.main()
