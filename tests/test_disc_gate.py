"""DISC GATE (her design 2026-12-04): on the CD-R discs (PLAY_MODE gdrom) a start that needs another disc shows one pop-up over the menu, "The selected content is on Disc N.
Please insert it now.", nothing goes on until the disc reads, B leaves. Compiled ONLY with DISC_GATE=1 (the launcher's gdrom make arguments); emulator, GDemu and build images
carry none of it. Host: the state machine the gate drives (tests/disc_gate_test.c over src/disc_swap.c); source pins; the build switch; the gate absent from a default object."""
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEXT = "The selected content is on Disc %u. Please insert it now."
SH_GCC = Path("C:/msys64/opt/toolchains/dc/sh-elf/bin/sh-elf-gcc.exe")
SH_NM = Path("C:/msys64/opt/toolchains/dc/sh-elf/bin/sh-elf-nm.exe")
KOS = ROOT / "third_party" / "KallistiOS"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


def gated(text, needle):
    """needle sits between an `#if defined(DCE_DISC_GATE) && DCE_DISC_GATE` and its #endif"""
    at = text.index(needle)
    head = text.rfind("#if defined(DCE_DISC_GATE) && DCE_DISC_GATE", 0, at)
    return head >= 0 and text.find("#endif", head, at) < 0


class HostStateMachine(unittest.TestCase):
    def test_gate_decision(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
        if not cc:
            self.skipTest("host gcc unavailable")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "dg.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/disc_gate_test.c"),
                            str(ROOT / "src/disc_swap.c"), "-o", str(exe)], check=True, env=env)
            out = subprocess.run([str(exe)], capture_output=True, text=True, env=env).stdout
        self.assertIn("disc_gate ok", out, out)


class Source(unittest.TestCase):
    def test_every_site_is_gated(self):
        main = read("src/main.c")
        for needle in ("static int disc_gate_launch(menu_t *m, int action) {", "menu_disc_gate = disc_gate_join;",
                       "if (menu.launch_level && !disc_gate_launch(&menu, menu.launch_level)) { menu.launch_level = 0; continue; }"):
            self.assertTrue(gated(main, needle), needle)
        # the hook runs before the menu is shut down for the start
        self.assertLess(main.index("!disc_gate_launch(&menu, menu.launch_level)"), main.index("int action=menu.launch_level;menu.launch_level=0;"))
        launch = main[main.index("static int disc_gate_launch(menu_t *m, int action) {"):]
        launch = launch[:launch.index("\n}\n")]
        for case in ("case 1:", "case 9:", "case 13:", "case 15:", "case 16:", "case 17:", "case 19:"):
            self.assertIn(case, launch)
        menu = read("src/menu.c")
        self.assertTrue(gated(menu, "if (menu_disc_gate && !menu_disc_gate(m)) return MENU_SILENT;"))
        self.assertLess(menu.index("if (menu_disc_gate && !menu_disc_gate(m)) return MENU_SILENT;"), menu.index("if (menu_directory_join && !menu_directory_join(m, row)) {"))
        self.assertTrue(gated(menu, "void menu_disc_popup(menu_t *m, unsigned disc) {"))
        self.assertTrue(gated(read("src/menu_draw.c"), "if (kind == MENU_POP_DISC) kind = MENU_POP_HOP;"))
        lobby = read("src/net/opence_lobby.c")
        self.assertEqual(lobby.count('if (!disc_gate_ready("/cd/MP.BIN"))'), 2)
        for m in re.finditer(re.escape('if (!disc_gate_ready("/cd/MP.BIN"))'), lobby):
            self.assertTrue(gated(lobby[:m.end()], 'if (!disc_gate_ready("/cd/MP.BIN"))'))
        prompt = read("src/disc_prompt.c")
        self.assertTrue(gated(prompt, "int disc_gate_run(const char *path, unsigned disc, unsigned map, const disc_gate_ui_t *ui) {"))
        self.assertTrue(gated(read("src/exec_hop.c"), "int exec_hop_gate(const char **path, unsigned *disc) {"))

    def test_words(self):
        """her words, one generic sentence; nothing says the disc is wrong (not the pop-up, not the prompt's hint)"""
        self.assertIn('"' + TEXT + '"', read("src/menu.c"))
        prompt = read("src/disc_prompt.c")
        self.assertNotIn("NOT DISC", prompt)
        self.assertIn('loading_set_banner("B: BACK TO MENU");', prompt)
        en = json.loads(read("src/lang_en.json"))
        self.assertTrue(any(s["text"] == TEXT and s.get("fmt") for s in en["strings"]))
        for code in ("pt", "ru", "fr", "it", "de", "ja", "el"):
            rows = [s for s in json.loads(read(f"src/lang_{code}.json"))["strings"] if s["text"] == TEXT]
            self.assertEqual(len(rows), 1, code)
            self.assertEqual(rows[0]["tr"].count("%u"), 1, code)


