#!/usr/bin/env python3
"""The subtitle bake from OUR translations (F-SUBTITLES-BAKE, #327): assets_editable/subtitles/<code>/<map>.json -> assets_build/<map>/subtitles_<code>.bin (DCSB, tools/assets/subtitle_blob.py).

  python tools/assets/convert_subtitles.py --map a30 [--languages en,pt_br,ru,fr,it,de,ja,el]     (default: all; build_map.steps: the "subtitles" step, after "dialogue")

A committed file is a JSON list of rows, one per clip permutation: {"folder", "clip", "tag", "perm_name"?, "seconds"?, "speaker", "text"} (the translators' files carry the text under its language key,
"en" / "pt_br" (or "pt-br", "pt") / "ru", and the speaker as "speaker_<code>"; both shapes are read). The row names its clip; this step finds the clip in the build's audio_manifest.json
(sound\\dialog\\<folder>\\<clip> + tag; when the tag has several permutations: perm_name, else the row's `perm` index in the manifest's own order, else the clip name) and takes the permutation's rank among that tag's pak offsets in dialogue_index.bin, the order src/dialogue.c
picks in. A row the build does not hold (tag, folder or permutation missing, or two rows for one permutation) STOPS the step naming the row: no clip silently lacks its line.
Hold is 0: the line shows for the clip's own length. No file for a map and language: nothing is baked and an older subtitles_<code>.bin of this step is removed (a build without the translation ships no
subtitle text). Code pages as lang_strings CODEPAGES (subtitle_blob.LANGUAGES: Latin-1 en / pt_br, cp1251 ru). Host only: nothing resident changes (the DCSB gates are in src/subtitles.c).
"""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import subtitle_blob as sb  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "assets_editable" / "subtitles"
BUILT = ROOT / "assets_build"
BS = chr(92)
CODES = {"EN": "en", "PT_BR": "pt_br", "RU": "ru", "FR": "fr", "IT": "it", "DE": "de", "JA": "ja", "EL": "el"}                        # subtitle_blob language -> the folder under assets_editable/subtitles
TEXT_KEYS = {"EN": ("text", "en"), "PT_BR": ("text", "pt_br", "pt-br", "pt"), "RU": ("text", "ru"), "FR": ("text", "fr"), "IT": ("text", "it"), "DE": ("text", "de"), "JA": ("text", "ja"), "EL": ("text", "el")}
SPEAKER_KEYS = {"EN": ("speaker",), "PT_BR": ("speaker_pt_br", "speaker_pt-br", "speaker_pt", "speaker"), "RU": ("speaker_ru", "speaker"), "FR": ("speaker_fr", "speaker"), "IT": ("speaker_it", "speaker"), "DE": ("speaker_de", "speaker"), "JA": ("speaker_ja", "speaker"), "EL": ("speaker_el", "speaker")}
INDEX_HEAD = struct.Struct("<4s5I")                                       # tools/assets/build_dialogue.py build_index: 'DCDL', 4, entries, loops, entry size, loop size
INDEX_ENTRY_BYTES = struct.calcsize("<IIIIHBBHHII")   # build_dialogue.ENTRY


class BakeError(ValueError):
    pass


def first(row, keys):
    for k in keys:
        if row.get(k) not in (None, ""):
            return str(row[k])
    return None


def read_rows(path, language):
    """The committed rows of one map and language: a list of dicts {folder, clip, tag, perm_name, text, speaker}. BakeError for a file that is not a list, a row without its fields."""
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except ValueError as e:
        raise BakeError(f"{Path(path).name}: not JSON ({e})") from None
    if not isinstance(data, list):
        raise BakeError(f"{Path(path).name}: expected a list of rows")
    out = []
    for n, r in enumerate(data):
        if not isinstance(r, dict):
            raise BakeError(f"{Path(path).name} row {n}: not an object")
        text = first(r, TEXT_KEYS[language])
        try:
            row = dict(folder=str(r["folder"]), clip=str(r["clip"]), tag=int(r["tag"]), perm_name=str(r["perm_name"]) if r.get("perm_name") not in (None, "") else None,
                       perm=int(r["perm"]) if r.get("perm") not in (None, "") else None, text=text, speaker=first(r, SPEAKER_KEYS[language]))
        except (KeyError, ValueError, TypeError) as e:
            raise BakeError(f"{Path(path).name} row {n} ({r.get('folder')}/{r.get('clip')}): {e!r} is missing or not a number") from None
        if not row["text"]:
            raise BakeError(f"{Path(path).name} row {n} ({row['folder']}/{row['clip']}): no text for {language}")
        out.append(row)
    return out


