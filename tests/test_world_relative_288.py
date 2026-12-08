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
        self.assertIn("(!cinema_mode || pl < placements + static_placement_count)", body)   # a cutscene actor: cine_world_shift (CutsceneWorldRelativePositionTest)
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


SHIFT_HARNESS = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#define CINEMATIC_MAX_ACTORS 128
typedef struct { float elem[12]; } anim_mat_t;
typedef struct { float pos[3], r[9], scale; } placement_t;
static placement_t placements[8];
static uint32_t placement_count = 4, static_placement_count = 2;
static int cinema_mode = 1;
%s
static void rot_z(float yaw, float *r) { memset(r, 0, 36); r[0] = cosf(yaw); r[1] = -sinf(yaw); r[3] = sinf(yaw); r[4] = cosf(yaw); r[8] = 1.0f; }
static void matrix(const placement_t *pl, anim_mat_t *place) {   /* placement_matrix's normal path, then the shift */
    float *e = place->elem;
    for (int k = 0; k < 3; k++) { e[k * 3 + 0] = pl->r[k] * pl->scale; e[k * 3 + 1] = pl->r[3 + k] * pl->scale; e[k * 3 + 2] = pl->r[6 + k] * pl->scale; }
    e[9] = pl->pos[0]; e[10] = pl->pos[1]; e[11] = pl->pos[2];
    cine_world_shift(pl, place);
}
static void apply(const anim_mat_t *m, const float v[3], float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = m->elem[i] * v[0] + m->elem[3 + i] * v[1] + m->elem[6 + i] * v[2] + m->elem[9 + i];
}
/* level.c draw_models' frustum test (the camera looks down +y here: x right, z up, depth y), radius rad */
static int in_view(const float c[3], const float cam[3], float rad) {
    const float x = c[0] - cam[0], z = c[1] - cam[1], y = c[2] - cam[2], fx = 0.7f, fy = 0.55f;
    return !(z < -rad || (x > (z + rad) * fx + rad) || (x < -(z + rad) * fx - rad) || (y > (z + rad) * fy + rad) || (y < -(z + rad) * fy - rad));
}
int main(void) {
    const float base[3] = { 22.94f, -107.18f, -72.40f }, node0[3] = { 22.54f, -106.92f, -71.34f };   /* d20 x20: Keyes' placement, the idle's node 0 (world) */
    const float off[3] = { 0.5f, -0.25f, 0.1f }, cam[3] = { 22.9f, -113.0f, -71.0f };
    int bad = 0;
    for (int with_yaw = 0; with_yaw < 2; with_yaw++) {
        const float yaw = with_yaw ? 0.4f : 0.0f;
        placement_t old = { { off[0], off[1], off[2] }, { 0 }, 1.0f };   /* before #288: position 0, the offset on top */
        rot_z(yaw, old.r);
        placement_t *p = &placements[static_placement_count + 1];   /* #288: the real position, the row marked */
        memset(cine_world_mask, 0, sizeof(cine_world_mask));
        for (int i = 0; i < 3; i++) p->pos[i] = base[i] + off[i];
        rot_z(yaw, p->r); p->scale = 1.0f;
        memcpy(cine_world_base[1], base, 12); cine_world_mask[0] |= 1u << 1;
        anim_mat_t mo, mn; float a[3], b[3];
        matrix(&old, &mo); matrix(p, &mn);
        apply(&mo, node0, a); apply(&mn, node0, b);
        const float d = fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]);
        if (!with_yaw && d > 1e-4f) { printf("mesh moved %%f\n", d); bad = 1; }   /* no offset yaw: the drawn mesh is what it was */
        if (with_yaw) {   /* the offset yaw turns it about where it stands (it swung about the world origin, 47 wu) */
            float about[3]; for (int i = 0; i < 3; i++) about[i] = base[i] + off[i];
            const float r = sqrtf((b[0] - about[0]) * (b[0] - about[0]) + (b[1] - about[1]) * (b[1] - about[1]));
            if (r > 1.0f) { printf("yaw swing %%f\n", r); bad = 1; }
        }
        if (!in_view(p->pos, cam, 1.5f)) { printf("culled at the real position\n"); bad = 1; }
        if (!with_yaw && in_view(old.pos, cam, 1.5f)) { printf("the old origin was in view: the test sees nothing\n"); bad = 1; }
    }
    placement_t copy = placements[static_placement_count + 1];   /* a copy outside the table, or an unmarked row: no shift */
    anim_mat_t m; matrix(&copy, &m);
    if (m.elem[9] != copy.pos[0]) { printf("copy shifted\n"); bad = 1; }
    cinema_mode = 0; matrix(&placements[static_placement_count + 1], &m);
    if (m.elem[9] != placements[static_placement_count + 1].pos[0]) { printf("shift out of a scene\n"); bad = 1; }
    if (!bad) printf("cine world ok\n");
    return bad;
}
"""


class CutsceneWorldRelativePositionTest(unittest.TestCase):
    """#288 after the fade (b7): a world relative cutscene actor keeps its real position (frustum, LOD, card, light, shadow read it); only its matrix drops it
    (OpenCE objects.c:2785, :2833). Before: position 0, so draw_models' frustum test ran at the world origin and Keyes vanished on the first visible frame."""

    @unittest.skipUnless(CC, "no C compiler")
    def test_the_shift_on_the_host(self):
        level = read("src/level.c")
        start = level.index("static float cine_world_base[CINEMATIC_MAX_ACTORS][3];")
        end = level.index("\n}\n", level.index("static void cine_world_shift(")) + 3
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "cw.c"
            src.write_text(SHIFT_HARNESS % level[start:end], encoding="utf-8")
            exe = Path(t) / "cw.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("cine world ok", out.stdout)

    def test_cinematic_models_keeps_the_position(self):
        level = read("src/level.c")
        body = level[level.index("static int cinematic_models(const cinematic_frame_t *frame) {"):]
        body = body[:body.index("\n}\n")]
        self.assertNotIn("p->pos[0]=p->pos[1]=p->pos[2]=0.0f;", body)
        self.assertIn("memcpy(cine_world_base[k],p->pos,12);cine_world_mask[k>>5]|=1u<<(k&31);", body)
        self.assertIn("memset(cine_world_mask,0,sizeof(cine_world_mask));", body)

    def test_every_matrix_of_a_cutscene_row_takes_the_shift(self):
        level = read("src/level.c")
        pm = level[level.index("static void placement_matrix(const placement_t *pl, anim_mat_t *place) {"):]
        self.assertIn("cine_world_shift(pl, place);", pm[:pm.index("\n}\n")])
        self.assertEqual(level.count("memcpy(place.elem+9,parent->pos,12);\n"), level.count("memcpy(place.elem+9,parent->pos,12);\n            cine_world_shift(parent,&place);") +
                         level.count("memcpy(place.elem+9,parent->pos,12);\n    cine_world_shift(parent,&place);"))
        self.assertIn("memcpy(place.elem+9,p->pos,12);\n    cine_world_shift(p,&place);", level)


if __name__ == "__main__":
    unittest.main()
