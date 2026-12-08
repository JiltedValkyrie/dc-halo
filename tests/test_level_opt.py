"""LEVEL_MODELS_O3 (Makefile, src/level_opt.h, src/level_pv.h; tracker F-LEVEL-O3): the A/B build switch that puts level.c's 20 hot draw functions at -O3.
  SourcePin   the default is 1 (her yes 2026-11-10; =0 is the escape), the -D flag exists only inside its `ifeq`, the stamp rebuilds level.o, mk/mp.mk mirrors it; the 20 hot and 8 display tags sit each on
              its own line above its function; level_pv.h is read only with the switch on, and draw_part's twelve part_vertices calls keep their text.
  DisplayLock the a10 F78 / F82 displays (AGENTS.md FROZEN) on the SH-4 compiler (KOS_CC_BASE / KOS_BASE / MINGW_BIN, environment or config/config.local): level.c
              built OFF, ON and PROOF (ON's layout with no hot tag: every caller at -O2). texanim_object / texanim_part / texanim_part_apply / texanim_detail_uv are the
              same code in all three; si_fill, lm_layer_fill, chunk_argb, texanim_clock and the twelve part_vertices wrappers (inlined into their callers OFF) are the
              same code ON as PROOF, so no caller's -O3 reaches them. Skips without the toolchain; three compiles at once, about a minute.
OFF = the code of before is not provable here (GCC's code moves with the source file's path: the same level.c from another folder differs by 14 B in
lamp_bake_apply): checked per patch by `make -n` and the loadable ELF bytes (tracker row)."""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

from opence_path import config_value

ROOT = Path(__file__).resolve().parents[1]
MAKEFILE = (ROOT / "Makefile").read_text(encoding="utf-8")
MP = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
NO_WINDOW = 0x08000000 if os.name == "nt" else 0
HOT = ("part_strips_fast", "placed_decals_draw", "portal_walk", "compute_visibility", "emit", "clip_emit", "chunk_strips_base", "chunk_strips_generic", "chunk_strips_base_m2", "chunk_strips_generic_m2",
       "draw_chunk", "build_ctx", "draw_part", "draw_env_part", "draw_matcap_part", "draw_regions", "draw_models", "draw_decals", "draw_shadows", "draw_list",
       "build_chunk_order", "render_world",
       "torch_cell_cut", "torch_cells_chunk", "torch_tri_frame", "torch_cell_leaf", "torch_c_cell", "torch_l_cell")   # #498: torch_l_cell, the light layer piece torch_cell_leaf sends before pass 0, same -O3 tier; F-TORCH-BUMP-CELLS / -FRAME (the bump pass's per-cell cut and its per-cell light, run per torch layer chunk every frame); torch_c_cell (b27, F-TORCH-C-DEBUG back as the release NORMAL MAPS engine) is the multi-pass emitter torch_cell_leaf calls per piece, the same -O3 tier, called from no display function; the tag list is the decision, a new -O3 function is added here on purpose
COLD = ("gallery_load_entry", "gallery_h2sky_load", "gallery_pose", "gallery_probe", "gallery_halo_draw", "gallery_model_pass",
        "gallery_floor_draw", "gallery_picker_draw", "gallery_hud_draw", "gallery_frame", "draw_stats", "verbose_build", "camdiag_print",
        "load_assets", "load_models", "load_model", "load_slot", "load_cards", "gsky_load")   # LEVEL_COLD (F-B10-LEVEL-COLD): never in a gameplay frame
