"""F112: at the load a failed texture upload shrinks the largest world map one level and retries (fit_shrink_one), because fit_room reads the pool's total free bytes
and a fragmented pool passes it (b12 a30a / b30a: 'Texture upload failed ... 23 KB, 35 KB VRAM free')."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class KeepLast(unittest.TestCase):
    def test_keep512_shrinks_last(self):
        """F-RADAR-512: her 512 pick gives way only when nothing else can."""
        at = LEVEL.index("static int fit_shrink_one(void) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        self.assertIn("if (e->flags & TEXCAP_F_KEEP512) {", body)
        self.assertIn("if (pick < 0) pick = keep;", body)


class VramRetry(unittest.TestCase):
    def test_a_failed_load_upload_shrinks_and_retries(self):
        at = LEVEL.index("static gpu_texture *texture_for_scope(int entry, int scope) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        loop = "for (int guard = 0; !t->mem && loading_textures && entries[entry].fmt != TEX_FMT_BUMP && guard < 16 && fit_shrink_one(); guard++)"
        self.assertIn(loop, body)
        self.assertLess(body.index("fit_room((entries[entry].size + 31) & ~31u)"), body.index(loop))
        self.assertLess(body.index(loop), body.index("prof_upload_fails++;"))   # before the failure is counted


class XfarShrinks(unittest.TestCase):
    """her rule (2026-11-01): XFAR cross-quads are never the thing that loses; the world maps shrink until the quad and its reserve fit"""

    def test_the_cross_quad_makes_room_before_it_is_skipped(self):
        at = LEVEL.index("static void xfar_load_cross_quads(void) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        loop = "for (int guard = 0; guard < 32 && h16[0] == 1 && pvr_mem_available() < bytes + XFAR_VRAM_RESERVE && fit_shrink_one(); guard++) {}"
        self.assertIn(loop, body)
        self.assertLess(body.index(loop), body.index("VRAM under XFAR_VRAM_RESERVE"))
        self.assertIn("!(c->mem = xfar_vram_alloc(bytes))", body)
        helper = LEVEL[LEVEL.index("static pvr_ptr_t xfar_vram_alloc(size_t bytes) {"):]
        self.assertIn("fit_shrink_one(); guard++) p = pvr_mem_malloc(bytes);", helper[:300])


if __name__ == "__main__":
    unittest.main()
