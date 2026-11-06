"""Sentinel beam draw order and the fx sheet latch (docs/plans/FEATURE_GAPS.md "Sentinel" A and B, dc-halo-vehicles 2026-10-30; source rules, level.c cannot be built on the host).
A: draw_sentinel_beams runs before draw_fx in the translucent pass (the particle pool and the rest of the list spent the vertices the beam needs; the beam drew last).
B: fx_sheet_ready no longer latches a sheet unavailable on the first failed lazy texture upload: FX_HDR_TRIES attempts, reset with reset_fx_headers."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))


class SentinelBeamTests(unittest.TestCase):
    def test_the_beam_is_drawn_before_the_particle_pool(self):
        part = LEVEL[LEVEL.index("draw_cards();\n        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_cine_wing_ribbons()));   /* a baked scene\'s Banshee wingtips (cinema_mode only) */\n        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_sentinel_beams()))"):]
        self.assertLess(part.index("draw_sentinel_beams()"), part.index("draw_fx()"))
        self.assertEqual(1, len(re.findall(r"FX_TIMED\(\d, draw_sentinel_beams\(\)\)", LEVEL)))

    def test_a_failed_lazy_upload_is_tried_again(self):
        body = LEVEL[LEVEL.index("static int fx_sheet_ready(unsigned sheet) {"):]
        body = body[:body.index("return fx_hdr_state[sheet] == 1;")]
        self.assertIn("if (!t && entry >= 0 && ++fx_hdr_tries[sheet] < FX_HDR_TRIES) fx_hdr_state[sheet] = 0;", body)
        self.assertIn("#define FX_HDR_TRIES 8", LEVEL)
        self.assertIn("memset(fx_hdr_tries,0,sizeof(fx_hdr_tries));", LEVEL)


if __name__ == "__main__":
    unittest.main()
