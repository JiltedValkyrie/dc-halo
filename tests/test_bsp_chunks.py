"""F-BSP-CHUNKS: a30_a loads as two resident halves (a30_a_out / a30_a_cave, cut at portal 47) behind DEBUG AI > BSP CHUNKS (session only, default OFF = today's whole BSP).
The cutter and its look-preserving checks run on the baked a30_a when assets_build has it; the level.c / menu / save / build wiring is pinned as source."""
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import cut_bsp_chunks as cut  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
BASE = ROOT / "assets_build" / "a30" / "bsp" / "a30_a.dcb"


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


class Cutter(unittest.TestCase):
    @unittest.skipUnless(BASE.is_file(), "assets_build/a30 not baked")
    def test_cut_is_look_preserving_and_matches_level_constants(self):
        spec = cut.SPLITS["a30"]
        d = cut.Dcb(BASE.read_bytes())
        a, b = cut.sides(d, spec["portal"])
        front, back = d.portals[spec["portal"]]["front"], d.portals[spec["portal"]]["back"]
        # both sides really are separated by the portal (sides() asserts a bridge); the build asserts the skirts are the portal's two clusters
        self.assertIn(front, a)
        self.assertIn(back, b)
        plan = [(spec["chunks"][0], a, [back]), (spec["chunks"][1], b, [front])]
        dco = BASE.with_suffix(".dco").read_bytes()
        dcn = BASE.with_suffix(".dcn").read_bytes()
        parts = []
        for chunk, own, skirt in plan:
            raw, _o, _n, info = cut.cut(d, own, skirt, dco, dcn)
            parts.append((chunk, raw, info))
        dup = cut.verify(d, parts)   # every kept vertex / strip / material byte is the base's, every base chunk is in a side
        self.assertEqual({1, 2}, dup)
        m = re.search(r'bsp_chunk_a30 = \{ "a30_a", \{ "a30_a_out", "a30_a_cave" \}, \{ (\d+), (\d+) \}, \{ (0x[0-9a-f]+)ULL, (0x[0-9a-f]+)ULL \}, '
                      r'\{ (-?[\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f \} \};', LEVEL)
        self.assertIsNotNone(m, "bsp_chunk_a30 row not found in src/level.c")
        masks = cut.owner_masks(plan)
        self.assertEqual([int(m.group(1)), int(m.group(2))], [masks[0][2], masks[1][2]])   # skirt[0] the out half's skirt (cluster 15), skirt[1] the cave half's (14)
        self.assertEqual([int(m.group(3), 16), int(m.group(4), 16)], [masks[0][1], masks[1][1]])
        want = cut.plane(d, spec["portal"])
        for got, w in zip(m.groups()[4:], want):
            self.assertAlmostEqual(float(got), w, delta=2e-5)

    def test_trigger_planes_are_eight_wu_apart(self):
        # forward at +4 past the portal plane inside the out half's skirt, return at -4 inside the cave half's skirt: a player standing on either trigger cannot trip the other
        self.assertIn("me == 0 && c == bsp_chunk_a30.skirt[0] && d > 4.0f", LEVEL)
        self.assertIn("me == 1 && c == bsp_chunk_a30.skirt[1] && d < -4.0f", LEVEL)

    def test_cutter_and_build_step(self):
        bm = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('table["bsp-chunks"] = [T + "cut_bsp_chunks.py", *m]', bm)
        self.assertIn('"bsp-chunks": ["tools/assets/cut_bsp_chunks.py"]', bm)
        self.assertIn('order.insert(order.index("bsp") + 1, "bsp-chunks")', bm)
        self.assertEqual({"a30"}, set(cut.SPLITS))


