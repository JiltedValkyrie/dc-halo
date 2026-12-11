"""The player-visible text by language (F-LANG-TABLE, src/lang.h, design D: the English literals stay at their sites, the menu sinks translate).

src/lang_en.json is the English list a translator works from: {"strings": [{"text", "files", "ctx"?, "fmt"?, "level"?, "blob"?}]}. "text" is the English (the
key), "files" where it is a literal, "ctx" a context key for one English text with two meanings (the site reads lang_trc(ctx, text)), "fmt" a composed text's
format (the site reads LT(...)), "level" drawn in a level too (the part a level keeps), "blob" the tables it goes in (D2, Lead 2026-11-13; absent: "M"):
M the menu and pause pages (lang_<code>.bin, only while a page is up), H the level's HUD, prompts, controls and map names (lang_<code>_hud.bin, with the
level), F FIREFIGHT (lang_<code>_ff.bin), O OUTPOST (lang_<code>_op.bin) and P MULTIPLAYER (lang_<code>_mp.bin, the match's own words), only in that mode; S the OUTPOST story (tools/assets/outpost_story/*.txt: the
reports, the ending, the briefings and debriefs; #344): never a table, the translated story image lang_<code>_story.bin (outpost_story.py story_bytes_lang)
the STORY pages and the reader open in place of outpost_story.bin. A translator does M and H first, F, O and S last. The
map's tag text is in src/tag_text_en.json (tools/lang_tags.py, from the built maps): its ui\\ rows go in H, a map's in T (<map>/lang_<code>.bin, one
table a map, baked by build_map stage_map); load_all() is both lists, the bake's English.

  python tools/lang_strings.py extract [--check]   write src/lang_en.json from the literals of FILES, BLOB_FILES and SITE_FILES (--check: exit 1 when it differs)
  python tools/lang_strings.py blobs               each blob's keys and English bytes (the cap is per blob)
  python tools/lang_strings.py lt FILE             wrap the format literals of FILE's snprintf calls in LT(); writes only when restore gives the file back
  python tools/lang_strings.py restore FILE        FILE with LT(x) back to x and the lang.h include dropped (stdout): its English view
  python tools/lang_strings.py bake IN.json OUT [--lang L] [--blob B]   a translation {"lang"?, "strings": [{"text", "ctx"?, "blob"?, "tr"}]} in language L (CODEPAGES;
                                                 --lang or the file's "lang", default pt-br) -> the table of blob B (default M) lang_use_blob() reads, its texts in L's
                                                 code page; refuses a hash collision, a text the English list has not, a format whose % conversions differ, a blob
                                                 past 65,536 B
"""
import bisect
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JSON = ROOT / "src" / "lang_en.json"
INCLUDE_LINE = '#include "lang.h"'
FILES = ("src/menu.c", "src/menu_draw.c", "src/menu_widgets.c", "src/net/directory_console_text.h", "src/crossplay_text.h")   # the files whose text reaches the hooked sinks (menu_draw_page, menu_draw_load_error)
LEVEL_FILES = ()   # files drawn only in a level (the HUD, level.c's overlays): every row they hold keeps in a level; the pause's rows: LEVEL_TEXTS
# D2: whole files whose text the level draws (hud.c's text sink and the menu sinks look each one up), and the blobs it goes in. controls.c and map.c are the
# menu's too (the CONTROLS page, the level list). Not here: outpost_names.h, outpost_callsigns.h (names, never translated), level.c (SITE_FILES).
BLOB_FILES = {
    "src/hud_game.c": "H", "src/hud_item_own.h": "P", "src/controls.c": "MH", "src/controls_ui.h": "H", "src/map.c": "MH", "src/musicstream.c": "H", "src/credits_play.c": "H",
    "src/credits_text.c": "H",
    "src/outpost_intro_play.c": "O", "src/outpost_intro_text.c": "O", "src/outpost_talk.c": "O",
    "src/mp_hud.h": "P", "src/mp_carnage.h": "P",   # MULTIPLAYER: the kill feed, state and score lines (mp_hud_text / mp_hud_format) and the CARNAGE REPORT's words (P: a match's own table, beside H)
    "src/mp_gate.h": "P",   # #569: Zanzibar's gate prompt (level.c mp_gate_draw, LH(MP_GATE_PROMPT))
}
FORMAT_FILES = ("src/mp_hud.h", "src/mp_gate.h")   # the table's own templates: each is a format (mp_hud_format walks its %s / %d / %.2f), a translation keeps the conversions
BLOB_GLOBS = (("src/firefight*.h", "F"), ("src/ff_*.h", "F"), ("src/outpost_*.h", "O"))
BLOB_SKIP = ("src/outpost_names.h", "src/outpost_callsigns.h")
SITE_FILES = ("src/level.c",)   # mixed files (debug rows next to prompts): only LH("...") (H), LB("...") (F and O) and the literals of a line marked /* LANG H */ or /* LANG B */
LINE_MARK = re.compile(r"/\*\s*LANG ([HB])\s*\*/")
SITE_CALL = {"LH": "H", "LB": "FO"}
MARK_BLOB = {"H": "H", "B": "FO"}
BLOB_ORDER = "MHTFOSP"
STORY_FILES = "tools/assets/outpost_story"   # #344: the S rows' source (outpost_story.story_texts)
ONLY_CALLS = {"src/credits_text.c": ("H",)}   # the credits: the headers (H("Music")) are text, the names (N(...)) are not
DEV_BEGIN, DEV_END = "LANG DEV BEGIN", "LANG DEV END"   # a comment pair around dev-image rows (DEBUG, COMPARE, TOOLS, test-image rows): never in a table
C_WORDS = {"return", "case", "else", "do", "sizeof", "goto"}   # a word a literal may follow that is not a macro
DEFINE = re.compile(r"(?m)^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)[ \t]+(.*)$")   # an object-like macro (a function-like one has "(" at the name)
LIT = re.compile(r'"(?:[^"\\\n]|\\.)*"')
SKIP_CALLS = {"printf", "fprintf", "dbglog", "puts", "perror", "assert", "_Static_assert", "strcmp", "strncmp", "strstr", "strcasecmp", "memcmp",
              "strchr", "strrchr", "fopen", "open", "fs_open", "getenv", "lang_trc", "dbgio_printf", "map_file", "find_tag",
              "menu_net_host_refused"}   # lang_trc: its own rows (CTX_SITE); menu_net_host_refused: a serial row's why-word (#483)
