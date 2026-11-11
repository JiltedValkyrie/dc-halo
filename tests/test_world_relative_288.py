"""#288 (b7): a world relative clip that is a graph's idle (d20 captain: Keyes' flood_captain "stand unarmed idle", c20 index platform) is drawn as OpenCE draws it:
node 0 in world space, the object's position and facing not applied (objects.c:2677, :2785, :2833). convert_anims.py marks it in the DCN2 entry's spare word (bit 14,
0x4000); src/anim.c anim_world_relative reads it; level.c placement_matrix (play) and cinematic_models (a scene's idle) use the identity frame. Run from tests/."""
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("cc")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
typedef struct { char name[32]; uint16_t frames, loop; int16_t next; uint16_t type; uint32_t offset; uint8_t left_foot, right_foot; uint16_t spare; } entry_t;
typedef struct { int anim_count; entry_t e[4]; } anim_set_t;
static const entry_t *entry(const anim_set_t *s, int i) { return &s->e[i]; }
%s
int main(void) {
    anim_set_t s = { 4, { { "a", 1 }, { "b", 1 }, { "c", 1 }, { "d", 1 } } };
    s.e[1].spare = 0x4000u;            /* world relative */
    s.e[2].spare = 0x8000u | 0x4001u;  /* an MP class idle whose throw index + 1 has bit 14: not world relative */
    s.e[3].spare = 200u;               /* an MP throw's primary key + 1 */
    int bad = !(!anim_world_relative(&s, 0) && anim_world_relative(&s, 1) && !anim_world_relative(&s, 2) && !anim_world_relative(&s, 3) &&
                !anim_world_relative(&s, -1) && !anim_world_relative(&s, 4) && !anim_world_relative(NULL, 1));
    if (!bad) printf("world relative ok\n");
    return bad;
}
"""


class WorldRelativeIdleTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_the_spare_bit_on_the_host(self):
        anim = read("src/anim.c")
        m = re.search(r"int anim_world_relative\(const anim_set_t \*s, int anim\) \{.*?\n\}\n", anim, re.S)
        self.assertIsNotNone(m)
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "wr.c"
            src.write_text(HARNESS % m.group(0), encoding="utf-8")
            exe = Path(t) / "wr.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)

    def test_the_bake_writes_it(self):
        ca = read("tools/assets/convert_anims.py")
        self.assertIn("WORLD_RELATIVE_SPARE = 0x4000", ca)
        self.assertIn('struct.pack("<32sHHhHIBBH", a.name.encode("latin-1")[:31]', ca)
        self.assertIn('WORLD_RELATIVE_SPARE if getattr(a, "flags", 0) >> WORLD_RELATIVE_BIT & 1 else 0', ca)
        self.assertIn("WORLD_RELATIVE_BIT = 1", ca)

    def test_the_draw_uses_the_identity_frame(self):
        level = read("src/level.c")
        body = level[level.index("static void placement_matrix(const placement_t *pl, anim_mat_t *place) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("anim_world_relative(&models[pl->model].graph->set, pl->anim.anim)", body)
        self.assertIn("(!cinema_mode || pl < placements + static_placement_count)", body)   # a cutscene actor: cinematic_models (keeps the editor's yaw offset)
        self.assertIn("!pl->cinema_anim", body)
        self.assertIn("anim_mat_identity(place);", body)
        self.assertIn("e[0] = e[4] = e[8] = pl->scale;", body)
        self.assertIn("(!p->cinema_anim && p->anim.anim>=0 && models[model].graph && anim_world_relative(&models[model].graph->set,p->anim.anim))", level)

    def test_d20_keyes_idle_is_marked(self):
        """The baked d20 pak (when there is one baked with this change): flood_captain's only clip carries the bit, and no other d20 clip but the world relative ones."""
        pak = ROOT / "assets_build/d20/anims.pak"
        if not pak.exists():
            self.skipTest("d20 not baked")
        d = pak.read_bytes()
        hits, marked = 0, []
        at = d.find(b"DCN2")
        while at >= 0:
            nn, na = struct.unpack_from("<HH", d, at + 4)
            table = at + 64 + ((nn * 2 + 3) & ~3)
            if table + 48 * na <= len(d):
                for i in range(na):
                    name = d[table + 48 * i:table + 48 * i + 32].split(b"\0")[0]
                    spare = struct.unpack_from("<H", d, table + 48 * i + 46)[0]
                    if name == b"stand unarmed idle" and na == 1:
                        hits += 1
                        if not spare & 0x4000:
                            self.skipTest("d20 anims.pak baked before #288")
                    if (spare & 0xC000) == 0x4000:
                        marked.append(name)
            at = d.find(b"DCN2", at + 4)
        self.assertGreaterEqual(hits, 1)
        self.assertTrue(set(marked) <= {b"stand unarmed idle", b"D20JumpDown"}, marked)


if __name__ == "__main__":
    unittest.main()
