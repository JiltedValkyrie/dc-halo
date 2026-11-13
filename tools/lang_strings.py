"""The player-visible text by language (F-LANG-TABLE, src/lang.h, design D: the English literals stay at their sites, the menu sinks translate).

src/lang_en.json is the English list a translator works from: {"strings": [{"text", "files", "ctx"?, "fmt"?, "level"?}]}. "text" is the English (the key),
"files" where it is a literal, "ctx" a context key for one English text with two meanings (the site reads lang_trc(ctx, text)), "fmt" a composed text's
format (the site reads LT(...)), "level" drawn in a level too (the part a level keeps).

  python tools/lang_strings.py extract [--check]   write src/lang_en.json from the literals of FILES (--check: exit 1 when it differs)
  python tools/lang_strings.py lt FILE             wrap the format literals of FILE's snprintf calls in LT(); writes only when restore gives the file back
  python tools/lang_strings.py restore FILE        FILE with LT(x) back to x and the lang.h include dropped (stdout): its English view
  python tools/lang_strings.py bake IN.json OUT [--lang L]    a translation {"lang"?, "strings": [{"text", "ctx"?, "tr"}]} in language L (CODEPAGES; --lang
                                                 or the file's "lang", default pt-br) -> the table lang_use() reads, its texts in L's code page; refuses a hash
                                                    collision, a text the English list has not, a format whose % conversions differ
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JSON = ROOT / "src" / "lang_en.json"
INCLUDE_LINE = '#include "lang.h"'
FILES = ("src/menu.c", "src/menu_draw.c", "src/menu_widgets.c")   # the files whose text reaches the hooked sinks (menu_draw_page, menu_draw_load_error)
LEVEL_FILES = ()   # files drawn only in a level (the HUD, level.c's overlays): every row they hold keeps in a level; the pause's rows: LEVEL_TEXTS
DEFINE = re.compile(r"(?m)^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)[ \t]+(.*)$")   # an object-like macro (a function-like one has "(" at the name)
LIT = re.compile(r'"(?:[^"\\\n]|\\.)*"')
SKIP_CALLS = {"printf", "fprintf", "dbglog", "puts", "perror", "assert", "_Static_assert", "strcmp", "strncmp", "strstr", "strcasecmp", "memcmp",
              "strchr", "strrchr", "fopen", "open", "fs_open", "getenv", "lang_trc"}   # lang_trc: its own rows (CTX_SITE), with the context
CTX_SITE = re.compile(r'\blang_trc\(\s*("(?:[^"\\\n]|\\.)*")\s*,\s*("(?:[^"\\\n]|\\.)*")\s*\)')   # lang_trc("ctx", "text"): one English text, two meanings
# The single-byte code page of each language's texts (the font's glyph row per byte; H3 maps the Cyrillic of CP1251). Not UTF-8: a Russian table is
# 68,930 B in UTF-8, past the 65,536 B blob, and 39,023 B in CP1251. English keys stay Latin-1 (the C literals' bytes).
CODEPAGES = {"en": "latin-1", "pt-br": "latin-1", "ru": "cp1251"}
FORMAT_CALLS = {"snprintf", "sprintf", "vsnprintf", "lang_snprintf"}
CONV = re.compile(r"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcspn%]")
MAGIC = 0x544C4344
KEY_LEVEL = 1
BLOB_MAX = 0x10000   # a table's texts, in all (src/lang.c lang_key_t: u16 offsets)


def c_decode(c):
    """The bytes a C string literal (one or more adjacent pieces) holds."""
    out = bytearray()
    pieces = re.findall(r'"((?:[^"\\\n]|\\.)*)"', c)
    if not pieces or re.sub(r'"((?:[^"\\\n]|\\.)*)"', "", c).strip():
        raise ValueError(f"not a C string literal: {c}")
    simple = {"n": 10, "t": 9, "r": 13, "0": 0, "\\": 92, '"': 34, "'": 39, "a": 7, "b": 8, "f": 12, "v": 11, "?": 63}
    for p in pieces:
        i = 0
        while i < len(p):
            ch = p[i]
            if ch != "\\":
                out += ch.encode("utf-8")
                i += 1
                continue
            e = p[i + 1]
            if e == "x":
                m = re.match(r"[0-9a-fA-F]+", p[i + 2:])
                out.append(int(m.group(0), 16) & 255)
                i += 2 + len(m.group(0))
            elif e in "01234567":
                m = re.match(r"[0-7]{1,3}", p[i + 1:])
                out.append(int(m.group(0), 8) & 255)
                i += 1 + len(m.group(0))
            else:
                out.append(simple[e])
                i += 2
    return bytes(out)


def text_of(c):
    return c_decode(c).decode("latin-1")


def fnv1a(ctx, text):
    """src/lang.c lang_hash: FNV-1a 32 of ctx, 0x1F, text (text alone without ctx), over the Latin-1 bytes the C literal holds."""
    h = 2166136261
    data = (ctx.encode("latin-1") + b"\x1f" if ctx else b"") + text.encode("latin-1")
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def mask(text):
    """Per character: 'c' code, 's' string literal (quotes included), 'k' char literal, 'm' comment, 'p' preprocessor line."""
    m = ["c"] * len(text)
    i, n, line_start = 0, len(text), True
    while i < n:
        ch = text[i]
        if line_start and ch in " \t":
            i += 1
            continue
        if line_start and ch == "#":
            j = i
            while j < n and text[j] != "\n":
                if text.startswith("/*", j):
                    k = text.find("*/", j + 2)
                    j = n if k < 0 else k + 2
                    continue
                j += 2 if text[j] == "\\" else 1
            m[i:j] = "p" * (j - i)
            i, line_start = j, False
            continue
        line_start = ch == "\n"
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            m[i:j] = "m" * (j - i)
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            m[i:j] = "m" * (j - i)
            line_start = False
            i = j
        elif ch in "\"'":
            j = i + 1
            while j < n and text[j] != ch:
                j += 2 if text[j] == "\\" else 1
            m[i:j + 1] = ("s" if ch == '"' else "k") * (j + 1 - i)
            i = j + 1
        else:
            i += 1
    return m


def is_text(t):
    """A literal a player reads: three letters in a row, or a two-letter word alone (ON, OK, NO, LT; "< ON >" a value): Gouache 2026-11-13, ON was missing."""
    return bool(re.search(r"[A-Za-z]{3}", t) or re.fullmatch(r"[<\s]*[A-Za-z]{2}[>\s]*", t))


def enclosing_call(code, pos):
    depth = 0
    for i in range(pos - 1, -1, -1):
        ch = code[i]
        if ch == ")":
            depth += 1
        elif ch == "(":
            if depth == 0:
                m = re.search(r"([A-Za-z_]\w*)\s*$", code[:i])
                return m.group(1) if m else ""
            depth -= 1
        elif ch in ";{}" and depth == 0:
            return ""
    return ""


def literals(text):
    """The player-text candidates of a C source: (start, end, c, text, call) for each literal (adjacent pieces one run) with three letters in a row,
    outside comments and preprocessor lines and not an argument of a printf-family, assert, compare or file call."""
    m = mask(text)
    code = "".join(ch if k == "c" or ch == "\n" else ("\x01" if k == "s" else " ") for ch, k in zip(text, m))
    out, macros = [], {}
    for d in DEFINE.finditer(text):   # #define NAME "..." ["..."] (a list of literals: each one; only literals: NAME joins a run below)
        body, at, pieces, pure = d.group(2), 0, [], True
        while at < len(body):
            if body[at] in " \t,":
                pure = pure and body[at] != ","
                at += 1
                continue
            lit = LIT.match(body, at)
            if not lit:
                break
            pieces.append((d.start(2) + at, d.start(2) + lit.end(), lit.group()))
            at = lit.end()
        rest = body[at:].strip()
        if not pieces or (rest and not rest.startswith(("/*", "//"))):
            continue
        for a, b, c in pieces:
            if is_text(text_of(c)):
                out.append((a, b, c, text_of(c), ""))
        if pure:
            macros[d.group(1)] = "".join(text_of(c) for _, _, c in pieces)
    for lit in LIT.finditer(text):
        a = lit.start()
        if m[a] != "s" or (a and m[a - 1] == "s"):
            continue
        b, t = lit.end(), text_of(lit.group())
        while True:
            j = b
            while j < len(text) and text[j] in " \t\n" and m[j] == "c":
                j += 1
            name = re.match(r"[A-Za-z_]\w*", text[j:])
            if j < len(text) and m[j] == "s" and text[j] == '"':
                nxt = LIT.match(text, j)
                b, t = nxt.end(), t + text_of(nxt.group())
            elif name and name.group() in macros and m[j] == "c":   # "Set up a match. " MP_ALONE_BOTS: one text on screen
                b, t = j + name.end(), t + macros[name.group()]
            else:
                break
        c = text[a:b]
        if not is_text(t):
            continue
        call = enclosing_call(code, a)
        if call in SKIP_CALLS:
            continue
        out.append((a, b, c, t, call))
    return out


def extract(files=FILES, old=None):
    """The English list from the sources; a row's ctx / level kept from the old list."""
    keep = {(r["text"], r.get("ctx")): r for r in (old or [])}
    rows = {}
    for f in files:
        text = (ROOT / f).read_text(encoding="utf-8")
        for _, _, _, t, call in literals(text):
            r = rows.setdefault(t, {"text": t, "files": []})
            if f not in r["files"]:
                r["files"].append(f)
            if (call == "LT" or call in FORMAT_CALLS) and CONV.search(t.replace("%%", "")):   # a format: its translation keeps the conversions
                r["fmt"] = True
        mk = mask(text)
        for site in CTX_SITE.finditer(text):   # lang_trc("ctx", "text"): a row per context, whatever the text's length (a plural "s")
            if mk[site.start()] != "c":
                continue
            ctx, t = text_of(site.group(1)), text_of(site.group(2))
            r = rows.setdefault((t, ctx), {"text": t, "ctx": ctx, "files": []})
            if f not in r["files"]:
                r["files"].append(f)
    for (t, ctx), r in keep.items():   # a context row (lang_trc at its site) or a level mark stays the translator's
        if ctx and (t, ctx) in rows:
            rows[(t, ctx)] = dict(r, files=rows[(t, ctx)]["files"])
        elif ctx and t in rows:
            rows[(t, ctx)] = dict(r, files=rows[t]["files"])
        elif r.get("level") and t in rows:
            rows[t]["level"] = True
    return sorted(rows.values(), key=lambda r: (r["text"], r.get("ctx") or ""))


