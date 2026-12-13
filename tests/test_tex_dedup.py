"""Upload once (her order 2026-12-02): byte-identical pictures share one VRAM copy. Host run of tests/tex_dedup_test.c (cache hit, refcount and hand-over, distinct bytes stay
distinct) plus source pins on level.c (every VRAM free of a row goes through tex_vram_free; a hit needs the bytes; PAL8 never shares; the row; RAM 0)."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class TexDedup(unittest.TestCase):
    def test_host(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "dedup.exe"
            c = subprocess.run(["gcc", "-std=c11", "-O1", "-Wall", "-Werror", str(ROOT / "tests" / "tex_dedup_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, c.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_level_wiring(self):
        # a row's VRAM is freed only by tex_vram_free, except fit_shrink_one's own pick (never a shared row)
        frees = re.findall(r"pvr_mem_free\((textures\[[^]]*\]\.mem|t->mem)\)", LEVEL)
        self.assertEqual(len(frees), 2, frees)
        self.assertIn("if (tex_share_release(&textures[0].sh, sizeof(gpu_texture), entry_count, (uint32_t)(t - textures))) pvr_mem_free(t->mem);", LEVEL)
        self.assertIn("        if (textures[i].sh.owner || textures[i].sh.refs) continue;   /* upload once: a shared copy is never halved", LEVEL)
        # byte-identical only: the owner's bytes are read again and compared
        self.assertIn("!memcmp(cmp, bytes, f->size);   /* byte-identical only */", LEVEL)
        self.assertIn("if (read_ok && upload_self >= 0 && e->fmt != TEX_FMT_PAL8 && (loading_textures || !tex_async_running())) {", LEVEL)
        self.assertIn("upload_self = gallery_on ? -1 : entry;", LEVEL)
        self.assertEqual(LEVEL.count('printf("TEX DEDUP: %u shared, %lu KB\\n", n, (unsigned long)(kb / 1024u));'), 2)   # both load paths, VERBOSE
        # RAM 0: the share and the world byte take the row's tail padding; no older field moves
        self.assertIn("_Static_assert(sizeof(gpu_texture) == 64u && offsetof(gpu_texture, hslot) == 42u", LEVEL)


if __name__ == "__main__":
    unittest.main()
