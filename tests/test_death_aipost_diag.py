"""F138 + F-AI-EXIT-IDLE diag rows (2026-11-05): src/level.c prints the cause of an old-pose death and the AIPOST rows a cap would hide, in a PARITYTEST image only.
A release image (SERIAL_VERBOSE 0) compiles to the same code as before (kos-cc: level.o text and BSS equal to HEAD); these tests keep every new byte behind the switch.
NO C RUNS HERE: level.c does not build on the host, so these are source tests (the text of each #if SERIAL_VERBOSE block is parsed); only the kos-cc compile and a PARITYTEST boot show the rows.
Run: python -m unittest tests.test_death_aipost_diag"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


def conditional_spans(src):
    """-> [(branch, text)]: the text of every '#if SERIAL_VERBOSE' branch ('on', up to its #else / #endif) and of every '#else' branch ('off', up to the #endif).
    The blocks of level.c do not nest another #if inside, which the first test pins."""
    spans = []
    directive = re.compile(r"^#\s*(if|ifdef|ifndef|else|elif|endif)\b.*$", re.M)
    for m in re.finditer(r"^#if SERIAL_VERBOSE\n", src, re.M):
        depth, branch, start = 1, "on", m.end()
        for d in directive.finditer(src, m.end()):
            word = d.group(1)
            if word in ("if", "ifdef", "ifndef"):
                depth += 1
            elif word == "endif":
                depth -= 1
                if depth == 0:
                    spans.append((branch, src[start:d.start()]))
                    break
            elif word in ("else", "elif") and depth == 1:
                spans.append((branch, src[start:d.start()]))
                branch, start = "off", d.end() + 1
    return spans


class DeathDiag(unittest.TestCase):
    level = read("src/level.c")
    spans = conditional_spans(level)
    on = "\n".join(t for b, t in spans if b == "on")
    off = "\n".join(t for b, t in spans if b == "off")

    def test_the_blocks_do_not_nest(self):
        for branch, text in self.spans:
            self.assertNotRegex(text, r"^#\s*if", branch)

    def test_the_helpers_compile_only_with_the_switch(self):
        for needle in ("static void death_old_row(", "static void death_note(int how) {", "static void death_summary(void) {", "static int body_dbg_head, body_dbg_landing",
                       "static int unload_watch_row_ok(void) {", "static uint8_t unload_watch_capped;", "#define DEATH_NOTE(how) death_note(how)", "static uint8_t death_logged;",
                       "static uint32_t death_count[3];"):
            self.assertIn(needle, self.on, needle)
            self.assertEqual(self.level.count(needle), 1, needle)   # and nowhere else
        self.assertIn("#define DEATH_NOTE(how) ((void)0)", self.off)   # a release image: nothing

    def test_every_new_call_and_assignment_is_inside_the_switch(self):
        for needle in ("body_dbg_head = from_table ? head : -1;", "body_dbg_clip = clip; body_dbg_frames = frames;", "death_old_row(a, m, !m ? \"no animated model\" : \"no death table\");",
                       "death_old_row(a, m, body_fail ? body_fail : \"?\");", "if(unload_watch_row_ok()) printf(\"AIPOST: id %u slot %d not watched",
                       "if(unload_watch_row_ok()) printf(\"AIPOST: id %u slot %d +%ld gone", "if(!unload_watch_row_ok()) { w->shown=2; continue; }"):
            self.assertIn(needle, self.on, needle)
            self.assertEqual(self.level.count(needle), 1, needle)
        # the one use outside a switch is the macro, which is empty in a release image
        self.assertEqual(self.level.count("DEATH_NOTE(from_table ? 0 : 1);"), 1)
        self.assertNotIn("death_note(", self.off)
        self.assertNotIn("death_old_row(", self.off)
        self.assertNotIn("unload_watch_row_ok(", self.off)

    def test_the_release_rows_are_the_old_ones(self):
        old = 'printf("DEATH actor %lu kind %u: old pose (%s) [%lu KB RAM free]\\n"'
        self.assertEqual(self.level.count(old), 2)
        self.assertEqual(self.off.count(old), 2)   # both are the #else branch of the switch
        self.assertEqual(self.on.count(old), 0)
        self.assertIn("if(unload_watch_rows>=UNLOAD_WATCH_ROWS || !a->occupied || a->id!=w->id || w->id>=ai_state.rows) { w->shown=2; continue; }\n        unload_watch_rows++;", self.off)

    def test_the_death_row_is_one_per_death_and_capped(self):
        self.assertIn("#define DEATH_LOG 40", self.on)
        self.assertIn("if (death_logged >= DEATH_LOG) {", self.on)
        self.assertIn("if (death_logged == DEATH_LOG) { death_logged++;", self.on)   # the cap row is said once
        self.assertIn("if (all % 10u == 0) death_summary();", self.on)               # a summary every tenth death: bounded by the deaths
        self.assertEqual(len(re.findall(r"\bdeath_old_row\(", self.level)), 3)       # the definition and the two failures of actor_death_start: nothing calls it per frame
        self.assertIn("table head %d landing %d clip %d frames %d", self.on)
        self.assertIn("models %u first graph %u rig %u", self.on)

    def test_the_row_names_the_model_animated_model_reads(self):
        # animated_model: the Chief's tag names two models and the body is player_body; every other tag is the first model with it
        self.assertIn("models[player_body].tag == a->model_tag) used = &models[player_body];", self.on)
        self.assertIn("if (!used) used = &models[j];", self.on)
        self.assertIn("graph = used->graph != NULL; rig = used->rig != NULL;", self.on)
        animated = self.level[self.level.index("static const model_t *animated_model(uint32_t tag) {"):]
        self.assertIn("models[player_body].tag == tag", animated[:600])

    def test_the_counts_do_not_wrap(self):
        self.assertIn("static uint32_t death_count[3];", self.on)
        self.assertNotIn("uint16_t death_count", self.level)

    def test_the_caps_restart_with_the_map(self):
        # campaign_begin_state, which level_campaign reaches at every begin_map
        reset = "unload_watch_capped=0;\n    death_summary();memset(death_count,0,sizeof(death_count));death_logged=0;"
        self.assertIn(reset, self.on)
        self.assertIn("memset(unload_watch,0,sizeof(unload_watch));unload_watch_rows=0;   /* AIPOST */", self.level)
        i = self.level.index(reset)
        begin = self.level.rindex("static int campaign_begin_state(unsigned difficulty) {", 0, i)
        self.assertLess(i - begin, 20000)
        self.assertEqual(self.level.count("campaign_begin_state(difficulty)"), 2)   # begin_map and the F61 retry
        self.assertIn("begin_map:", self.level)

    def test_aipost_says_what_it_could_not_show(self):
        for needle in ('printf("AIPOST: id %u slot %d not watched (all %u watches busy)\\n"', 'printf("AIPOST: id %u slot %d +%ld gone (%s)\\n"',
                       'printf("AIPOST: %u rows printed, later units are not shown\\n"'):
            self.assertIn(needle, self.on, needle)
        self.assertEqual(len(re.findall(r"\bunload_watch_row_ok\(\)", self.level)), 3)   # three users, all in the switch (above): every AIPOST row counts against UNLOAD_WATCH_ROWS
        self.assertIn("#define UNLOAD_WATCH_ROWS 40", self.level)


if __name__ == "__main__":
    unittest.main()
