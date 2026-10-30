"""The loading screen's banner was cut on the left ("RSION: THE LEVEL STARTS FROM ITS BEGINNING"): line() kept the last 42 characters. It now squeezes a long line to the safe
width (src/loading_fit.h, the menu notes' idiom) and only drops the left end when even the squeeze does not fit."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


C = r'''
#include <stdio.h>
#include "loading_fit.h"
int main(void) {
    int bad = 0;
    for (int w = 1; w < 2000; w++) {
        int pct = loading_fit_pct(w);
        if (pct > 100 || pct < LOADING_MIN_PCT) bad++;
        if (w * pct / 100 > LOADING_SAFE_W && pct > LOADING_MIN_PCT) bad++;   /* squeezed lines fit */
        if (w <= LOADING_SAFE_W && pct != 100) bad++;
    }
    /* her banner: 62 characters at about 9 px is 560 px, squeezed to fit */
    int pct = loading_fit_pct(560);
    if (560 * pct / 100 > LOADING_SAFE_W || pct < 80) bad++;
    printf(bad ? "bad %d\n" : "ok\n", bad);
    return bad != 0;
}
'''


class Fit(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_pct(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "t.c"
            src.write_text(C)
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-Wall", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual("ok", r.stdout.strip(), r.stdout)

    def test_wiring(self):
        loading = read("src/loading.c")
        body = loading[loading.index("static void line("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("loading_fit_pct(", body)
        self.assertIn("font_draw_scaled(", body)
        self.assertNotIn("text+=length-42", body)   # the old left cut
        self.assertIn("SAVE FROM ANOTHER BUILD: STARTING THE LEVEL FROM THE BEGINNING", read("src/level.c"))


if __name__ == "__main__":
    unittest.main()
