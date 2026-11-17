"""#339 (her b6 / b7: ONLINE SETUP failed in 31 ms, the note flashed away, no reason logged; the disc had no DIRDCE.CFG): the reason is held until a
button press (tests/online_setup_look_test.c draws it), the disc config is checked before any dial, one ONLINE SETUP row a try on every image, and
tools/net/stage_directory_config.py puts DIRECTORY_CONFIG_FILE on the disc (a warning and no file when unset: the build goes on)."""
import contextlib
import io
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.net import configure_directory, stage_directory_config as stage  # noqa: E402


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class Source(unittest.TestCase):
    def test_reasons_and_row(self):
        k = read("src/net/directory_console_kos.c")
        self.assertIn('printf("ONLINE SETUP: %s r=%d link=%d heap=%u KB\\n"', k)
        self.assertIn("if(try_said)return;", k)
        self.assertIn("try_said=0;directory_setup_why_clear();", k)
        self.assertLess(k.index("if(!disc_configured())"), k.index("calloc(1,sizeof *c)"))   # no dial, no heap, when the disc cannot go online
        self.assertIn('fopen(DIRECTORY_CONFIG_ROOT "/DIRDCE.CFG","rb")', k)
        self.assertIn("j->result=DCON_NET;j->why=DWHY_NO_CONFIG;", k)
        self.assertIn("result==DCON_NET?DWHY_SERVER", k)
        self.assertNotIn("directory_setup_present(DSET_SETUP_FAILED", k)   # every failure carries its reason
        self.assertNotIn("#define dcon_log(step) ((void)0)\n#endif\nstatic uint8_t try_said", k)

    def test_held_until_a_press(self):
        s = read("src/net/directory_setup.c")
        self.assertIn("void directory_setup_why_clear(void) {if(view.why){view.why=DWHY_NONE;view.revision++;}}", s)
        self.assertIn("view.state=DSET_CANCELLED;view.why=DWHY_NONE;view.revision++;", s)
        begin = s[s.index("uint32_t directory_setup_begin(int hosting) {"):s.index("void directory_setup_cancel(void) {")]
        self.assertNotIn("why", begin)   # a later check of the card keeps the note
        n = read("src/net/menu_net.c")
        self.assertIn('online_why_dismiss("A");', n)
        self.assertIn('online_why_dismiss("cancel");', n)
        self.assertIn('printf("ONLINE SETUP: note %u cleared by %s\\n"', n)
        d = read("src/menu_draw.c")
        self.assertIn("const int held = v && v->why;", d)

    def test_make_hooks(self):
        for rel, disc in (("Makefile", "$(DISC_ASSETS)"), ("mk/mp.mk", "$(MP_DISC_ASSETS)")):
            self.assertIn('$(if $(filter 1,$(DIRECTORY_CONSOLE_SETUP)),"$(PYTHON)" tools/net/stage_directory_config.py --disc "%s"' % disc, read(rel))
        self.assertIn("\nDIRECTORY_CONFIG_FILE=\n", read("config/paths.example.cfg"))
        self.assertIn("DIRECTORY_CONFIG_FILE ?= $(or $(shell sed -n 's/^DIRECTORY_CONFIG_FILE=//p' config/config.local", read("mk/mp.mk"))
        self.assertIn("$(wildcard config/dirdce.cfg))", read("mk/mp.mk"))


class Stage(unittest.TestCase):
    def config(self, version=None):
        data = bytearray(configure_directory.encode("https://example.org", "00" * 32, b"\x30\x00", "dce", 0))
        if version is not None:
            struct.pack_into("<H", data, 8, version)
        return bytes(data)

    def test_unset_warns_and_goes_on(self):
        with tempfile.TemporaryDirectory() as tmp:
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(stage.disc_args(Path(tmp) / "disc", Path(tmp) / "out", None), [])
            self.assertIn("DIRECTORY_CONFIG_FILE not set", err.getvalue())
            self.assertFalse((Path(tmp) / "out").exists())

    def test_copies_a_good_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "dce.cfg"
            cfg.write_bytes(self.config())
            (Path(tmp) / "disc").mkdir()
            args = stage.disc_args(Path(tmp) / "disc", Path(tmp) / "out", cfg)
            self.assertEqual(args, ["-f", str(Path(tmp) / "out" / "DIRDCE.CFG")])
            self.assertEqual((Path(tmp) / "out" / "DIRDCE.CFG").read_bytes(), cfg.read_bytes())

    def test_refuses_a_bad_or_old_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "dce.cfg"
            for data in (b"nope", self.config(version=configure_directory.network_version("dce") + 1)):
                cfg.write_bytes(data)
                with self.assertRaises(ValueError):
                    stage.disc_args(Path(tmp) / "disc", Path(tmp) / "out", cfg)

    def test_staged_file_must_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp) / "disc"; disc.mkdir()
            (disc / "DIRDCE.CFG").write_bytes(self.config())
            self.assertEqual(stage.disc_args(disc, Path(tmp) / "out", None), [])   # already on the stage: mkdcdisc packs it
            other = Path(tmp) / "o.cfg"; other.write_bytes(self.config()[:-1] + b"\x01")
            with self.assertRaises(ValueError):
                stage.disc_args(disc, Path(tmp) / "out", other)


if __name__ == "__main__":
    unittest.main()
