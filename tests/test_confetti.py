"""GitHub #33 GRUNT BIRTHDAY PARTY: src/confetti.h (the pool and the motion of the Grunt headshot confetti fountain) on the host, and the pins on level.c / menu / settings
that keep the option, the hook, the cost and the campaign-only scope as Lead froze them (her ruling 2026-11-06).

tests/confetti_test.c runs the pure emitter: 32 B pieces, the pool of 64 never overrun, an even stream, 64 / (fountains + 1), the oldest recycled first, the closed form against a fine
integration, never below the floor, flat when landed, shrunk away at the end of the life."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("src/level.c")
MENU = read("src/menu.c")
MENU_H = read("src/menu.h")
DRAW = read("src/menu_draw.c")
SETTINGS = read("src/settings.c")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class ConfettiHost(unittest.TestCase):
    def run_c(self, flags):
        if not CC:
            self.skipTest("SKIPPED, NOT RUN: needs a host C compiler (gcc / CC) and there is none")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "confetti_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/confetti_test.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("confetti: 0 failures", run.stdout)

    def test_emitter(self):
        self.run_c([])

    def test_emitter_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


class ConfettiHook(unittest.TestCase):
    def test_hook_is_the_headshot_kill_by_the_player_in_campaign_gameplay(self):
        hook = re.search(r"if\(dead && skull_party_on\(\) && ([^\n]*)\) confetti_party\(dead\);", LEVEL)
        self.assertIsNotNone(hook)
        cond = hook.group(1)
        for part in ("dead->kind==GP_GRUNT", "(dead->death_flags&GP_HITF_KILLED_INSTANTLY)", "dead->death_source==-1", "!cinema_mode", "!cinematic_on"):
            self.assertIn(part, cond)
        self.assertEqual(1, LEVEL.count("confetti_party(dead)"))
        self.assertNotIn("firefight_mode", cond)   # the campaign-only rule lives in ONE gate (skull_party_on), not per skull
        self.assertNotIn("mp_mode", cond)
        self.assertNotIn("death_part==GP_PART_HEAD", cond)   # the headshot rule is OpenCE's killed-instantly bit (damage.c:1238-1268), not the part alone
        self.assertRegex(LEVEL, r"if\(dead\) actor_death_start\(dead_slot,dead,&drop_delay\);\n[^\n]*\n\s+if\(dead && skull_party")   # after the body is in the pool

    def test_party_plays_the_fanfare_and_never_counts(self):
        party = function(LEVEL, "static void confetti_party(")
        self.assertIn("sfx_play(pickup_snd[3], 255, 128)", party)
        self.assertNotIn("achievement", party.lower())
        self.assertIn("memalign(32, sizeof(*confetti_pool))", party)   # the pool is made by the first fountain
        self.assertIn("feet[2] + 0.44f", party)                        # the fallback head, until the draw pass hands over the marker
        self.assertRegex(LEVEL, r'"sound\\\\sfx\\\\ui\\\\grunt_birthday_party" \}')
        self.assertIn("static uint32_t pickup_snd[4]", LEVEL)
        find = function(LEVEL, "static void pickup_sounds_find(")
        self.assertIn("names[4]", find)
        self.assertEqual(2, find.count("k < 4; k++"))   # reset and match by name: all four entries
        self.assertIn("for (int k = 0; k < (fanfare_now ? 4 : 3); k++) if (pickup_snd[k] != WPN_NONE) preload_sound(pickup_snd[k]);", find)   # the preload: the fanfare for the campaign (1), not for a match (0; #450, e8ec35aa)

    def test_head_marker_and_tracking(self):
        track = function(LEVEL, "static void confetti_track_head(")
        self.assertIn('model_marker(m, "head", pl_variant_key(pl), &node, &marker)', track)
        self.assertIn("anim_mat_mul(&skin[h->node], &h->bm, &tmp);", track)
        self.assertRegex(LEVEL, r"if \(confetti_pool && posed && pl->corpse && !translucent\) confetti_track_head\(m, pl, skin\);")
        frame = function(LEVEL, "static void confetti_frame(")
        self.assertIn("confetti_step(&w->c, dt);", frame)
        self.assertIn("corpse_get(&corpse_pool, f->corpse)", frame)   # the root motion of an undrawn body
        self.assertEqual(1, LEVEL.count("confetti_frame(dt);"))

    def test_no_frozen_quads_in_a_scene(self):
        draw = function(LEVEL, "static void confetti_draw(")
        self.assertRegex(draw, r"if \(cinema_mode \|\| cinematic_on\) \{ confetti_free\(\); return; \}")   # confetti_frame does not run in a scene: the pool goes, nothing hangs
        self.assertLess(draw.index("cinema_mode || cinematic_on"), draw.index("confetti_active("))
        frame = function(LEVEL, "static void confetti_frame(")
        self.assertIn("cinema_mode || cinematic_on", frame)

    def test_a_reused_corpse_slot_is_not_followed(self):
        frame = function(LEVEL, "static void confetti_frame(")
        self.assertIn("b->actor_id != f->owner", frame)
        self.assertIn("if (f->corpse < 0) continue;", frame)   # no body made: the fountain stays at its first head, it is not ended
        track = function(LEVEL, "static void confetti_track_head(")
        self.assertIn("own->actor_id != f->owner", track)
        party = function(LEVEL, "static void confetti_party(")
        self.assertIn("confetti_start(&confetti_pool->c, a->id, cs,", party)   # the seed is the actor id: it becomes the owner
        self.assertIn("fo->owner = seed;", read("src/confetti.h"))

    def test_one_gate_single_player_campaign_only(self):
        gate = re.search(r"static inline int skull_party_on\(void\) \{ ([^\n]*) \}", LEVEL)
        self.assertIsNotNone(gate)
        self.assertEqual("return skull_on(SKULL_GRUNT) || (skull_option && menu_dev_image && skull_world_ok());", gate.group(1))   # the profile selection, or the DEBUG row on a dev image; skull_world_ok is the one campaign-only gate (OUTPOST runs in firefight_mode)
        self.assertIn("static inline int skull_world_ok(void) { return campaign_mode && !firefight_mode && !mp_mode && !cinema_mode; }", LEVEL)
        self.assertEqual(0, len(re.findall(r"\bskull_party\b", LEVEL.replace("video->skull_party", ""))))   # nobody reads a latched copy
        self.assertIn("skull_option = video && video->skull_party;", function(LEVEL, "static void video_apply_options("))
        frame = function(LEVEL, "static void confetti_frame(")
        self.assertIn("if (w && !skull_party_on()) confetti_free();", frame)   # a FIREFIGHT run that starts frees the pool
        draw = function(LEVEL, "static void confetti_draw(")
        self.assertIn("if (!skull_party_on()) { confetti_free(); return; }", draw)
        locked = MENU[MENU.index("menu_dbg_row_locked"):MENU.index("menu_dbg_row_locked") + 2500]
        self.assertIn("VROW_SKULL_GRUNT", locked)   # the match row stays greyed
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md", "docs/plans/FEATURE_GAPS.md"):
            self.assertIn("ingle-player campaign only; no effect in multiplayer, FIREFIGHT or OUTPOST", read(doc), doc)   # "Single-" in the guide, "single-" in the notes

    def test_cost_when_off_is_one_pointer(self):
        self.assertIn("static confetti_world_t *confetti_pool;", LEVEL)
        self.assertIn("skull_option = video && video->skull_party;", function(LEVEL, "static void video_apply_options("))
        frame = function(LEVEL, "static void confetti_frame(")
        self.assertIn("if (w && !skull_party_on()) confetti_free();", frame)
        self.assertIn("confetti_free();   /* GRUNT BIRTHDAY PARTY: the pool goes with the level", LEVEL)
        draw = function(LEVEL, "static void confetti_draw(")
        self.assertIn("if (!w) return;", draw)
        self.assertIn("if (!confetti_active(&w->c)) return;", draw)
        self.assertNotIn("printf", draw)
        self.assertNotIn("printf", function(LEVEL, "static void confetti_frame("))

    def test_draw_is_opaque_flat_and_bounded(self):
        draw = function(LEVEL, "static void confetti_draw(")
        self.assertIn("PVR_LIST_OP_POLY", draw)
        self.assertIn("PVR_CULLING_NONE", draw)
        self.assertIn("i < CONFETTI_POOL && verts_left > 8", draw)
        self.assertRegex(LEVEL, r"firefight_draw\(0\);[^\n]*\n\s+confetti_draw\(\);")   # after the sky, before the model lists
        h = read("src/confetti.h")
        self.assertIn("CONFETTI_POOL = 64", h)
        self.assertIn("CONFETTI_STREAM = 32", h)
        self.assertIn("_Static_assert(sizeof(confetti_piece_t) == 32", h)


class ConfettiOption(unittest.TestCase):
    def test_skulls_tab_and_row(self):
        self.assertRegex(MENU_H, r"VIDEO_TAB_CONTROLLERS,\s*(?:PVR_FX_TAB_ENUM\s*)?VIDEO_TAB_SKULLS")
        self.assertIn("VROW_SKULL_GRUNT", MENU_H)
        self.assertIn("int skull_party;", MENU_H)
        self.assertIn('"TOOLS", "AI", "CONTROLLERS", /* LANG DEV END */ PVR_FX_TAB_NAMES "SKULLS"', DRAW)
        self.assertIn('"GRUNT BIRTHDAY PARTY"', DRAW)
        self.assertIn("Grunt headshots burst into confetti and cheers.", DRAW)
        self.assertIn("case VROW_SKULL_GRUNT: m->video.skull_party ^= 1; break;", MENU)
        self.assertIn("m->video.skull_party = m->video.skull_party != 0;", MENU)
        self.assertEqual(2, len(re.findall(r"\{ VROW_SKULL_GRUNT, VROW_SKULL_ALL \}", MENU)))   # the campaign table and the match table

    def test_note_fits_the_menu_rule(self):
        note = "Grunt headshots burst into confetti and cheers."
        self.assertLessEqual(len(note), 100)   # one short sentence, ~60 chars (100 max)

    def test_byte_327_bit_7_is_retired(self):
        self.assertNotIn("skull_party ? 0x80", SETTINGS)   # byte 327 bit 7 is RETIRED: the writer writes 0 there
        self.assertIn("m->video.skull_party = 0;   /* GRUNT BIRTHDAY PARTY: byte 327 bit 7 is RETIRED", SETTINGS)   # ... and the reader ignores it


if __name__ == "__main__":
    unittest.main()