NOT_TEXT = re.compile(r"\\|(?<! )\|(?! )|^/|%s/|\.(?:bin|pak|dcm|txt|wav|adp)$|^_|^[a-z0-9]+_[a-z0-9_]*$|^[a-z0-9_]+\.[a-z]+$|ABCDEFGHIJ")   # a tag path (levels\a10\...), a
# chat matcher list (music|songs|...), a disc path or file name, a tag identifier (a50_hangar, _shielded), an alphabet: the code reads them, nobody does
MARK = r"/\*[ \t]*LANG (?:DEV (?:BEGIN|END)\b[^*]*|[HB][ \t]*)\*/"   # a D2 marker comment (restore drops it)
MARK_LINE = re.compile(r"(?m)^[ \t]*" + MARK + r"[ \t]*\r?\n")
MARK_INLINE = re.compile(r"[ \t]*" + MARK)
_LL, _ARG = r'L[HB]\("(?:[^"\\]|\\.)*"\)', r"[\w>.\[\]-]+"
WHOLE_SITE = re.compile(r"(snprintf\(\s*" + _ARG + r"\s*,\s*sizeof\s*\(?" + _ARG + r"\)?\s*,\s*)\"%s\", ((?:[^,;()?]+\?\s*)?" + _LL + r"(?:\s*:\s*" + _LL + r")?)(\s*\);)")
CTX_SITE = re.compile(r'\blang_trc\(\s*("(?:[^"\\\n]|\\.)*")\s*,\s*("(?:[^"\\\n]|\\.)*")\s*\)')   # lang_trc("ctx", "text"): one English text, two meanings
# The single-byte code page of each language's texts (the font's glyph row per byte; H3 maps the Cyrillic of CP1251). Not UTF-8: a Russian table is
# 68,930 B in UTF-8, past the 65,536 B blob, and 39,023 B in CP1251. English keys stay Latin-1 (the C literals' bytes).
def disabled_codes():
    """The language codes switched off by src/lang.h LANG_DISABLED_MASK (2026-11-17: Greek and Japanese garbled on hardware): no stage, no disc check for them.
    DCE_LANG_ALL=1 in the environment (#431, the Makefile's LANG_ALL: the same single flag): none, every language staged. Staging only, never a bake input.
    The objects' gate (Parity): a gdrom build never takes it (Makefile DISC_GATE 1; here disc_profile.play_mode gdrom), tools/release_build.py drops it for a release candidate."""
    import os
    if os.environ.get("DCE_LANG_ALL") == "1":
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import disc_profile
        if disc_profile.play_mode(ROOT) != "gdrom":
            return set()
    text =(ROOT / "src" / "lang.h").read_text(encoding="utf-8")
    m = re.search(r"#define LANG_DISABLED_MASK \((.*)\)", text)
    names = {"LANG_PT_BR": "pt", "LANG_RU": "ru", "LANG_FR": "fr", "LANG_IT": "it", "LANG_DE": "de", "LANG_JA": "ja", "LANG_EL": "el"}
    return {names[n] for n in re.findall(r"LANG_[A-Z_]+", m.group(1)) if n in names} if m else set()