def index_offsets(index):
    """{tag: [pak offsets in dialogue_index.bin order]}, the order the runtime picks in. BakeError for a file that is not a DCDL index."""
    if len(index) < INDEX_HEAD.size or index[:4] != b"DCDL":
        raise BakeError("dialogue_index.bin is not a DCDL index")
    _magic, _version, count, _loops, size, _loop_size = INDEX_HEAD.unpack_from(index)
    if size != INDEX_ENTRY_BYTES or INDEX_HEAD.size + count * size > len(index):
        raise BakeError("dialogue_index.bin: entry size or count does not fit")
    out = {}
    for i in range(count):
        tag, offset = struct.unpack_from("<II", index, INDEX_HEAD.size + i * size)
        out.setdefault(tag, []).append(offset)
    return out


def clip_permutation(row, manifest, offsets):
    """(tag, the permutation's rank in dialogue_index order) of a row, checked against the build. BakeError naming the row when the build does not hold it."""
    who = f"{row['folder']}/{row['clip']} (tag {row['tag']})"
    sound = "sound" + BS + "dialog" + BS + row["folder"] + BS + row["clip"]
    mine = [e for e in manifest["entries"] if e.get("sound") == sound and e.get("tag") == row["tag"]]
    if not mine:
        raise BakeError(f"{who}: not in the audio manifest of this build (folder, clip or tag differ: the translation file is stale for this map)")
    if len(mine) > 1:   # several permutations of one tag: by name, else by the row's perm index in the manifest's own order (the order extract_clips numbered them in), else by the clip name
        if row["perm_name"]:
            mine = [e for e in mine if e.get("perm") == row["perm_name"]]
        elif row["perm"] is not None:
            mine = mine[row["perm"]:row["perm"] + 1]
        else:
            mine = [e for e in mine if e.get("perm") == row["clip"]]
    if len(mine) != 1:
        raise BakeError(f"{who}: {len(mine)} permutations match (name its perm_name)")
    offset = mine[0]["offset"]
    held = sorted(offsets.get(row["tag"], []))
    if offset not in held:
        raise BakeError(f"{who}: its pak offset {offset} is not in dialogue_index.bin (run the dialogue step first)")
    return row["tag"], held.index(offset)


JA_FONT_FILE = sb.JA_FONT_FILE   # staged beside the ja blob (subtitle_blob.disc_file_names)


def ja_glyph_ids(rows, map_name=None):
    """The ids (in the shared glyph list) of the non-ASCII characters a map's ja gameplay text draws: its subtitles and speaker names and the map's H / T text, all after the
    fallback (tools/lang_strings.py ja_fold: no kanji outside the Joyo list)."""
    charset = sb._ja_charset()
    index = {ch: i for i, ch in enumerate(charset)}
    ls = sb._lang_strings()
    level = ls.ja_level_text(map_name) if map_name else []   # the HUD (H) and the map's tag text (T): drawn with the same pool
    return {index[ch] for r in rows for ch in ls.ja_fold(r["text"] + (r["speaker"] or "")) if ord(ch) > 126} | {index[ch] for t in level for ch in t if ord(ch) > 126}


def ja_glyph_file(rows, map_name=None):
    """The DCJG of one map's ja rows: every non-ASCII character of the texts and speaker names (and the map's H / T text), by its id in the shared glyph list (subtitle_blob._ja_charset)."""
    import convert_fonts
    return convert_fonts.ja_glyph_pak(sb._ja_charset(), ja_glyph_ids(rows, map_name))


