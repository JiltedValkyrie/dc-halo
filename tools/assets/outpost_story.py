#!/usr/bin/env python3
"""OUTPOST's story texts: the opening, the 24 mission reports (a debrief and a diary page for each of the 8 arenas x 3 sides), the ending, the 8 briefings and the 24 short debriefs
(docs/plans/OUTPOST.md 3.4; the bible and its canon check in D:/tmp/patches/83_story_opening_draft.md). Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer. Original text, 2554,
strict canon, no canon person on stage. The sources are tools/assets/outpost_story/*.txt; this tool checks them and packs outpost_story.bin, which src/outpost_story.h reads.

A source file is a list of lines. `#` starts a comment, a blank line is ignored.
    @doc ID TITLE        a document of the reader (src/outpost_reader.h): ID 0 the opening, 1 + arena * 3 + side the report of a contract, 25 the ending; TITLE the page's header (<= 24 chars)
    @unlock BIT [BIT..]  the bits of the 24 bit cleared mask (arena * 3 + side) any of which opens it (none: always)
    H text   a heading   N text   a line of text   -   a blank line      (the reader's layout: the credits column, 34 characters at most, {TAG} and {SIR} filled when drawn)
    @brief ARENA         the briefing of an arena (3 lines, 38 characters like the chat) then   L text   lines
    @debrief ARENA SIDE  the short debrief shown when a contract is first cleared (2 lines)
ARENA is LANDFALL, SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT, PURGATORY, TERMINUS; SIDE is FLOOD, COVENANT or FORERUNNER.

    outpost_story.py [-o outpost_story.bin] [--stats] [dir]

Image (little endian): "OST1", u16 entries, u16 lines, u32 pool offset; then the entries (16 bytes: kind u8 (0 doc, 1 briefing, 2 debrief), id u8, first line u16, line count u16, u16 0,
unlock mask u32, title offset u32), sorted by (kind, id); then the lines (4 bytes: kind u8 (0 blank, 1 heading, 2 text), text offset u24); then the pool of NUL terminated strings."""
import argparse
import re
import struct
import sys
from pathlib import Path

