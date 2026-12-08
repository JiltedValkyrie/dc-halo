#!/usr/bin/env python3
"""DCSB: the baked subtitle blob of one map and one language (prototype, docs/archive/feature/SUBTITLE_BLOB.md; Junior, 2026-11-13, revised the same day: one entry per clip PERMUTATION, the
pool in the language's single byte code page, the header language = src/lang.h lang_t).

TEXT ONLY: a line, the clip permutation it belongs to, its speaker. No audio, no font data. src/dialogue.c plays a dialogue sound by its u16 tag index and then picks one of its (up to 32)
permutations at random; the game looks the line up by (tag, permutation) the moment the permutation starts (bsearch over the entries), shows it for the clip's own length (hold 0) or for
hold * 10 ms, and draws it with the language's font, which maps by byte.

  header 16 B : 'DCSB' | u8 version (1) | u8 language (lang_t: 0 EN, 1 PT_BR, 2 RU) | u16 count | u16 speakers | u16 0 | u32 pool_size
  speakers    : speakers x u16, the offset of each speaker's name in the pool
  entries     : count x 8 B, SORTED by (clip, perm), one per clip permutation:
                u16 clip (the sound tag index of the map) | u8 perm (the permutation's order among that tag's entries of dialogue_index.bin, 0..31) | u8 speaker (index into the speaker
                table, 255 none) | u16 text offset | u16 hold (10 ms; 0 = the clip's length). A line break is one LF in the text.
  pool        : NUL terminated strings in the language's single byte code page (Latin-1 for EN and PT_BR, CP1251 for RU), speaker names first; every text offset below 65,536

A baked blob holds only what the localisation step gave the bake; this module knows nothing about where the text came from: it packs whatever rows it is given (the tests use made-up text).
"""
import struct
import unicodedata

MAGIC = b"DCSB"
VERSION = 1
HEADER = struct.Struct("<4sBBHHHI")      # 16 B
ENTRY = struct.Struct("<HBBHH")          # 8 B
LANGUAGES = {"EN": (0, "latin-1"), "PT_BR": (1, "latin-1"), "RU": (2, "cp1251"), "FR": (3, "latin-1"), "IT": (4, "latin-1"), "DE": (5, "latin-1"), "JA": (6, "ja2"), "EL": (7, "cp1253")}   # src/lang.h lang_t, the font's code page
NO_SPEAKER = 255
MAX_POOL = 65535
MAX_PERMS = 32   # OpenCE's 32 random permutations (tools/assets/build_dialogue.py build_index)
SELECTABLE = ("tie",)   # tie rows of the tie list; anything else (ambiguous, unsure, missing) is used only when a human approved the clip
# typographic marks the single byte pages lack, folded to their plain form before encoding (anything else that does not encode stops the bake); U+E900 is the source's speaker separator.
# U+00A0 (the non-breaking space) is NOT folded: both pages have it as byte 0xA0 and the game's wrap never breaks on it (a name, a number group stay on one line: src/subtitles.c)
FOLD = {"‘": "'", "’": "'", "“": '"', "”": '"', "–": "-", "—": "-", "…": "...", "": ""}
FOLD_KEEP = {"cp1251": ("–", "—")}   # per code page: the marks the page has AND the subtitle font row draws stay (convert_fonts.py SUBTITLE_RU_CHARS: « » – — ° are in the RU row); the ellipsis is not in it, so it folds everywhere


class SubtitleError(ValueError):
    pass


def file_name(language):
    """The baked file of a language: subtitles_<code>.bin (code lower case: en, pt_br, ru)."""
    if language not in LANGUAGES:
        raise SubtitleError(f"unknown language {language!r}")
    return f"subtitles_{language.lower()}.bin"


JA_FONT_FILE = "subtitles_ja_font.bin"   # the map's ja glyph file (convert_subtitles.ja_glyph_file), baked and staged with the ja blob


def disc_file_names(disabled=()):
    """THE list of every file the subtitle bake leaves in a map folder that a disc may carry, in language order (en, pt_br, ru, fr, it, de, ja + its glyph file, el).
    The bake default (convert_subtitles), the stage (build_map), the disc order (disc_sort) and the stage check (verify_build_inputs) all read it, so no language is named twice.
    disabled: lang_strings.disabled_codes() (src/lang.h LANG_DISABLED_MASK, 'pt' for PT_BR): those languages are left out."""
    names = []
    for language in LANGUAGES:
        if {"PT_BR": "pt"}.get(language, language.lower()) in disabled:
            continue
        names.append(file_name(language))
        if language == "JA":
            names.append(JA_FONT_FILE)
    return tuple(names)


def _lang_strings():
    import sys
    from pathlib import Path
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    import lang_strings
    return lang_strings


_JA = []


def _ja_charset():
    """src/lang_ja.json + the ja subtitle files: the glyph list every ja table, blob and pak shares."""
    if not _JA:
        import json
        from pathlib import Path
        ls = _lang_strings()
        tr = json.loads((Path(__file__).resolve().parent.parent.parent / "src" / "lang_ja.json").read_text(encoding="utf-8"))
        _JA.append(ls.ja_charset(tr, ls.ja_subtitle_text()))
    return _JA[0]


