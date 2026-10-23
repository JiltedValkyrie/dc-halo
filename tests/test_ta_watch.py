"""The TA's out-of-memory interrupts are counted on a real console (src/ta_watch.c): pinned as text, the KOS build compiles it."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TaWatchTests(unittest.TestCase):
    def test_events_and_hooks(self):
        watch = (ROOT / "src/ta_watch.c").read_text(encoding="utf-8")
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for event in ("ASIC_EVT_PVR_ISP_OUTOFMEM", "ASIC_EVT_PVR_OPB_OUTOFMEM", "ASIC_EVT_PVR_TA_INPUT_OVERFLOW"):
            self.assertIn(event, watch)
        self.assertIn("TA WATCH", watch)
        self.assertLess(level.index("pvr_init(&p);"), level.index("ta_watch_start();"))   # hooked after the PVR is up
        self.assertIn("ta_watch_frame();", level)


if __name__ == "__main__":
    unittest.main()