def load(path=JSON):
    return json.loads(Path(path).read_text(encoding="utf-8"))["strings"]


def dump(rows):
    return "{\n  \"strings\": [\n" + ",\n".join("    " + json.dumps(r, ensure_ascii=False) for r in rows) + "\n  ]\n}\n"


SNPRINTF = re.compile(r"(?<![\w.>])snprintf\(")


def lt(path):
    """FILE with its snprintf calls as lang_snprintf (the format and every %s argument through the table) and the lang.h include."""
    text = Path(path).read_text(encoding="utf-8")
    mk = mask(text)
    edits = [m.start() for m in SNPRINTF.finditer(text) if mk[m.start()] == "c"]
    out, at = [], 0
    for a in edits:
        out += [text[at:a], "lang_"]
        at = a
    out.append(text[at:])
    new = "".join(out)
    if edits and INCLUDE_LINE not in new:
        inc = re.search(r'(?m)^#include "[^"]+"[^\n]*\n', new)   # after the first project include, outside any #if
        new = new[:inc.end()] + INCLUDE_LINE + "\n" + new[inc.end():]
    return new, len(edits)


def restore_text(text, keep_include=False):
    """The English view: lang_snprintf is snprintf, LT(x) is x, the lang.h include line gone unless the base already had it (the source before
    the hooks, byte for byte)."""
    if not keep_include:
        text = text.replace(INCLUDE_LINE + "\n", "", 1)
    text = re.sub(r"\blang_snprintf\(", "snprintf(", text)
    text = CTX_SITE.sub(lambda m: m.group(2), text)   # lang_trc("ctx", "text") -> "text"
    out, i = [], 0
    for m in re.finditer(r"\bLT\(", text):
        if m.start() < i:
            continue
        depth, j = 1, m.end()
        while depth:
            depth += {"(": 1, ")": -1}.get(text[j], 0)
            j += 1
        out.append(text[i:m.start()] + text[m.end():j - 1])
        i = j
    return "".join(out) + text[i:]


