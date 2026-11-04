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

    def test_hop_record_wired(self):
        """F15.exec landing: exec_hop stores the record (exec_hop.h hop_rec_store, host tested in mp_menu_test.c) after the read, before arch_exec; main() takes it."""
        hop = (ROOT / "src/exec_hop.c").read_text(encoding="utf-8")
        store, jump = hop.find("hop_rec_store((volatile uint32_t *)HOP_REC_ADDR, main_id)"), hop.find("arch_exec(buf")
        self.assertTrue(0 < store < jump, "the record is stored just before the jump")
        self.assertGreater(store, hop.find("fs_close(f)"), "only after the read succeeded")
        self.assertIn("hop_rec_take((volatile uint32_t *)HOP_REC_ADDR)", (ROOT / "src/main.c").read_text(encoding="utf-8"))



class DiscFiles(unittest.TestCase):
    """F15.exec: which plain images an image carries, from its staged folder's marker (tools/stage_discs.py image_marker) and maps."""

    def folder(self, t, single, content, maps=()):
        import stage_discs
        f = Path(t)
        f.mkdir(parents=True, exist_ok=True)
        (f / "image.bin").write_bytes(stage_discs.image_marker(single, content))
        for m, probe in maps:
            (f / m).mkdir(parents=True, exist_ok=True)
            (f / m / probe).write_bytes(b"x")
        return f

    def test_exec_files_by_marker(self):
        import tempfile
        cases = [((True, 3, ()), ["MP.BIN", "HALO.BIN"]),                       # the single image of both halves: the hop both ways, no prompt
                 ((True, 1, (("a10", "map.bin"),)), []),                          # campaign-only single image: "MULTIPLAYER is not on this image"
                 ((True, 2, (("bloodgulch", "mpgame.bin"),)), []),                 # MP-only single image
                 ((False, 3, (("a10", "map.bin"),)), ["HALO.BIN"]),                # release disc 1: the way back from disc 3
                 ((False, 3, (("c10", "map.bin"),)), []),                          # release disc 2
                 ((False, 3, (("bloodgulch", "mpgame.bin"),)), ["MP.BIN"])]        # release disc 3
        for (single, content, maps), want in cases:
            with tempfile.TemporaryDirectory() as t:
                self.assertEqual([n for n, _ in mx.exec_files(self.folder(t, single, content, maps))], want, (single, content, maps))
        with tempfile.TemporaryDirectory() as t:
            self.assertEqual(mx.exec_files(t), [], "no marker (an image made before F15.content): none")

    def test_disc_files_writes_scrubbed_images_and_mkdcdisc_args(self):
        import tempfile
        banner = b"someone@somehost:/home/someone/KallistiOS"
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            folder = self.folder(t / "disc", True, 3)
            camp, mp = t / "c.elf", t / "m.elf"
            camp.write_bytes(elf([(mx.LOAD_BASE, b"C" * 64 + banner + b"\0" * 23, 128)]))
            mp.write_bytes(elf([(mx.LOAD_BASE, b"M" * 96, 96)]))
            args = mx.disc_files(folder, t / "exec", {"campaign": str(camp), "mp": str(mp)})
            self.assertEqual(args, ["-f", (t / "exec" / "MP.BIN").as_posix(), "-f", (t / "exec" / "HALO.BIN").as_posix()])
            halo = (t / "exec" / "HALO.BIN").read_bytes()
            self.assertEqual(len(halo) % mx.ALIGN, 0)
            self.assertNotIn(b"someone", halo)   # the KOS banner scrubbed (scrub_build_identity), in memory only
            self.assertIn(banner, camp.read_bytes(), "the ELF on disk is left as it is")
            self.assertEqual((t / "exec" / "MP.BIN").read_bytes()[:96], b"M" * 96)
            with self.assertRaisesRegex(ValueError, "make mp-elf"):
                mx.disc_files(folder, t / "exec", {"campaign": str(camp)})
            self.assertEqual(mx.disc_files(self.folder(t / "camp", True, 1), t / "exec", {}), [])


if __name__ == "__main__":
    unittest.main()
