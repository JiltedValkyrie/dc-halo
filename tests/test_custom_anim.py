"""hs custom_animation (a50's jailed marines and Captain Keyes; OpenCE units/units.c unit_start_user_animation, unit_scripting_stop_custom_animation; FEATURE_GAPS skipped ops).

* convert_campaign.py: custom_animation / unit_stop_custom_animation on the module's named bipeds compile to CAMP_ANIM events whose value indexes CUSTOM_CLIPS (customanim.bin).
* convert_anims.py: the level specific clips are baked as one extra DCN2 per base graph under CUSTOM_KEY; the C reader (src/anim.c anim_set_append) appends them to the real a50
  graph without moving a base clip, and anim_find reaches them by name.
* level.c wiring as source rules. Needs the built a50 campaign and anims.pak (skips without them). Run from PowerShell."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))
A50 = ROOT / "assets_build" / "a50"
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
CUSTOM_KEY, GRAPH_KEY = 0x90000000, 0x80000000


def rows(pak):
    n = struct.unpack_from("<I", pak, 4)[0]
    return {struct.unpack_from("<I", pak, 8 + 12 * i)[0]: struct.unpack_from("<II", pak, 12 + 12 * i) for i in range(n)}


@unittest.skipUnless((A50 / "anims.pak").exists() and (A50 / "campaign/inventory.json").exists(), "a50 not built")
class CustomAnim(unittest.TestCase):
    def test_the_package_events(self):
        import campaign_maps
        import convert_campaign as cc
        module = campaign_maps.load("a50")
        report = {}
        cc.package(A50, None, module, dry_run=True, report=report)
        comp = report["compiler"]
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["anim"]]
        plays = [i for i in events if i[3] == 1]
        stops = [i for i in events if i[3] == 0]
        self.assertEqual(len(module.CUSTOM_CLIPS), len({int(i[4]) & 255 for i in plays}))   # every module clip is played
        self.assertTrue(all((int(i[4]) & 255) < len(module.CUSTOM_CLIPS) for i in plays))
        self.assertGreaterEqual(len(stops), 3)                                              # enc_spawn_marines stops the jailed marines
        blob = cc.build_custom_names(module)
        self.assertEqual(b"DCCN", blob[:4])
        entries = len(module.CUSTOM_CLIPS) + len(getattr(module, "PERMUTATIONS", ())) + len(getattr(module, "SOUND_CLASS_ARGS", ()))   # clip names, region|permutation pairs, sound class strings
        self.assertEqual(entries, struct.unpack_from("<I", blob, 4)[0])
        self.assertEqual(8 + 32 * entries, len(blob))
        self.assertTrue((A50 / "campaign/customanim.bin").exists())
        self.assertEqual(blob, (A50 / "campaign/customanim.bin").read_bytes())

    @unittest.skipUnless(CC, "no host compiler")
    def test_the_c_reader_appends_the_clips(self):
        pak = (A50 / "anims.pak").read_bytes()
        table = rows(pak)
        customs = {k & 0xFFFF: v for k, v in table.items() if k & 0xF0000000 == CUSTOM_KEY and not k & 0x0FFF0000}
        self.assertGreaterEqual(len(customs), 2)   # the marine and the captain graph
        prog = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); static unsigned char b[1 << 20], x[1 << 18], o[1 << 20];
    size_t bs = fread(b, 1, sizeof b, f); fclose(f);
    f = fopen(argv[2], "rb"); size_t xs = fread(x, 1, sizeof x, f); fclose(f);
    anim_set_t base, extra, merged;
    if (anim_set_init(&base, b, bs) || anim_set_init(&extra, x, xs)) { puts("init"); return 1; }
    size_t total = anim_set_append_size(b, bs, x, xs);
    if (!total || total > sizeof o || anim_set_append(b, bs, x, xs, o, total) || anim_set_init(&merged, o, total)) { puts("append"); return 1; }
    if (merged.anim_count != base.anim_count + extra.anim_count) { puts("count"); return 1; }
    for (int i = 0; i < base.anim_count; i++) if (anim_frame_count(&merged, i) != anim_frame_count(&base, i)) { puts("moved"); return 1; }
    for (int i = 3; i < argc; i++) {
        int c = anim_find(&merged, argv[i]);
        printf("%s %d %d\n", argv[i], c >= base.anim_count ? 1 : 0, c >= 0 ? anim_frame_count(&merged, c) : -1);
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "r.c").write_text(prog)
            exe = Path(d) / "r.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(Path(d) / "r.c"),
                            str(ROOT / "src/anim.c"), str(ROOT / "src/fp_weapon.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            seen = {}
            for tag, (off, size) in customs.items():
                goff, gsize = table[GRAPH_KEY | tag]
                (Path(d) / "b.bin").write_bytes(pak[goff:goff + gsize])
                (Path(d) / "x.bin").write_bytes(pak[off:off + size])
                run = subprocess.run([str(exe), str(Path(d) / "b.bin"), str(Path(d) / "x.bin"), "A50CellSit", "A50KeyesSit", "A50CellCelebrate01"], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                for line in run.stdout.split("\n"):
                    parts = line.split()
                    if len(parts) == 3 and parts[1] == "1":
                        seen[parts[0]] = int(parts[2])
            self.assertEqual({"A50CellSit": 50, "A50KeyesSit": 60, "A50CellCelebrate01": 53}, seen)   # frame counts of the retail clips

    def test_level_wiring(self):
        load = LEVEL[LEVEL.index("static graph_t *load_graph(uint32_t antr_tag) {"):]
        self.assertIn("custom_clips_merge(g, antr_tag);", load[:6000])
        animate = LEVEL[LEVEL.index("static void actor_animate(int slot, gameplay_actor_t *a, const model_t *m, unsigned delta) {"):]
        self.assertIn("if (actor_custom_animate(slot, a, m, delta)) return;", animate[:600])
        self.assertIn("if(e.type==CAMP_ANIM) custom_anim_event(&e);", LEVEL)
        self.assertIn('custom_anim_load(map_file("campaign/customanim.bin"));', LEVEL)
        self.assertIn("a->state == GP_DEAD) { custom_spawn[a->id] = 0;", LEVEL)
        start = LEVEL.index("static int restore_checkpoint(void) {")
        self.assertIn("custom_anim_reset();", LEVEL[start:LEVEL.index(chr(10) + "}" + chr(10), start)])   # a revert drops the scripted animations


if __name__ == "__main__":
    unittest.main()
