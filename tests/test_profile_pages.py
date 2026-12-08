"""GitHub #23 / #33 on the real menu and draw code (tests/profile_pages_test.c) plus the source pins that keep the wiring: the pages in EXTRAS, the shipped set, the earn gate, the cheat locks, the one-frame write
(profile_frame after the present), the boot load, and the words (Gouache's copy: 29 rows, every note one short sentence)."""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")


SKULL_SHIPPED = 0x7F
SHOWN_MASK = 0xFFFE0 | 0 | (SKULL_SHIPPED << 20) | (1 << 27) | (1 << 28) | (1 << 29) | (1 << 30)   # profile.h: PRF_EGG_SHIPPED 0, PRF_SKULL_SHIPPED 0x7F (Spoils shipped 2026-11-24)


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def unc(literals):
    """C string literals side by side -> the text (a hex escape is one character)"""
    out = ""
    for part in re.findall(r'"((?:[^"\\]|\\.)*)"', literals):
        out += re.sub(r"\\x([0-9a-fA-F]{2})", lambda m: chr(int(m.group(1), 16)), part)
    return out


def host_cc():
    import shutil
    return str(MSYS_GCC) if MSYS_GCC.exists() else shutil.which("gcc")


class WiringTests(unittest.TestCase):
    def test_words_are_gouaches_and_short(self):
        draw = read("src/menu_draw.c")
        body = draw[draw.index("prf_text[PRF_ACH_COUNT]"):draw.index("/* #51 the OUTPOST and MULTIPLAYER rows")]
        lit = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
        rows = [(unc(a), unc(b), p) for a, b, p in re.findall(r"\{ " + lit + ", " + lit + r", (\d+) \}", body)]
        self.assertEqual(len(rows), 31)
        self.assertEqual(sum(int(p) for _, _, p in rows), 530)   # 5 eggs + 10 missions + 7 skulls at 10, 20 + 10/20/40/60, 30, Time Paradox 20, 100, Two Heads 10 (#473)
        shown = [i for i in range(31) if (SHOWN_MASK >> i) & 1]
        self.assertEqual(len(shown), 26)   # 10 missions + Finish + 4 difficulties + 7 skulls (Spoils joined 2026-11-24) + Headhunter + Time Paradox + It's Thinking (Gouache 2026-11-06) + Two Heads are Better than One (#473)
        self.assertEqual(sum(int(rows[i][2]) for i in shown), 480)
        self.assertEqual(rows[30][0], "Two Heads are Better than One")   # the name is Gouache's
        for name, note, _ in rows:
            self.assertLessEqual(len(note), 60, note)   # menu note rule: one short sentence
            self.assertTrue(note.endswith("."), note)
        self.assertIn('"Set foot on the ring."', draw)   # row 7 after Parity's fact check

    def test_outpost_and_mp_rows(self):
        """#51: Gouache's final OUTPOST (11 rows, 370 points) and MULTIPLAYER (11 rows, 190 points) copy; one more 'OF 11' block each; Killtacular four, Running Riot ten (the engine's own messages)."""
        draw = read("src/menu_draw.c")
        body = draw[draw.index("prf_text2[PRF_ACH2_COUNT]"):draw.index("const char *profile_ach2_name")]
        lit = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
        rows = [(unc(a), unc(b), int(p)) for a, b, p in re.findall(r"\{ " + lit + ", " + lit + r", (\d+) \}", body)]
        self.assertEqual(len(rows), 22)
        self.assertEqual(sum(p for _, _, p in rows[:11]), 370)
        self.assertEqual(sum(p for _, _, p in rows[11:]), 190)
        for name, note, _ in rows:
            self.assertLessEqual(len(note), 60, note)
            self.assertTrue(note.endswith("."), note)
        self.assertEqual(rows[17][1], "Kill four enemies in quick succession.")
        self.assertEqual(rows[18][1], "Kill ten enemies without dying.")
        self.assertEqual(rows[21][0], "How Did We Get Here?")
        self.assertIn("Unlock every other campaign achievement.", draw)
        level = read("src/level.c")
        self.assertIn("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_KILLTACULAR)", level)   # the engine's multiple_kills >= 4 message
        self.assertIn("kills_in_a_row >= 10u", level)
        self.assertIn("prf_mp_win(&profile, profile_may_earn(), m->game.v.mode, mp_ach_map)", level)
        self.assertIn("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_H2)", level)
        self.assertIn("mmp && strcmp(mmp->folder, mmp->info.id)", level)   # a Halo 2 map = its folder is not its id (the map table's origin)
        count = int(re.search(r"#define MAP_MP_COUNT (\d+)", read("src/map_mp.h")).group(1))
        self.assertLessEqual(count, 32)   # F-MP-MAPS-U32: the mask is u32 at body 22..25 (PRF_BODY_BYTES 26), room for 32 match maps
        save = read("src/profile_save.h")
        self.assertIn("#define PRF_BODY_BYTES 26", save)
        self.assertIn("uint32_t ach2; uint8_t mp_modes; uint32_t mp_maps; } prf_t;", save)
        self.assertIn("prf_put32(b + 22, p->mp_maps);", save)
        self.assertIn("if (used >= 26) q.mp_maps |=", save)   # a used 24 file (b3) keeps its 16 bits
        self.assertIn("#define PRF_MP_MAPS_ALL 0xFFFFFFFFu", save)
        self.assertIn("#define PRF_MP_MAPS_ALL (MAP_MP_COUNT >= 32 ? 0xFFFFFFFFu : (1u << MAP_MP_COUNT) - 1u)", read("src/profile.h"))   # the MP build derives it from the table

    def test_wiring(self):
        level, main, menu, header = read("src/level.c"), read("src/main.c"), read("src/menu.c"), read("src/profile.h")
        self.assertIn("#define PRF_SKULL_SHIPPED 0x7Fu", header)   # Bandanna 0, Grunt Birthday Party 1, Spoils 2, Mythic 3, Boom 4, Famine 5, Pinata 6: nothing unfinished is in the list (Spoils joined 2026-11-24, her ruling: Headhunter needs it too)
        self.assertIn("profile_boot();", main)
        self.assertIn("if (!prf_leave_ok(&profile)) input = 0;", main)   # no button reaches a menu while a write is armed
        self.assertIn("profile_frame();", main)
        self.assertIn("    PROFILE_JOB(FP_PRESENT, pvr_scene_finish());\n    profile_frame();", level)   # the write is the frame after its SAVING corner was submitted
        self.assertIn("profile_overlay_draw();", level)
        body = level[level.index("static void profile_overlay_draw(void) {"):]
        body = body[:body.index("\n}\n")]
        pop = body[body.index("    {   /* #134"):]
        self.assertNotIn("cinema_mode", pop)   # #134: the toast and its fanfare show over a cutscene too (her call, b8); only #261's level-end hold looks at the scene
        self.assertNotIn("cinematic_on", pop)
        self.assertIn("else gallery_hud_draw(label, back, map, timer_ms_gettime64());\n    profile_overlay_draw();", level.replace("\r\n", "\n"))   # #49: the ONI DATABASE draws the toast of its own unlock (Time Paradox)
        self.assertIn("if (gallery_entry_is_egg(list[row])) { prf_unlock(&profile, profile_may_earn(), PRF_A_PARADOX); profile_flush(); }", level)
        gal = (ROOT / "src" / "gallery.h").read_text(encoding="utf-8")
        self.assertIn('#define GALLERY_EGG_TAG "characters' + chr(92)*2 + 'masterchief_h2' + chr(92)*2 + 'masterchief_h2"', gal)   # the egg is only the Halo 2 Chief
        self.assertIn("!strcmp(gallery_catalog[index].tag, GALLERY_EGG_TAG)", gal)
        self.assertIn("if(status==4 && campaign_mode) profile_map_won(map_current(),campaign.state.difficulty);", level)
        self.assertIn("const int allowed = profile_may_earn();", level)   # a skull in hand does not stop the earn (her word 2026-11-06); only a skull ON does
        self.assertIn("static inline int profile_may_earn(void) { return (profile.p.skulls_selected & ~(uint32_t)PRF_SKULL_COSMETIC) == 0u; }", header)
        self.assertEqual(level.count("prf_cheat(&profile)"), 5)   # video_apply_options (MENU_DBG_CHEAT), TELEPORT to a vehicle, TELEPORT / NEXT cluster, TELEPORT to a control, GIVE
        tele = level[level.index("static void debug_teleport_frame(void) {"):level.index("int level_view(const char *name")]
        self.assertEqual(tele.count("prf_cheat(&profile)"), 3)   # every teleport branch locks the profile
        self.assertEqual(tele.count("menu_debug_teleport = -1;"), 3)   # the three branches that move the player (vehicle, cluster, control): each is followed by prf_cheat
        vehicle_branch = tele[tele.index("if (v >= 0 && vp && menu_dev_image"):tele.index("const float side")]
        self.assertIn("prf_cheat(&profile);", vehicle_branch)
        self.assertIn("if (dbg_bits & MENU_DBG_LOCKS) { SKULL_CHEAT_SRC(1); prf_cheat(&profile); }", level)   # the skull diagnostic marks its source (93917055); #331: gameplay bits only
        menu_h = read("src/menu.h")
        self.assertIn("#define MENU_DBG_LOOK (MENU_DBG_QUADS_OFF | MENU_DBG_ROCKS_OFF | MENU_DBG_BALANCED_OFF | MENU_DBG_SPHERE_OFF | MENU_DBG_VIS_OFF)", menu_h)   # draw only: no lock
        self.assertIn("#define MENU_DBG_LOCKS (MENU_DBG_CHEAT & ~MENU_DBG_LOOK)", menu_h)   # HIDE (the AI awake range) still locks
        self.assertIn("prf_cheat(&profile);   /* #23: the title code", main)
        self.assertIn("EXTRAS_ACHIEVE, EXTRAS_SKULLS, EXTRAS_ROWS", read("src/menu.h"))
        self.assertIn("prf_select(&profile, 1, profile.p.skulls_selected ^ (1u << skull));", menu)

    def test_eggs_are_listed_only_with_their_hook(self):
        header, level, main = read("src/profile.h"), read("src/level.c"), read("src/main.c")
        mask = int(re.search(r"#define PRF_EGG_SHIPPED (\d+)u", header).group(1))
        self.assertEqual(SHOWN_MASK & 0x1F, mask)
        for egg in range(5):
            hooked = ("PRF_A_EGG0 + %d" % egg) in level + main or (egg == 0 and "PRF_A_EGG0)" in level + main)
            self.assertEqual(bool(mask >> egg & 1), bool(hooked), "egg %d: shown only with its prf_unlock hook" % egg)

    def test_the_card_files_are_two_and_apart(self):
        vmu = read("src/profile_vmu.c")
        self.assertIn("PRF_FILE_A", vmu)
        self.assertIn("VMUFS_OVERWRITE", vmu)
        self.assertEqual(vmu.count("vmufs_write("), 1)   # the one write
        self.assertNotIn('"HALOCFG"', vmu)   # never touches the settings file


@unittest.skipUnless(host_cc() and PACK.exists(), "needs compiler and fonts.pak")
class HostTests(unittest.TestCase):
    def test_pages(self):
        cc = host_cc()
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "profile_pages_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/profile_pages_test.c"), *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe), "-lm"], check=True, env=env)
            run = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("profile_pages: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
