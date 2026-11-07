#!/usr/bin/env python3
"""Re-cite OpenCE `path:line` references after the OpenCE checkout moves from one commit to another.

Every `name.c:123` / `ai/actions.c:689` / `hs/hs.c:100-120` cite in docs/, src/, tests/, tools/ and the root *.md files names a line of OpenCE source
text. When the pinned OpenCE commit moves, the line numbers drift. For each cite this tool
  1. resolves the file in the OLD commit (full path, `source/` prefix optional, or a bare name that is unique in the tree),
  2. maps the line through the git diff old..new of that file (lines outside a changed hunk shift exactly),
  3. for a line inside a changed hunk finds the same text in the new file (exact line text, the nearest to where it should be),
and rewrites the number. Anything it cannot place without guessing goes to the report, never into the files.

Classes: same (file unchanged or line shifted by 0), moved (number rewritten), ambiguous (file name not unique, name also one of this
repository's own files, trivial line text, or several equal candidates), gone (the line text no longer exists), nofile (not an OpenCE file).

Dry run by default; --apply rewrites the files. OPENCE_SOURCE (environment or config/config.local) names the checkout's source folder.
  python tools/opence_recite.py --old 8102e711 --new 899219cc [--apply] [--report out.txt]
"""
import argparse
import fnmatch
import os
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))

CITE = re.compile(r"(?<![A-Za-z0-9_./\\-])((?:[A-Za-z0-9_]+/)*[A-Za-z0-9_]+\.[ch]):(\d+)(?:-(\d+))?(?![0-9A-Za-z_])")
SCAN_DIRS = ("docs", "src", "tests", "tools")
SCAN_EXT = {".md", ".c", ".h", ".py", ".txt", ".ps1", ".bat", ".cfg", ".ini"}
# Files that already carry cites of the NEW commit (PR #55, networking): never re-cited. Patterns match the repo path, or the base name when they hold no "/".
DEFAULT_SKIP = ("src/net/opence_*", "net_proto.h", "net_snap.h", "mp_motion.h", "docs/multiplayer/*", "tests/test_opence_*")
TRIVIAL = 12   # a stripped line shorter than this is not evidence of identity


def git(cwd, *args):
    r = subprocess.run(["git", *args], cwd=cwd, capture_output=True)
    if r.returncode:
        raise RuntimeError("git %s failed: %s" % (" ".join(args), r.stderr.decode("utf-8", "replace")[:300]))
    return r.stdout