CODEPAGES = {"en": "latin-1", "pt-br": "latin-1", "ru": "cp1251", "fr": "latin-1", "it": "latin-1", "de": "latin-1", "ja": "ja2", "el": "cp1253"}
# ja2 (F-LANG-JA, #418): ASCII stays one byte; every other character is two bytes 0x80|(g >> 7), 0x80|(g & 0x7F), g = its index in the language's glyph list
# (ja_charset: every non-ASCII character of the whole file, sorted by code point; the font pak holds the glyphs in the same order). Both bytes are >= 0x80: no NUL,
# no ASCII, a lead byte is told from a trail byte only by position. 14 bits = 16,384 glyphs. 2 B a character: the table is about the English size, UTF-8 would be 1.4x.
JA_NAME_CHARS = "日本語英ポルトガロシアフ、。！？」ー・「ランスイタリドツギャ"   # #431: glyph ids 0..29 of every ja charset: 0..2 and 3..11 and 20..29 the letters of src/lang.c lang_name's ja row (the language names in Japanese), 12..19 the fixed punctuation (src/subtitles.c kinsoku); convert_fonts.py JA_NAME_CHARS: same string


JA_FALLBACK = Path(__file__).resolve().parent / "assets" / "ja_fallback_readings.json"   # the words that carry a kanji outside the Joyo list, and how they are written instead
_JA_FORMS = []


def _ja_forms():
    """(old, new) of every form of JA_FALLBACK, the longest old text first (a text that contains another is swapped whole)."""
    if not _JA_FORMS:
        forms = json.loads(JA_FALLBACK.read_text(encoding="utf-8"))["forms"]
        _JA_FORMS.extend(sorted(((f["old"], f["new"]) for f in forms), key=lambda p: -len(p[0])))
    return _JA_FORMS


def ja_fold(text):
    """A ja text (a subtitle, a speaker, a menu, HUD or tag row) with its words that carry a kanji outside the Joyo list written as the fallback says (the kana, or the kanji
    word with that one kanji in kana). Every ja string goes through it before it is encoded, so no table, pak or glyph file holds such a kanji."""
    for src, dst in _ja_forms():
        text = text.replace(src, dst)
    return text


def ja_subtitle_text():
    """Every ja subtitle text and speaker of assets_editable/subtitles/ja/*.json (the characters the subtitle blobs and the per-map glyph files use: one charset for the table,
    the pak and the blobs)."""
    import json
    out = []
    for f in sorted((Path(__file__).resolve().parent.parent / "assets_editable" / "subtitles" / "ja").glob("*.json")):
        for r in json.loads(f.read_text(encoding="utf-8")):
            out += [ja_fold(r.get("ja") or ""), ja_fold(r.get("speaker_ja") or "")]
    return out


