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
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")


SKULL_SHIPPED = 0x7B
SHOWN_MASK = 0xFFFE0 | 0 | (SKULL_SHIPPED << 20) | (1 << 27) | (1 << 28) | (1 << 29)   # profile.h: PRF_EGG_SHIPPED 0, PRF_SKULL_SHIPPED 0x7B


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
        body = draw[draw.index("prf_text[PRF_ACH_COUNT]"):draw.index("const char *profile_ach_name")]
        lit = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
        rows = [(unc(a), unc(b), p) for a, b, p in re.findall(r"\{ " + lit + ", " + lit + r", (\d+) \}", body)]
        self.assertEqual(len(rows), 30)
        self.assertEqual(sum(int(p) for _, _, p in rows), 520)   # 5 eggs + 10 missions + 7 skulls at 10, 20 + 10/20/40/60, 30, Time Paradox 20, 100
        shown = [i for i in range(30) if (SHOWN_MASK >> i) & 1]
        self.assertEqual(len(shown), 24)   # 10 missions + Finish + 4 difficulties + 6 skulls + Headhunter + Time Paradox + It's Thinking (Gouache 2026-11-06)
        self.assertEqual(sum(int(rows[i][2]) for i in shown), 460)
        for name, note, _ in rows:
            self.assertLessEqual(len(note), 60, note)   # menu note rule: one short sentence
            self.assertTrue(note.endswith("."), note)
        self.assertIn('"Set foot on the ring."', draw)   # row 7 after Parity's fact check

    def test_wiring(self):
        level, main, menu, header = read("src/level.c"), read("src/main.c"), read("src/menu.c"), read("src/profile.h")
        self.assertIn("#define PRF_SKULL_SHIPPED 0x7Bu", header)   # Bandanna 0, Grunt Birthday Party 1, Mythic 3, Boom 4, Famine 5, Pinata 6: nothing unfinished is in the list
        self.assertIn("profile_boot();", main)
        self.assertIn("if (!prf_leave_ok(&profile)) input = 0;", main)   # no button reaches a menu while a write is armed
        self.assertIn("profile_frame();", main)
        self.assertIn("    PROFILE_JOB(FP_PRESENT, pvr_scene_finish());\n    profile_frame();", level)   # the write is the frame after its SAVING corner was submitted
        self.assertIn("profile_overlay_draw();", level)
        self.assertIn("else gallery_hud_draw(label, back, map, timer_ms_gettime64());\n    profile_overlay_draw();", level.replace("\r\n", "\n"))   # #49: the ONI DATABASE draws the toast of its own unlock (Time Paradox)
        self.assertIn("if (gallery_entry_is_egg(list[row])) { prf_unlock(&profile, profile_may_earn(), PRF_A_PARADOX); profile_flush(); }", level)
        gal = (ROOT / "src" / "gallery.h").read_text(encoding="utf-8")
        self.assertIn('#define GALLERY_EGG_TAG "characters' + chr(92)*2 + 'masterchief_h2' + chr(92)*2 + 'masterchief_h2"', gal)   # the egg is only the Halo 2 Chief
        self.assertIn("!strcmp(gallery_catalog[index].tag, GALLERY_EGG_TAG)", gal)
        self.assertIn("if(status==4 && campaign_mode) profile_map_won(map_current(),campaign.state.difficulty);", level)
        self.assertIn("const int allowed = profile_may_earn();", level)   # a skull in hand does not stop the earn (her word 2026-11-06); only a skull ON does
        self.assertIn("static inline int profile_may_earn(void) { return profile.p.skulls_selected == 0u; }", header)
        self.assertEqual(level.count("prf_cheat(&profile)"), 4)   # video_apply_options (MENU_DBG_CHEAT), TELEPORT to a vehicle, TELEPORT / NEXT cluster, GIVE
        tele = level[level.index("static void debug_teleport_frame(void) {"):level.index("int level_view(const char *name")]
        self.assertEqual(tele.count("prf_cheat(&profile)"), 2)   # every teleport branch locks the profile
        self.assertEqual(tele.count("menu_debug_teleport = -1;"), 2)   # the two branches that move the player (vehicle, cluster): each is followed by prf_cheat
        vehicle_branch = tele[tele.index("if (v >= 0 && vp && menu_dev_image"):tele.index("const float side")]
        self.assertIn("prf_cheat(&profile);", vehicle_branch)
        self.assertIn("if (dbg_bits & MENU_DBG_CHEAT) prf_cheat(&profile);", level)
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
            subprocess.run([cc, "-std=c11", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/profile_pages_test.c"), *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe), "-lm"], check=True, env=env)
            run = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("profile_pages: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