class BuildSwitch(unittest.TestCase):
    def test_only_the_cd_r_discs(self):
        launcher = read("launcher/launcher.py")
        self.assertEqual(launcher.count('"DISC_GATE=1"'), 2)   # disc 1 / 2 and disc 3, the gdrom steps only
        for m in re.finditer(r'"DISC_GATE=1"', launcher):
            self.assertGreater(m.start(), launcher.rindex('if play_mode(cfg) == "gdrom":', 0, m.start()))
        make = read("Makefile")
        self.assertIn("DISC_GATE ?= 0", make)
        self.assertIn("$(DISC_GATE_OBJS): $(DISC_GATE_STAMP)", make)
        self.assertIn("$(DISC_GATE_OBJS): EXTRA_CFLAGS += $(if $(filter 1,$(DISC_GATE)),-DDCE_DISC_GATE=1,)", make)
        mp = read("mk/mp.mk")
        self.assertIn("build/mp/opence_lobby.o", mp[mp.index("MP_DISC_GATE_OBJS ="):])
        self.assertIn("$(MP_DISC_GATE_OBJS): $(DISC_GATE_STAMP)", mp)

    def test_absent_without_the_switch(self):
        """a default (emulator / GDemu / build) object has none of the gate; the same file with DISC_GATE=1 has it"""
        if not (SH_GCC.exists() and SH_NM.exists()):
            self.skipTest("sh-elf toolchain unavailable")
        env = dict(os.environ)
        env["PATH"] = str(SH_GCC.parent) + os.pathsep + "C:/msys64/mingw64/bin" + os.pathsep + env.get("PATH", "")
        flags = ["-O2", "-m4-single", "-ml", "-ffunction-sections", "-D_arch_dreamcast=1", "-D_arch_sub_pristine=1", "-D__DREAMCAST__",
                 "-I", str(KOS / "include"), "-I", str(KOS / "kernel/arch/dreamcast/include"), "-I", str(KOS / "addons/include"),
                 "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                 "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include")]
        with tempfile.TemporaryDirectory() as tmp:
            for src, symbol in (("src/disc_prompt.c", "disc_gate_run"), ("src/menu.c", "menu_disc_popup"), ("src/exec_hop.c", "exec_hop_gate")):
                names = []
                for gate in ("", "-DDCE_DISC_GATE=1"):
                    obj = Path(tmp) / f"{Path(src).stem}{gate and '_on'}.o"
                    subprocess.run([str(SH_GCC), *flags, *([gate] if gate else []), "-c", str(ROOT / src), "-o", str(obj)], check=True, env=env, capture_output=True)
                    names.append(subprocess.run([str(SH_NM), str(obj)], capture_output=True, text=True, env=env).stdout)
                self.assertNotIn(symbol, names[0], src)
                self.assertIn(symbol, names[1], src)


if __name__ == "__main__":
    unittest.main()
