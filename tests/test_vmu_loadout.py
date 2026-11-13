"""F-VMU-LOADOUT (her 11-03): the VMU LOADOUT screen (tests/vmu_loadout_test.c: the picture against Gouache's coordinates, docs/archive/ui/VMU_LOADOUT.md), and the
wiring: two VMUs, the picker's order, the saved screen kept and resolved at use, the logo at the title / loading / INSERT DISC, the level's read-only sample on
change only. The menu and save rules run in tests/menu_test.c and settings_test.c (test_hud)."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def read(name):
    return (SRC / name).read_text(encoding="utf-8")


class Picture(unittest.TestCase):
    def test_host_render(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "vmu_loadout_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(SRC), str(ROOT / "tests/vmu_loadout_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), tmp], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("vmu_loadout_test: ok", out.stdout)
            self.assertTrue((Path(tmp) / "full.pgm").is_file())

    def test_codes_follow_the_weapon_kinds(self):
        # Scholar's codes (MENU_WORDING.md section 10) by WPN_* index, one table
        kinds = re.search(r"enum \{ (WPN_PISTOL, [^}]*?), WPN_TYPES \};", read("weapon.h")).group(1).split(", ")
        codes = re.search(r"vmu_loadout_code\[WPN_TYPES\] = \{ ([^}]*) \};", read("vmu_loadout.h")).group(1).replace('"', "").split(", ")
        self.assertEqual(dict(zip(kinds, codes)), {"WPN_PISTOL": "PISTL", "WPN_RIFLE": "AR", "WPN_PLASMA_PISTOL": "PP", "WPN_PLASMA_RIFLE": "PR",
                                                   "WPN_SNIPER": "SNIPR", "WPN_SHOTGUN": "SHOTG", "WPN_ROCKET": "SPNKR", "WPN_NEEDLER": "NEEDL"})


class Wiring(unittest.TestCase):
    def test_two_vmus_and_the_defaults(self):
        menu_h, menu_c = read("menu.h"), read("menu.c")
        self.assertIn("#define VMU_SLOTS 2", menu_h)
        self.assertIn("VMU_SCREEN_CORTANA, VMU_SCREEN_LOADOUT, VMU_SCREEN_LEADERBOARD, VMU_SCREEN_COUNT };", menu_h)   # appended: the saved nibble keeps its meaning
        self.assertIn("static const int vmu_defaults[VMU_SLOTS] = { VMU_SCREEN_LEADERBOARD, VMU_SCREEN_CORTANA };", menu_c)
        self.assertIn("static const int vmu_order[] = { VMU_SCREEN_LOADOUT, VMU_SCREEN_CORTANA, VMU_SCREEN_FPS, VMU_SCREEN_LEADERBOARD, VMU_SCREEN_GEOMETRY, VMU_SCREEN_POSITION, VMU_SCREEN_FRAME };", menu_c)
        self.assertIn("return menu_dev_image ? (int)(sizeof(vmu_order) / sizeof(vmu_order[0])) : VMU_ORDER_PLAYER;", menu_c)   # the debug code shows the test screens

    def test_the_save_keeps_what_it_holds(self):
        settings = read("settings.c")
        self.assertIn("out[VIDEO_MORE_AT + 10] = m->vmu_spare;", settings)
        self.assertIn("vmu_screens_migrate(m->vmu_screen, &m->vmu_spare);", settings)   # fires once: the spare byte marks it (Parity 11-03)
        self.assertNotIn("settings_save", settings[settings.index("vmu_screens_migrate(m->vmu_screen"):settings.index("vmu_screens_migrate(m->vmu_screen") + 400])   # nothing written at load

    def test_every_draw_resolves_at_use(self):
        vmu, draw = read("vmu.c"), read("menu_draw.c")
        self.assertIn("int screen = i < VMU_SLOTS ? vmu_shown(screens, i) : VMU_DARK;", vmu)   # past two VMUs: dark in a level
        self.assertEqual(vmu.count("vmu_screen_effective(screens, i)"), 3)   # show, loadout (any), loadout tick, animated, animate
        self.assertIn("vmu_screen_name(vmu_screen_effective(m->vmu_screen, i))", draw)
        self.assertIn('c.status = "VMU 1 is the first found, port A first.";', draw)   # Gouache 11-03: the card foot, every row
        self.assertIn('STR(VMU_TESTERS_NOTE, "For testers.")', read("lang_en.inc"))   # the note: src/lang_en.json (F-LANG-TABLE)

    def test_logo_at_title_loading_and_insert_disc(self):
        self.assertIn("vmu_logo_all();   /* F-VMU-LOADOUT: once per stage, written only on an LCD not showing it yet */", read("loading.c"))
        self.assertIn("vmu_logo_all();   /* F-VMU-LOADOUT: a load follows", read("disc_prompt.c"))
        self.assertIn("vmu_logo_all(); } }   /* F-VMU-LOADOUT: the Halo logo on every VMU at the title", read("main.c"))
        level = read("level.c")
        self.assertIn("vmu_logo_all();   /* F-VMU-LOADOUT: the logo while loading", level)
        self.assertNotIn("vmu_screens_show(pause_menu ? pause_menu->vmu_screen : NULL, NULL);", level)

    def test_the_level_samples_on_change_only(self):
        level = read("level.c")
        block = level[level.index("if (now_ms >= vmu_loadout_ms) {"):]
        block = block[:block.index("if (now_ms >= vmu_next_ms) {")]
        self.assertIn("vmu_loadout_ms = now_ms + VMU_LOADOUT_MS;", block)
        self.assertIn("if (vmu_screens_loadout(pause_menu ? pause_menu->vmu_screen : NULL)) {", block)   # no VMU on LOADOUT: no sample
        fill = level[level.index("static void vmu_loadout_fill(vmu_loadout_t *l) {"):]
        fill = fill[:fill.index("\n}\n")]
        self.assertIn("const int held = held_weapon_kind();", fill)   # the HUD's own rule (f.weapon_kind)
        rule = re.search(r"static int held_weapon_kind\(void\) \{ return (.*?) \}\n", level).group(1)
        self.assertIn("f.weapon_kind = " + rule + "   /* no weapon", level)   # the same text as the HUD's line: the VMU and the HUD agree, the gameplay code is not touched
        self.assertNotRegex(fill, r"(weapon|gameplay\.player)\.[a-z_\[\]\.]+ *(=[^=]|\+\+|--)")   # read-only
        vmu = read("vmu.c")
        tick = vmu[vmu.index("void vmu_loadout_tick("):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("!memcmp(&loadout_shown[i], &loadout, sizeof(loadout))", tick)   # written only when it changed


if __name__ == "__main__":
    unittest.main()
