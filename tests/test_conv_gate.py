"""Conversation gates (FEATURE_GAPS F26): trigger distance, the run to the player, the line waits (OpenCE ai_communication.c :4155, :5337, ai/action_converse.c).
tests/conv_gate_test.c checks src/conv_gate.h with a simulated player far, near and blocked and the never-hang limits; the wiring pins level.c, the compiler and the ai.bin v2 gates
table. A version 1 ai.bin still loads."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Host(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_decisions(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "cg.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/conv_gate_test.c"), "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, r.returncode, r.stdout)
            self.assertIn("conv_gate ok", r.stdout)


LOADER = "#include <stdio.h>\n#include \"ai.h\"\nint main(int c, char **v) { ai_data_t d; (void)c; if (ai_load(&d, v[1])) return 2; printf(\"%u %d\", d.conversation_count, d.gates != 0); ai_free(&d); return 0; }\n"


class Format(unittest.TestCase):
    def test_gates_table_in_the_writer_and_the_reader(self):
        writer = read("tools/assets/convert_ai.py")
        self.assertIn('struct.pack(HEADER, b"DCAI", 4 if bombard else 2, *counts)', writer)   # F-BOMBARD / #272: version 4 only for a map with a bombarding variant
        self.assertIn('(struct.pack("<Iff", *bombard) if bombard else b"")', writer)              # #272: tag, range, super ballistic range
        self.assertIn('struct.pack("<I2f"', writer)
        ai = read("src/ai.c")
        self.assertIn("(h[1] >= 1 && h[1] <= 4)", ai)          # versions 1 to 4 load (3: the bombardment tail, 4: + super ballistic range)
        self.assertIn("const size_t tail = ok && h[1] == 4 ? 12u : ok && h[1] == 3 ? 8u : 0u;", ai)
        self.assertIn("at + gate_bytes + tail != (size_t)n", ai)
        self.assertIn("free((void *)d->gates)", ai)

    @unittest.skipUnless(CC and (ROOT / "assets_build/a30/campaign/ai.bin").exists(), "no host compiler or a30 not built")
    def test_real_ai_bin_loads_as_v2_and_as_v1(self):
        data = (ROOT / "assets_build/a30/campaign/ai.bin").read_bytes()
        version, = struct.unpack_from("<I", data, 4)
        if version != 2:
            self.skipTest("ai.bin from before the gates table")
        conversations = struct.unpack_from("<I", data, 8 + 8 * 4)[0]
        v1 = data[:4] + struct.pack("<I", 1) + data[8:len(data) - 12 * conversations]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "v2.bin").write_bytes(data)
            (Path(tmp) / "v1.bin").write_bytes(v1)
            (Path(tmp) / "v3.bin").write_bytes(data[:4] + struct.pack("<I", 3) + data[8:] + struct.pack("<If", 1, 7.0))   # F-BOMBARD: the 8 B tail
            (Path(tmp) / "v3bad.bin").write_bytes(data[:4] + struct.pack("<I", 3) + data[8:])                             # version 3 without its tail is refused
            (Path(tmp) / "v4.bin").write_bytes(data[:4] + struct.pack("<I", 4) + data[8:] + struct.pack("<Iff", 1, 7.0, 30.0))   # #272: the 12 B tail
            (Path(tmp) / "v4bad.bin").write_bytes(data[:4] + struct.pack("<I", 4) + data[8:] + struct.pack("<If", 1, 7.0))         # version 4 with an 8 B tail is refused
            src = Path(tmp) / "t.c"
            src.write_text(LOADER)
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), str(src), str(ROOT / "src/ai.c"),
                            str(ROOT / "src/gameplay.c"), str(ROOT / "src/ai_nav.c"), str(ROOT / "src/campaign.c"), str(ROOT / "src/weapon.c"), str(ROOT / "src/collision.c"),
                            "-Dmemalign(a,n)=malloc(n)", "-lm", "-o", str(exe)], check=True, capture_output=True)
            two = subprocess.run([str(exe), str(Path(tmp) / "v2.bin")], capture_output=True, text=True)
            one = subprocess.run([str(exe), str(Path(tmp) / "v1.bin")], capture_output=True, text=True)
            self.assertEqual(f"{conversations} 1", two.stdout.strip(), two.stderr)
            self.assertEqual(f"{conversations} 0", one.stdout.strip(), one.stderr)
            three = subprocess.run([str(exe), str(Path(tmp) / "v3.bin")], capture_output=True, text=True)
            bad = subprocess.run([str(exe), str(Path(tmp) / "v3bad.bin")], capture_output=True, text=True)
            self.assertEqual(f"{conversations} 1", three.stdout.strip(), three.stderr)
            self.assertEqual(2, bad.returncode)
            four = subprocess.run([str(exe), str(Path(tmp) / "v4.bin")], capture_output=True, text=True)
            bad4 = subprocess.run([str(exe), str(Path(tmp) / "v4bad.bin")], capture_output=True, text=True)
            self.assertEqual(f"{conversations} 1", four.stdout.strip(), four.stderr)
            self.assertEqual(2, bad4.returncode)


class Wiring(unittest.TestCase):
    def test_compiler_and_runtime(self):
        cc = read("tools/assets/convert_campaign.py")
        self.assertIn('"conv_variant", "conv_hold", "random_pick", "jump_table"))}', cc)   # #359 appended the begin_random predicates after conv_hold
        self.assertIn("CONVERSATION_BEGIN_TIMEOUT = 45.0", cc)
        self.assertIn('self.emit("wait",start,2+self.conv_stop_tokens(conversation_index,begun),CONVERSATION_WAIT_PERIOD,value=CONVERSATION_LINE_TIMEOUT)', cc)
        camp = read("src/campaign.c")
        self.assertIn("case CAMP_P_CONV_HOLD:", camp)
        self.assertIn("event->aux==1 && CAMP_CONV_STATUS", camp)   # aux 2 (a line gate) must not finish the conversation
        level = read("src/level.c")
        self.assertIn("if(conv_gate_dest(spawn,dest)) return 1;", level)
        self.assertIn("conv_gate_frame();      /* F26", level)
        self.assertIn("conv_gate_reset();", level)


if __name__ == "__main__":
    unittest.main()