def restore(path, keep_include=False):
    return restore_text(Path(path).read_text(encoding="utf-8"), keep_include)


_SOURCE_CACHE = {}


def source(path):
    """The English view of a source file for the tests' text pins (restore: LT() back to the literal). Any file reads as it is when it has no LT."""
    path = Path(path).resolve()
    stamp = path.stat().st_mtime_ns
    hit = _SOURCE_CACHE.get(path)
    if hit and hit[0] == stamp:
        return hit[1]
    raw = path.read_text(encoding="utf-8", errors="replace")
    text = restore_text(raw) if "LT(" in raw or "lang_snprintf(" in raw else raw
    _SOURCE_CACHE[path] = (stamp, text)
    return text


def bake(english, translation, lang=None):
    """The table src/lang.c lang_use() reads: "DCLT", count, blob size, (hash u32, offset u16, flags u8, pad u8) sorted by hash, the texts in the
    language's code page (CODEPAGES: `lang`, else the translation's "lang", else pt-br)."""
    lang = (lang or translation.get("lang") or "pt-br").lower()
    if lang not in CODEPAGES:
        raise ValueError(f"no code page for language {lang!r} (CODEPAGES: {', '.join(CODEPAGES)})")
    page = CODEPAGES[lang]
    en = {(r["text"], r.get("ctx")): r for r in english}
    seen = {}
    for (t, ctx) in en:
        h = fnv1a(ctx, t)
        if h in seen:
            raise ValueError(f"hash collision: {seen[h]!r} and {(t, ctx)!r}: give one a ctx")
        seen[h] = (t, ctx)
    keys, blob = [], bytearray()
    for r in translation["strings"]:
        k = (r["text"], r.get("ctx"))
        if k not in en:
            raise ValueError(f"not in the English list: {k!r}")
        if en[k].get("fmt") and CONV.findall(r["text"]) != CONV.findall(r["tr"]):   # a format only: "100% distance" is text
            raise ValueError(f"{r['text']!r}: the translation's % conversions differ")
        off = len(blob)
        try:
            blob += r["tr"].encode(page) + b"\0"
        except UnicodeEncodeError as e:
            raise ValueError(f"{r['text']!r}: {r['tr'][e.start:e.end]!r} is not in {page} ({lang})") from None
        keys.append((fnv1a(k[1], k[0]), off, KEY_LEVEL if en[k].get("level") else 0))
    keys.sort()
    while len(blob) % 4:
        blob += b"\0"
    if len(blob) > BLOB_MAX:   # the whole blob, not only a start: the offsets are 16 bits
        raise ValueError(f"the texts are {len(blob)} B, past the {BLOB_MAX} B a table holds (16 bit offsets)")
    return struct.pack("<III", MAGIC, len(keys), len(blob)) + b"".join(struct.pack("<IHBB", h, o, f, 0) for h, o, f in keys) + bytes(blob)


