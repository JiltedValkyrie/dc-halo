"""OBJECT DETAIL keeps two values, LOW and DYNAMIC (her rule 2026-11-15, Lead GO; Gouache's notes): the menu, the presets, the saved-value retirement and the language rows.
The stored numbers did not move (LOW 1, DYNAMIC 5: no settings version step); DYNAMIC (STRONG) 0, MEDIUM 2, HIGH 3 and SUPER HIGH 4 stay as the engine's own tiers."""
import json
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class Source(unittest.TestCase):
    def setUp(self):
        self.menu_h = read("src/menu.h")
        self.menu_c = read("src/menu.c")
        self.draw = read("src/menu_draw.c")
        self.settings = read("src/settings.c")

    def test_two_menu_values_stored_numbers_unchanged(self):
        self.assertIn("#define VIDEO_OBJECT_MENU 2", self.menu_h)
        self.assertIn("#define VIDEO_OBJECT_DETAIL_LEVELS 6", self.menu_h)
        self.assertIn("#define VIDEO_OBJECT_PERFORMANCE 1", self.menu_h)
        self.assertIn("#define VIDEO_OBJECT_DYNAMIC 5", self.menu_h)
        self.assertIn("const int video_object_order[VIDEO_OBJECT_MENU] = { VIDEO_OBJECT_DYNAMIC, VIDEO_OBJECT_PERFORMANCE };", self.menu_c)

    def test_the_menu_steps_the_two(self):
        for piece in ("while (pos < VIDEO_OBJECT_MENU - 1 && video_object_order[pos] != v->object_detail) pos++;", "ends_at(video_object_pos(v), VIDEO_OBJECT_MENU)",
                      "if (!step_option(&pos, VIDEO_OBJECT_MENU, movement, accept)) return MENU_SILENT;"):
            self.assertIn(piece, self.menu_c)
        self.assertIn("for (int i = 0; i < VIDEO_OBJECT_MENU; i++) names[i] = object_levels[video_object_order[i]];", self.draw)

    def test_every_preset_is_dynamic(self):
        at = self.menu_c.index("const video_preset_t video_presets[VIDEO_PRESETS] = {")
        rows = self.menu_c[at:self.menu_c.index("};", at)]
        for name in ("VIDEO_OBJECT_DYNAMIC_STRONG", "VIDEO_OBJECT_BALANCED", "VIDEO_OBJECT_XTREME", "VIDEO_OBJECT_FIDELITY", "VIDEO_OBJECT_PERFORMANCE"):
            self.assertNotIn(name, rows)
        self.assertEqual(len(re.findall(r"VIDEO_OBJECT_DYNAMIC\b|VIDEO_OBJECT_DETAIL_DEFAULT", rows)), 4)   # four rows: Performance, Balanced (the default), Fidelity, Xtreme

    def test_the_old_rows_for_old_saves_are_untouched(self):
        at = self.menu_c.index("static const video_preset_t video_presets_v43[VIDEO_PRESETS] = {")
        rows = self.menu_c[at:self.menu_c.index("};", at)]
        for name in ("VIDEO_OBJECT_PERFORMANCE", "VIDEO_OBJECT_BALANCED", "VIDEO_OBJECT_XTREME"):
            self.assertIn(name, rows)

    def test_notes_are_gouaches(self):
        at = self.draw.index("static const char *const level_notes[VIDEO_OBJECT_DETAIL_LEVELS] = {")
        notes = re.findall(r'"([^"]*)"', self.draw[at:self.draw.index("};", at)])
        self.assertEqual(notes, ["", "Models use their lightest version.", "", "", "", "The enemy you aim at is shown in full detail."])
        self.assertTrue(all(len(n) <= 60 for n in notes))
        labels = re.findall(r'"([^"]*)"', self.draw[self.draw.index("static const char *const object_levels[VIDEO_OBJECT_DETAIL_LEVELS] = {"):self.draw.index("static const char *const level_notes")])
        self.assertEqual([x for x in labels if x], ["< LOW >", "< DYNAMIC >"])

    def test_a_retired_value_is_read_as_dynamic_when_a_save_is_applied(self):
        self.assertIn("static inline int video_object_sanitize(int object_detail) { return object_detail == VIDEO_OBJECT_PERFORMANCE ? VIDEO_OBJECT_PERFORMANCE : VIDEO_OBJECT_DYNAMIC; }", self.menu_h)
        self.assertIn("static void settings_retire_values(menu_t *m) { m->video.object_detail = video_object_sanitize(m->video.object_detail); }", self.settings)
        self.assertIn("if (r == 0) settings_retire_values(m);", self.settings)
        fn = self.settings[self.settings.index("int settings_apply_saved("):]
        self.assertLess(fn.index("settings_retire_values(m)"), fn.index("menu_t *old = malloc"))   # the current generation only: an older save is reset to the defaults anyway
        unpack = self.settings[self.settings.index("int settings_unpack("):self.settings.index("static void settings_retire_values(")]
        self.assertNotIn("video_object_sanitize", unpack)   # the migrations in settings_unpack still read the stored value

    def test_the_engine_tiers_stay(self):
        for name in ("VIDEO_OBJECT_DYNAMIC_STRONG 0", "VIDEO_OBJECT_BALANCED 2", "VIDEO_OBJECT_FIDELITY 3", "VIDEO_OBJECT_XTREME 4"):
            self.assertIn("#define " + name, self.menu_h)
        self.assertIn("static inline int video_object_tier(int object_detail) {", self.menu_h)


