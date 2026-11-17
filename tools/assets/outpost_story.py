#!/usr/bin/env python3
"""OUTPOST's story texts: the opening, the tie-in, the 27 contracts' reports (a debrief and a diary page each), the ending, the bridge, and the 27 briefings and 27 short debriefs
(docs/plans/OUTPOST_MISSIONS.md 2.1 and 12.3, docs/plans/OUTPOST_STORY_M4.md; the bible and its canon check in <patches>/83_story_opening_draft.md). Halo: DCE DEPARTURE, not OpenCE: OpenCE has
no OUTPOST layer. Original text, 2554, strict canon, no canon person on stage. The sources are tools/assets/outpost_story/*.txt; this tool checks them and packs outpost_story.bin, which
src/outpost_story.h reads.

A source file is a list of lines. `#` starts a comment, a blank line is ignored.
    @doc ID TITLE        a document of the reader (src/outpost_reader.h): ID 0 the opening, 1 to 27 the report of contract ID, 28 THE CONTRACTS (the tie-in), 29 the ending, 30 the disc 2 bridge;
                         TITLE the page's header (<= 24 chars)
    @unlock BIT [BIT..]  the bits of the 27 bit chain mask (contract n = bit n - 1) any of which opens it (none: always readable)
    H text   a heading   N text   a line of text   -   a blank line      (the reader's layout: the credits column, 34 characters at most, {TAG} and {SIR} filled when drawn)
    @brief N             the briefing of contract N (1..27): 2 lines, 38 characters like the chat, then   L text   lines
    @debrief N           the short debrief shown when contract N is first cleared (2 lines)

    outpost_story.py [-o outpost_story.bin] [--stats] [dir]

By language (#344): every text above is a row of blob S in src/lang_en.json (tools/lang_strings.py, story_texts); story_bytes_lang packs the same image with a
translation's rows (src/lang_<code>.json) in its code page, lang_<code>_story.bin on the disc (build_map.py stage_lang_tables). A text with no row stays English;
a translation keeps the placeholders and the pick fields, and the width (34 / 38 / 24 characters).

Image (little endian): "OST2", u16 entries, u16 lines, u32 pool offset; then the entries (16 bytes: kind u8 (0 doc, 1 briefing, 2 debrief), id u8, first line u16, line count u16, u16 0,
unlock mask u32, title offset u32), sorted by (kind, id); then the lines (4 bytes: kind u8 (0 blank, 1 heading, 2 text), text offset u24); then the pool of NUL terminated strings."""
import argparse
import re
import struct
import sys
from pathlib import Path

BIN_NAME = "outpost_story.bin"
DEFAULT_DIR = Path(__file__).resolve().parent / "outpost_story"
DOC_MAX_LINES = 232           # the reader's buffer (src/outpost_story.h OST_MAX_LINES)
DOC_WIDTH = 34                # characters in the reader's column
SHORT_WIDTH = 38              # the chat's width
CONTRACTS = 27               # outpost_chain.h OPC_CONTRACTS
DOC_OPENING = 0
DOC_TIE_IN = 28
DOC_ENDING = 29
DOC_BRIDGE = 30
DOC_MAX_ID = 30
MASK_BITS = CONTRACTS        # the chain mask
K_DOC, K_BRIEF, K_DEBRIEF = 0, 1, 2
L_BLANK, L_HEADING, L_TEXT = 0, 1, 2


class StoryError(Exception):
    pass


def filled_len(text):
    """the length with {TAG} as 4 characters (WWWW is the widest the C test measures) and {SIR} as ma'am"""
    return len(text.replace("{TAG}", "WWWW").replace("{SIR}", "ma'am"))


