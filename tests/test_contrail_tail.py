"""Contrail lengths in the campaign (FEATURE_GAPS F6 TRAILS A / B): the plasma bolt and the Scorpion shell drew 0.9 wu; OpenCE's contrail ribbons are speed x point life long.
src/contrail_tail.h is the one place of the numbers; level.c draw_projectiles uses it in the campaign only (FIREFIGHT keeps ffb_campaign_tail)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class Host(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_lengths(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/contrail_tail_test.c"), "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, r.returncode, r.stdout)
            self.assertIn("contrail_tail ok", r.stdout)

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        body = level[level.index("static void draw_projectiles(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if (!firefight_mode) {", body)
        self.assertNotIn("CT_BOLT_TICKS", body)   # her ruling 2026-10-30: a plasma bolt has no tail ("Only the needler needs it")
        self.assertIn("const int head_only = !firefight_mode && d->render_class == WPN_RENDER_BOLT;", body)
        self.assertIn("tail[k] = head_only ? head[k] : head[k] - p->vel[k] * tail_length;", body)
        self.assertIn("contrail_tail_wu(speed, CT_SHELL_TICKS, CT_SHELL_MAX_WU)", body)
        self.assertIn("(firefight_mode ? ffb_tail_scale(campaign_tail) : campaign_tail)", body)
        self.assertIn("if (campaign_tail > flown) campaign_tail = flown > old_tail ? flown : old_tail;", body)   # never behind the muzzle
        self.assertIn("d->render_class == WPN_RENDER_TRACER && d->contrail_tag != WPN_NONE", body)   # the Scorpion shell keeps its tail

    def test_frag_grenade_smokes(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        self.assertIn("pd->render_class==WPN_RENDER_GRENADE && !firefight_mode && !(pd->flags&4u) && !(pr->flags&GP_PF_ATTACHED) && (gameplay.tick+i)%5==0 && frag_smoke_tick[i]!=gameplay.tick) { frag_smoke_tick[i]=gameplay.tick; fx_trail(&fx_pool,pr->pos); }", level)


if __name__ == "__main__":
    unittest.main()
