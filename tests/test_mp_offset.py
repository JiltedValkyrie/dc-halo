"""F-MP-OFFSET: the checkpoint and the dialogue stream buffers are off the MP ELF's BSS; the machines are a real BSS block again (PR #55 S1-1, #61).

  - tests/devices_test.c and tests/dialogue_test.c pass in the MP layout (-DDCE_MULTIPLAYER=1): devices_t head first, stream buffers on the heap;
  - a match's devices_t head alone answers every call a match reaches (tests/mp_offset_test.c);
  - level.c: every walk of the table by name and every write in a match is guarded, a match and a FIREFIGHT run never touch the checkpoint, and the campaign takes the block first.
Needs host gcc."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MP_FLAGS = ["-std=gnu17", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Ithird_party/SH4DER-PVR/include"]


def function(name):
    start = LEVEL.index(name)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


@unittest.skipUnless(CC, "host gcc unavailable")
class MpLayoutRuns(unittest.TestCase):
    def build_run(self, sources, *run_args):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, *MP_FLAGS, *sources, "-lm", "-o", str(exe)], check=True, cwd=ROOT)
            return subprocess.run([str(exe), *run_args], capture_output=True, text=True)

    def test_device_model_in_the_mp_layout(self):
        run = self.build_run(["tests/devices_test.c", "src/devices.c"])
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_head_alone_answers_a_match(self):
        run = self.build_run(["tests/mp_offset_test.c", "src/devices.c"])
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("PASS", run.stdout)

    @unittest.skipIf(sys.platform == "win32", "memalign: no such call in the Windows host libc")
    def test_dialogue_with_heap_stream_buffers(self):
        sys.path.insert(0, str(ROOT / "tests"))
        import test_dialogue as td
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "dialogue_index.bin").write_bytes(td.module.build_index(td.fixture(), dict(dialog=1648), td.MOUTHS))
            (tmp / "dialog.bin").write_bytes(b"\x12" * 1248 + b"\xa0\xc0" * 200)
            run = self.build_run(["tests/dialogue_test.c", "src/map.c", "src/spatial.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"], str(tmp))
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


class LevelGuards(unittest.TestCase):
    GUARD = r"#if DCE_MULTIPLAYER\n\s*if \(DEVICES_RESIDENT\)\n#endif\n\s*"

    def test_every_walk_by_name_is_guarded(self):
        walks = re.findall(r"(.*)\n\s*for ?\(unsigned i ?= ?0; ?i ?< ?DEVICE_NAMES; ?i\+\+\)[^\n]*(?:\n[^\n]*)?devices\.dev\[i\]", LEVEL)
        self.assertEqual(walks, ["#endif"] * 3)

    def test_writes_of_the_table_are_guarded(self):
        for call in ("devices_clear_area(&devices);", "PHYS_JOB(PS_DEVICES, devices_update(&devices,dt,list,listed));",
                     "if(p->kind==5 && p->device>=0) devices_set_absent(",
                     "for(device_sound_t machine_sound;devices_pop_sound(&devices,&machine_sound);) device_sound(machine_sound.pos,machine_sound.tag,200,machine_sound.min_dist,machine_sound.max_dist);   /* devices.c",
                     "if (vehsound_machine_count()) {   /* the machines and controls"):
            self.assertRegex(LEVEL, self.GUARD + re.escape(call))

    def test_every_clear_area_call_is_guarded(self):   # PR #55 S1-1 (#61): one guarded site passed the old regex while level_set_map_folder's ran unguarded
        calls = LEVEL.count("devices_clear_area(&devices)")   # every call, bare or in the macro
        self.assertGreaterEqual(calls, 2)
        guarded = len(re.findall(self.GUARD + re.escape("devices_clear_area(&devices);"), LEVEL)) + LEVEL.count("DEVICES_IF_RESIDENT(devices_clear_area(&devices));")
        self.assertEqual(guarded, calls)
        self.assertIn("#define DEVICES_IF_RESIDENT(call) do { if (DEVICES_RESIDENT) call; } while (0)", LEVEL)
        self.assertIn("#else\nstatic devices_t devices;\n#define DEVICES_IF_RESIDENT(call) call\n#endif", LEVEL)   # the campaign ELF: the bare call

    def test_machines_are_a_real_block(self):   # S1-1: no 16 B head stand-in; a missed guard lands in zeroed machines
        self.assertIn("static devices_t devices;\n#define DEVICES_RESIDENT (campaign_resident != NULL)", LEVEL)
        self.assertNotIn("devices_none", LEVEL)
        for name in ("static int campaign_resident_take(", "static void campaign_resident_give("):
            self.assertIn("memset(&devices, 0, sizeof(devices));", function(name))

    def test_begin_state_builds_no_table_on_the_head(self):
        self.assertIn("#define devices_init(d) do { if (DEVICES_RESIDENT) (devices_init)(d); } while (0)", LEVEL)

    def test_a_match_and_a_run_leave_the_checkpoint_alone(self):
        for name in ("static int level_multiplayer_run(", "int level_firefight("):
            body = function(name)
            self.assertIn("campaign_resident_give();", body)
        self.assertNotIn("&checkpoint.", function("static int level_multiplayer_run("))
        begin = function("static int campaign_begin_state(")
        self.assertIn("if(campaign_resident && (gameplay_copy(&checkpoint.combat", begin)

    def test_the_campaign_takes_the_block_first(self):
        body = function("int level_campaign(int action")
        self.assertLess(body.index("campaign_resident_take()"), body.index("campaign_mode=1"))
        self.assertEqual(LEVEL.count("campaign_resident_take()"), 1)   # only level_campaign (level_theatre calls level_campaign)


if __name__ == "__main__":
    unittest.main()