def remove_own(map_name, languages=tuple(CODES), root=None):
    """The older subtitles_<code>.bin of this step for a map (only those names), so a run that bakes nothing leaves nothing for the stage to copy. -> the names removed."""
    root = BUILT if root is None else Path(root)
    gone = []
    for language in languages:
        path = root / map_name / sb.file_name(language)
        if path.is_file():
            path.unlink()
            gone.append(path.name)
        if language == "JA" and (root / map_name / JA_FONT_FILE).is_file():
            (root / map_name / JA_FONT_FILE).unlink()
            gone.append(JA_FONT_FILE)
    return gone


def bake(map_name, language, rows, manifest, index, root=None):
    """The blob of one map and language from its committed rows. -> (bytes, report). BakeError for a row the build does not hold or two rows for one permutation."""
    offsets = index_offsets(index)
    placed = {}
    for r in rows:
        tag, perm = clip_permutation(r, manifest, offsets)
        if (tag, perm) in placed:
            raise BakeError(f"{r['folder']}/{r['clip']}: tag {tag} permutation {perm} is claimed by {placed[(tag, perm)]['folder']}/{placed[(tag, perm)]['clip']} as well")
        placed[(tag, perm)] = r
    entries = [dict(clip=tag, perm=perm, text=r["text"], speaker=r["speaker"]) for (tag, perm), r in sorted(placed.items())]
    blob = sb.pack(entries, language)
    return blob, dict(lines=len(entries), bytes=len(blob))


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--map", default="a10")
    p.add_argument("--languages", default=",".join(c for c in CODES.values()))   # every language: subtitle_blob.LANGUAGES order; one with no committed file is skipped
    p.add_argument("--source", default=str(SOURCE), help="the committed translation folder (tests)")
    p.add_argument("--out", default=str(BUILT), help="the assets_build folder (tests)")
    a = p.parse_args(argv)
    wanted = [l.strip().upper() for l in a.languages.split(",") if l.strip()]
    unknown = [l for l in wanted if l not in CODES]
    if unknown:
        raise SystemExit(f"subtitles: unknown language {', '.join(unknown)} ({', '.join(CODES.values())})")
    todo = {l: Path(a.source) / CODES[l] / f"{a.map}.json" for l in wanted}
    todo = {l: path for l, path in todo.items() if path.is_file()}
    for l in wanted:
        if l not in todo:
            gone = remove_own(a.map, (l,), a.out)
            print(f"subtitles {a.map} {l}: no translation file, nothing baked" + (f"; removed the older {', '.join(gone)}" if gone else ""))
    if not todo:
        return 0
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    audio = ht.audio_dir(a.map) if a.out == str(BUILT) else Path(a.out) / a.map / "audio"
    try:
        manifest = json.loads((audio / "audio_manifest.json").read_text(encoding="utf-8"))
        index = (audio / "dialogue_index.bin").read_bytes()
    except FileNotFoundError as e:
        raise SystemExit(f"subtitles: {e.filename} is missing: run the audio and dialogue steps of {a.map} first")
    for language, path in todo.items():
        try:
            blob, report = bake(a.map, language, read_rows(path, language), manifest, index)
        except (BakeError, sb.SubtitleError) as e:
            raise SystemExit(f"subtitles {a.map} {language}: {e}")
        out = Path(a.out) / a.map / sb.file_name(language)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(blob)
        print(f"subtitles {a.map} {language}: {report['lines']} lines, {report['bytes']} B")
        if language == "JA":   # F-LANG-JA (#418): the map's glyph file (src/subtitles.c jg_open): the characters of this map's lines, 136 B each, kept in RAM while the level is open
            font = Path(a.out) / a.map / JA_FONT_FILE
            glyphs = ja_glyph_file(read_rows(path, language), a.map)
            font.write_bytes(glyphs)
            print(f"subtitles {a.map} JA: glyph file {len(glyphs)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