NOT_COLD = ("level_gallery",)   # never tag it: sh-elf-gcc 15.2 ICE with -m4-single (gen_reg_rtx in reload, the b11 image build)
EVERY_FRAME = ("perf_feed", "physdiag_frame", "dbg_log_draw", "camdiag_frame", "upfails_draw")   # diag hooks called every frame: never cold
DISPLAY = ("texanim_clock", "lm_layer_fill", "chunk_argb", "si_fill", "texanim_object", "texanim_part", "texanim_part_apply", "texanim_detail_uv")
PV = tuple(f"pv_{sk}_{mo}_{jig}" for sk in (1, 0) for mo, jig in (("PV_FLAT", 1), ("PV_FLAT", 0), ("PV_SHADE", 0), ("PV_FLASH", 0), ("PV_LIT", 0), ("PV_LIT_FLASH", 0)))
OUT_OF_LINE = ("texanim_object", "texanim_part", "texanim_part_apply", "texanim_detail_uv")   # out of line in every build, OFF too
HELD = ("si_fill", "lm_layer_fill", "chunk_argb", "texanim_clock") + PV
CLONE = re.compile(r"\.(?:isra|constprop|part|cold)\.\d+")
MODES = {"off": [], "on": ["-DLEVEL_MODELS_O3=1"], "proof": ["-DLEVEL_MODELS_O3=1", "-DLEVEL_OPT_PROOF=1"]}
# LEVEL_COLD with the image's real level.o defines (b11 pt.log: campaign PARITYTEST, MP crossplay). The b11 image build hit an ICE (level_gallery, gen_reg_rtx in
# reload) that a check on the wrong ABI (-m4-single-only) missed, so the cold builds compile here with -m4-single. Second wave: at most three compiles at once.
COLD_MODES = {"cold": ["-DLEVEL_MODELS_O3=1", "-DLEVEL_COLD_SIZE=1"],
              "cold_mp": ["-DLEVEL_MODELS_O3=1", "-DLEVEL_COLD_SIZE=1", "-DSERIAL_VERBOSE=1", "-DDCE_MULTIPLAYER=1", "-DDCE_CHUPATHINGY_POC=1",
                          "-DDCE_OPENCE_WORLD_PROBE=1", "-DDCE_OPENCE=1", "-DPERCEPTION_ON=0"]}


def tagged(tag):
    """The function names under a `tag` line (the tag alone, the definition on the next line)."""
    return re.findall(r"^" + tag + r"\n[\w ()*]*?(?!__attribute__)\b(\w+)\(", LEVEL, re.M)


def strip_source(src):
    """level.c without comments and string literals (their braces and parentheses are not code); newlines kept."""
    src = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group()), src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return re.sub(r'"(?:\.|[^"\\n])*"', '""', src)


def function_body(src, name):
    """The brace-matched body of `name`'s definition (it starts in column 0), None when level.c does not define it."""
    m = re.search(r"^[A-Za-z_][^\n;#]*\b" + re.escape(name) + r"\([^;{}]*\)\s*\{", src, re.M)
    if not m:
        return None
    depth, i = 1, m.end()
    while depth and i < len(src):
        depth += (src[i] == "{") - (src[i] == "}")
        i += 1
    return src[m.end():i]


