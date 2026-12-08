"""F-TORCH-C NORMAL MAPS multi-pass, release path (b27): ONE palette, never the held skull's bank 0 (Lead 2026-11-30, Option A: the negative half of a cross is the one palette read through the
inverted map). Host run of tests/torch_c_palette_test.c plus source pins on level.c."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def block(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i)]


class Palette(unittest.TestCase):
    def test_inverted_map_equals_the_retired_second_palette(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "pal.exe"
            c = subprocess.run(["gcc", "-std=c11", "-fasm", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / "torch_c_palette_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, c.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_the_skull_palette_bank_is_never_written(self):
        bake = block("static int torch_c_bake(", "\n#endif\nstatic FILE *upload_src(")
        self.assertNotIn("bank_q", LEVEL)
        writes = re.findall(r"pvr_set_pal_entry\(([^;]*)\);", bake)
        self.assertEqual(len(writes), 1, writes)
        self.assertIn("lst->bank_p * 256u + q", writes[0])
        for m in re.finditer(r"\{ (MAP_\w+), (\d+)u, \{", block("static const torch_c_list_t torch_c_list[] = {", "};")):
            self.assertEqual(int(m.group(2)), 0 if m.group(1) == "MAP_B40" else 3)   # 1 the HUD / dossier 4 bit palettes, 2 the sun ramp; b40 bank 0 (3 its volume light)
        # the 16 bit skull ball (bank 0 free for b40): her yes 2026-12-02 (Lead), RGB565 (Cortana: no alpha, max error 7/255); the MULTIPLAYER ELF (TORCH_BUMP 0) keeps PAL8 on bank 0
        self.assertIn("#define TORCH_C_SKULL16 1 ", LEVEL)
        self.assertIn("#if TORCH_C && TORCH_C_SKULL16\n    if (e->fmt == TEX_FMT_PAL8 && (e->flags & TEX_F_PAL0)) return PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED;", LEVEL)
        self.assertIn("wide[i] = (uint16_t)(((c >> 8) & 0xF800u) | ((c >> 5) & 0x07E0u) | ((c >> 3) & 0x001Fu));", LEVEL)
        self.assertNotIn("PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED;   /* the skull", LEVEL)
        self.assertIn("SKULL art: ball RGB565, 2 KB VRAM", LEVEL)   # the SKULL art row says which
        self.assertIn("#else\nstatic inline unsigned tex_pal8_bank(const pak_texture *e) { return (e->flags & TEX_F_PAL0) ? 0u : TEX_PAL8_BANK; }", LEVEL)   # HEAD's: the skull on bank 0
        self.assertIn("#if TORCH_C_SKULL16\n    { MAP_B40, 0u, { 3502, 3490, 3485 } },", LEVEL)   # bank 0 is b40's only with the 16 bit ball
        self.assertEqual(len(re.findall(r"8BPP_PAL\(bank\)", bake)), 1)
        self.assertIn("bank = lst->bank_p", bake)

    def test_cross_negative_half_reads_the_inverted_map(self):
        self.assertIn("#define TORCH_C_VMAPS 8u", LEVEL)
        self.assertIn("#define TORCH_C_HDRS 16u", LEVEL)
        cell = block("static void __attribute__((noinline)) torch_c_cell(", "\n}\n")
        self.assertIn("hdr[n++] = (uint8_t)((TORCH_C_MAPS + j - 2u) * 2u + (t[j] > 0.0f ? 1u : 0u));", cell)
        self.assertIn("(uint8_t)(255u - g[j * TORCH_C_BYTES + t])", LEVEL)
        # Cortana 2026-11-30: the inverted map is 255 - k of the SAME stored byte (a second bake from -v differs by 1 level at 3 to 7 texels): it is made from g[] after the grey bake, never re-baked
        self.assertIn("g[(TORCH_C_MAPS + j - 2u) * TORCH_C_BYTES + t] = (uint8_t)(255u - g[j * TORCH_C_BYTES + t]);", LEVEL)
        self.assertEqual(LEVEL.count("0.5f + v[j] * k[j]"), 1)   # the grey bake runs once; the inverted maps do not call it

    def test_the_engine_is_in_the_release_tier_and_the_row_stays_debug(self):
        fx = (ROOT / "src" / "pvr_fx.h").read_text(encoding="utf-8")
        self.assertIn("#define TORCH_C (TORCH_BUMP && PVR_FX_SUBSET)", fx)
        self.assertIn("#define TORCH_C_DEBUG (TORCH_BUMP && PVR_FX_LIVE)", fx)
        self.assertIn("const int nm_mode = MENU_NM_MULTI_DEFAULT;", LEVEL)   # a release image: ON = BEST 2 (her 2026-12-02)
        lst = block("static const torch_c_list_t torch_c_list[] = {", "};")
        # her order 2026-12-02: every normal-mapped map but a10 (dot3, F78 / F82); b40 on bank 0 since the skull went 16 bit
        self.assertEqual(sorted(re.findall(r"MAP_\w+", lst)), ["MAP_A30", "MAP_A50", "MAP_B40", "MAP_C20", "MAP_D20", "MAP_D40"])   # 2026-12-02 flat audit: b30 / c10 have none left
        self.assertEqual(set(re.findall(r"\{ MAP_\w+, (\d+)u,", lst)), {"0", "3"})

    def test_no_single_pass(self):   # Lead's call 2026-12-02 (her: no single pass): a torch layer is multi-pass or has no live normal map; a10's monitors (F78 / F82) keep theirs
        self.assertNotIn("torch_c_map && c_slot < 0", LEVEL)
        self.assertIn("if (ci >= 0) material_c_slot[i * 2u + (unsigned)l] = (int8_t)(-2 - ci);", LEVEL)   # a candidate until the bake after the cards
        self.assertIn("const int screen = a10_screen || (material_c_slot && material_c_slot[i * 2u + (unsigned)l] <= -2);", LEVEL)
        # her rulings 2026-12-02: the dropped normal maps, code-side
        drop = block("static const torch_nm_drop_t torch_nm_drop[] = {", "};")
        self.assertEqual(sorted(re.findall(r"MAP_\w+", drop)), ["MAP_A10", "MAP_A30", "MAP_A50", "MAP_B30", "MAP_B40", "MAP_C10", "MAP_C20", "MAP_D20", "MAP_D40"])
        self.assertNotIn("3276", drop)   # a10 monitors: F78 / F82
        for kept in ("3502", "3490", "3485", "2835", "1776", "1770", "3119", "2104", "3280", "2647", "2639"): self.assertNotIn(kept, drop)   # her kept list
        lst = block("static const torch_c_list_t torch_c_list[] = {", "};")
        for tag in ("3284", "3252", "2651", "2672"): self.assertNotIn(tag, lst)

    def test_normals_never_shrink_a_picture(self):   # her rule 2026-12-02: a bake only while 448 KB stays free; nothing else is uploaded for a torch layer
        fit = block("static void torch_c_bake_fit(uint32_t count) {", "\n}\n")
        self.assertIn("const uint32_t need = TORCH_C_VMAPS * TORCH_C_BYTES + (lazy_reserve > TORCH_C_VRAM_KEEP ? lazy_reserve : TORCH_C_VRAM_KEEP);", fit)   # the fit pass target: no indirect shrink
        self.assertIn("if ((!torch_c_slot[ci].mem[0] && pvr_mem_available() < need) || !torch_c_bake(&entries[e], lst, ci)) {\n"
                      "            material_detail_texture[x >> 1][x & 1u] = -1;", fit)   # the keep holds after every bake, every map
        # her words 2026-12-02: "No floors or walls get a shrink. Props are fine." Every multi-pass map may shrink PROPS for a bake; never a world (BSP material base) map
        self.assertIn("static int torch_c_may_shrink(unsigned map) { return map == MAP_A30 || map == MAP_A50 || map == MAP_D20 || map == MAP_B40 || map == MAP_C20 || map == MAP_D40; }", LEVEL)
        self.assertIn("if (!torch_c_slot[ci].mem[0] && pvr_mem_available() < need && may_shrink) { fit_props_only = 1; fit_room(need); fit_props_only = 0; }", fit)
        self.assertIn("        if (fit_props_only && textures[i].world) continue;", block("static int fit_shrink_one(void) {", "\n}\n"))
        self.assertIn("        textures[entry].shrink_ok = 1;\n#if TORCH_C\n        textures[entry].world = 1;", LEVEL)   # every BSP material base map is world
        self.assertEqual(LEVEL.count("textures[entry].world = 1;"), 1)   # model maps (props) never
        self.assertEqual(LEVEL.count("fit_props_only = 1;"), 1)   # the load's own fit pass is unchanged
        self.assertEqual(fit.count("fit_room("), 1)
        for gone in ("texture_for", "owed", "fit_shrink_one", "pvr_mem_free"): self.assertNotIn(gone, fit)   # no normal map upload, no free, no shrink
        self.assertIn("#define TORCH_C_VRAM_KEEP (448u * 1024u)", LEVEL)
        at = LEVEL.index("        torch_c_bake_fit(counts[0]);")
        self.assertLess(LEVEL.index("        placed_decals_load();"), at)   # after every picture of the load
        self.assertLess(at, LEVEL.index("    fit_short = !cinema_mode && !fit_room(lazy_reserve);"))
        self.assertEqual(LEVEL.count("torch_c_bake(&entries["), 1)   # baked only there
        skip = LEVEL.index("if (material_c_slot && material_c_slot[i * 2u + (unsigned)l] <= -2) continue;")   # the detail loop never uploads a candidate
        self.assertLess(skip, LEVEL.index('loading_show("Loading detail texture"'))
        self.assertIn("without live normal map; VRAM free %lu -> %lu KB, bake shrink %lu levels %lu KB (props only)", LEVEL)   # the row, after the fit pass
        self.assertIn('"TORCH C SHORT %u mat, %lu KB free"', LEVEL)

if __name__ == "__main__":
    unittest.main()
