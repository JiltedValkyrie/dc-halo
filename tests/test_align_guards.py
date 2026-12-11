"""F-ALIGN-SWEEP (#491 follow-up, her order: release must not trust the writer): the BSP, model and XFAR loaders refuse a blob whose sections are off the
alignment their typed reads need, instead of an SH-4 address error (the emulator forgives an unaligned load, the console locks). The guards are pinned in
src/level.c; the baked data test proves no blob the bakers write today is refused (convert_bsp.py and the DCMD writers pad sections to 32, xfar.py writes
its texture at 64)."""
import mmap
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"


def level():
    return (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


PAKS = ("models*.pak", "gallery.pak", "spartan_f.bin", "spartan_h2.bin", "cross_quads.pak", "xfar_cards.pak")   # the files the bakers write DCMD / DCXC blobs into


def blobs(magic):
    """(file, view, offset) of every blob with this magic in the model and card paks; mmap, so a pak is never read into the heap (the shard runner)."""
    files = sorted({f for pattern in PAKS for f in BUILD.rglob(pattern) if f.is_file() and f.stat().st_size})
    for f in files:
        with open(f, "rb") as handle, mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ) as view:
            at = view.find(magic)
            while at >= 0:
                yield f, view, at
                at = view.find(magic, at + 4)


class Guards(unittest.TestCase):
    def test_bsp_sections(self):
        src = level()
        self.assertIn("for (int k = 0; k < 7; k++)   /* F-ALIGN-SWEEP b:", src)
        self.assertIn('if (offsets[k] & 3u) { printf("LOAD FAILED: %s: section %d at %lu is not 4 byte aligned\\n", path, k, (unsigned long)offsets[k]); return -1; }', src)
        # checked before the first typed pointer is made from an offset
        self.assertLess(src.index("F-ALIGN-SWEEP b:"), src.index("materials = (bsp_material *)(bsp + offsets[0]);"))

    def test_model_sections(self):
        src = level()
        self.assertIn("for (int k = 0; k < 9; k++)   /* F-ALIGN-SWEEP c:", src)
        self.assertIn("if (m->off[k] & 3u) { printf(\"MODEL REFUSED: tag %lu section %d at %lu is not 4 byte aligned\\n\"", src)
        body = src[src.index("static int load_model(model_t *m, const model_row_t *row) {"):]
        self.assertLess(body.index("F-ALIGN-SWEEP c:"), body.index("m->tex = malloc("))

    def test_xfar_texture(self):
        self.assertIn("if (h16[0] != 1 || tex_offset < 64 || (tex_offset & 31u) || tex_offset > size ||", level())


@unittest.skipUnless(BUILD.is_dir(), "no baked assets")
class BakedDataPasses(unittest.TestCase):
    def test_every_bsp_passes(self):
        n = 0
        for f in BUILD.rglob("*.dcb"):
            head = f.read_bytes()[:96]
            if head[:4] != b"DCBS":
                continue
            n += 1
            offsets = struct.unpack_from("<7I", head, 64)
            self.assertFalse([o for o in offsets if o & 3], f"{f.relative_to(ROOT)}: {offsets}")
        if not n:
            self.skipTest("no .dcb baked")

    def test_every_model_passes(self):
        n = 0
        for f, data, at in blobs(b"DCMD"):
            if at + 72 > len(data):
                continue
            off = struct.unpack_from("<9I", data, at + 36)
            if not (off[7] <= off[8] and all(o < len(data) - at for o in off)):
                continue   # the magic inside other bytes, not a model header
            n += 1
            self.assertFalse([o for o in off if o & 3], f"{f.relative_to(ROOT)} @{at}: {off}")
        if not n:
            self.skipTest("no model baked")

    def test_every_xfar_card_passes(self):
        n = 0
        for f, data, at in blobs(b"DCXC"):
            if at + 52 > len(data) or struct.unpack_from("<H", data, at + 4)[0] != 1:
                continue
            n += 1
            self.assertEqual(0, struct.unpack_from("<I", data, at + 44)[0] & 31, f"{f.relative_to(ROOT)} @{at}")
        if not n:
            self.skipTest("no XFAR card baked")


if __name__ == "__main__":
    unittest.main()
