"""PR #222-#226 perf re-review N2: the QAUNIT / QAUNIT0 diag rows (NET_MODEM_DIAG images only, src/level.c mp_native_unit) print at most 40 + 20 rows a boot, down from 120 + 60
(about 2.3 s of serial stall at 115200 baud, ESTIMATE; now about 0.8 s). A source pin: the rows are diag-only and sit in the MP level code, no host build of level.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class QaunitCaps(unittest.TestCase):
    def test_caps(self):
        body = LEVEL[LEVEL.index("static int mp_native_unit(void *ctx"):]
        body = body[:body.index("static const opence_world_ops_t mp_native_ops")]
        self.assertIn("if (slot<2 && q && logged<40) {", body)
        self.assertIn("if (logged<20) { logged++;", body)
        self.assertNotIn("logged<120", body)
        self.assertNotIn("logged<60", body)

    def test_both_rows_stay_diag_only(self):
        for row in ('printf("QAUNIT slot=', 'printf("QAUNIT0 why='):
            at = LEVEL.index(row)
            before = LEVEL[:at]
            self.assertGreater(before.rindex("#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG"), before.rindex("#endif"), row)   # inside the diag guard

    def test_only_two_such_rows(self):
        self.assertEqual(len(re.findall(r'printf\("QAUNIT', LEVEL)), 2)


if __name__ == "__main__":
    unittest.main()