class Tree:
    """The OpenCE checkout between two commits: file lists, texts and line maps, all cached."""

    def __init__(self, cwd, old, new):
        self.cwd, self.old, self.new = cwd, old, new
        self.old_files = set(git(cwd, "ls-tree", "-r", "--name-only", old, ".").decode().split("\n")) - {""}
        self.new_files = set(git(cwd, "ls-tree", "-r", "--name-only", new, ".").decode().split("\n")) - {""}
        self.changed = set(git(cwd, "diff", "--name-only", "--relative", old, new, "--", ".").decode().split("\n")) - {""}
        self.by_tail = {}
        for f in self.old_files:
            self.by_tail.setdefault(f.rsplit("/", 1)[-1], []).append(f)
        self.text_cache, self.hunk_cache = {}, {}

    def resolve(self, cite_path):
        """(file, why): the unique old-tree file for a cite path, or (None, 'nofile' | 'ambiguous')."""
        p = cite_path[len("source/"):] if cite_path.startswith("source/") else cite_path
        if p in self.old_files:
            return p, None
        hits = [f for f in self.by_tail.get(p.rsplit("/", 1)[-1], []) if f == p or f.endswith("/" + p)]
        if len(hits) == 1:
            return hits[0], None
        return None, ("ambiguous" if hits else "nofile")

    def lines(self, rev, f):
        key = (rev, f)
        if key not in self.text_cache:
            try:
                self.text_cache[key] = git(self.cwd, "show", "%s:./%s" % (rev, f)).decode("utf-8", "replace").split("\n")
            except RuntimeError:
                self.text_cache[key] = None
        return self.text_cache[key]

    def hunks(self, f):
        """[(old_start, old_count, new_start, new_count)] of the file's diff, -U0."""
        if f not in self.hunk_cache:
            out = git(self.cwd, "diff", "--no-color", "-U0", "--relative", self.old, self.new, "--", f).decode("utf-8", "replace")
            hs = []
            for m in re.finditer(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@", out, re.M):
                a, b, c, d = m.groups()
                hs.append((int(a), 1 if b is None else int(b), int(c), 1 if d is None else int(d)))
            self.hunk_cache[f] = hs
        return self.hunk_cache[f]

    def map_line(self, f, n):
        """(class, new_line): same / moved / ambiguous / gone for line n of file f."""
        if f not in self.changed:
            return "same", n
        if f not in self.new_files:
            return "gone", None
        shift = 0
        for a, b, c, d in self.hunks(f):
            if b == 0:   # pure insertion after old line a
                if n > a:
                    shift += d
                continue
            if n < a:
                break
            if n < a + b:   # inside a changed hunk: find the text
                return self.find_text(f, n, c, d, shift)
            shift += d - b
        return ("same" if shift == 0 else "moved"), n + shift

    def find_text(self, f, n, c, d, shift):
        old = self.lines(self.old, f)
        new = self.lines(self.new, f)
        if old is None or new is None or n > len(old):
            return "gone", None
        text = old[n - 1].strip()
        if len(text) < TRIVIAL:
            return "ambiguous", None
        hits = [i + 1 for i, t in enumerate(new) if t.strip() == text]
        if not hits:
            return "gone", None
        inside = [h for h in hits if c <= h < c + max(d, 1)]
        pool = inside or hits
        expect = n + shift
        best = min(abs(h - expect) for h in pool)
        near = [h for h in pool if abs(h - expect) == best]
        if len(near) != 1:
            return "ambiguous", None
        return ("same" if near[0] == n else "moved"), near[0]


def own_names():
    """Base names of this repository's tracked files: `level.c:123` may be ours, not OpenCE's."""
    out = git(ROOT, "ls-files").decode("utf-8", "replace").split("\n")
    return {o.rsplit("/", 1)[-1] for o in out if o}


def skipped(rel, patterns):
    base = rel.rsplit("/", 1)[-1]
    return any(fnmatch.fnmatch(rel, p) or ("/" not in p and fnmatch.fnmatch(base, p)) for p in patterns)


def scan_files(skip=DEFAULT_SKIP):
    out = git(ROOT, "ls-files").decode("utf-8", "replace").split("\n")
    for rel in out:
        if not rel:
            continue
        top = rel.split("/", 1)[0]
        if "/" not in rel and not rel.endswith(".md"):
            continue
        if "/" in rel and top not in SCAN_DIRS:
            continue
        if Path(rel).suffix.lower() not in SCAN_EXT:
            continue
        if rel == "tools/opence_recite.py" or skipped(rel, skip):
            continue
        yield rel


def recite(tree, files, own, root=ROOT, apply=False, counts=None, report=None, bare_opence=False, ours=frozenset(), hand=None):
    """Walk the files under root; returns Counter of classes. With apply, rewrites the moved cites in place."""
    counts = counts if counts is not None else Counter()
    for rel in files:
        path = Path(root) / rel
        try:
            raw = path.read_bytes()
        except OSError:
            continue
        text = raw.decode("utf-8", "surrogateescape")
        changed = []

        def sub(m):
            cite_path, a, b = m.group(1), int(m.group(2)), m.group(3)
            f, why = tree.resolve(cite_path)
            where = "%s: %s" % (rel, m.group(0))
            if f is None:
                counts[why] += 1
                if why == "ambiguous" and report is not None:
                    report.append("ambiguous (name not unique) %s" % where)
                return m.group(0)
            if hand:
                key = "%s:%s%s" % (f, m.group(2), "-" + b if b else "")
                if key in hand:
                    counts["moved"] += 1
                    changed.append(1)
                    return "%s:%s" % (cite_path, hand[key])
            clash = "/" not in cite_path and cite_path in own
            near = text[max(0, m.start() - 160):m.start()].lower()
            if clash and f not in tree.changed:
                counts["same"] += 1   # no drift whoever owns the name
                return m.group(0)
            line_key = "%s:%d" % (rel, text.count(chr(10), 0, m.start()) + 1)
            if clash and (line_key in ours or "%s|%s" % (rel, m.group(0)) in ours):   # by line, or by file|cite text (stable when rows are added above)
                counts["ours"] += 1   # listed as our own file's line (tools/opence_recite_ours.txt)
                return m.group(0)
            if clash and not bare_opence and "opence" not in near and "open ce" not in near:
                counts["ambiguous"] += 1
                if report is not None:
                    report.append("ambiguous (also our own file name, no OpenCE word before it) %s" % where)
                return m.group(0)
            ca, na = tree.map_line(f, a)
            if b is not None:
                cb, nb = tree.map_line(f, int(b))
                cls = ca if ca == cb else ("ambiguous" if "ambiguous" in (ca, cb) else "gone" if "gone" in (ca, cb) else "moved")
                if cls in ("same", "moved") and (na > nb):
                    cls = "ambiguous"
            else:
                cls, nb = ca, None
            counts[cls] += 1
            if cls in ("ambiguous", "gone"):
                if report is not None:
                    report.append("%s %s (%s line %s)" % (cls, where, f, m.group(2) + ("-" + b if b else "")))
                return m.group(0)
            if cls == "same":
                return m.group(0)
            changed.append(1)
            new = "%s:%d" % (cite_path, na) + ("-%d" % nb if nb is not None else "")
            return new

        out = CITE.sub(sub, text)
        if apply and changed and out != text:
            path.write_bytes(out.encode("utf-8", "surrogateescape"))
    return counts


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--source", help="OpenCE source folder (default: OPENCE_SOURCE)")
    ap.add_argument("--apply", action="store_true", help="rewrite the files (default: dry run)")
    ap.add_argument("--bare-opence", action="store_true", help="a bare main.c / hud.c with no OpenCE word is an OpenCE cite, except the lines listed in --ours")
    ap.add_argument("--ours", default=str(ROOT / "tools" / "opence_recite_ours.txt"), help="list of bare cites that name OUR file, never re-cited: `file|cite` (e.g. docs/x.md|main.c:556, stable) or `file:line` (one per line, # comments)")
    ap.add_argument("--hand", help="file of hand-resolved cites (tools/opence_recite_hand.txt): OPENCE_FILE:OLD => NEW; applied before the automatic mapping")
    ap.add_argument("--report", help="write the ambiguous / gone list here")
    ap.add_argument("--skip", action="append", metavar="GLOB", help="a file pattern never re-cited (repeatable, added to DEFAULT_SKIP: the PR #55 network files); --skip none alone clears the defaults")
    args = ap.parse_args(argv)
    src = args.source
    if not src:
        from opence_path import config_value
        src = config_value("OPENCE_SOURCE")
    if not src or not os.path.isdir(src):
        print("OPENCE_SOURCE unavailable", file=sys.stderr)
        return 2
    ours = set()
    if os.path.exists(args.ours):
        ours = {l.split("#")[0].strip() for l in Path(args.ours).read_text(encoding="utf-8").splitlines() if l.split("#")[0].strip()}
    hand = {}
    if args.hand:
        for l in Path(args.hand).read_text(encoding="utf-8").splitlines():
            l = l.split(" # ")[0].split("#")[0].strip() if not l.startswith("#") else ""
            if "=>" in l:
                k, v = l.split("=>")
                hand[k.strip()] = v.strip()
    tree = Tree(src, args.old, args.new)
    report = []
    counts = recite(tree, list(scan_files(() if args.skip == ["none"] else tuple(args.skip) + DEFAULT_SKIP if args.skip else DEFAULT_SKIP)), own_names(), apply=args.apply, report=report, bare_opence=args.bare_opence, ours=ours, hand=hand)
    print("%s %s -> %s: %s" % ("APPLIED" if args.apply else "dry run", args.old, args.new,
                               ", ".join("%s %d" % (k, counts[k]) for k in ("same", "moved", "ambiguous", "gone", "nofile", "ours"))))
    if args.report:
        Path(args.report).write_text("\n".join(report) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
