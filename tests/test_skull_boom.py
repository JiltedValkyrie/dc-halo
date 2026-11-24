"""#473 F-SKULLBASHER P5: the boom-skull sound 0.2 s after a skull grenade's blast, and the VMU cell SK-n. The block is baked by tools/assets/weapon_audio.py (tests/test_weapon_audio_boom.py);
level.c is one unit no host test links, so the wiring is pinned as source; the VMU picture runs in tests/vmu_loadout_test.c (the FG cell becomes SK, nothing else moves)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("src/level.c")
VMU = read("src/vmu_loadout.h")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start) + 3]


class BoomSkull(unittest.TestCase):
    def test_the_tag_is_the_producers(self):
        wa = read("tools/assets/weapon_audio.py")
        self.assertIn("BOOM_TAG = 0xFFFF0473", wa)
        self.assertIn("#define BOOM_SKULL_TAG 0xFFFF0473u", LEVEL)
        self.assertIn('BOOM_BLOCK = "boomskull"', wa)
        self.assertIn('sfx_block_find("boomskull", &b)', LEVEL)

    def test_six_ticks_after_the_blast_with_the_frag_sound(self):
        self.assertIn("#define BOOM_SKULL_DELAY 6u", LEVEL)   # 0.2 s at the 30 Hz GP_STEP
        note = function(LEVEL, "static void boom_skull_note(const float pos[3]) {")
        self.assertIn("boom_skull[at].due = gameplay.tick + BOOM_SKULL_DELAY;", note)
        self.assertIn("if (!boom_skull_ready) return;", note)   # no block resident: the frag blast alone
        update = function(LEVEL, "static void boom_skull_update(void) {")
        self.assertIn("(int32_t)(gameplay.tick - boom_skull[i].due) < 0", update)   # wrap safe
        self.assertIn("world_sound(boom_skull[i].pos, BOOM_SKULL_TAG, 200);", update)
        event = LEVEL[LEVEL.index("blast_light_note(id & ~GP_EXPLOSION_SKULL,pos,"):]
        self.assertIn("if(id & GP_EXPLOSION_SKULL) boom_skull_note(pos);", event[:600])
        # the frag's own detonation sound is emitted by gameplay.c detonate and is not touched: the boom is added, never instead
        gp = read("src/gameplay.c")
        self.assertIn("uint32_t boom = super_done ? wpn_projectile_super_sound(d) : d->detonation_sound;", gp)
        self.assertEqual(1, LEVEL.count("boom_skull_update();"))

    def test_loaded_only_where_a_skull_can_be_held(self):
        load = function(LEVEL, "static void boom_skull_load(void) {")
        self.assertIn("if (!skull_art_wanted() || sfx_block_find(\"boomskull\", &b) < 0) return;", load)   # a place, HEAD START, a carried skull: the art's own test
        self.assertIn("boom_skull_ready = sfx_preload_block(b.first, b.count) > 0;", load)
        self.assertNotIn("\n", re.search(r'printf\("SKULL boom[^;]*;', load).group(0).replace("\\n", ""))   # one literal on one line
        self.assertIn("weapon_audio_load();   /* reserve the held gun loop before ambience */\n        boom_skull_load();", LEVEL)   # right after the gun loop, before the ambience takes the budget
        self.assertEqual(1, LEVEL.count("boom_skull_load();"))

    def test_memory(self):
        self.assertIn("static struct { uint32_t due; float pos[3]; uint8_t live; } boom_skull[2];", LEVEL)   # 2 x 20 B, no heap


class NoSwallowedCode(unittest.TestCase):
    def test_no_comment_opens_inside_a_comment(self):
        """P5 shipped `boom_skull_update();   /* #473: ...` with no closing mark: the comment ran on over the next line, so the boom call and sync_vehicle_placements() were both inside it
        (gcc -Wcomment: '/*' within comment). A source pin cannot see a call that is only text, so walk level.c as gcc does: a '/*' met while a comment is open is the bug."""
        for rel in ("src/level.c", "src/gameplay.c"):
            text = read(rel)
            i, n, line, in_comment, opened = 0, len(text), 1, False, 0
            while i < n:
                c = text[i]
                if c == "\n":
                    line += 1
                if in_comment:
                    if text.startswith("*/", i):
                        in_comment = False
                        i += 1
                    elif text.startswith("/*", i):
                        self.fail(f"{rel}:{line}: '/*' inside the comment opened at line {opened}: the code between is swallowed")
                elif text.startswith("/*", i):
                    in_comment, opened = True, line
                    i += 1
                elif text.startswith("//", i):
                    i = text.index("\n", i) - 1 if "\n" in text[i:] else n
                elif c == '"':
                    i += 1
                    while i < n and text[i] != '"':
                        i += 2 if text[i] == "\\" else 1
                elif c == "'":
                    i += 1
                    while i < n and text[i] != "'":
                        i += 2 if text[i] == "\\" else 1
                i += 1
            self.assertFalse(in_comment, f"{rel}: a comment opened at line {opened} is never closed")


class VmuCell(unittest.TestCase):
    def test_the_cell_reads_sk_in_skull_mode(self):
        self.assertIn('(l->grenade_type & 2u) ? "SK-%u" : "FG-%u"', VMU)
        self.assertIn("const int plasma_active = l->grenade_type & 1u, fg_on = !plasma_active && l->frag, pg_on = plasma_active && l->plasma;", VMU)
        self.assertIn("_Static_assert(sizeof(vmu_loadout_t) == 12", read("tests/vmu_loadout_test.c"))   # no new field: the same 12 B the LCD compares whole
        fill = function(LEVEL, "static void vmu_loadout_fill(vmu_loadout_t *l) {")
        self.assertIn("(gameplay.player.grenade_type == 0 && skull_grenade_mode() ? 2u : 0u)", fill)   # only while the frag is the one the button throws


if __name__ == "__main__":
    unittest.main()