def ja_level_text(map_name):
    """The ja texts a gameplay level draws with the pool besides its subtitles: the H table (HUD, prompts, map names) and the T table of `map_name` (tag text). The map's
    glyph file (tools/assets/convert_subtitles.py ja_glyph_file) holds their characters too."""
    import json
    root = Path(__file__).resolve().parent.parent
    en = {(r["text"], r.get("ctx")): r for r in json.loads((root / "src" / "lang_en.json").read_text(encoding="utf-8"))["strings"]}
    for r in json.loads((root / "src" / "tag_text_en.json").read_text(encoding="utf-8"))["strings"]:
        en.setdefault((r["text"], r.get("ctx")), r)
    out = []
    for r in json.loads((root / "src" / "lang_ja.json").read_text(encoding="utf-8"))["strings"]:
        e = en.get((r["text"], r.get("ctx")))
        if e and ("H" in blob_of(e) or ("T" in blob_of(e) and map_name in e.get("maps", ()))):
            out.append(ja_fold(r["tr"]))
    return out


def ja_charset(translation, extra=()):
    """The ja glyph list: JA_NAME_CHARS first (ids 0..29), then every other non-ASCII character of the translation rows and `extra` texts, sorted by code point."""
    rest = {ch for r in translation["strings"] for ch in ja_fold(r["tr"]) if ord(ch) > 126} | {ch for t in extra for ch in t if ord(ch) > 126}
    return list(JA_NAME_CHARS) + sorted(rest - set(JA_NAME_CHARS))


def encode_ja(text, charset):
    index = {ch: i for i, ch in enumerate(charset)}
    out = bytearray()
    for ch in text:
        if ord(ch) <= 126:
            out.append(ord(ch))
        else:
            g = index[ch]
            out += bytes((0x80 | (g >> 7), 0x80 | (g & 0x7F)))
    return bytes(out)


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
    return bool(re.search(r"[A-Za-z]{3}|[A-Za-z]{2}'[A-Za-z]{2}", t) or re.fullmatch(r"[<\s]*[A-Za-z]{2}[>\s]*", t)   # O2: ma'am
                or re.fullmatch(r"\d+(?:st|nd|rd|th)", t)   # MP place ordinal "1st" .. "16th" (mp_hud.h: an argument of the place lines)
                or re.fullmatch(r"%s is it\.", t))   # MP: the tag line "%s is it." (mp_hud.h: the king / oddball holder)


def enclosing_call(code, pos):
    depth = 0
    for i in range(pos - 1, -1, -1):
        ch = code[i]
        if ch == ")":
            depth += 1
        elif ch == "(":
            if depth == 0:
                j = i
                while j > 0 and code[j - 1] in " \t\n":
                    j -= 1
                k = j
                while k > 0 and (code[k - 1].isalnum() or code[k - 1] == "_"):
                    k -= 1
                name = code[k:j]
                return name if name and not name[0].isdigit() else ""
            depth -= 1
        elif ch in ";{}" and depth == 0:
            return ""
    return ""


def text_macros(text):
    """{NAME: text} of the #define NAME "..." ["..."] of a source (literals only)."""
    out = {}
    for d in DEFINE.finditer(text):
        body = re.sub(r"/\*.*?\*/|//.*", "", d.group(2)).strip()
        pieces = LIT.findall(body)
        if pieces and not LIT.sub("", body).strip():
            out[d.group(1)] = "".join(text_of(c) for c in pieces)
    return out


_HEADER_MACROS = {}


def header_macros():
    """The text macros of every src/*.h: a file's run may end in a header's macro ("John" MW_HARD_SPACE_S "Brooks.")."""
    if not _HEADER_MACROS:
        for h in sorted((ROOT / "src").glob("*.h")):
            _HEADER_MACROS.update(text_macros(h.read_text(encoding="utf-8", errors="replace")))
    return _HEADER_MACROS


