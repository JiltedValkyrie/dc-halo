#!/usr/bin/env python3
"""Which characters the Japanese pause menu draws (#522 follow-up, F-JA-SETTINGS-PAKS): the pause page and every SETTINGS page under it, read off the real menu.

  python tools/assets/ja_pause_paks.py          print what the menu draws and whether tools/assets/ja_pause_pages.json says the same
  python tools/assets/ja_pause_paks.py --write  rewrite ja_pause_pages.json

tests/ja_pause_dump.c draws the pause page through a recording sink with the Japanese menu table in, in every state the page has (both themes, both widths, every row, every
confirm card, with and without a checkpoint); tests/ja_settings_dump.c draws the pages under SETTINGS (SETTINGS, AUDIO, CONSOLE, VMU, CONTROLS, REMAP, BUTTON GUIDE, VIDEO and its
cards, the resolution test) with the cursor on every row and the right arrow pressed through every value of it. This script builds both with the host compiler, runs them, and reads the
characters from the bytes they printed. The text a page builds at run time is caught too, which a search of the source for string literals would miss. The OBJECTIVE line and the
save result are level text, drawn through the HUD's own glyphs (src/menu_sink_hud.c), so they are not in the paks.
A pak holds a list of glyphs for each of its three font rows (page name, rows, notes): the page names are a few characters, so the rows that draw them stay small. Pages are grouped
into one pak each (PAGE_GROUPS, src/level.c pause_pak_group): the pause page, the SETTINGS hub with AUDIO / CONSOLE / VMU, CONTROLS with REMAP and the BUTTON GUIDE, VIDEO, the
resolution test. Each pak has to fit the pause's 40 KB of VRAM and 48 KB of RAM (tests/test_ja_pause_pak.py).
The result is tools/assets/ja_pause_pages.json: {"pause": {"title": {"glyphs": "...", "ascii": "..."}, "text": {...}, "small": {...}}, "settings": ...}, characters, not ids;
convert_fonts.py build_ja_pause_pak makes a pak of each.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import convert_fonts  # noqa: E402
import lang_strings  # noqa: E402

PAGES = convert_fonts.JA_PAUSE_PAGES
SRC = ROOT / "src"
HARNESS_SRC = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c", "lang.c", "menu_sink_frame.c")
MSYS_GCC = Path("C:/msys64/ucrt64/bin/gcc.exe")


def compiler():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def scratch():
    """A scratch folder under the TEMP / TMP of the environment: never the default (C: is full, AGENTS.md). Without a TEMP on another drive it stops."""
    temp = os.environ.get("TEMP") or os.environ.get("TMP")
    if not temp or Path(temp).drive.upper() == "C:":
        raise SystemExit("set TEMP and TMP to a folder off C: (the harness builds in it)")
    return tempfile.TemporaryDirectory(dir=temp)


ROWS = ("title", "text", "small")   # FONT_DOSSIER_TITLE, TEXT, SMALL: the font_id_t of a dumped text is 4, 5, 6 (src/font.h)
GROUPS = ("pause", "settings", "controls", "video", "wide")   # the pak of each is ja_<name>.pak (convert_fonts.JA_PAUSE_OUTS); src/lang.h LANG_PAUSE_PAK_* in this order
PAGE_GROUPS = {   # the label a dump gives a page -> its group; src/level.c pause_pak_group names the same pages
    "PAUSE": "pause",
    "SETTINGS": "settings", "AUDIO": "settings", "CONSOLE": "settings", "VMU": "settings", "DEFAULTS": "settings",
    "CONTROLS": "controls", "REMAP": "controls", "GUIDE": "controls",
    "VIDEO": "video", "VIDEO_CONFIRM": "video",
    "WIDE_TEST": "wide",
}


def group_of(label):
    """The group of a dump label ("CONTROLS3" is CONTROLS with scheme 3, "VIDEO2" the VIDEO tab 2)."""
    return PAGE_GROUPS[re.sub(r"\d+$", "", label)]


def dump(cc, work):
    """The 'T <page>/<font row> <hex>' lines of tests/ja_pause_dump.c and tests/ja_settings_dump.c, run against a whole Japanese pak and table made in `work`."""
    work = Path(work)
    translation = json.loads(convert_fonts.LANG_JA_JSON.read_text(encoding="utf-8"))
    table = lang_strings.bake(lang_strings.load_all(), translation, "ja", "M")
    (work / "lang_ja.bin").write_bytes(table)
    blobs, _ = convert_fonts.build_ja_pak(convert_fonts.LANG_JA_JSON)
    convert_fonts.write_pak(work / "dossier_fonts_ja.pak", blobs)
    env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
    lines = []
    for name in ("ja_pause_dump", "ja_settings_dump"):
        exe = work / (name + ".exe")
        subprocess.run([cc, "-std=c11", "-fasm", "-DMENU_LANG=1", "-DLANG_DISABLED_MASK=0u", "-w", "-I", str(SRC), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests" / (name + ".c")), *[str(SRC / s) for s in HARNESS_SRC], "-o", str(exe), "-lm"], check=True, env=env)
        lines += subprocess.run([str(exe), str(work / "dossier_fonts_ja.pak"), str(work / "lang_ja.bin")], check=True, capture_output=True, text=True, env=env).stdout.splitlines()
    return lines


def characters(lines):
    """{group: {row: ({the Japanese characters}, {the ASCII characters})}} of the dumped texts (a text is bytes: ASCII, or a lead and a trail byte, both >= 0x80, tools/lang_strings.py encode_ja)."""
    charset = convert_fonts.ja_charset_of(convert_fonts.LANG_JA_JSON)
    out = {g: {r: (set(), set()) for r in ROWS} for g in GROUPS}
    for line in lines:
        parts = line.split(" ")
        if len(parts) != 3 or parts[0] != "T":
            continue
        label, font = parts[1].rsplit("/", 1)
        ja, ascii_chars = out[group_of(label)][ROWS[int(font) - 4]]
        b = bytes.fromhex(parts[2])
        i = 0
        while i < len(b):
            if b[i] < 0x80:
                if b[i] >= 32:
                    ascii_chars.add(chr(b[i]))
                i += 1
            else:
                ja.add(charset[((b[i] & 0x7F) << 7) | (b[i + 1] & 0x7F)])
                i += 2
    return out


def pages_of(chars):
    return {g: {r: {"glyphs": "".join(sorted(ja)), "ascii": "".join(sorted(a))} for r, (ja, a) in rows.items()} for g, rows in chars.items()}


def current():
    """What the menu draws now, as the JSON's entries."""
    cc = compiler()
    if not cc:
        raise SystemExit("no host C compiler (gcc)")
    with scratch() as work:
        return pages_of(characters(dump(cc, work)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--write", action="store_true", help="rewrite tools/assets/ja_pause_pages.json")
    args = ap.parse_args()
    now = current()
    for g, rows in now.items():
        print(f"{g:9}", "  ".join(f"{r} {len(v['glyphs'])} + {len(v['ascii'])} ASCII" for r, v in rows.items()))
    old = json.loads(PAGES.read_text(encoding="utf-8")) if PAGES.is_file() else None
    if old == now:
        print("ja_pause_pages.json: current")
    elif args.write:
        PAGES.write_text(json.dumps(now, ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")
        print("ja_pause_pages.json: written")
    else:
        print("ja_pause_pages.json: STALE (run with --write)")
        sys.exit(1)


if __name__ == "__main__":
    main()
