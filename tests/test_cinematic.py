import importlib.util
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 3.1, 0, 0, 1.2, 0)),
        event(0, 2, values=(10, 0, 0, -3.1, 0, 0, 1.2, 30)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)), event(0, 15, 5, 100),
        event(0, 12, 5, 3, (60,)),
        event(0, 7, 12, 255), event(10, 1, 1), event(10, 5, 5, values=(7, 2, 3, 0, 0, 0)),
        event(15, 6, 5, values=(2,)), event(18, 12, 5, 0xffffffff), event(20, 4, 5)])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 33, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 11, 11, 30, 0) for i in range(3)) + events * 3


def recording_fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 16, 5, 1, (44,)),
        event(3, 16, 5, 2, (50,)),
        event(4, 4, 5, 1),  # old recording completes after a replacement
        event(6, 4, 5, 2),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 10, 0) for i in range(3)) + events * 3


def beautify_fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 17, 5, 1),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(1, 17, 6, 1),
        event(2, 17, 5, 0),
        event(3, 4, 6),
        event(4, 4, 5),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 8, 8, 10, 0) for i in range(3)) + events * 3


class CinematicTests(unittest.TestCase):
    def test_source_beautify_emits_per_object_flag(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import BEAUTIFY, Compiler, NONE
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": []}
        compiler.events = []
        compiler.tick = 4
        compiler.nodes = {
            0: {"flags": 0, "child": 1},
            1: {"text": "object_beautify", "next": 2},
            2: {"flags": 1, "data": 5, "type_id": 0, "next": 3},
            3: {"flags": 1, "data": 1, "type_id": 5, "next": NONE},
        }
        compiler.eval(0)
        self.assertEqual(compiler.events[0][:4], (4, BEAUTIFY, 5, 1))
        compiler.nodes[3]["data"] = 0
        compiler.eval(0)
        self.assertEqual(compiler.events[1][:4], (4, BEAUTIFY, 5, 0))

    def test_every_source_clip_is_in_resident_model_graph(self):
        import json
        root = ROOT / "assets_build/a10/campaign"
        if not (root / "cinematic_anims.pak").exists():
            self.skipTest("converted cinematic assets unavailable")
        pack = (root / "cinematic_anims.pak").read_bytes()
        graphs = {}
        for i in range(struct.unpack_from("<I", pack, 4)[0]):
            key, offset, size = struct.unpack_from("<3I", pack, 8 + i * 12)
            self.assertLessEqual(offset + size, len(pack))
            self.assertEqual(pack[offset:offset + 4], b"DCN2")
            graphs[key] = struct.unpack_from("<HH", pack, offset + 4)
        timeline = (root / "cinematics.bin").read_bytes()
        counts = []
        for scene in range(3):
            first, count, _, _ = struct.unpack_from("<4I", timeline, 24 + scene * 16)
            actors, recording_tokens, clips = {}, {}, 0
            for i in range(first, first + count):
                _, op, actor, aux, *_ = struct.unpack_from("<4I8f", timeline, 72 + i * 48)
                if op == 3:
                    actors[actor] = aux
                    recording_tokens[actor] = 0
                elif op == 16:
                    recording_tokens[actor] = aux
                elif op == 4:
                    if not aux or recording_tokens.get(actor) == aux:
                        actors.pop(actor, None)
                        recording_tokens.pop(actor, None)
                elif op == 10:
                    actors.clear()
                    recording_tokens.clear()
                elif op == 12 and aux != 0xffffffff and actor in actors:
                    key = (scene << 16) | actors[actor]
                    self.assertIn(key, graphs)
                    self.assertLess(aux, graphs[key][1])
                    clips += 1
            counts.append(clips)
        self.assertTrue(all(c > 0 for c in counts))
        report = json.loads((root / "cinematic_anims.json").read_text())
        bridge = [r for r in report if r["scene"] == 0]
        self.assertTrue(any(r["model"] == 208 and any(c["name"] == "stand_salute" for c in r["clips"]) for r in bridge))
        self.assertTrue(any(r["model"] == 402 and any(c["name"] == "how_did_they" for c in r["clips"]) for r in bridge))

    def test_actual_runtime_synthetic_and_extracted_timelines(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            path = tmp / "cinematics.bin"
            path.write_bytes(fixture())
            exe = tmp / "cinematic_test.exe"
            subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/cinematic_test.c"),
                            str(ROOT / "src/cinematic.c"), "-lm", "-o", str(exe)], check=True)
            subprocess.run([str(exe), str(path)], check=True)
            stalled = bytearray(fixture())
            for scene in range(3):
                struct.pack_into("<I", stalled, 24+scene*16+8, 300)
                struct.pack_into("<I", stalled, 72+(scene*11+10)*48, 240)
            path.write_bytes(stalled)
            subprocess.run([str(exe), str(path), "stall"], check=True)
            path.write_bytes(recording_fixture())
            subprocess.run([str(exe), str(path), "recording"], check=True)
            path.write_bytes(beautify_fixture())
            subprocess.run([str(exe), str(path), "beautify"], check=True)
            for offset, value in ((24, 0xFFFFFFFF), (72 + 4, 99), (72 + 16, 0x7FC00000)):
                damaged = bytearray(fixture())
                struct.pack_into("<I", damaged, offset, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(fixture()[:-1])
            subprocess.run([str(exe), str(path), "reject"], check=True)
            real = ROOT / "assets_build/a10/campaign/cinematics.bin"
            if real.exists():
                subprocess.run([str(exe), str(real), "source"], check=True)


if __name__ == "__main__":
    unittest.main()
