"""#378 matcap cache (Lead GO 2026-11-15, no look change): the opaque pass keeps the ridden vehicle's matcap parts' view positions, outcodes and projection; the matcap pass restores them instead of
running part_vertices again. Pins + a host harness that compiles the real helpers (mc_cache_*) out of src/level.c and round-trips them."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class Pins(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        self.part = body(self.level, "static __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm, int cull, const pvr_poly_hdr_t *receiver_header) {")

    def test_restore_only_in_the_matcap_pass_on_the_same_part(self):
        self.assertIn("const int mc_hit = env_mode == 3 && part == mc_use_part && mc_cache_restore(part, vertex_count);", self.part)
        self.assertIn("if (mc_hit) {\n        } else if (c->skinned) {", self.part)
        self.assertEqual(self.level.count("mc_cache_restore(part, vertex_count)"), 1)

    def test_store_is_after_the_vertex_loop_and_before_the_body_channel(self):
        i = self.part.index("if (part == mc_store_part) { mc_store_part = NULL; mc_cache_store(part, vertex_count); }")
        self.assertLess(self.part.index("else part_vertices(m, src, vertex_count, 0, PV_LIT_FLASH"), i)
        self.assertLess(i, self.part.index("body_part_vertices(m, part, src, vertex_count);"))

    def test_the_opaque_pass_arms_it_only_for_the_ridden_matcap_parts(self):
        reg = body(self.level, "static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        want = ("mc_store_part = !translucent && (draw_veh_matcap || draw_matcap) && !lod && !detail_mode && m->env && kind == 0 && m->env[shader].tex >= 0 && !(shader < 32 && (m->matcap_skip >> shader & 1u)) &&\n"
                "                            (draw_veh_matcap || (draw_matcap && m->env[shader].min_level == ENV_LEVEL_SHEEN)) ? part : NULL;")
        self.assertIn(want, reg)
        self.assertLess(reg.index(want), reg.index("draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"))
        self.assertIn("            mc_store_part = NULL;", reg)

    def test_the_matcap_pass_arms_and_clears_the_restore(self):
        mp = body(self.level, "static void draw_matcap_part(const model_t *m, const uint8_t *part, unsigned shader) {")
        self.assertIn("mc_use_part = part;   /* #378 */\n    draw_part(m, part, 0, m->cull[shader], NULL);\n    mc_use_part = NULL;", mp)

    def test_reset_per_opaque_pass_and_free_with_the_models(self):
        self.assertIn("matcap_skin_used = 0;\n        mc_cache_reset();   /* #378 */", self.level)
        self.assertIn("static void unload_models(void) {\n    mc_cache_free();   /* #378 */", self.level)

    def test_size(self):
        self.assertIn("#define MC_CACHE_VERTS 1536", self.level)
        self.assertIn("#define MC_CACHE_RAM_MIN (1536u * 1024u)", self.level)
        self.assertIn("static inline int mc_cache_ram_ok(size_t free_ram) { return free_ram >= MC_CACHE_RAM_MIN + MC_CACHE_BYTES; }", self.level)
        self.assertIn("!mc_cache_ram_ok(sys_free_ram())", self.level)
        self.assertIn("#define MC_CACHE_PARTS 64", self.level)


class Harness(unittest.TestCase):
    def test_round_trip(self):
        gcc = shutil.which("gcc")
        if not gcc:
            self.skipTest("no host gcc")
        level = read("src/level.c")
        a = level.index("#define MC_CACHE_VERTS 1536")
        b = level.index("static __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm")
        helpers = level[a:b]
        src = r'''
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define XF_STRIDE 8
static float xf[1024 * XF_STRIDE], xf_scr[1024 * 4];
static uint8_t xf_out[1024];
#define LEVEL_HOT   /* level.c tags draw_part on the line after the helpers: the extracted slice ends with that tag */
static size_t fake_free_ram = 64u * 1024u * 1024u;
static size_t sys_free_ram(void) { return fake_free_ram; }
''' + helpers + r'''
int main(void) {
    (void)mc_store_part; (void)mc_use_part;
    static uint8_t partA[64], partB[64], partC[64];
    for (unsigned i = 0; i < 300; i++) { for (int k = 0; k < 3; k++) xf[i * XF_STRIDE + k] = (float)(i * 3 + k) + .25f; for (int k = 0; k < 3; k++) xf_scr[i * 4 + k] = (float)(i + k) * .5f; xf_out[i] = (uint8_t)(i & 15); }
    mc_cache_reset();
    mc_cache_store(partA, 300);
    static float want_xf[1024 * XF_STRIDE], want_scr[1024 * 4]; static uint8_t want_out[1024];
    memcpy(want_xf, xf, sizeof(xf)); memcpy(want_scr, xf_scr, sizeof(xf_scr)); memcpy(want_out, xf_out, sizeof(xf_out));
    memset(xf, 0xA5, sizeof(xf)); memset(xf_scr, 0xA5, sizeof(xf_scr)); memset(xf_out, 0xA5, sizeof(xf_out));
    if (!mc_cache_restore(partA, 300)) { puts("restore miss"); return 1; }
    for (unsigned i = 0; i < 300; i++) {
        if (memcmp(&xf[i * XF_STRIDE], &want_xf[i * XF_STRIDE], 3 * sizeof(float)) || memcmp(&xf_scr[i * 4], &want_scr[i * 4], 3 * sizeof(float)) || xf_out[i] != want_out[i]) { printf("diff at %u\n", i); return 2; }
    }
    if (mc_cache_restore(partA, 299)) { puts("size mismatch accepted"); return 3; }
    if (mc_cache_restore(partB, 300)) { puts("unknown part accepted"); return 4; }
    mc_cache_store(partB, 200);                    /* 300 + 200 fits */
    if (!mc_cache_restore(partB, 200)) { puts("B miss"); return 5; }
    mc_cache_store(partC, 1100);                   /* 500 + 1100 > 1536: refused whole */
    if (mc_cache_restore(partC, 1100)) { puts("overfull accepted"); return 6; }
    mc_cache_reset();
    if (mc_cache_restore(partA, 300)) { puts("stale after reset"); return 7; }
    for (unsigned i = 0; i < 70; i++) { static uint8_t p[70][4]; mc_cache_store(p[i], 1); }   /* parts cap 64 */
    if (mc_cache.parts != 64) { printf("parts %u\\n", mc_cache.parts); return 8; }
    mc_cache_free();
    if (mc_cache.v || mc_cache.oc) { puts("not freed"); return 9; }
    if (!mc_cache_ram_ok(MC_CACHE_RAM_MIN + MC_CACHE_BYTES)) { puts("guard refuses the exact fit"); return 10; }
    if (mc_cache_ram_ok(MC_CACHE_RAM_MIN + MC_CACHE_BYTES - 1)) { puts("guard accepts one byte short"); return 11; }
    fake_free_ram = MC_CACHE_RAM_MIN;                       /* a50_control-class map: tight */
    static uint8_t tight[4];
    mc_cache_reset();
    mc_cache_store(tight, 100);
    if (mc_cache.v || mc_cache.oc || mc_cache.parts) { puts("allocated under the guard"); return 12; }
    if (mc_cache_restore(tight, 100)) { puts("fallback: a refused store was restored"); return 13; }   /* draw_part then takes part_vertices */
    fake_free_ram = 64u * 1024u * 1024u;
    mc_cache_store(tight, 100);
    if (!mc_cache.v || !mc_cache_restore(tight, 100)) { puts("no store with RAM"); return 14; }
    mc_cache_free();
    puts("ok");
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            c = Path(d) / "h.c"
            exe = Path(d) / "h.exe"
            c.write_text(src, encoding="utf-8")
            r = subprocess.run([gcc, "-O1", "-Wall", "-Werror", "-o", str(exe), str(c)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("ok", r.stdout)


if __name__ == "__main__":
    unittest.main()
