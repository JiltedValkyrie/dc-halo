"""No local drive path, user name or scratch path in committed text (AGENTS.md: refer to config keys such as OPENCE_SOURCE, HALO2_XISO,
or placeholders such as <OpenCE checkout>).

Every file `git ls-files` lists is scanned, except binaries (a NUL byte in the first 8 KB) and third_party/. The patterns are written so this file
does not match itself (a character class around one letter). ALLOW: repo paths that may keep a hit, with the reason; it starts empty.
"""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# (name, pattern)
PATTERNS = (
    ("workspace folder", re.compile(r"Workspace-Claud[e]", re.I)),
    ("user name", re.compile(r"jilt[e](?!d[ _-]?valkyrie)", re.I)),   # the GitHub handle JiltedValkyrie / "Jilted Valkyrie" is public, not a path
    ("drive scratch path", re.compile(r"(?<![A-Za-z])[A-Za-z]:[/\\]+(?:tm[p]\b|halo_scratc[h]|halo_recover[y]|dc-halo-tm[p]|hdce_releas[e]|dc-ou[t]\b|User[s][/\\]+jilt[e])",
                                      re.I)),
    ("msys workspace path", re.compile(r"/d/Workspac[e]")),
    # a drive letter, a colon and a control character (not tab, newline, return): a path whose backslash met a string escape and became a character (a drive, then a backspace where a
    # backslash and the letter b were; Lead 2026-12-03, docs/EXECUTIVEACTIONS.md). The path is gone from the text, the stray byte marks where one was.
    ("drive path with a control character", re.compile(r"(?<![A-Za-z])[A-Za-z]:[\x00-\x08\x0b\x0c\x0e-\x1f]")),
    ("scratch root or clone path", re.compile(r"(?<![A-Za-z])(?:[A-Za-z]:[/\\]+|/[a-z]/)(?:dc[e][/\\]+build|de[v][/\\]+dc-halo)\b", re.I)),   # the session scratch root and the clone (Lead 2026-12-01: a tracker row held one; use <scratch>)
)
ALLOW = []   # [("path/in/repo", "why"), ...]
SKIP_PREFIXES = ("third_party/",)


def tracked_files():
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout
    return [p for p in out.decode("utf-8", "replace").split("\0") if p]


def hits():
    """[(path, line number, pattern name, matched text)] over the tracked text files."""
    allowed = {p for p, _ in ALLOW}
    found = []
    for rel in tracked_files():
        if rel.startswith(SKIP_PREFIXES) or rel in allowed:
            continue
        path = ROOT / rel
        try:
            data = path.read_bytes()
        except OSError:   # listed but not in the working tree (deleted, a submodule folder)
            continue
        if b"\0" in data[:8192]:
            continue
        text = data.decode("utf-8", "replace")
        for name, rx in PATTERNS:
            for m in rx.finditer(text):
                found.append((rel, text.count("\n", 0, m.start()) + 1, name, m.group()))
    return found


class NoLocalPathTests(unittest.TestCase):
    def test_no_local_path_in_committed_text(self):
        found = hits()
        files = sorted({h[0] for h in found})
        report = "\n".join(f"{p}:{n}: {name}: {t}" for p, n, name, t in found[:200])
        self.assertEqual(files, [], f"{len(found)} local path hit(s) in {len(files)} file(s):\n{report}")

    def test_the_patterns_still_catch_samples(self):
        """Synthetic samples, built by joining so they are not themselves a hit."""
        samples = ["X:/Workspace-" + "Claude/x", "C:\\Users\\" + "jil" + "te\\x", "D:/" + "tmp/patches", "J:\\" + "halo_scratch", "C:/" + "halo_recovery",
                   "D:/" + "dc-halo-tmp/lead", "D:\\" + "hdce_release", "E:/" + "dc-out", "/d/" + "Workspace/x",
                   "J:/" + "dce/build/cortana/x.json", "J:" + chr(8) + "uild" + chr(92) + "lead", "d:" + chr(7) + "x", "C:" + chr(27) + "[0m", "D:\\" + "dce\\build\\lead", "/j/" + "dce/build/x", "J:\\" + "dev\\dc-halo\\src", "/j/" + "dev/dc-halo"]
        for s in samples:
            self.assertTrue(any(rx.search(s) for _, rx in PATTERNS), s)
        for s in ("JiltedValkyrie", "Jilted Valkyrie", "jiltedvalkyrie@example", "C:/msys64/mingw64/bin", "a:\\n", "out/tmp", "<scratch>/dce/build", "tools/dce/build_x.py",
                  "Note:\tvalue", "key:\nnext", "a:\r\nb", "http://x", "v1:2", "std::string"):
            self.assertFalse(any(rx.search(s) for _, rx in PATTERNS), s)


if __name__ == "__main__":
    unittest.main()
