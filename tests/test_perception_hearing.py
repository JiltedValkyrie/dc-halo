"""F21-S3 hearing and the PERCEPTION_ON switch (2026-11-05): the shots that reach gameplay_note_shot, and the Makefile / mk/mp.mk var that turns the F21 flag on:
1 in the campaign image (her order 2026-11-05, hearing ships ON), always 0 in the MP ELF. The rules themselves are host tests (tests/perception_test.c, tests/perception_sense_test.c)."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class HearingSources(unittest.TestCase):
    def test_an_actor_shot_notes_its_trigger_noise(self):
        body = function(read("src/gameplay.c"), "static void actor_shoot(")
        self.assertIn("gameplay_note_shot(g, slot, t ? t->firing_noise : PERCEPTION_NOISE_LOUD);", body)
        self.assertLess(body.index("GP_EVENT_ACTOR_SHOT"), body.index("gameplay_note_shot("))

    def test_the_player_shot_notes_its_trigger_noise_once_a_pull(self):
        level = read("src/level.c")
        body = function(level, "static void fire_player_shot(")
        self.assertEqual(1, body.count("gameplay_note_shot("))
        self.assertIn("gameplay_note_shot(&gameplay,-1,t->firing_noise);", body)
        self.assertLess(body.index("if(!t) return;"), body.index("gameplay_note_shot("))
        self.assertLess(body.index("gameplay_note_shot("), body.index("for(int i=0;i<n;i++)"))   # before the pellets: one note a trigger pull

    def test_a_slot_that_changes_owner_forgets_its_shot(self):
        gameplay = read("src/gameplay.c")
        self.assertIn("shot_noise_forget(slot);", function(gameplay, "static void perception_forget("))
        self.assertIn("shot_noise_reset();", function(gameplay, "static void perception_reset("))
        self.assertIn("memset(shot_noise, 0, sizeof(shot_noise)); shot_noise_last = 0;", function(gameplay, "static void shot_noise_reset("))

    def test_hearing_runs_only_behind_the_flag(self):
        gameplay = read("src/gameplay.c")
        accepts = function(gameplay, "static int perception_accepts(")
        self.assertIn("perception_heard(s, a, id, at)", accepts)
        sense = function(gameplay, "static void sense(")
        self.assertIn("if (pp && shot_noise_last", sense)   # no row (flag off) keeps the flat 18 wu: no widening
        self.assertIn("if (!pp || perception_accepts(&scan, a, -1, seen_at, d2))", sense)


class ReleaseCarriesNoHearing(unittest.TestCase):
    """Lead's review 2026-11-05 (D3): the flag OFF release pays no BSS, no text, no call for stage 3."""
    def test_every_stage_3_piece_is_behind_perception_on(self):
        gameplay = read("src/gameplay.c")
        for signature in ("static uint32_t shot_noise[", "void gameplay_note_shot(", "static int perception_heard(", "static void shot_noise_reset("):
            at = gameplay.index(signature)
            self.assertIn("#if PERCEPTION_ON", gameplay[max(0, at - 1200):at], signature)
        self.assertIn("#else\n#define shot_noise_reset() ((void)0)\n#define shot_noise_forget(slot) ((void)0)\n#endif", gameplay)
        self.assertEqual(7, gameplay.count("#if PERCEPTION_ON"))   # the state block, the scan fields, chest + perception_heard, accepts (hearing, sight ray), the scan init, the sense() widening

    def test_the_call_sites_are_a_macro_that_does_nothing_without_the_flag(self):
        header = read("src/gameplay.h")
        self.assertIn("#if PERCEPTION_ON\nvoid gameplay_note_shot(", header)
        self.assertIn("#else\n#define gameplay_note_shot(g, owner, volume) ((void)0)\n#endif", header)

    def test_gameplay_o_gets_the_same_flag_as_level_o(self):
        make, mp = read("Makefile"), read("mk/mp.mk")
        self.assertIn("build/level.o build/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(PERCEPTION_ON_NOW)", make)
        self.assertIn("build/level.o build/gameplay.o: $(PERCEPTION_STAMP)", make)
        self.assertIn("build/mp/level.o build/mp/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(MP_PERCEPTION_ON_NOW)", mp)
        self.assertIn("build/mp/level.o build/mp/gameplay.o: $(MP_PERCEPTION_STAMP)", mp)


