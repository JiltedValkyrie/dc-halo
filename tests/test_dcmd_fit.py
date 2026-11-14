"""Sky DCMD bounds (src/dcmd_fit.h): load_sky_mesh and gsky_load refuse a blob whose tables or parts lie past its end (counted, one SKY row), never
read past it. Host run of the header on a good blob, each table's offset pushed past the end, a truncated blob and bad part ranges; source pins."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")

# h[2] regions 40 B, h[3] permutations 48 B, h[4] shaders 16 B, h[5] geometries 8 B, h[6] parts 40 B, vertices 24 B, indices 2 B
TABLES = ((1, 2, 40), (2, 3, 48), (4, 4, 16), (5, 5, 8), (6, 6, 40), (7, None, 24), (8, None, 2))


def blob(counts=(1, 1, 1, 1, 2), vcount=3, icount=3, push=None, cut=0):
    h = [0, 0, counts[0], counts[1], counts[2], counts[3], counts[4], 1]
    off, at = [0] * 9, 72
    for slot, hi, stride in TABLES:
        n = h[hi] if hi is not None else (vcount if slot == 7 else icount)
        off[slot] = at
        at += n * stride
    if push is not None:
        off[push] = at - 1   # this table now starts one byte before the end: past it
    b = bytearray(b"DCMD" + struct.pack("<8H", *h) + struct.pack("<II", vcount, icount) + bytes(8) + struct.pack("<9I", *off))
    b += bytes(at - len(b))
    return bytes(b[:len(b) - cut])


class DcmdFit(unittest.TestCase):
    def test_header_on_corrupt_blobs(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        cases = [("good", blob())] + [("push%d" % s, blob(push=s)) for s, _, _ in TABLES] + [("cut1", blob(cut=1)), ("short", blob()[:71]),
                                                                                                 ("magic", b"XCMD" + blob()[4:])]
        with tempfile.TemporaryDirectory() as tmp:
            for name, b in cases:
                (Path(tmp) / (name + ".bin")).write_bytes(b)
            c = Path(tmp) / "t.c"
            c.write_text("\n".join([
                "#include <stdio.h>", "#include <stdlib.h>", '#include "dcmd_fit.h"',
                "int main(int argc, char **argv) {",
                "  for (int a = 1; a < argc; a++) {",
                "    FILE *f = fopen(argv[a], \"rb\"); static uint8_t d[4096]; size_t n = fread(d, 1, sizeof d, f); fclose(f);",
                "    printf(\"%d\\n\", dcmd_tables_fit(d, (uint32_t)n));",
                "  }",
                "  const uint32_t ok[4] = { 0, 3, 0, 3 }, v[4] = { 1, 3, 0, 3 }, i[4] = { 0, 3, 1, 3 }, wrap[4] = { 0xFFFFFFFFu, 2, 0, 3 };",
                "  printf(\"%d %d %d %d\\n\", dcmd_part_fits(ok, 3, 3), dcmd_part_fits(v, 3, 3), dcmd_part_fits(i, 3, 3), dcmd_part_fits(wrap, 3, 3));",
                "  return 0;", "}"]) + "\n", encoding="utf-8")
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)] + [str(Path(tmp) / (n + ".bin")) for n, _ in cases], capture_output=True, text=True, check=True).stdout.split("\n")
        self.assertEqual(out[0], "1")                                  # a good blob loads
        self.assertEqual(out[1:len(cases)], ["0"] * (len(cases) - 1))  # every table pushed past the end, a cut byte, a short header, a bad magic: refused
        self.assertEqual(out[len(cases)], "1 0 0 0")                   # a part's vertices or indices past their table (u32 wrap too): refused

    def test_both_loaders_check_first(self):
        for head, read in (("static void load_sky_mesh(int sky, const char *name) {", "loading_read(row.file"), ("static void gsky_load(int sky) {", "read_at(row.file")):
            i = LEVEL.index(head)
            body = LEVEL[i:LEVEL.index("\n}\n", i)]
            self.assertLess(body.index(read), body.index("if (!dcmd_tables_fit(d, size)) { sky_dcmd_refused++;"))
            self.assertLess(body.index("if (!dcmd_tables_fit(d, size))"), body.index("memcpy(h, d + 4, 16);"))   # before the first table read
            self.assertIn("!dcmd_part_fits(p, vcount, icount)", body)
        self.assertIn("sky_available = 0; sky_index = -1; sky_dcmd_refused = 0;", LEVEL)
        self.assertIn("%u without texture, %u refused,", LEVEL)


if __name__ == "__main__":
    unittest.main()