class Runtime(unittest.TestCase):
    def test_default_off_and_never_saved(self):
        h = (ROOT / "src" / "menu.h").read_text(encoding="utf-8")
        self.assertIn("MENU_DBG_BSP_CHUNKS = 4194304u", h)   # above MENU_DBG_ALL (65535): settings.c never saves or loads it, every boot starts OFF
        sel = block(LEVEL, "static void bsp_chunk_select(", "\n}\n")
        self.assertIn("menu_dev_image && (dbg_bits & MENU_DBG_BSP_CHUNKS) && campaign_mode && !firefight_mode && !cinema_mode", sel)
        self.assertIn("bsp == 0", sel)
        self.assertIn("{ bsp_chunk_cur = 0; return; }", sel)   # toggle off, any other BSP, a match, FIREFIGHT, a cutscene: nothing is armed, the name is untouched

    def test_only_the_three_cut_files_use_the_half_name(self):
        la = block(LEVEL, "static int load_assets(const char *name) {", "static int load_assets_firefight(const char *name) {")
        for ext in ("dcb", "dco", "dcn"):
            self.assertRegex(la, r'"%s/bsp/%s\.' + ext + r'", map_root\(\), bsp_half\(name\)\)')
        for ext in ("dcv", "dcc", "dcm", "dcl", "dyl", "vis", "dcf", "dcw"):
            self.assertRegex(la, r'"%s/bsp/%s\.' + ext + r'", map_root\(\), name\)')   # the whole BSP's, level_view's name is never the half's
        self.assertIn("lm_layer_load(name)", la)
        self.assertIn("att_load(name)", la)
        lm = block(LEVEL, "static int load_models(const char *name) {", "\nstatic ")
        self.assertIn('"%s/bsp/%s.pl", map_root(), name)', lm)
        self.assertIn("bsp_chunk_cur && !firefight_mode && !bsp_chunk_has_point(f)", lm)
        self.assertNotIn("bsp_stem", LEVEL)
        # pickups and weapons are .pl rows of kind 3 / 4 (populate_pickups walks placements only): the row filter above runs before any kind test, so they follow the cluster; the found skulls filter alone
        self.assertIn("(int)p->bsp != loading_bsp || !bsp_chunk_has_point(p->pos)) continue;", LEVEL)
        self.assertIn("campaign_bsp_hold_named(bsp_half(name));", LEVEL)   # the hole is held for the half's file
        self.assertIn("bsp_switch_keep=0;bsp_chunk_cur=0;bsp_chunk_entry_ms=0;", LEVEL)   # a scene, the viewer or the next BSP after this level loads the whole file

    def test_switch_is_a_full_load_without_a_campaign_event(self):
        self.assertIn("bsp_chunk_next=want;vehicle_switch_save();transition=2;", LEVEL)
        self.assertIn("if (bsp_chunk_cur) return 0;   /* F-BSP-CHUNKS: a half is never kept across a switch", LEVEL)
        self.assertIn("three switches without 3 s of play between, held in", LEVEL)   # the loop breaker: a wrong cut never reloads for ever
        self.assertIn("bsp_chunk_select(name,loading_bsp);", LEVEL)
        self.assertIn("campaign.state.bsp", LEVEL)   # the state BSP is never rewritten for a half: nothing in this block assigns it
        self.assertNotRegex(block(LEVEL, "static const bsp_chunk_def_t bsp_chunk_a30", "static int chunk_vis_validated"), r"campaign\.state\.bsp\s*=")

    def test_checkpoint_and_save_name_the_half(self):
        self.assertIn("checkpoint.chunk=bsp_chunk_cur;", LEVEL)
        self.assertIn("if(checkpoint.chunk) bsp_chunk_next=checkpoint.chunk;", LEVEL)
        self.assertIn("s->chunk=(uint8_t)(checkpoint.chunk==2);", LEVEL)   # the save is built from the checkpoint, level_view may have left already
        self.assertIn("checkpoint.chunk=s->chunk ? 2 : 0;", LEVEL)
        self.assertIn("if (bsp_chunk_cur && checkpoint.chunk && checkpoint.chunk != bsp_chunk_cur) return -1;", LEVEL)   # a resident revert into the other half is a full load
        sg = (ROOT / "src" / "savegame.c").read_text(encoding="utf-8")
        self.assertIn("(s->won ? 1u : 0u) | (s->chunk ? 2u : 0u)", sg)   # header flags bit 1, no SAVE_VERSION step: an older file reads 0
        self.assertIn("info->chunk = (uint8_t)(flags >> 1 & 1u)", sg)

    def test_row_is_wired_through_the_menu(self):
        mc = (ROOT / "src" / "menu.c").read_text(encoding="utf-8")
        md = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8")
        self.assertEqual(5, mc.count("VROW_DEBUG_BSP_CHUNKS"))   # greyed in a match, the tab table x2, the toggle case, its bit
        self.assertIn("{ VROW_DEBUG_BSP_CHUNKS, MENU_DBG_BSP_CHUNKS }", mc)
        self.assertIn('*label = "BSP CHUNKS";', md)

    def test_keep_across_bsp_comments_say_f142k(self):
        self.assertNotRegex(LEVEL, r"KEEP ACROSS BSP \(F142,")
        self.assertNotRegex(LEVEL, r"KEEP ACROSS BSP \(F142, docs")
        self.assertIn("KEEP ACROSS BSP (F142K, DEBUG COMPARE", LEVEL)
        keep = (ROOT / "tests" / "test_keep_across_bsp.py").read_text(encoding="utf-8").splitlines()[0]
        self.assertIn("F142K", keep)


if __name__ == "__main__":
    unittest.main()