def main(argv):
    if len(argv) >= 2 and argv[1] == "extract":
        old = load() if JSON.exists() else []
        want = dump(extract(old=old))
        if "--check" in argv:
            ok = JSON.exists() and JSON.read_text(encoding="utf-8") == want
            print("lang_en.json up to date" if ok else "lang_en.json is stale: python tools/lang_strings.py extract")
            return 0 if ok else 1
        JSON.write_text(want, encoding="utf-8", newline="\n")
        print(f"lang_en.json: {want.count(chr(10)) - 4} texts")
        return 0
    if len(argv) == 3 and argv[1] == "lt":
        path = Path(argv[2])
        old = path.read_text(encoding="utf-8")
        new, n = lt(path)
        if not n:
            print(f"{path.name}: no format to wrap")
            return 0
        if restore_text(new) != old:
            print("restore does not give the file back: nothing written")
            return 1
        path.write_text(new, encoding="utf-8", newline="\n")
        print(f"{path.name}: {n} formats in LT()")
        return 0
    if len(argv) == 3 and argv[1] == "restore":
        sys.stdout.buffer.write(restore(argv[2]).encode("utf-8"))
        return 0
    if len(argv) in (4, 6) and argv[1] == "bake" and (len(argv) == 4 or argv[4] == "--lang"):
        data = bake(load(), json.loads(Path(argv[2]).read_text(encoding="utf-8")), argv[5] if len(argv) == 6 else None)
        Path(argv[3]).write_bytes(data)
        blob = struct.unpack_from("<I", data, 8)[0]
        print(f"{argv[3]}: {len(data)} B, texts {blob} of {BLOB_MAX} B ({BLOB_MAX - blob} B left)")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
