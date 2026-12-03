"""#499 (her order 2026-12-03: "we cannot have invisible / unsounded lifts") and F15.tele's cue for everyone: the hosted Halo 2 arenas' gravity lifts get a glow, rising halos and a hum;
a jump's two pads flash and sound for every jumper. Resident assets only (vlight_halo discs, the wpncharge loop, teleporter_activate); MP ELF only (campaign: 0 B)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    at = LEVEL.index(sig)
    return LEVEL[at:LEVEL.index("\n}\n", at)]


class LiftFx(unittest.TestCase):
    def test_numbers(self):
        for define, value in (("MP_LIFT_REACH", "40.0f"), ("MP_LIFT_HALOS", "3"), ("MP_LIFT_CYCLE_S", "2.0f"), ("MP_LIFT_FILL_SCREENS", "0.75f"), ("MP_LIFT_DISC_MAX_PX", "120.0f"),
                              ("MP_TELE_FX_TICKS", "12u"), ("MP_LIFT_HEAR", "24.0f"), ("MP_LIFT_PITCH", "166")):
            self.assertIn("#define %s %s" % (define, value), LEVEL)
        self.assertAlmostEqual(256 * 0.65, 166, delta=0.5)   # the hum's pitch: x0.65 of the clip's own rate

    def test_campaign_has_none(self):   # every definition is inside DCE_MULTIPLAYER (the campaign ELF's level.o does not change)
        first = LEVEL.index("#define MP_LIFT_REACH")
        self.assertIn("#if DCE_MULTIPLAYER", LEVEL[first - 1400:first])
        draw_call = LEVEL.index("mp_lift_fx_draw()));")
        self.assertIn("#if DCE_MULTIPLAYER", LEVEL[draw_call - 200:draw_call])

    def test_draw_is_table_driven_and_budgeted(self):
        draw = body("static void mp_lift_fx_draw(void) {")
        self.assertIn("mp_lift_rows[i]", draw)
        self.assertIn("MP_LIFT_FILL_SCREENS * 640.0f * rscale * 480.0f * rscale", draw)   # the frame's fill: 0.75 screen
        self.assertIn("MP_LIFT_REACH * MP_LIFT_REACH", draw)
        self.assertIn("verts_left <= 24 + 54 * 8", draw)
        disc = body("static void mp_lift_disc(")
        self.assertIn("if (area > *fill_left) return;", disc)
        self.assertIn("vlight_halo(c, radius, rgb, level);", disc)   # no new texture, no new pass
        self.assertIn("mp_lift_fx_draw()));   /* #499", LEVEL)

    def test_hum_is_the_resident_charge_loop(self):
        hum = body("static void mp_lift_hum_tick(mp_run_t *r) {")
        self.assertIn('sfx_block_find("wpncharge", &b)', hum)   # 13,768 B, already resident (weapon_audio_load runs in a match)
        self.assertIn("sfx_loop_set_pitch(mp_lift_chan, MP_LIFT_PITCH)", hum)
        self.assertIn("sfx_loop_start(mp_lift_entry, vol, pan)", hum)
        self.assertIn("sfx_loop_stop(mp_lift_chan)", hum)   # out of earshot
        self.assertIn('printf("MP lifts: %u pads, hum %s\\n"', hum)   # the match's one row, the QUIET tier's one-line summary
        self.assertIn("the hum did not start", hum)   # honest status when it is not resident
        self.assertIn("mp_level_sound(r, MP_SOUND_TELEPORTER_ACTIVATE);", hum)   # the entry cue
        self.assertIn("mp_lift_hum_tick(r);", LEVEL)

    def test_cue_loaded_on_lift_maps(self):   # +7,536 B AICA on Midship / Lockout / Cyclotron (Lead 2026-12-03, option A)
        self.assertIn("for (unsigned k = 0; k < (r->tele_n || mp_lift_n ? 3u : 2u); k++) {", LEVEL)
        self.assertIn("lift_in && !mp_lift_in) mp_lift_cue = 1;", LEVEL)

    def test_teleporter_cue_for_everyone(self):
        tele = body("static void mp_level_teleport(mp_run_t *r) {")
        self.assertIn("mp_tele_cue(r, p, src->pos, dst->pos);", tele)
        self.assertLess(tele.index("mp_tele_cue(r, p, src->pos, dst->pos);"), tele.index("if (p == 0) {"))
        cue = body("static void mp_tele_cue(")
        self.assertIn("if (p != 0) { mp_pos_cue(r, from); mp_pos_cue(r, to); }", cue)   # the human's own cue is the 2D one
        self.assertIn("MP_TELE_FX", cue)

    def test_state_reset_each_match(self):
        self.assertIn("mp_tele_fx_n = 0; mp_lift_chan = -1; mp_lift_entry = UINT32_MAX; mp_lift_said = 0; mp_lift_in = mp_lift_cue = 0;", LEVEL)

    def test_lift_table_unchanged(self):   # table driven: the rows are the existing 13 (Midship 0-4, Lockout 5-6, Cyclotron 7-12)
        table = (ROOT / "src" / "mp_h2_lifts.h").read_text(encoding="utf-8")
        self.assertIn("#define MP_H2_LIFT_COUNT 13", table)
        self.assertIn("mp_h2_lift_first[4] = { 0, 5, 7, 13 }", table)


if __name__ == "__main__":
    unittest.main()
