#!/usr/bin/env python3
"""OUTPOST callsign rules (Halo: DCE DEPARTURE, not OpenCE): tools/assets/outpost_lists/outpost.json as the C tables src/outpost_callsigns.h (generated; the test checks the two agree).

The JSON is the author's own list and is not strict JSON. Under "user_tags" = { ... } each category is `"name" = [ ... ]` with one quoted entry per line (commas optional); `"neutral" = []` is empty.
  banned         a callsign with one of these inside it is refused: "Callsign not allowed"; the opening uses the banned lines (and LOSR)
  reserved       a whole callsign that is refused (the story volunteers, the recruits, LOSR); the opening uses the banned lines
  inappropriate  allowed; the opening uses the "Are you serious?" lines (a word inside the callsign)
  impressive     allowed; the opening uses the "Impressive!" lines (the whole callsign)
  really         allowed; the opening uses the neutral lines (the whole callsign)
  neutral        everything else
The "responses" block of that file is the opening's text: it is kept in tools/assets/outpost_story/00_opening.txt (the story source), not read here.
Matching is on the callsign with its hyphens dropped, in upper case.

  python tools/assets/outpost_lists.py           # write src/outpost_callsigns.h
  python tools/assets/outpost_lists.py --check   # exit 1 when the header is not the list's
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "tools" / "assets" / "outpost_lists" / "outpost.json"
HEADER = ROOT / "src" / "outpost_callsigns.h"

# category -> (C table, match: "word" = inside the callsign, "whole" = the whole callsign)
CATEGORIES = {
    "banned": ("oc_banned", "word"),
    "reserved": ("oc_reserved", "whole"),
    "inappropriate": ("oc_questionable", "word"),
    "impressive": ("oc_impressive", "whole"),
    "really": ("oc_really", "whole"),
    "neutral": (None, None),
}
TOP = re.compile(r'^"(\w+)"\s*=\s*\{\s*$')
LIST_OPEN = re.compile(r'^"(\w+)"\s*=\s*\[(.*)$')
ENTRY = re.compile(r'^"([^"]*)"\s*,?\s*$')
CALLSIGN = re.compile(r"^[A-Z0-9]{1,8}$")   # a reserved name is a roster or walk-in callsign (up to 8 letters); a profile callsign is 4 at most, so a longer entry never matches one


class ListError(Exception):
    pass


def norm(s: str) -> str:
    """the matching form: upper case, hyphens dropped"""
    return s.upper().replace("-", "")


def load(path: Path = LIST) -> dict[str, list[str]]:
    lists: dict[str, list[str]] = {k: [] for k in CATEGORIES}
    # Preserve author order in generated tables while deduplicating in constant time.
    seen: dict[str, set[str]] = {k: set() for k in CATEGORIES}
    section = None   # the top level key: user_tags, responses
    current = None   # the category inside user_tags
    for no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        s = raw.strip()
        if not s or s.startswith("#"):
            continue
        if section is None:
            m = TOP.match(s)
            if not m:
                raise ListError(f"{path.name}:{no}: expected a top level section, got '{s}'")
            section = m.group(1)
            continue
        if section == "responses":   # the opening's lines: read from 00_opening.txt
            if s == "}":
                section = None
            continue
        if s == "}":
            section = None
            current = None
            continue
        if current is not None:
            if s.startswith("]"):
                current = None
                continue
            m = ENTRY.match(s)
            if m:
                word = norm(m.group(1))
                if word:
                    if not CALLSIGN.match(word):
                        raise ListError(f"{path.name}:{no}: '{m.group(1)}' is not A-Z 0-9 (hyphens aside)")
                    if word not in seen[current]:
                        seen[current].add(word)
                        lists[current].append(word)
                continue
            raise ListError(f"{path.name}:{no}: cannot read '{s}'")
        m = LIST_OPEN.match(s)
        if m:
            name = m.group(1)
            if name not in CATEGORIES:
                raise ListError(f"{path.name}:{no}: unknown category '{name}'")
            current = None if "]" in m.group(2) else name   # `[]` opens and closes on one line; `[ comment` stays open
            continue
        if section == "user_tags" and s.startswith('"') and s.endswith("{"):
            raise ListError(f"{path.name}:{no}: unknown section '{s}'")
        raise ListError(f"{path.name}:{no}: cannot read '{s}'")
    return lists


def header(lists: dict[str, list[str]]) -> str:
    def c(s: str) -> str:
        return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

    def table(name: str, words: list[str]) -> str:
        body = ", ".join(c(w) for w in words) if words else "NULL"   # an empty list still has a legal initialiser
        return f"static const char *const {name}[] = {{ {body} }};\nstatic const unsigned {name}_n = {len(words)};\n"

    tables = "".join(table(CATEGORIES[k][0], lists[k]) for k in CATEGORIES if CATEGORIES[k][0])
    return (
        "/* GENERATED by tools/assets/outpost_lists.py from tools/assets/outpost_lists/outpost.json: do not edit, run the tool.\n"
        " * The callsign rules of the OUTPOST profile (Halo: DCE DEPARTURE, not OpenCE). Matching is on the callsign with its hyphens dropped, upper case.\n"
        " * banned and reserved: refused (the profile says so); inappropriate, impressive, really: allowed, the opening answers them differently (oc_response).\n"
        " * oc_label: what the other characters see for a callsign that is refused (LOSR), a beauty label only: the saved callsign is never changed. */\n"
        "#ifndef DCE_OUTPOST_CALLSIGNS_H\n"
        "#define DCE_OUTPOST_CALLSIGNS_H\n\n"
        "#include <stddef.h>\n"
        "#include <string.h>\n\n"
        "enum { OC_CLEAN, OC_IMPRESSIVE, OC_REALLY, OC_QUESTIONABLE, OC_BANNED, OC_RESERVED };\n"
        "#define OC_RESPONSES 4   /* the opening's pick lines: 0 neutral (and really), 1 impressive, 2 inappropriate, 3 banned or reserved */\n"
        '#define OC_LABEL "LOSR"\n\n'
        "/* The game keeps one copy of the tables and of oc_class (src/outpost_callsigns.c, which\n"
        "   defines OC_DEFINE); a host test, one file, gets its own. */\n"
        "#if defined(_arch_dreamcast) && !defined(OC_DEFINE)\n"
        "int oc_class(const char *tag);\n"
        "#else\n"
        "#ifdef OC_DEFINE\n"
        "#define OC_CLASS_LINK\n"
        "#else\n"
        "#define OC_CLASS_LINK static inline\n"
        "#endif\n\n"
        + tables
        + "\n"
        "/* the callsign as the matching sees it: upper case, hyphens dropped, into out (cap bytes, always terminated) */\n"
        "static inline void oc_norm(const char *tag, char *out, size_t cap) {\n"
        "    size_t n = 0;\n"
        "    if (!cap) return;\n"
        "    for (; tag && *tag && n + 1 < cap; tag++) {\n"
        "        char ch = *tag;\n"
        "        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);\n"
        "        if (ch != '-') out[n++] = ch;\n"
        "    }\n"
        "    out[n] = 0;\n"
        "}\n\n"
        "/* the class of a callsign, most serious first: banned (a word inside it), reserved (the whole callsign), inappropriate (a word inside it), impressive, really, else clean */\n"
        "OC_CLASS_LINK int oc_class(const char *tag) {\n"
        "    char n[8];\n"
        "    oc_norm(tag, n, sizeof(n));\n"
        "    for (unsigned i = 0; i < oc_banned_n; i++) if (strstr(n, oc_banned[i])) return OC_BANNED;\n"
        "    for (unsigned i = 0; i < oc_reserved_n; i++) if (!strcmp(n, oc_reserved[i])) return OC_RESERVED;\n"
        "    for (unsigned i = 0; i < oc_questionable_n; i++) if (strstr(n, oc_questionable[i])) return OC_QUESTIONABLE;\n"
        "    for (unsigned i = 0; i < oc_impressive_n; i++) if (!strcmp(n, oc_impressive[i])) return OC_IMPRESSIVE;\n"
        "    for (unsigned i = 0; i < oc_really_n; i++) if (!strcmp(n, oc_really[i])) return OC_REALLY;\n"
        "    return OC_CLEAN;\n"
        "}\n"
        "#endif\n\n"
        "/* a callsign the profile keeps: not banned, not reserved */\n"
        "static inline int oc_allowed(const char *tag) { return oc_class(tag) <= OC_QUESTIONABLE; }\n\n"
        "/* which of the opening's answers this callsign gets (OC_RESPONSES): 0 neutral, 1 impressive, 2 inappropriate, 3 banned or reserved */\n"
        "static inline int oc_response(const char *tag) {\n"
        "    const int c = oc_class(tag);\n"
        "    return c >= OC_BANNED ? 3 : c == OC_QUESTIONABLE ? 2 : c == OC_IMPRESSIVE ? 1 : 0;\n"
        "}\n\n"
        "/* the callsign the other characters see: LOSR for a refused one (a byte edited save), else the callsign itself */\n"
        "static inline const char *oc_label(const char *tag) { return oc_class(tag) >= OC_BANNED ? OC_LABEL : tag; }\n\n"
        "#endif\n"
    )


def main(argv: list[str]) -> int:
    try:
        text = header(load())
    except ListError as e:
        print(f"outpost_lists: {e}", file=sys.stderr)
        return 1
    if "--check" in argv:
        if not HEADER.exists() or HEADER.read_text(encoding="utf-8") != text:
            print(f"outpost_lists: {HEADER.name} is not {LIST.name}'s; run tools/assets/outpost_lists.py", file=sys.stderr)
            return 1
        return 0
    HEADER.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {HEADER}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