def literals(text):
    """The player-text candidates of a C source: (start, end, c, text, call) for each literal (adjacent pieces one run) with three letters in a row,
    outside comments and preprocessor lines and not an argument of a printf-family, assert, compare or file call."""
    m = mask(text)
    code = "".join(ch if k == "c" or ch == "\n" else ("\x01" if k == "s" else " ") for ch, k in zip(text, m))
    out, macros = [], dict(header_macros())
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
        k = a - 1
        while k >= 0 and text[k] in " \t\n" and m[k] == "c":
            k -= 1
        if m[a] != "s" or (k >= 0 and m[k] == "s"):   # a later piece of "Madrigal D\xe9" "but": the run above has it
            continue
        b, t = lit.end(), text_of(lit.group())
        i = k + 1
        while i > 0 and (text[i - 1].isalnum() or text[i - 1] == "_") and m[i - 1] == "c":
            i -= 1
        before = text[i:k + 1]
        if before and not before[0].isdigit() and before not in C_WORDS:   # NAME "piece": a macro's run (FF_FL_HUM " needler": a tag path)
            q = i - 1
            while q >= 0 and text[q] in " \t\n" and m[q] == "c":
                q -= 1
            if before not in macros or (q >= 0 and m[q] == "s"):   # a tag path's piece, or the run of the literal before the macro has it
                continue
            a, t = i, macros[before] + t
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


def dev_spans(text):
    """The [begin, end) spans between a LANG DEV BEGIN and its LANG DEV END comment."""
    spans, at = [], 0
    while True:
        a = text.find(DEV_BEGIN, at)
        if a < 0:
            return spans
        b = text.find(DEV_END, a)
        b = len(text) if b < 0 else b
        spans.append((a, b))
        at = b + 1


def blob_files():
    """{file: blobs} of every file the list reads: FILES (M), BLOB_FILES, BLOB_GLOBS, SITE_FILES (their sites say the blob)."""
    out = {f: "M" for f in FILES}
    for pattern, blob in BLOB_GLOBS:
        for p in sorted(ROOT.glob(pattern)):
            f = p.relative_to(ROOT).as_posix()
            if f not in BLOB_SKIP:
                out.setdefault(f, blob)
    out.update(BLOB_FILES)
    for f in SITE_FILES:
        out[f] = ""
    return out


def blob_join(a, b):
    return "".join(sorted(set(a) | set(b), key=BLOB_ORDER.index))


def extract(files=None, old=None):
    """The English list from the sources; a row's ctx / level kept from the old list."""
    keep = {(r["text"], r.get("ctx")): r for r in (old or [])}
    rows = {}
    for f, blob in (blob_files() if files is None else {x: "M" for x in files}).items():
        text = (ROOT / f).read_text(encoding="utf-8")
        dev = dev_spans(text)
        line_blob, nl = {}, [i for i, ch in enumerate(text) if ch == "\n"]
        if f in SITE_FILES:
            mk = mask(text)
            for mark in LINE_MARK.finditer(text):
                if mk[mark.start()] == "m":
                    line_blob[bisect.bisect_left(nl, mark.start())] = MARK_BLOB[mark.group(1)]
        for a, _, _, t, call in literals(text):
            if any(x <= a < y for x, y in dev) or (blob != "M" and NOT_TEXT.search(t)):
                continue
            if f in SITE_FILES:
                site_blob = SITE_CALL.get(call) or line_blob.get(bisect.bisect_left(nl, a))
                if not site_blob:
                    continue
            elif f in ONLY_CALLS and call not in ONLY_CALLS[f]:
                continue
            else:
                site_blob = blob
            r = rows.setdefault(t, {"text": t, "files": []})
            if f not in r["files"]:
                r["files"].append(f)
            r["blob"] = blob_join(r.get("blob", ""), site_blob)
            if (call in ("LT", "LH", "LB", "LA") or call in FORMAT_CALLS or f in FORMAT_FILES) and CONV.search(t.replace("%%", "")):   # a format: its translation keeps the conversions
                r["fmt"] = True
        mk = mask(text)
        for site in CTX_SITE.finditer(text):   # lang_trc("ctx", "text"): a row per context, whatever the text's length (a plural "s")
            if mk[site.start()] != "c":
                continue
            ctx, t = text_of(site.group(1)), text_of(site.group(2))
            r = rows.setdefault((t, ctx), {"text": t, "ctx": ctx, "files": []})
            if f not in r["files"]:
                r["files"].append(f)
            r["blob"] = blob_join(r.get("blob", ""), blob or "H")
    if files is None:   # #344: the OUTPOST story's texts, blob S (the translated image, never a table)
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import outpost_story
        for t in outpost_story.story_texts():
            r = rows.setdefault(t, {"text": t, "files": []})
            if STORY_FILES not in r["files"]:
                r["files"].append(STORY_FILES)
            r["blob"] = blob_join(r.get("blob", ""), "S")
    for r in rows.values():   # "M" alone is the default: the menu's rows read as they did
        if r.get("blob") == "M":
            del r["blob"]
    for (t, ctx), r in keep.items():   # a context row (lang_trc at its site) or a level mark stays the translator's
        if ctx and (t, ctx) in rows:
            rows[(t, ctx)] = dict({k: v for k, v in r.items() if k != "blob"}, files=rows[(t, ctx)]["files"], **({"blob": rows[(t, ctx)]["blob"]} if "blob" in rows[(t, ctx)] else {}))
        elif ctx and t in rows:
            rows[(t, ctx)] = dict({k: v for k, v in r.items() if k != "blob"}, files=rows[t]["files"], **({"blob": rows[t]["blob"]} if "blob" in rows[t] else {}))
        elif r.get("level") and t in rows:
            rows[t]["level"] = True
    return sorted(rows.values(), key=lambda r: (r["text"], r.get("ctx") or ""))


