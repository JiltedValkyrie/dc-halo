"""MULTIPLAYER exec images (tools/mp_exec_image.py; docs/archive/multiplayer/MP_PORT_PLAN.md section 12): the plain MP.BIN / HALO.BIN that arch_exec loads.
Synthetic ELFs, plus the real build's ELF when out/halo-dce.elf exists. Run: python -m unittest tests.test_mp_exec_image"""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import mp_exec_image as mx  # noqa: E402


def elf(segments, entry=mx.LOAD_BASE, machine=mx.EM_SH):
    """A minimal ELF32 LE with PT_LOAD segments [(vaddr, bytes, memsz)]."""
    phoff, phent = 52, 32
    data_off = phoff + phent * len(segments)
    head = bytearray(b"\x7fELF\x01\x01\x01" + bytes(9))
    head += struct.pack("<HHIIIIIHHHHHH", 2, machine, 1, entry, phoff, 0, 0, 52, phent, len(segments), 40, 0, 0)
    ph, body = bytearray(), bytearray()
    for vaddr, d, memsz in segments:
        ph += struct.pack("<8I", 1, data_off + len(body), vaddr, vaddr, len(d), memsz, 5, 4)
        body += d
    return bytes(head + ph + body)


class ExecImage(unittest.TestCase):
    def test_objcopy_layout_and_pad(self):
        text = bytes(range(1, 101))   # 100 B
        data = b"\xaa" * 7
        img = mx.exec_image(elf([(mx.LOAD_BASE, text, 100), (mx.LOAD_BASE + 0x100, data, 7 + 4096)]))   # .bss after data: not stored
        self.assertEqual(len(img) % mx.ALIGN, 0)
        self.assertEqual(len(img), 0x100 + 7 + (-(0x107) % 32))
        self.assertEqual(img[:100], text)
        self.assertEqual(img[100:0x100], bytes(0x100 - 100), "gap zero filled")
        self.assertEqual(img[0x100:0x107], data)
        self.assertEqual(img[0x107:], bytes(len(img) - 0x107), "pad zero")

    def test_refuses_what_arch_exec_cannot_run(self):
        with self.assertRaises(ValueError):
            mx.exec_image(elf([(mx.LOAD_BASE + 0x1000, b"x" * 32, 32)], entry=mx.LOAD_BASE + 0x1000))   # linked elsewhere
        with self.assertRaises(ValueError):
            mx.exec_image(elf([(mx.LOAD_BASE, b"x" * 32, 32)], entry=mx.LOAD_BASE + 4))   # entry not the base
        with self.assertRaises(ValueError):
            mx.exec_image(elf([(mx.LOAD_BASE, b"x" * 32, 32)], machine=3))   # not SH
        with self.assertRaises(ValueError):
            mx.check_image(b"x" * 33)
        mx.check_image(b"x" * 64)

    def test_real_elf(self):
        path = ROOT / "out" / "halo-dce.elf"
        if not path.is_file():
            self.skipTest("no out/halo-dce.elf in this tree")
        img = mx.exec_image(path.read_bytes())
        self.assertEqual(len(img) % 32, 0)
        self.assertLess(len(img), 4 << 20, "an exec image well under the 16 MB RAM")


if __name__ == "__main__":
    unittest.main()