def _decode_ja(data):
    cs, out, i = _ja_charset(), "", 0
    while i < len(data):
        if data[i] >= 0x80:
            out += cs[((data[i] & 0x7F) << 7) | (data[i + 1] & 0x7F)]
            i += 2
        else:
            out += chr(data[i])
            i += 1
    return out


def encode(text, language, what="text"):
    """text in the language's single byte code page (after FOLD; a character the page lacks that Unicode compatibility folds to one it has, a full width letter, is folded too).
    SubtitleError names the first character that still does not fit."""
    page = LANGUAGES[language][1]
    if page == "ja2":   # 2-byte glyph codes, ASCII one byte (tools/lang_strings.py encode_ja); no fold
        ls = _lang_strings()
        try:
            return ls.encode_ja(ls.ja_fold(text), _ja_charset())
        except KeyError as e:
            raise SubtitleError(f"{what}: {e.args[0]!r} is not in the ja glyph list") from None
    out = bytearray()
    fold = {k: v for k, v in FOLD.items() if k not in FOLD_KEEP.get(page, ())}
    for c in "".join(fold.get(c, c) for c in text):
        try:
            out += c.encode(page)
        except UnicodeEncodeError:
            alt = unicodedata.normalize("NFKC", c)
            try:
                out += alt.encode(page)
            except UnicodeEncodeError:
                raise SubtitleError(f"{what}: {c!r} (U+{ord(c):04X}) is not in {page}") from None
    return bytes(out)


def select_ties(rows, approved=()):
    """The tie rows a bake may use (Scholar round 2): a row of class 'tie' with score >= 90 and at least 3 words, or a clip a human approved (row['approved'] or its name in `approved`);
    never an 'excluded' clip. 'ambiguous', 'unsure', 'noline' and 'missing' rows, short clips and ties under 90 stay out until a human approved them.
    rows: dicts with 'clip', 'cls', 'score', 'words'. -> (kept rows, number dropped)."""
    approved = set(approved)
    kept = []
    for r in rows:
        if r["cls"] == "excluded":
            continue
        if r.get("approved") or r["clip"] in approved or (r["cls"] in SELECTABLE and r["score"] >= 90 and r["words"] >= 3):
            kept.append(r)
    return kept, len(rows) - len(kept)


def perm_order(rows):
    """The `perm` of each clip row: its rank among the rows of the same sound tag ordered by the permutation's PAK OFFSET, because dialogue_index.bin is sorted by (tag, pak offset)
    (tools/assets/build_dialogue.py build_index) and src/dialogue.c picks entries[first + pick] in that order. rows: dicts with 'tag' and 'offset' (the entry's offset in the dialog pak,
    from the audio manifest of the same build; NOT the permutation's index in the tag); -> the same rows with 'perm_rank' added, sorted by (tag, perm_rank)."""
    by = {}
    for r in rows:
        by.setdefault(r["tag"], []).append(r)
    out = []
    for tag, group in by.items():
        offsets = [int(r["offset"]) for r in group]
        if len(set(offsets)) != len(offsets):
            raise SubtitleError(f"tag {tag}: two permutations at one pak offset")
        for rank, r in enumerate(sorted(group, key=lambda x: int(x["offset"]))):
            out.append(dict(r, perm_rank=rank))
    return sorted(out, key=lambda r: (r["tag"], r["perm_rank"]))