def load(path=JSON):
    return json.loads(Path(path).read_text(encoding="utf-8"))["strings"]


TAGS = ROOT / "src" / "tag_text_en.json"   # D2 T: the maps' tag text (tools/lang_tags.py from the built tags): H rows (ui\ tags) and T rows (a map's)
TOKEN = re.compile(r"%[a-z-]+")   # a help row's control tokens (src/hud_help.c hud_help_expand_text)


def load_all(path=JSON, tags=TAGS):
    """The bake's English list: src/lang_en.json and the tag rows ({"text", "blob", "maps"?, "kind", "fmt"?}); a tag text the code also has: one row, both
    tables (blob_join)."""
    rows = [dict(r) for r in load(path)]
    by = {(r["text"], r.get("ctx")): r for r in rows}
    for t in json.loads(Path(tags).read_text(encoding="utf-8"))["strings"] if Path(tags).is_file() else ():
        r = by.get((t["text"], None))
        if r is None:
            r = by[(t["text"], None)] = dict(t)
            rows.append(r)
            continue
        r["blob"] = blob_join(blob_of(r), t["blob"])
        for k in ("maps", "kind", "fmt"):
            if k in t:
                r[k] = t[k]
    return rows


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
    text = MARK_INLINE.sub("", MARK_LINE.sub("", text))
    text = WHOLE_SITE.sub(lambda m: m.group(1) + m.group(2) + m.group(3), text)   # snprintf(b, n, "%s", LB("TEXT")): the format was the text
    text = CTX_SITE.sub(lambda m: m.group(2), text)   # lang_trc("ctx", "text") -> "text"
    out, i = [], 0
    for m in re.finditer(r"\bL[THBA]\(", text):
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
    text = restore_text(raw) if re.search(r"\bL[THBA]\(|lang_snprintf\(|LANG (?:DEV|[HB] )", raw) else raw
    _SOURCE_CACHE[path] = (stamp, text)
    return text


def blob_of(row):
    return row.get("blob", "M")