class SourcePin(unittest.TestCase):
    def test_default_on_with_zero_as_the_escape(self):
        self.assertIn("\nLEVEL_MODELS_O3 ?= 1\n", MAKEFILE)   # ?= : a make argument or environment value (=0) still wins
        self.assertNotIn("LEVEL_MODELS_O3 ?= 0", MAKEFILE)
        self.assertIn("LEVEL_MODELS_O3=0 is the A/B escape", MAKEFILE)   # level_opt.h keeps default 0: a host compile without the Makefile flag is the -O2 code
        header = (ROOT / "src/level_opt.h").read_text(encoding="utf-8")
        for key in ("LEVEL_MODELS_O3", "LEVEL_OPT_PROOF"):
            self.assertRegex(header, rf"#ifndef {key}[^\n]*\n#define {key} 0\n#endif\n")

    def test_flag_only_inside_the_switch(self):
        for text, obj in ((MAKEFILE, "build/level.o"), (MP, "build/mp/level.o")):
            self.assertIn(f"{obj}: $(LEVEL_OPT_STAMP)\n", text)
            self.assertIn(f"ifeq ($(LEVEL_MODELS_O3),1)\n{obj}: EXTRA_CFLAGS += -DLEVEL_MODELS_O3=1\nendif\n", text)
            self.assertIn(f"ifeq ($(LEVEL_COLD_SIZE),1)\n{obj}: EXTRA_CFLAGS += -DLEVEL_COLD_SIZE=1\nendif\n", text)
            outside = re.sub(r"ifeq \(\$\((?:LEVEL_MODELS_O3|LEVEL_COLD_SIZE)\),1\)\n.*?\nendif\n|^#[^\n]*", "", text, flags=re.S | re.M)
            self.assertNotIn("-DLEVEL_", outside)
        self.assertIn('@echo "$(LEVEL_MODELS_O3) $(LEVEL_COLD_SIZE)" > $@.tmp', MAKEFILE)
        cold = " ".join(re.findall(r"^COLD_OBJS \+?= (.*)$", MAKEFILE, re.M))
        self.assertNotIn("build/level.o", cold)   # -Os on level.o would fight the -O3

    def test_the_tags(self):
        self.assertEqual(sorted(tagged("LEVEL_HOT")), sorted(HOT))
        self.assertEqual(sorted(tagged("LEVEL_DISPLAY")), sorted(DISPLAY))
        self.assertNotRegex(LEVEL, r"^(?:LEVEL_HOT|LEVEL_DISPLAY|LEVEL_COLD) ")

    def test_cold_tags(self):
        """LEVEL_COLD (F-B10-LEVEL-COLD): the 19 never-in-a-gameplay-frame functions, none hot, display or called every frame; ON by the Makefile only."""
        self.assertEqual(sorted(tagged("LEVEL_COLD")), sorted(COLD))
        self.assertFalse(set(COLD) & set(HOT + DISPLAY + PV + EVERY_FRAME + NOT_COLD))
        self.assertIn("\nLEVEL_COLD_SIZE ?= 1\n", MAKEFILE)
        header = (ROOT / "src/level_opt.h").read_text(encoding="utf-8")
        self.assertRegex(header, r"#ifndef LEVEL_COLD_SIZE[^\n]*\n#define LEVEL_COLD_SIZE 0\n#endif\n#if LEVEL_COLD_SIZE\n#define LEVEL_COLD __attribute__\(\(cold\)\)\n")

    def test_display_callees_are_not_in_the_o3_list(self):
        """Parity's pin: an -O2 display function (F78 / F82) must not call into -O3 code. Every function level.c defines that a display function calls, transitively,
        is followed; none of them is one of the 20 LEVEL_HOT functions. (A callee inlined into the display function is -O2 with it; one called out of line is checked here.)"""
        src = strip_source(LEVEL)
        seen, todo = set(DISPLAY), list(DISPLAY)
        while todo:
            fn = todo.pop()
            body = function_body(src, fn)
            self.assertIsNotNone(body, f"{fn} is not defined in level.c")
            for callee in set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body)) - seen:
                if function_body(src, callee) is not None:
                    seen.add(callee)
                    todo.append(callee)
        self.assertEqual(sorted(seen & set(HOT)), [], "a display function reaches an -O3 function")
        self.assertGreater(len(seen), len(DISPLAY), "the walk found no helper at all: the parser, not the code, is wrong")

    def test_part_vertices_wrappers(self):
        self.assertIn('#if LEVEL_MODELS_O3\n#include "level_pv.h"', LEVEL)
        self.assertIn("#if LEVEL_MODELS_O3\n#undef part_vertices\n#endif\nLEVEL_HOT\nstatic void draw_env_part(", LEVEL)
        start = LEVEL.index('#include "level_pv.h"')
        body = LEVEL[start:LEVEL.index("#undef part_vertices")]
        calls = re.findall(r"part_vertices\(m, src, vertex_count, (\d), (PV_\w+), ([^;]*), (\d)\);", body)
        self.assertEqual(len(calls), 12)
        pv = (ROOT / "src/level_pv.h").read_text(encoding="utf-8")
        for sk, mo, colours, jig in calls:   # each call has its wrapper with the call's literal arguments
            fr, fg, fb, sb, sm = (a.strip() for a in colours.split(","))
            self.assertIn(f"PV_WRAP({sk}, {mo}, {jig}, {fr}, {fg}, {fb}, {sb}, {sm})", pv)
        self.assertEqual(len(re.findall(r"PV_WRAP\(\d, PV_", pv)), 12)


def tool(name):
    base = config_value("KOS_CC_BASE")
    if not base:
        return None
    path = Path(base) / "bin" / (f"sh-elf-{name}.exe" if os.name == "nt" else f"sh-elf-{name}")
    return path if path.is_file() else None


def kos_flags():
    """kos-cc's compile flags (KOS environ.sh KOS_CFLAGS, less -g: debug info changes no code) and the Makefile's for level.o (make -n: OPTFLAGS, MATHFLAGS, EXTRA_CFLAGS)."""
    kos = Path(config_value("KOS_BASE") or ROOT / "third_party/KallistiOS")
    inc = []
    for d in (kos / "include", kos / "kernel/arch/dreamcast/include", kos / "addons/include", kos.parent / "kos-ports/include"):
        inc += ["-isystem", str(d)]
    return (["-DNDEBUG", "-DDBGLOG_DISABLED", "-O2", "-fno-PIC", "-fno-PIE", "-fomit-frame-pointer", "-m4-single", "-ml", "-mfsrra", "-mfsca", "-ffunction-sections",
             "-fdata-sections", "-matomic-model=soft-gusa", "-ftls-model=local-exec", "-D__DREAMCAST__", *inc, "-D_arch_dreamcast=1", "-D_arch_sub_pristine=1",
             "-O2", "-w", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Ithird_party/SH4DER-PVR/third_party/kosmaths/include", "-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca", "-fno-math-errno",
             "-DSH4DOW_COLUMN_MAX=16", "-Ithird_party/SH4DER-PVR/include", "-DSHADERS_TEST=0", "-DSHADOW_BENCH=0", "-DX10PERF=0",
             "-DSERIAL_VERBOSE=0", "-DCINE_SHAKE_OFF=0", "-DPERCEPTION_ON=1", "-DFIREFIGHT_BSP_ARENA=1"], kos)