def pack(entries, language="EN"):
    """entries: dicts {clip: int (u16), perm: int (0..31, default 0), text: str, speaker: str | None, hold_ms: int = 0}. -> the blob. SubtitleError for a duplicate (clip, perm), a clip
    over 65,535, a perm over 31, a NUL in a text, a character the language's code page lacks, more than 254 speakers or a text offset over 65,535."""
    if language not in LANGUAGES:
        raise SubtitleError(f"unknown language {language!r}")
    seen = set()
    for e in entries:
        c, p = e["clip"], e.get("perm", 0)
        if not isinstance(c, int) or isinstance(c, bool) or not 0 <= c <= 0xFFFF:
            raise SubtitleError(f"clip {c!r} is not a u16 sound tag index")
        if not isinstance(p, int) or isinstance(p, bool) or not 0 <= p < MAX_PERMS:
            raise SubtitleError(f"clip {c}: permutation {p!r} is not 0..{MAX_PERMS - 1}")
        if (c, p) in seen:
            raise SubtitleError(f"clip {c} permutation {p} twice")
        seen.add((c, p))
        if "\0" in e["text"] or "\0" in (e.get("speaker") or ""):
            raise SubtitleError(f"clip {c}: a NUL in the text")
        if not 0 <= int(e.get("hold_ms", 0)) // 10 <= 0xFFFF:
            raise SubtitleError(f"clip {c}: hold_ms out of range")
    if len(seen) > 0xFFFF:
        raise SubtitleError(f"{len(seen)} entries, at most 65,535 (the header's u16 count)")
    speakers = []
    for e in entries:
        s = e.get("speaker")
        if s and s not in speakers:
            speakers.append(s)
    if len(speakers) > 254:
        raise SubtitleError("more than 254 speakers")
    pool = bytearray()
    at = {}

    def put(text, what):
        b = encode(text, language, what) + b"\0"
        if b in at:
            return at[b]
        if len(pool) > MAX_POOL:
            raise SubtitleError(f"text pool over {MAX_POOL} bytes")
        at[b] = len(pool)
        pool.extend(b)
        return at[b]

    sp_off = [put(s, f"speaker {s!r}") for s in speakers]
    rows = []
    for e in sorted(entries, key=lambda x: (x["clip"], x.get("perm", 0))):
        off = put(e["text"], f"clip {e['clip']} permutation {e.get('perm', 0)}")
        rows.append(ENTRY.pack(e["clip"], e.get("perm", 0), speakers.index(e["speaker"]) if e.get("speaker") else NO_SPEAKER, off, int(e.get("hold_ms", 0)) // 10))
    return (HEADER.pack(MAGIC, VERSION, LANGUAGES[language][0], len(rows), len(speakers), 0, len(pool)) + b"".join(struct.pack("<H", o) for o in sp_off) + b"".join(rows) + bytes(pool))


def unpack(blob):
    """-> dict(language, speakers [names], lines [dict(clip, perm, speaker (name or None), hold_ms, text)]). SubtitleError for anything that does not fit."""
    if len(blob) < HEADER.size:
        raise SubtitleError("shorter than the header")
    magic, version, lang, count, nsp, zero, pool_size = HEADER.unpack_from(blob)
    if magic != MAGIC or version != VERSION or zero:
        raise SubtitleError("not a DCSB v1 blob")
    name = next((k for k, v in LANGUAGES.items() if v[0] == lang), None)
    if name is None:
        raise SubtitleError(f"unknown language id {lang}")
    page = LANGUAGES[name][1]
    want = HEADER.size + 2 * nsp + ENTRY.size * count + pool_size
    if len(blob) != want:
        raise SubtitleError(f"size {len(blob)}, the header says {want}")
    pool = blob[HEADER.size + 2 * nsp + ENTRY.size * count:]

    def text(off):
        if off >= len(pool):
            raise SubtitleError("an offset outside the pool")
        end = pool.find(b"\0", off)
        if end < 0:
            raise SubtitleError("an unterminated string")
        try:
            return _decode_ja(pool[off:end]) if page == "ja2" else pool[off:end].decode(page)
        except UnicodeDecodeError as e:   # CP1251 has one undefined byte (0x98): a damaged pool is an error of ours, not a leak of codec's
            raise SubtitleError(f"a string is not valid {page} (byte {pool[off + e.start]:#04x})") from None

    speakers = [text(struct.unpack_from("<H", blob, HEADER.size + 2 * i)[0]) for i in range(nsp)]
    lines, last = [], (-1, -1)
    for i in range(count):
        clip, perm, sp, off, hold = ENTRY.unpack_from(blob, HEADER.size + 2 * nsp + ENTRY.size * i)
        if (clip, perm) <= last:
            raise SubtitleError("entries are not sorted by (clip, perm)")
        last = (clip, perm)
        if perm >= MAX_PERMS:
            raise SubtitleError("a permutation over 31")
        if sp != NO_SPEAKER and sp >= nsp:
            raise SubtitleError("a speaker index outside the table")
        lines.append(dict(clip=clip, perm=perm, speaker=None if sp == NO_SPEAKER else speakers[sp], hold_ms=hold * 10, text=text(off)))
    return dict(language=name, speakers=speakers, lines=lines)


def lookup(blob, clip, perm=0):
    """The reference of the game's lookup: a binary search over the entries sorted by (clip, perm), the rest not unpacked. -> (speaker, text, hold_ms) or None."""
    magic, version, lang, count, nsp, zero, pool_size = HEADER.unpack_from(blob)
    name = next(k for k, v in LANGUAGES.items() if v[0] == lang)
    page = LANGUAGES[name][1]
    base = HEADER.size + 2 * nsp
    pool = base + ENTRY.size * count
    key = (clip, perm)
    lo, hi = 0, count - 1
    while lo <= hi:
        mid = (lo + hi) // 2
        c, p, sp, off, hold = ENTRY.unpack_from(blob, base + ENTRY.size * mid)
        if (c, p) == key:
            def cstr(o):
                raw = blob[pool + o:blob.index(b"\0", pool + o)]
                return _decode_ja(raw) if page == "ja2" else raw.decode(page)
            return (None if sp == NO_SPEAKER else cstr(struct.unpack_from("<H", blob, HEADER.size + 2 * sp)[0])), cstr(off), hold * 10
        lo, hi = (mid + 1, hi) if (c, p) < key else (lo, mid - 1)
    return None


def size_of(entries, language="EN"):
    """The blob's size in bytes for these rows (a baker's report)."""
    return len(pack(entries, language))
