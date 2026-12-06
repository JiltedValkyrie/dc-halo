"""F-SERIAL-TIER: src/serial_tier.h's table on rows the boots print, compiled on the host, and the wiring in src/level.c, sfx.c, menu.c, the Makefile (source pins).  The time saved needs a boot."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
LEVEL = (SRC / "level.c").read_text(encoding="utf-8", errors="replace")
# Rows the review gate (AGENTS.md), the boot sheet and a tester's report need, printed in QUIET.
ALWAYS = ("MSG item DROPPED x", "MSG DROPPED: HUD globals tag too small", "LOAD FAILED: x", "Texture upload failed: x", "UPFAIL 3 x", "RAM MODE x", "RAM STEP 1", "DEBUG FORCE x", "Object card skipped x", "Card request degraded x", "Cinematic models: x", "Cinematic preload: x",
          "KEEP CHECK x", "SCENE: no x", "Disc swap x", "HEAP after load: free 4534 KB", "HEAPLEAK level exit +3 KB", "VRAM LEDGER: end of load: 463 KB", "VRAM LEDGER: lazy reserve 448 KB",
          "LOADTIME files = 1743.0 ms in 15 rows", "Hitch #37 108ms", "Player body: x", "AICA TIERS: T1 1511 KB", "Campaign failure: x", "Actor model unavailable: x", "Vehicle: no baked path x", "DEATH x",
          "ai_spawn_actor x no unit made", "LOGSPAM CINE WATCH: 7 rows 1081 B a frame", "NMAP load: bases clean 0, relief-only 7, mode dot3", "SFX block ambd0 (3 clips) NOT loaded: no AICA room", "DIFF: normal 1 enemy column: damage 1.000", "a row nobody listed")
# FULL only.
VERBOSE = ("SPAWNACT: enc 3 ref 00000003 track mission living 2 -> 3 cap-row 0 of 24 globals g16=1.100", "DIFFCTL: restore difficulty 2 track mission pc 27 g16=1.100", "DECALDIST 3: hover 0.000 wu", "UPDSPLIT 1: frame 212 ms", "LOADRAM 4428 KB free","HEAPCENSUS after load", "HEAPWALK hole x", "HEAPFRAG menu buffers", "HEAP menu buffers: free", "LOADTIME pvr start", "LOADTIME   file bsp dcb", "LOADTIME   sound voices",
           "LOADTIME slow anims", "LOADTIME kind models", "AUDIO: sfx clip 105 (tag 344) failed", "SFX block footsteps (campaign): 26 sounds", "CAMDIAG view", "VEH EVT op1 n2 no vehicle", "VEH DEL 3", "SCRIPT WAKE section1",
           "AIFIRE x", "BOTTAKE: bot 1 item kind 0", "AIGREN: slot 1 variant 2 danger 120", "DOORSET: tick 9 device 32 to 0.00 accepted", "ACTORSVOL: tick 9 predicate 125 TRUE", "DEVFX x", "TEXANIM DEV x", "VOICE start x", "MUSIC start tag 1", "MSG item x", "ANIM damage x", "LOADING text sheet", "Dynamic lights 3", "HUD: message tags level hmt ok", "Change colour maps on", "CINE WATCH placement 1",
           "NMAP base material 3 tag 415: relief")


class Table(unittest.TestCase):
    def test_every_row_in_its_tier(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            c = Path(d) / "t.c"
            rows = ",".join('"%s"' % r for r in ALWAYS + VERBOSE)
            c.write_text('#include <stdio.h>\n#include "serial_tier.h"\nstatic const char *const r[] = {%s};\nint main(void) { for (size_t i = 0; i < sizeof(r) / sizeof(r[0]); i++) printf("%%d", serial_row_verbose(r[i])); return 0; }\n' % rows, encoding="utf-8")
            exe = Path(d) / "t.exe"
            subprocess.run([cc, "-I", str(SRC), str(c), "-o", str(exe)], check=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout
        self.assertEqual(out, "0" * len(ALWAYS) + "1" * len(VERBOSE))

    def test_every_prefix_is_a_row_of_the_source(self):
        import re
        header = (SRC / "serial_tier.h").read_text(encoding="utf-8")
        table = re.search(r"SERIAL_VERBOSE_PREFIX\[\] = \{(.*?)\};", header, re.S)[1]
        source = "".join(p.read_text(encoding="utf-8", errors="replace") for p in sorted(SRC.glob("*.[ch]")) if p.name != "serial_tier.h")
        self.assertIn('"AUDIO: %s failed', source)   # sfx_fail: the row's "sfx clip" is its argument
        self.assertIn('"sfx clip %u (tag %u)"', source)
        for prefix in re.findall(r'"([^"]+)"', table):
            if prefix != "AUDIO: sfx clip":
                self.assertIn('"' + prefix, source)


FLOOD = ("PMOVE vel -0.00,0.01 (0.01 wu/s)", "WINC1 x", "WINC2 x", "WINC3 x", "HEAPOWNER after load: x", "AIFIRE x", "CAMDIAG view", "DYNSTEP S1 lights", "CONTROL x",
         "HITCHM x", "HEAPCLASS play 60 s", "HEAPNEW swap exit", "MSG help queued x", "LOADTIME kind models", "HEAPCENSUS after load 8c412fb8 1176 B: 2a82058c")
KEPT = ("FRAMESUM map 7 frames 120 F<33 0", "FRAMELOG map 7 frames 120 | avg F 12.00 ms", "HITCHX1 #4 F 121 map 7", "TRSPLIT map 7 frames 120 | a frame vtx/us: tint 0/0", "MSG DROPPED: HUD globals tag too small", "MSG item DROPPED x", "MSG help DROPPED x", "LOADRAM x", "HEAP after load: free 2846 KB, arena free 378 KB", "HEAPCENSUS after load: 201 chunks >= 1024 B (9216 KB, 201 not listed)", "HEAPWALK hole 0: x", "VRAM LEDGER: end of load: 463 KB",
        "Texture upload failed: x", "UPFAIL 3 x", "SFX block ambd0 (3 clips) NOT loaded: no AICA room", "Hitch #37 108ms", "SKY: sky 0 6 parts", "TORCH: lum_avg x1000 240", "LOADTIME files = 1743.0 ms in 15 rows")


class Flood(unittest.TestCase):
    """Her ask 2026-11-11 (PARITYTEST log 4.8 MB): a SERIAL_VERBOSE image sends the gate rows only until DEBUG > SERIAL LOG is FULL."""
    def test_flood_rows_in_their_tier(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            c = Path(d) / "t.c"
            rows = ",".join('"%s"' % r for r in KEPT + FLOOD)
            c.write_text('#include <stdio.h>\n#include "serial_tier.h"\nstatic const char *const r[] = {%s};\nint main(void) { for (size_t i = 0; i < sizeof(r) / sizeof(r[0]); i++) printf("%%d", serial_row_flood(r[i])); return 0; }\n' % rows, encoding="utf-8")
            exe = Path(d) / "t.exe"
            subprocess.run([cc, "-I", str(SRC), str(c), "-o", str(exe)], check=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout
        self.assertEqual(out, "0" * len(KEPT) + "1" * len(FLOOD))

    def test_wiring(self):
        send = LEVEL[LEVEL.index("static int level_printf(const char *fmt, ...) {"):]
        send = send[:send.index("\n}\n")]
        self.assertIn("serial_row_quiet = serial_out_tier() == SERIAL_OFF || (serial_verbose ? !serial_flood && serial_row_flood(buf) : serial_row_verbose(buf));", send)   # F-SERIAL-OFF: OFF skips stdout
        draw = (SRC / "menu_draw.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('{ "OFF", "ERRORS", "FULL", "FLOOD" }', draw)
        self.assertIn("tier_name[serial_menu_tier(v->debug_serial)]", draw)
        self.assertIn("SERIAL_BOOT", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))


class Wiring(unittest.TestCase):
    def function(self, name):
        start = LEVEL.index(name + " {")
        return LEVEL[start:LEVEL.index("\n}\n", start)]

    def test_the_rings_read_every_row(self):
        body = self.function("static int level_printf(const char *fmt, ...)")
        self.assertIn("if (dbg_capture_on) dbg_capture(buf);", body)
        at = body.index("if (!serial_row_quiet) {")
        self.assertGreater(body.index("if (dbg_capture_on) dbg_capture(buf);"), body.index("va_end(full);"), "after the gate's block")
        self.assertLess(at, body.index("va_end(full);"))
        sfx = (SRC / "sfx.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("if (sfx_log_verbose || !serial_row_verbose(sl_)) fputs(sl_, stdout);", sfx)
        self.assertIn("if (sfx_log_hook) sfx_log_hook(sl_);", sfx)

    def test_logspam_counts_only_in_full_and_runs_each_frame(self):
        self.assertIn("if (serial_verbose && n > 0) {", self.function("static int level_printf(const char *fmt, ...)"))
        self.assertIn("frame_profile_finish(&frame_profile,end);\n    logspam_frame();", LEVEL.replace("\r\n", "\n"))

    def test_the_row_flips_the_image_default_this_session_only(self):
        # F-SERIAL-OFF: the row picks OFF / ERRORS / FULL (/ FLOOD on PARITYTEST); 0 = the image's SERIAL_BOOT (default OFF)
        self.assertIn("const int tier = menu_dev_image && video && video->debug_serial ? video->debug_serial - 1 : SERIAL_BOOT;", LEVEL)
        self.assertIn("serial_out_set(tier);", LEVEL)
        self.assertIn("serial_verbose = tier >= SERIAL_FULL;", LEVEL)
        self.assertIn("serial_flood = tier == SERIAL_FLOOD || (tier == SERIAL_FULL && !SERIAL_VERBOSE);", LEVEL)
        self.assertNotIn("debug_serial", (SRC / "settings.c").read_text(encoding="utf-8", errors="replace"))
        menu = (SRC / "menu.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("m->video.debug_serial = menu_dev_image && m->video.debug_serial > 0 && m->video.debug_serial <= SERIAL_TIERS ? m->video.debug_serial : 0;", menu)
        self.assertIn("m->video.debug_serial = serial_menu_next(m->video.debug_serial);", menu)

    def test_the_load_census_lists_only_after_3_s_of_play(self):   # F-CENSUS-STALL: ~200 rows in the first gameplay frame were her 2 s stall
        text = LEVEL.replace("\r\n", "\n")
        self.assertIn('heap_census_load("after load");', text)
        self.assertIn('heap_census_load("level loaded");', text)
        self.assertNotIn('heap_census_row("after load");', text)
        self.assertIn("#define HEAP_CENSUS_PLAY 90u", text)
        self.assertIn("if (list && lines++ < HEAP_CENSUS_LINES) {", text)
        self.assertIn("    heap_census_walk(where, 0);\n    if (serial_verbose) { heap_census_where = where; heap_census_play = 1; }", text)
        self.assertIn("if (serial_verbose) heap_census_walk(heap_census_where, 1);", text)
        self.assertIn("heap_census_tick(walk_mode && !cinema_mode);", text)
        self.assertIn("static void heap_census_row(const char *where) { heap_census_walk(where, serial_verbose); }", text)   # the exits: a list only on FULL

    def test_a_parity_image_is_full_a_numbered_one_quiet(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)", make)
        self.assertIn("build/level.o build/pvr_fx.o build/crt_filter.o build/sfx.o build/vehsound.o build/menu_draw.o build/menu.o build/collision.o build/objcoll.o build/devices.o build/alloc_tag.o build/loading.o build/campaign.o build/map.o build/hud.o build/menu_sink_hud.o: EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(SERIAL_VERBOSE)", make)   # collision.o / objcoll.o: the verbose collision observer only (F-FRAMETIME-CATCHUP phase 2); devices.o: the ELEV rows (#36)

    def test_every_file_that_tests_the_tier_gets_it(self):   # #36: devices.c ELEV rows were built with SERIAL_VERBOSE 0 on every image (no -D for devices.o)
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        mp = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        flag = next(l for l in make.splitlines() if l.endswith("EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(SERIAL_VERBOSE)"))
        mp_flag = next(l for l in mp.splitlines() if l.endswith("EXTRA_CFLAGS += -DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE)"))
        stamp = next(l for l in make.splitlines() if l.endswith(": $(SERIAL_STAMP)") and "level.o" in l)
        for src in sorted((ROOT / "src").glob("*.c")):
            if "SERIAL_VERBOSE" not in src.read_text(encoding="utf-8", errors="replace") or src.stem == "exec_hop":   # exec_hop reads it as MP_EXEC_FORCE_SWAP
                continue
            self.assertIn(f"build/{src.stem}.o", flag.split(":")[0].split(), src.name)
            self.assertIn(f"build/{src.stem}.o", stamp.split(":")[0].split(), src.name)
            if src.stem == "pvr_fx":   # #496: the SH4DER frame effects have no MP object (mk/mp.mk filters build/mp/pvr_fx.o out), so no MP flag
                self.assertIn("build/mp/pvr_fx.o", mp.split("filter-out", 1)[1].split(",")[0].split())
                continue
            self.assertIn(f"build/mp/{src.stem}.o", mp_flag.split(":")[0].split(), src.name)



class FullOnlyGuards(unittest.TestCase):
    """Parity 2026-12-02: the per base NMAP rows are FULL only twice over (serial_verbose at the call and the table above); the NMAP load row stays QUIET. The SHADOW HIGH rows went with SHADOW MAP (2026-12-02)."""

    def test_guards(self):
        self.assertIn("if (serial_verbose && nmap_rows < NMAP_BASE_ROWS)", LEVEL)
        self.assertNotIn('SHADOW HIGH', LEVEL)

if __name__ == "__main__":
    unittest.main()