def functions(dump):
    """objdump -d -r of a -ffunction-sections object: function name -> its instructions (offsets in its own section, relocations by symbol). GCC's clones
    (si_fill.isra.0, .constprop.0, .part.0) go under the plain name, all of one name's bodies together."""
    out, name = {}, None
    for line in dump.splitlines():
        head = re.match(r"^[0-9a-f]+ <_?([\w.]+)>:$", line)
        if head:
            name = CLONE.sub("", head.group(1))
            out.setdefault(name, []).append([head.group(1)])
        elif name and re.match(r"^\s+[0-9a-f]+:", line):
            out[name][-1].append(CLONE.sub("", re.sub(r"^\s+[0-9a-f]+:\s*", "", line).strip()))
    return {k: "\n".join("\n".join(b[1:]) for b in sorted(v)) for k, v in out.items()}


@unittest.skipUnless(tool("gcc") and tool("objdump"), "SH-4 compiler unavailable (KOS_CC_BASE in the environment or config/config.local)")
class DisplayLock(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        flags, kos = kos_flags()
        if not (kos / "include/kos.h").is_file():
            raise unittest.SkipTest("KallistiOS headers unavailable (KOS_BASE)")
        env = dict(os.environ, LC_ALL="C")
        mingw = config_value("MINGW_BIN")
        if mingw:
            env["PATH"] = mingw + os.pathsep + env.get("PATH", "")
        cls.folder = tempfile.TemporaryDirectory()
        cls.code = {}
        for wave in (MODES, COLD_MODES):
            jobs = {}
            for mode, extra in wave.items():   # src/level.c by the path make uses, from the repo root; one wave at once (about 1 GB each)
                obj = Path(cls.folder.name) / f"{mode}.o"
                log = open(Path(cls.folder.name) / f"{mode}.log", "w")
                jobs[mode] = (subprocess.Popen([str(tool("gcc")), *flags, *extra, "-c", "src/level.c", "-o", str(obj)], cwd=ROOT, env=env, stdout=log, stderr=log,
                                               creationflags=NO_WINDOW), obj, log)
            for mode, (proc, obj, log) in jobs.items():
                proc.wait()
                log.close()
                if proc.returncode != 0:
                    raise AssertionError(f"{mode}: sh-elf-gcc failed\n" + Path(log.name).read_text(errors="replace")[-3000:])
                dump = subprocess.run([str(tool("objdump")), "-d", "-r", "--no-show-raw-insn", str(obj)], capture_output=True, text=True, env=env, creationflags=NO_WINDOW)
                cls.code[mode] = functions(dump.stdout)

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def same(self, name, modes):
        bodies = {m: self.code[m].get(name) for m in modes}
        missing = [m for m, b in bodies.items() if not b]
        self.assertFalse(missing, f"{name}: not out of line in {missing}")
        for m in modes[1:]:
            self.assertTrue(bodies[m] == bodies[modes[0]], f"{name}: {m} differs from {modes[0]}")

    def test_out_of_line_display_code_is_the_off_code(self):
        for name in OUT_OF_LINE:
            with self.subTest(name):
                self.same(name, ("off", "on", "proof"))

    def test_held_display_code_is_the_proof_code(self):
        for name in HELD:
            with self.subTest(name):
                self.same(name, ("proof", "on"))

    def test_cold_keeps_the_display_code(self):
        """LEVEL_COLD (F-B10-LEVEL-COLD): the F78 / F82 display code and every pv_* wrapper are the ON code with the cold tags; the cold ones got smaller."""
        for name in OUT_OF_LINE + HELD:
            with self.subTest(name):
                self.same(name, ("on", "cold"))
        self.assertLess(sum(len(self.code["cold"].get(n, "")) for n in COLD), sum(len(self.code["on"].get(n, "")) for n in COLD))

    def test_off_has_no_wrapper_and_the_switch_reaches_the_hot_code(self):
        self.assertFalse([n for n in self.code["off"] if n.startswith("pv_")])
        for name in ("draw_list", "draw_part", "draw_chunk"):
            self.assertNotEqual(self.code["off"][name], self.code["on"][name], name)   # -O3 reached it
            self.assertNotEqual(self.code["proof"][name], self.code["on"][name], name)


if __name__ == "__main__":
    unittest.main()