def check_text(text, width):
    if "|" in text:   # a pick line: four answers (neutral, impressive, inappropriate, banned), one per callsign class; an answer may be empty
        fields = [f.strip() for f in text.split("|")]
        if len(fields) != 4:
            raise StoryError("a pick line needs four answers separated by |, got %d: %r" % (len(fields), text))
        for f in fields:
            if f:
                check_text(f, width)
        return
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
    if re.search(r"\bchief\b", text, re.I) and not re.search(r"\b(the|master) chief\b", text, re.I) and not re.search(r"\bchief['s]", text, re.I) and "CHIEF (SIM)" not in text:   # CHIEF (SIM) is the roster entry's name (the reward)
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
                    if doc > DOC_MAX_ID or len(m.group(2)) > 24:
                        raise StoryError("doc id / title")
                    check_text(m.group(2), 24)
                    cur = {"kind": K_DOC, "id": doc, "title": m.group(2), "mask": 0, "lines": []}
                    key = (K_DOC, doc)
                elif s == "@unlock" or s.startswith("@unlock "):
                    if cur is None or cur["kind"] != K_DOC:
                        raise StoryError("@unlock outside a @doc")
                    for b in s[8:].split():
                        if not b.isdigit() or int(b) >= MASK_BITS:
                            raise StoryError("bad unlock bit %r" % b)
                        cur["mask"] |= 1 << int(b)
                    continue
                elif s.startswith("@brief "):
                    a = s[7:].strip()
                    if not a.isdigit() or not 1 <= int(a) <= CONTRACTS:
                        raise StoryError("@brief needs a contract number 1..%d, got %r" % (CONTRACTS, a))
                    cur = {"kind": K_BRIEF, "id": int(a), "title": "", "mask": 0, "lines": []}
                    key = (K_BRIEF, cur["id"])
                elif s.startswith("@debrief "):
                    a = s[9:].strip()
                    if not a.isdigit() or not 1 <= int(a) <= CONTRACTS:
                        raise StoryError("@debrief needs a contract number 1..%d, got %r" % (CONTRACTS, a))
                    cur = {"kind": K_DEBRIEF, "id": int(a), "title": "", "mask": 0, "lines": []}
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
        if e["kind"] == K_BRIEF and len(e["lines"]) != 2:
            raise StoryError("briefing %d needs 2 lines" % e["id"])
        if e["kind"] == K_DEBRIEF and len(e["lines"]) != 2:
            raise StoryError("debrief %d needs 2 lines" % e["id"])
    return [entries[k] for k in sorted(entries)]


def check_complete(entries):
    """The repo's sources: contracts 1..27 each have a briefing, a debrief and a report (document n, unlocked by bit n - 1) exactly once; documents 0 and 28 to 30 exist."""
    have = {(e["kind"], e["id"]): e for e in entries}
    for n in range(1, CONTRACTS + 1):
        for kind, what in ((K_BRIEF, "briefing"), (K_DEBRIEF, "debrief"), (K_DOC, "report")):
            if (kind, n) not in have:
                raise StoryError("contract %d has no %s" % (n, what))
        if have[(K_DOC, n)]["mask"] != 1 << (n - 1):
            raise StoryError("report %d must unlock with bit %d only" % (n, n - 1))
    for doc, mask in ((DOC_OPENING, 0), (DOC_TIE_IN, 0), (DOC_ENDING, 1 << (CONTRACTS - 1)), (DOC_BRIDGE, 1 << 13)):
        if (K_DOC, doc) not in have:
            raise StoryError("document %d is missing" % doc)
        if have[(K_DOC, doc)]["mask"] != mask:
            raise StoryError("document %d unlock mask %#x, expected %#x" % (doc, have[(K_DOC, doc)]["mask"], mask))


def pack(entries, page="ascii"):
    pool = bytearray()
    offs = {}

    def put(s):
        if s not in offs:
            offs[s] = len(pool)
            pool.extend(s.encode(page) + b"\0")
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
    out = struct.pack("<4sHHI", b"OST2", len(entries), len(lines), head_len) + bytes(ent)
    out += b"".join(struct.pack("<B", k) + o.to_bytes(3, "little") for k, o in lines)
    return out + bytes(pool)