def bake(english, translation, lang=None, blob="M", map_name=None):
    """The table src/lang.c lang_use_blob() reads: "DCLT", count, blob size, (hash u32, offset u16, flags u8, pad u8) sorted by hash, the texts in the
    language's code page (CODEPAGES: `lang`, else the translation's "lang", else pt-br). Only the rows of `blob` (M, H, T, F, O; None: every row), for T only
    the rows of `map_name`; none: b"" (no file)."""
    lang = (lang or translation.get("lang") or "pt-br").lower()
    if lang not in CODEPAGES:
        raise ValueError(f"no code page for language {lang!r} (CODEPAGES: {', '.join(CODEPAGES)})")
    page = CODEPAGES[lang]
    charset = ja_charset(translation, ja_subtitle_text()) if page == "ja2" else None
    en = {(r["text"], r.get("ctx")): r for r in english}
    seen = {}
    for (t, ctx) in en:
        h = fnv1a(ctx, t)
        if h in seen:
            raise ValueError(f"hash collision: {seen[h]!r} and {(t, ctx)!r}: give one a ctx")
        seen[h] = (t, ctx)
    keys, texts = [], bytearray()
    own = {(r["text"], r.get("ctx")) for r in translation["strings"] if blob and r.get("blob") == blob}   # O2: a table's own text for an English text
    for r in translation["strings"]:
        k = (r["text"], r.get("ctx"))
        if k not in en:
            raise ValueError(f"not in the English list: {k!r}")
        if r.get("blob") and (len(r["blob"]) != 1 or r["blob"] not in blob_of(en[k])):
            raise ValueError(f"{k!r}: \"blob\" {r['blob']!r} is not one of its tables ({blob_of(en[k])})")
        if blob and blob not in blob_of(en[k]):
            continue
        if r.get("blob") != blob and (r.get("blob") or k in own):   # another table's own text; or the plain row where this table has its own
            continue
        if blob == "T" and map_name not in en[k].get("maps", ()):
            continue
        if en[k].get("kind") == "help" and sorted(TOKEN.findall(r["text"])) != sorted(TOKEN.findall(r["tr"])):
            raise ValueError(f"{r['text'][:60]!r}: the translation's %name control tokens differ")
        if en[k].get("fmt") and CONV.findall(r["text"]) != CONV.findall(r["tr"]):   # a format only: "100% distance" is text
            raise ValueError(f"{r['text']!r}: the translation's % conversions differ")
        off = len(texts)
        try:
            texts += (encode_ja(ja_fold(r["tr"]), charset) if charset is not None else r["tr"].encode(page)) + b"\0"
        except UnicodeEncodeError as e:
            raise ValueError(f"{r['text']!r}: {r['tr'][e.start:e.end]!r} is not in {page} ({lang})") from None
        keys.append((fnv1a(k[1], k[0]), off, KEY_LEVEL if en[k].get("level") else 0))
    if not keys and blob != "M":   # a level table with no row yet: no file (the menu's table is always one: lang_probe offers by it)
        return b""
    keys.sort()
    while len(texts) % 4:
        texts += b"\0"
    if len(texts) > BLOB_MAX:   # the whole blob, not only a start: the offsets are 16 bits
        raise ValueError(f"blob {blob}: the texts are {len(texts)} B, past the {BLOB_MAX} B a table holds (16 bit offsets)")
    return struct.pack("<III", MAGIC, len(keys), len(texts)) + b"".join(struct.pack("<IHBB", h, o, f, 0) for h, o, f in keys) + bytes(texts)


def blob_sizes(rows):
    """{blob: (keys, English bytes with the NULs)}: what each table holds when every row is translated as long as the English."""
    out = {}
    for r in rows:
        for b in blob_of(r):
            k, n = out.get(b, (0, 0))
            out[b] = (k + 1, n + len(r["text"].encode("latin-1")) + 1)
    return out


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
    if len(argv) == 2 and argv[1] == "blobs":
        for b, (k, n) in sorted(blob_sizes(load_all()).items(), key=lambda x: BLOB_ORDER.index(x[0])):
            print(f"{b}: {k} keys, {n} B English of {BLOB_MAX} B")
        return 0
    if len(argv) >= 4 and argv[1] == "bake":
        opts = dict(zip(argv[4::2], argv[5::2]))
        if len(argv) % 2 or set(opts) - {"--lang", "--blob", "--map"}:
            print(__doc__)
            return 2
        data = bake(load_all(), json.loads(Path(argv[2]).read_text(encoding="utf-8")), opts.get("--lang"), opts.get("--blob", "M"), opts.get("--map"))
        Path(argv[3]).write_bytes(data)
        texts = struct.unpack_from("<I", data, 8)[0] if data else 0
        print(f"{argv[3]}: {len(data)} B, texts {texts} of {BLOB_MAX} B ({BLOB_MAX - texts} B left)")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
