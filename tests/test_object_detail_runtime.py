"""Object detail runtime (DCMD v2, src/level.c): the detail table parser on synthetic blobs, and the draw wiring that keeps the
detail layer on the opaque pass's exact parts and z. No assets needed."""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENTRY = struct.Struct("<I3fBBH")   # convert_models.py DETAIL_ENTRY
NONE = 0xFFFFFFFF


def blob(version, entries, detail_off=None, count=None, size=None):
    """A DCMD header (80 B) with only what load_model_detail reads, the table at detail_off (default 96)."""
    off = 96 if detail_off is None else detail_off
    head = bytearray(b"DCMD" + struct.pack("<8H", 0, 0, 0, 0, len(entries), 0, 0, version) + bytes(80 - 20))
    struct.pack_into("<II", head, 72, off, len(entries) if count is None else count)
    data = bytes(head) + bytes(max(0, off - 80)) + b"".join(ENTRY.pack(*e) for e in entries)
    return data if size is None else data[:size]


def extract(source, pattern):
    m = re.search(pattern, source, re.M | re.S)
    assert m, pattern
    return m.group(0)


class ObjectDetailRuntimeTests(unittest.TestCase):
    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def body(self, text, signature):
        start = text.index(signature)
        depth, i = 0, text.index("{", start)
        while True:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
            if depth == 0:
                return text[start:i]

    def test_table_parser(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = self.level()
        parts = [extract(src, r"^#define MODEL_DETAIL_ENTRY .*?$"), extract(src, r"^#define MODEL_DETAIL_ELIGIBLE .*?$"),
                 extract(src, r"^#define MODEL_DETAIL_MASK_RED .*?$"),
                 extract(src, r"^typedef struct \{ int tex; float su, sv, far_sq; uint8_t func, mask; \} model_detail_t;"),
                 extract(src, r"^static model_detail_t \*load_model_detail\(.*?^\}")]
        good = (1005, 30.0, 45.0, 64.0, 0, 0, 1)
        cases = {   # name: (blob, kinds)
            "v1": (blob(1, [good]), [0]),
            "mixed": (blob(2, [good,
                                (1006, 8.0, 8.0, 25.0, 1, 0, 1),     # ab: eligible
                                (1007, 8.0, 8.0, 25.0, 0, 0, 1),     # kind 3 below: no
                                (1008, 8.0, 8.0, 25.0, 2, 0, 1),     # a+2b-1: no
                                (1009, 8.0, 8.0, 25.0, 0, 2, 1),     # masked by the vertex RED (the Chief's armor): eligible
                                (1010, 8.0, 8.0, 25.0, 0, 0, 0),     # not flagged eligible: no
                                (NONE, 0.0, 0.0, 0.0, 0, 0, 0),      # no detail map
                                (5, 8.0, 8.0, 25.0, 0, 0, 1),        # bitmap not in the pak: no
                                (1011, 8.0, 8.0, 25.0, 0, 3, 1)]),   # self illumination mask: no (no per vertex copy)
                      [0, 0, 3, 0, 0, 0, 0, 0, 0]),
            "count": (blob(2, [good, good], count=1), [0, 0]),
            "bounds": (blob(2, [good, good], size=96 + 30), [0, 0]),
            "offset": (blob(2, [good], detail_off=40), [0]),
            "none": (blob(2, [(1010, 8.0, 8.0, 25.0, 0, 0, 0)]), [0]),
        }
        c = ["#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>",
             "#define DETAIL_NONE 0xFFFFFFFFu", "#define DETAIL_FUNC_MUL 1",
             "static int find_entry(uint32_t tag, int data_index) { return data_index == 0 && tag >= 1000 ? (int)(tag - 1000) : -1; }"]
        c += parts
        main = ["int main(void) {"]
        for name, (data, kinds) in cases.items():
            c.append(f"static const uint8_t blob_{name}[] = {{{','.join(str(b) for b in data)}}};")
            c.append(f"static const uint8_t kind_{name}[] = {{{','.join(str(k) for k in kinds)}}};")
            version = struct.unpack_from("<H", data, 18)[0]
            main.append(f"  {{ model_detail_t *d = load_model_detail(blob_{name}, sizeof(blob_{name}), {version}, {len(kinds)}, kind_{name});")
            main.append(f'    printf("{name}");')
            main.append(f'    for (unsigned i = 0; d && i < {len(kinds)}; i++) printf(" %d:%g:%g:%g:%u:%u", d[i].tex, d[i].su, d[i].sv, d[i].far_sq, d[i].func, d[i].mask);')
            main.append('    printf(d ? "\\n" : " NULL\\n"); free(d); }')
        main.append("  return 0;\n}")
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text("\n".join(c + main) + "\n", encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(exe)], check=True)
            out = dict(line.split(" ", 1) for line in
                       subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines())
        self.assertEqual(out["v1"], "NULL")            # v1 blobs keep drawing with no detail layer
        rows = out["mixed"].split()
        self.assertEqual(rows[0], "5:30:45:64:0:0")    # eligible 2ab: pak entry, su, sv, far_sq, func, mask
        self.assertEqual(rows[1].split(":")[0], "6")    # eligible ab
        self.assertEqual(rows[4], "9:8:8:25:0:2")       # the Chief's armor: RED masked 2ab
        self.assertEqual([r.split(":")[0] for r in rows[2:4] + rows[5:]], ["-1"] * 6)
        for name in ("count", "bounds", "offset", "none"):
            self.assertEqual(out[name], "NULL", name)

    def test_draw_part_detail_branch_keeps_positions(self):
        text = self.level()
        self.assertIn("static __attribute__((noinline)) void draw_part(", text)
        body = self.body(text, "static __attribute__((noinline)) void draw_part(")
        branch = body.index("if (detail_mode) {", body.index("xf_out[i] = outcode_k("))
        self.assertLess(body.index("o[0] = p.x; o[1] = p.y; o[2] = p.z;"), branch)   # positions written before the branch
        self.assertIn("o[3] = uv[0] * du - fu;", body)
        self.assertIn("du = us * detail_su; dv = vs_ * detail_sv;", body)          # runtime base uv x su / sv
        self.assertIn("detail_fade_colour(detail_fade_at(detail_fade_p, shz_sqrtf(shz_vec3_magnitude_sqr(p))))", body)   # shz_sqrtf: shz_vec3_magnitude is NaN at zero (611ebb7)
        self.assertIn("detail_mask_colour(dc, pad_red(vb[15]), detail_mask == MODEL_DETAIL_MASK_RED_INVERSE)", body)   # the vertex pad byte: RED (pad_red: a packed part's high nibble)
        self.assertEqual(text.count("draw_part("), text.count("draw_part(m, part,") + 1)   # one definition, no second copy

    def test_detail_regions_and_queue(self):
        text = self.level()
        regions = self.body(text, "static void draw_regions(const model_t *m, int lod")
        self.assertIn("model_detail_near_sq > dt->far_sq", regions)
        self.assertIn("detail_offset_n = dt->func == DETAIL_FUNC_MUL ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;", regions)
        models = self.body(text, "static void draw_models(int translucent) {")
        self.assertIn("model_detail_count = 0;", models)
        self.assertRegex(models, r"!translucent && m->detail && verts_left > 6 && !pose_skip && fade >= 1\.0f")
        # posed: only the Chief (ARMOUR DETAIL on), with a copy of the opaque pass's skin
        self.assertIn("(m->chief ? armour_detail && chief_knob(GH_CH_WEAR) > 0.5f : detail_far > 0.0f) && (!posed || (m->chief && model_detail_skin_used < MODEL_DETAIL_SKIN_SLOTS))", models)
        # the Chief reaches his layers' grey-mip distance (OpenCE has no distance cut), the rest DETAIL DISTANCE
        self.assertIn("if (m->chief ? d <= 0.0f || d * d < model_detail_reach_sq(m) : d < detail_far) {", models)
        self.assertIn("memcpy(model_detail_skin[model_detail_skin_used], skin,", models)
        queue = self.body(text, "static void draw_model_detail(int heroes) {")
        self.assertIn("build_ctx(m, pl, q->skin ? model_detail_skin[q->skin - 1] : NULL, NULL);", queue)   # the opaque draw's pose (no lighting: the base pass has it)
        self.assertIn("draw_regions(m, q->lod, 0, pl->variant);", queue)
        hero = self.body(text, "static void draw_hero_detail(void) {")
        self.assertEqual(hero.count("draw_model_detail(1);"), 1)   # hero detail is now only the Chief bodies
        self.assertIn("!dyndist_s1_active(&dd_ctl)", hero)   # the hands are laid again (their armour detail pass), dropped only while S1 sheds
        viewmodel = self.body(text, "static void draw_viewmodel(int translucent) {")
        self.assertIn("viewmodel_place(&pl);", viewmodel)
        self.assertIn("draw_regions(armsmodel, 0, translucent, 0);", viewmodel)   # the one draw of the hands
        detail = self.body(text, "static void draw_detail(void) {")
        self.assertLess(detail.index("draw_hero_detail();"), detail.index("draw_model_detail(0);"))
        self.assertLess(detail.index("draw_model_detail(0);"), detail.index("for (uint32_t k = 0; material_detail_texture"))
        # the Chief: no runtime fade (his mips turn grey as on Xbox); the scenery and BSP after him: the DETAIL DISTANCE fade
        self.assertLess(detail.index("detail_fade_p = (detail_fade_t){ 0.0f, 0.0f };"), detail.index("draw_hero_detail();"))
        self.assertLess(detail.index("draw_hero_detail();"), detail.index("detail_fade_p = detail_fade_for(detail_far);"))
        self.assertLess(detail.index("detail_fade_p = detail_fade_for(detail_far);"), detail.index("draw_model_detail(0);"))
        self.assertNotIn("(detail_far <= 0.0f && bump_far <= 0.0f) ||", detail)   # DETAIL DISTANCE OFF keeps the Chief's layer
        self.assertIn("(!material_detail_texture && !model_detail_count && !fp_arms_detail) || verts_left <= DETAIL_RESERVE + 6", detail)   # a10: object detail without BSP detail
        self.assertIn("if (fp_arms_detail || model_detail_count) {   /* the Chief first", detail)
        self.assertIn("fp_arms_detail", detail)   # the hands' pass is laid from draw_hero_detail again

    def test_hands_detail_pass_gated_by_s1(self):
        """Her ruling 2026-10-29 (via the lead): the first person hands keep their armour detail pass (a Dreamcast departure: OpenCE applies the
        detail stage in the hands' one draw, interface/first_person_weapons.c:583 render_model(hands)). It is dropped ONLY while the dynamic
        controller's S1 sheds load (dyndist_s1_active, dyndist.h), and only with OBJECT DETAIL DYNAMIC (frame_far_on). FRAME FAR's ramp step 0
        (hands, framefar.h hands_shed) reports it, and the hands are the FIRST thing S1 sheds."""
        text = self.level()
        self.assertIn("static int fp_arms_detail;", text)
        view = self.body(text, "static void draw_viewmodel(int translucent) {")
        self.assertIn("if (!translucent) { fp_arms_detail = 0; fp_arms_detail_pass = 0;", view)
        self.assertIn("if (!translucent) fp_arms_detail = armsmodel->detail && armour_detail && verts_left > 6 && !dyndist_s1_active(&dd_ctl);", view)
        self.assertLess(view.index("draw_shield_arms(armsmodel);"), view.index("fp_arms_detail = armsmodel->detail"))   # after the shield hit, drawn-whole check
        self.assertEqual(text.count("draw_regions(armsmodel, 0, translucent, 0);"), 1)   # the opaque/translucent pass, unchanged
        self.assertEqual(view.count("draw_regions(armsmodel"), 1)
        hero = self.body(text, "static void draw_hero_detail(void) {")
        self.assertIn("if (fp_arms_detail && armsmodel && armsmodel->detail && !dyndist_s1_active(&dd_ctl)) {", hero)
        self.assertEqual(hero.count("draw_regions(armsmodel, 0, 0, 0);"), 1)
        self.assertIn("draw_tier = fp_arms_tier;", hero)
        self.assertIn("draw_model_detail(1);", hero)
        self.assertEqual(text.count("draw_regions(armsmodel, 0, 0, 0);"), 1)
        detail = self.body(text, "static void draw_detail(void) {")
        self.assertIn("(!material_detail_texture && !model_detail_count && !fp_arms_detail)", detail)
        self.assertIn("if (fp_arms_detail || model_detail_count) {", detail)
        # the per-frame shed report: FRAME FAR step 0's hands_shed, fed above the !dd_on return, reported only in campaign play with OBJECT DETAIL DYNAMIC
        dd = self.body(text, "static void dd_frame(void) {")
        self.assertIn("dyndist_s1_shed(&dd_ctl, frame_far_hands_shed && frame_far_hands_live());", dd)
        self.assertLess(dd.index("dyndist_s1_shed(&dd_ctl,"), dd.index("if (!dd_on || gallery_on"))   # not skipped by the early return
        self.assertIn("dyndist_stages(&dd_ctl, frame_far_on, frame_far_sat, player_vehicle >= 0, ug_frame());", dd)
        self.assertNotIn("TODO(dc-halo-performance)", dd)
        self.assertNotIn("dyndist_s1_shed(&dd_ctl, 0)", text)   # no hard-wired 0 any more
        # the models' queue never holds the hands
        self.assertNotIn("armsmodel", self.body(text, "static void draw_model_detail(int heroes) {"))
        self.assertNotRegex(text, r"model_detail_queue\[[^\]]*\]\s*=\s*armsmodel")
        menu = (ROOT / "src/menu_draw.c").read_text(encoding="utf8")
        note = extract(menu, r'\*label = "ARMOUR DETAIL"; \*note = "[^"]*";')
        self.assertIn("Fine detail on the armour.", note)   # pass 2 wording (Gouache / Scholar 11-03)   # the menu-note rule (2026-10-29): what it is; the hands and the under-load order are in docs/GAME_GUIDE.md and PERF_NOTES
        self.assertNotIn("4000", note)

    def test_residency(self):
        text = self.level()
        self.assertIn("models[j].detail[k].tex == (int)i", self.body(text, "static void trim_scene_textures(void) {"))
        self.assertIn("models[i].detail[shader].tex", self.body(text, "static void preload_model_textures(int heroes_only) {"))
        self.assertIn("free(m->detail);", self.body(text, "static void free_model(model_t *m) {"))


if __name__ == "__main__":
    unittest.main()