def story_bytes():
    """the image of the repo's story texts (what the build stages beside the FIREFIGHT hosts)"""
    entries = load(DEFAULT_DIR)
    check_complete(entries)
    return pack(entries)


def story_texts(directory=DEFAULT_DIR):
    """#344: the texts a player reads (the titles, the headings and lines, the briefings, the debriefs) once each, in source order: the English keys of blob S"""
    out = {}
    for e in load(directory):
        for t in ([e["title"]] if e["title"] else []) + [t for k, t in e["lines"] if k != L_BLANK]:
            out.setdefault(t, None)
    return list(out)


def check_tr(en, tr, width, page):
    """a translation of one story text: the same placeholders and pick fields (an empty answer stays empty), at most `width` characters filled, every letter in `page`"""
    if "|" in en or "|" in tr:
        a, b = [f.strip() for f in en.split("|")], [f.strip() for f in tr.split("|")]
        if len(a) != len(b) or [not f for f in a] != [not f for f in b]:
            raise StoryError("the pick fields differ: %r -> %r" % (en, tr))
        for x, y in zip(a, b):
            if y:
                check_tr(x, y, width, page)
        return
    if not tr.strip():
        raise StoryError("empty translation of %r" % en)
    if sorted(re.findall(r"\{[A-Z]+\}", en)) != sorted(re.findall(r"\{[A-Z]+\}", tr)):
        raise StoryError("the placeholders differ: %r -> %r" % (en, tr))
    if any(ord(ch) < 0x20 or ch == "\x7f" for ch in tr):
        raise StoryError("a control character in %r" % tr)
    try:
        tr.encode(page)
    except UnicodeEncodeError as e:
        raise StoryError("%r is not in %s: %r" % (tr[e.start:e.end], page, tr)) from None
    if filled_len(tr) > width:
        raise StoryError("%d characters (max %d): %r" % (filled_len(tr), width, tr))


def story_bytes_lang(translation, page, problems=None):
    """#344: the story image with a translation's rows ({"strings": [{"text", "tr", "ctx"?}]}, src/lang_<code>.json) in code page `page`; b"" when no story text has a row.
    A row check_tr refuses raises; with a `problems` list it is kept English there and its reason appended (the stage's warning, never a failed disc)."""
    if page == "ja2":   # F-LANG-JA: 2-byte glyph codes against the fixed byte widths of the story lines (34 / 38 / 24): the reader stays English until a ja story pass (#418)
        if problems is not None:
            problems.append("ja: the OUTPOST story is not translated (2-byte code, byte-width lines): English")
        return b""
    entries = load(DEFAULT_DIR)
    check_complete(entries)
    texts = set(story_texts())
    tr = {r["text"]: r["tr"] for r in translation["strings"] if not r.get("ctx") and r["text"] in texts and r.get("tr")}
    if not tr:
        return b""
    def take(en, width):
        try:
            check_tr(en, tr[en], width, page)
        except StoryError as e:
            if problems is None:
                raise
            problems.append(str(e))
            return en
        return tr[en]
    for e in entries:
        if e["title"] in tr:
            e["title"] = take(e["title"], 24)
        width = DOC_WIDTH if e["kind"] == K_DOC else SHORT_WIDTH
        for i, (k, t) in enumerate(e["lines"]):
            if t in tr:
                e["lines"][i] = (k, take(t, width))
    return pack(entries, page)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("dir", nargs="?", default=str(Path(__file__).resolve().parent / "outpost_story"))
    ap.add_argument("-o", "--out")
    ap.add_argument("--stats", action="store_true")
    a = ap.parse_args(argv)
    entries = load(a.dir)
    if Path(a.dir).resolve() == DEFAULT_DIR.resolve():
        check_complete(entries)   # the repo's sources are the whole story; a test fixture directory is not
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