BIN_NAME = "outpost_story.bin"
DEFAULT_DIR = Path(__file__).resolve().parent / "outpost_story"
DOC_MAX_LINES = 160           # the reader's buffer (src/outpost_story.h OST_MAX_LINES)
DOC_WIDTH = 34                # characters in the reader's column
SHORT_WIDTH = 38              # the chat's width
ARENAS = ["LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "PURGATORY", "TERMINUS"]
SIDES = ["FLOOD", "COVENANT", "FORERUNNER"]
DOC_OPENING = 0
DOC_ENDING = 25
K_DOC, K_BRIEF, K_DEBRIEF = 0, 1, 2
L_BLANK, L_HEADING, L_TEXT = 0, 1, 2


class StoryError(Exception):
    pass


def contract_bit(arena, side):
    return ARENAS.index(arena) * 3 + SIDES.index(side)


def report_id(arena, side):
    return 1 + contract_bit(arena, side)


def filled_len(text):
    """the length with {TAG} as 3 characters (WWW is the widest the C test measures) and {SIR} as ma'am"""
    return len(text.replace("{TAG}", "WWW").replace("{SIR}", "ma'am"))


def check_text(text, width):
    if not text and width:
        raise StoryError("empty text")
    for ch in text:
        if not (0x20 <= ord(ch) < 0x7F):
            raise StoryError("character %r in %r" % (ch, text))
    for tok in re.findall(r"\{[A-Z]+\}", text):
        if tok not in ("{TAG}", "{SIR}"):
            raise StoryError("unknown placeholder %s in %r" % (tok, text))
    if filled_len(text) > width:
        raise StoryError("%d characters (max %d): %r" % (filled_len(text), width, text))
    if re.search(r"\bchief\b", text, re.I) and not re.search(r"\b(the|master) chief\b", text, re.I) and not re.search(r"\bchief['s]", text, re.I):
        raise StoryError("\"Chief\" only as the legend: %r" % text)


def load(directory):
    """-> list of entries {kind, id, title, mask, lines:[(kind, text)]}"""
    entries = {}
    cur = None
    for path in sorted(Path(directory).glob("*.txt")):
        for no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            s = raw.rstrip()
            if not s.strip() or s.lstrip().startswith("#"):
                continue
            where = "%s:%d" % (path.name, no)
            try:
                if s.startswith("@doc "):
                    m = re.match(r"@doc (\d+) (.+)$", s)
                    if not m:
                        raise StoryError("bad @doc")
                    doc = int(m.group(1))
                    if doc > 31 or len(m.group(2)) > 24:
                        raise StoryError("doc id / title")
                    check_text(m.group(2), 24)
                    cur = {"kind": K_DOC, "id": doc, "title": m.group(2), "mask": 0, "lines": []}
                    key = (K_DOC, doc)
                elif s.startswith("@unlock "):
                    if cur is None or cur["kind"] != K_DOC:
                        raise StoryError("@unlock outside a @doc")
                    for b in s[8:].split():
                        if not b.isdigit() or int(b) > 23:
                            raise StoryError("bad unlock bit %r" % b)
                        cur["mask"] |= 1 << int(b)
                    continue
                elif s.startswith("@brief "):
                    a = s[7:].strip()
                    if a not in ARENAS:
                        raise StoryError("unknown arena %r" % a)
                    cur = {"kind": K_BRIEF, "id": ARENAS.index(a), "title": "", "mask": 0, "lines": []}
                    key = (K_BRIEF, cur["id"])
                elif s.startswith("@debrief "):
                    m = re.match(r"@debrief (.+) (FLOOD|COVENANT|FORERUNNER)$", s)
                    if not m or m.group(1) not in ARENAS:
                        raise StoryError("bad @debrief")
                    cur = {"kind": K_DEBRIEF, "id": contract_bit(m.group(1), m.group(2)), "title": "", "mask": 0, "lines": []}
                    key = (K_DEBRIEF, cur["id"])
                else:
                    if cur is None:
                        raise StoryError("a line before any @doc / @brief / @debrief")
                    if cur["kind"] == K_DOC:
                        if s == "-":
                            cur["lines"].append((L_BLANK, ""))
                        elif s[:2] in ("H ", "N "):
                            check_text(s[2:], DOC_WIDTH)
                            cur["lines"].append((L_HEADING if s[0] == "H" else L_TEXT, s[2:]))
                        else:
                            raise StoryError("a document line starts with H , N  or is -")
                    else:
                        if not s.startswith("L "):
                            raise StoryError("a short text line starts with L ")
                        check_text(s[2:], SHORT_WIDTH)
                        cur["lines"].append((L_TEXT, s[2:]))
                    continue
                if key in entries:
                    raise StoryError("twice: %r" % (key,))
                entries[key] = cur
            except StoryError as e:
                raise StoryError("%s: %s" % (where, e))
    for e in entries.values():
        if e["kind"] == K_DOC and not 1 <= len(e["lines"]) <= DOC_MAX_LINES:
            raise StoryError("document %d has %d lines (1..%d)" % (e["id"], len(e["lines"]), DOC_MAX_LINES))
        if e["kind"] == K_BRIEF and len(e["lines"]) != 3:
            raise StoryError("briefing %s needs 3 lines" % ARENAS[e["id"]])
        if e["kind"] == K_DEBRIEF and len(e["lines"]) != 2:
            raise StoryError("debrief %d needs 2 lines" % e["id"])
    return [entries[k] for k in sorted(entries)]


def pack(entries):
    pool = bytearray()
    offs = {}

    def put(s):
        if s not in offs:
            offs[s] = len(pool)
            pool.extend(s.encode("ascii") + b"\0")
        return offs[s]
    lines = []
    ent = bytearray()
    for e in entries:
        first = len(lines)
        for kind, text in e["lines"]:
            lines.append((kind, put(text)))
        ent += struct.pack("<BBHHHII", e["kind"], e["id"], first, len(e["lines"]), 0, e["mask"], put(e["title"]))
    if len(pool) >= 1 << 24 or len(lines) >= 1 << 16:
        raise StoryError("too large")
    head_len = 12 + 16 * len(entries) + 4 * len(lines)
    out = struct.pack("<4sHHI", b"OST1", len(entries), len(lines), head_len) + bytes(ent)
    out += b"".join(struct.pack("<B", k) + o.to_bytes(3, "little") for k, o in lines)
    return out + bytes(pool)


def story_bytes():
    """the image of the repo's story texts (what the build stages beside the FIREFIGHT hosts)"""
    return pack(load(DEFAULT_DIR))


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("dir", nargs="?", default=str(Path(__file__).resolve().parent / "outpost_story"))
    ap.add_argument("-o", "--out")
    ap.add_argument("--stats", action="store_true")
    a = ap.parse_args(argv)
    entries = load(a.dir)
    blob = pack(entries)
    if a.out:
        Path(a.out).write_bytes(blob)
    if a.stats or not a.out:
        docs = [e for e in entries if e["kind"] == K_DOC]
        print("%d entries (%d documents, %d lines), %d bytes" % (len(entries), len(docs), sum(len(e["lines"]) for e in entries), len(blob)))
        for e in docs:
            print("  doc %2d %-26s %3d lines" % (e["id"], e["title"], len(e["lines"])))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except StoryError as e:
        print("outpost_story: %s" % e, file=sys.stderr)
        sys.exit(1)