class Language(unittest.TestCase):
    REMOVED = ("Full-detail models up close. Next load.", "Medium models. Far characters simplify if frames drop.", "Medium models. Far ones simplify if frames drop; the aimed one stays sharp.",
               "Rounder models up close. Cortana glows. Next load.", "Simpler characters. Two sharp at a time: aimed, then nearest.", "Simplest models. Flat past 37 m. Next load.", "Every model uses its lightest version.")   # #404: Cortana keeps her DYNAMIC look on LOW, so not every model
    ADDED = ("Models use their lightest version.", "The enemy you aim at is shown in full detail.")

    def texts(self, rel):
        return {r["text"] for r in json.loads((ROOT / rel).read_text(encoding="utf-8"))["strings"]}

    def test_english_list_has_the_new_notes_and_not_the_old(self):
        en = self.texts("src/lang_en.json")
        for t in self.ADDED:
            self.assertIn(t, en)
        for t in self.REMOVED:
            self.assertNotIn(t, en)

    def test_the_translator_rows_are_in(self):
        for rel in ("src/lang_pt.json", "src/lang_ru.json"):
            have = self.texts(rel)
            for t in self.ADDED:
                self.assertIn(t, have, rel)

    def test_no_translation_row_keeps_a_removed_english_text(self):
        for rel in ("src/lang_pt.json", "src/lang_ru.json"):
            have = self.texts(rel)
            for t in self.REMOVED:
                self.assertNotIn(t, have, rel)


class HostHarness(unittest.TestCase):
    def test_sanitize_and_tier(self):
        gcc = shutil.which("gcc")
        if not gcc:
            self.skipTest("no host gcc")
        c = r'''
#include <stdio.h>
#include "menu.h"
int main(void) {
    for (int od = -3; od < 9; od++) {
        const int want = od == VIDEO_OBJECT_PERFORMANCE ? VIDEO_OBJECT_PERFORMANCE : VIDEO_OBJECT_DYNAMIC;
        if (video_object_sanitize(od) != want) { printf("sanitize %d\n", od); return 1; }
    }
    if (video_object_tier(VIDEO_OBJECT_PERFORMANCE) != 0 || video_object_tier(VIDEO_OBJECT_DYNAMIC) != 1) { puts("tier"); return 2; }
    puts("ok");
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "t.c"
            exe = Path(d) / "t.exe"
            src.write_text(c, encoding="utf-8")
            r = subprocess.run([gcc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src), "-o", str(exe)], capture_output=True, text=True)
            if r.returncode != 0 and "No such file" in (r.stderr + r.stdout):
                self.skipTest("menu.h needs headers this tree lacks")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("ok", r.stdout)


if __name__ == "__main__":
    unittest.main()