class ScanRules(unittest.TestCase):
    def test_a_deaf_actor_hears_nothing(self):
        body = function(read("src/gameplay.c"), "static int perception_heard(")
        self.assertLess(body.index("GP_AI_DEAF"), body.index("shot_noise[id + 1]"))
        self.assertIn("return PERCEPTION_NONE", body[body.index("GP_AI_DEAF"):body.index("GP_AI_DEAF") + 90])

    def test_the_chest_point_is_the_one_target_position_aims_at(self):
        gameplay = read("src/gameplay.c")
        chest = function(gameplay, "static void candidate_chest(")
        target = function(gameplay, "static int target_position(")
        self.assertIn("player_eye_height(g) * 0.8f", chest)
        self.assertIn("player_eye_height(g) * 0.8f", target)
        self.assertIn("g->actors[id].height * 0.6f", chest)
        self.assertIn("target->height * 0.6f", target)

    def test_the_sight_ray_order_fix_is_compiled_out_of_a_release_image(self):
        gameplay = read("src/gameplay.c")
        body = function(gameplay, "static int perception_accepts(")
        at = body.index("sight_clear(")
        self.assertIn("#if PERCEPTION_ON", body[:at])
        self.assertLess(body.rindex("#if PERCEPTION_ON", 0, at), body.rindex("candidate_chest(", 0, at))
        self.assertLess(at, body.index("#endif", at))
        self.assertIn("#if PERCEPTION_ON\n    const gameplay_t *g; const gameplay_world_t *world;\n#endif\n} perception_scan_t;", gameplay)

    def test_the_sight_ray_runs_before_a_candidate_is_accepted(self):
        body = function(read("src/gameplay.c"), "static int perception_accepts(")
        self.assertIn("if (!sight_clear(s->world, s->slot, id, s->eye, chest)) return 0;", body)
        self.assertLess(body.index("sight_clear("), body.index("percep_aware[s->slot] >= 1.0f"))   # before the accepted / partial bookkeeping
        self.assertLess(body.index("sight_clear("), body.index("s->partial_id = (int16_t)id"))


class PerceptionOnImage(unittest.TestCase):
    def test_level_flag_follows_perception_on_and_never_a_match(self):
        level = read("src/level.c")
        self.assertNotIn("#define PERCEPTION_ON 0", level)   # the default lives in gameplay.h, one source for gameplay.c and level.c
        self.assertIn("#ifndef PERCEPTION_ON\n#define PERCEPTION_ON 0", read("src/gameplay.h"))
        self.assertIn("#define PERCEPTION_NOW() perception_starts_on((dbg_bits & MENU_DBG_PERCEPTION) != 0, PERCEPTION_ON, mp_mode, gameplay.difficulty)", level)   # no SERIAL_VERBOSE in it: the campaign release image carries it
        self.assertNotIn("SERIAL_VERBOSE && PERCEPTION_ON", level)
        self.assertIn("return debug_row || (image_on && !match && difficulty == 0u);", read("src/perception.h"))   # F21-DIFF: EASY only (her word 2026-11-06)
        self.assertEqual(1, level.count("gameplay_set_perception("))
        self.assertEqual(2, level.count('PERCEPTION_NOW() ? "on" : "off"'))   # the serial row tells what the flag really is

    def test_makefile_var_defaults_on_for_the_campaign_in_every_image(self):
        make = read("Makefile")
        self.assertIn("PERCEPTION_ON ?= 1", make)
        self.assertIn("PERCEPTION_ON_NOW = $(if $(filter 1,$(PERCEPTION_ON)),1,0)", make)   # a release image (SERIAL_VERBOSE 0) has it too; PERCEPTION_ON=0 is the old bytes
        self.assertNotIn("filter 1,$(SERIAL_VERBOSE)),$(if $(filter 1,$(PERCEPTION_ON))", make)
        self.assertIn("build/level.o build/gameplay.o: $(PERCEPTION_STAMP)", make)
        self.assertIn("build/level.o build/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(PERCEPTION_ON_NOW)", make)
        self.assertEqual(1, make.count("-DPERCEPTION_ON="))

    def test_mp_makefile_var_is_always_zero_with_its_own_stamp(self):
        mp = read("mk/mp.mk")
        self.assertIn("MP_PERCEPTION_ON_NOW = 0\n", mp)   # enemy hearing is the campaign's: a match never has it, whatever PERCEPTION_ON is passed
        self.assertNotIn("PERCEPTION_ON ?=", mp)
        self.assertIn("build/mp/level.o build/mp/gameplay.o: $(MP_PERCEPTION_STAMP)", mp)
        self.assertIn("build/mp/level.o build/mp/gameplay.o: EXTRA_CFLAGS += -DPERCEPTION_ON=$(MP_PERCEPTION_ON_NOW)", mp)
        self.assertEqual(1, mp.count("-DPERCEPTION_ON="))
        clean = mp[mp.index("mp-clean:"):]
        self.assertIn("$(MP_PERCEPTION_STAMP)", clean[:clean.index("\n\n")])   # mp-clean removes the stamp like MP_SERIAL_STAMP


if __name__ == "__main__":
    unittest.main()
