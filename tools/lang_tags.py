"""D2 T (F-LANG-TABLE): the tag text the HUD and the pause draw, as the keys the runtime looks up, from each built campaign map's tags.pak.

The decode is the runtime's (src/hud_layout.c hud_message_find / hud_string_get / hud_ascii_unit / hud_item_name_skip, src/hud_game.c to_ascii /
objective_lines / hud_game_message_text, src/hud_help.c hud_help_template); tests/test_lang_tags.py runs the C on the same tags and compares. A row:
{"text", "blob": "H" (ui\\ tags: the same text in every map, the HUD table) or "T" (levels\\<map>\\ and the map's help: <map>/lang_<code>.bin),
"maps", "kind"}. Kinds: "run" a hud message's text piece (draw_runs: one key a line), "objective" the pause's objective text (whole), "item" an item
message before its count ("Picked up %d grenades": the translation keeps the one %d), "name" a pickup's weapon after "Picked up ", an icon text, a
custom object name, "help" a help screen with its %name control tokens (the translation keeps the same tokens; the runtime expands them after).

  python tools/lang_tags.py [--assets DIR] [--check]   write src/lang_tags_en.json from DIR/<map>/tags.pak + tagindex.bin (default assets_build)
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JSON = ROOT / "src" / "tag_text_en.json"   # not lang_*.json: build_map stage_lang_tables bakes those as translations
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # the campaign (FIREFIGHT arenas are these maps)
ASCII = {0x2018: "'", 0x2019: "'", 0x201C: '"', 0x201D: '"', 0x2013: "-", 0x2014: "-", 0x00A0: " ", 0x2026: "...", 0x00AB: "<", 0x00BB: ">"}
HELP_TEMPLATE = 640   # src/hud_help.h HUD_HELP_TEMPLATE


def unit(u):
    """hud_layout.c hud_ascii_unit."""
    return ASCII.get(u) or (chr(u) if 32 <= u < 127 else "?")


def to_ascii(units):
    """hud_game.c to_ascii: '|n' a new line, each unit through hud_ascii_unit."""
    out, i = [], 0
    while i < len(units):
        c = units[i]
        if c == ord("|") and i + 1 < len(units) and units[i + 1] == ord("n"):
            out.append("\n")
            i += 2
            continue
        out.append(unit(c))
        i += 1
    return "".join(out)


def objective_lines(s):
    """hud_game.c objective_lines."""
    w, start, r = [], True, 0
    while r < len(s):
        if s[r] == "\n":
            q = r + 1
            while q < len(s) and s[q] == " ":
                q += 1
            if q >= len(s) or s[q] == ">":
                if w and w[-1] != "\n":
                    w.append("\n")
                start = True
            elif w and w[-1] not in "\n ":
                w.append(" ")
            r = q
            continue
        if start and s[r] in "> ":
            r += 1
            continue
        start = False
        w.append(s[r])
        r += 1
    return "".join(w).rstrip("\n ")


BANSHEE = "To fly the Banshee like a plane:"


def help_template(units):
    """hud_help.c hud_help_template: \\r out, '\\n' kept, units through hud_ascii_unit, a %name token kept as written (the runtime expands it), the
    Banshee's Xbox SETTINGS sentence as this port's menu; at most HUD_HELP_TEMPLATE - 1 chars."""
    t = "".join("\n" if u == 10 else unit(u) for u in units if u != 13)
    x = t.find(BANSHEE)
    if x >= 0 and "INVERT FLIGHT CONTROL" in t[x:]:
        t = t[:x] + "Push the look control up to climb. SETTINGS > CONTROLS > INVERT LOOK Y swaps it."
    return t[:HELP_TEMPLATE - 1]


def read_pak(data):
    """tags.pak: {tag index: blob}."""
    if data[:4] != b"DCTG":
        raise ValueError("tags.pak: bad magic")
    count = struct.unpack_from("<I", data, 4)[0]
    out = {}
    for i in range(count):
        index, _cls, offset, size = struct.unpack_from("<I4sII", data, 8 + 16 * i)
        out[index] = data[offset:offset + size]
    return out


def read_index(data):
    """tagindex.bin: [(class reversed, name)]."""
    if data[:4] != b"DCTI":
        raise ValueError("tagindex.bin: bad magic")
    count = struct.unpack_from("<I", data, 4)[0]
    out = []
    for i in range(count):
        cls, off, _flags = struct.unpack_from("<4sII", data, 8 + 12 * i)
        out.append((cls, data[off:data.index(b"\0", off)].decode("latin-1")))
    return out


def hmt_messages(b):
    """hud_message_find over every message: [(name, [units of each text run])] (icons dropped: draw_runs puts them as their own runs)."""
    if len(b) < 0x80:
        return []
    text_size, = struct.unpack_from("<I", b, 0)
    text_off, = struct.unpack_from("<I", b, 12)
    element_count, element_off, message_count, message_off = struct.unpack_from("<IIxxxxII", b, 0x14)
    if text_off + text_size > len(b) or element_off + element_count * 2 > len(b) or message_off + message_count * 0x40 > len(b):
        return []
    out = []
    for m in range(message_count):
        msg = b[message_off + m * 0x40:message_off + m * 0x40 + 0x40]
        name = msg[:32].split(b"\0")[0].decode("latin-1")
        text_start, element_start = struct.unpack_from("<HH", msg, 0x20)
        position, runs = text_start, []
        for k in range(min(msg[0x24], 12)):
            if element_start + k >= element_count:
                break
            el = b[element_off + (element_start + k) * 2:element_off + (element_start + k) * 2 + 2]
            if el[0] == 0:
                if (position + el[1]) * 2 > text_size:
                    break
                units = list(struct.unpack_from(f"<{el[1]}H", b, text_off + position * 2))
                if units and units[-1] == 0:
                    units.pop()
                runs.append(units)
                position += el[1]
        out.append((name, runs))
    return out


def ustr_strings(b):
    """hud_string_get over every string: [units]."""
    if len(b) < 12:
        return []
    count, offset = struct.unpack_from("<iI", b, 0)
    out = []
    for i in range(max(count, 0)):
        if offset + (i + 1) * 20 > len(b):
            break
        size, = struct.unpack_from("<I", b, offset + i * 20)
        address, = struct.unpack_from("<I", b, offset + i * 20 + 12)
        if address + size > len(b) or size < 2:
            out.append([])
            continue
        units = list(struct.unpack_from(f"<{size // 2}H", b, address))
        if units and units[-1] == 0:
            units.pop()
        out.append(units)
    return out


def lines(text):
    return [l for l in text.split("\n") if l.strip()]


def map_rows(folder, name):
    """{(text, blob, kind)} of one built map."""
    pak = read_pak((folder / "tags.pak").read_bytes())
    index = read_index((folder / "tagindex.bin").read_bytes())
    rows = set()
    level = f"levels\\{name}\\"
    for i, (cls, tag) in enumerate(index):
        blob = pak.get(i)
        if blob is None:
            continue
        fourcc = cls[::-1].decode("latin-1")
        mine = tag.startswith(level)
        if fourcc == "hmt ":
            if mine and tag != level + "hud messages":
                continue
            where = "T" if mine else "H"
            for _msg, runs in hmt_messages(blob):
                for units in runs:
                    for l in lines(to_ascii(units)):
                        rows.add((l, where, "run"))
                if mine:   # the pause's objective: hud_game_message_text (the runs joined, objective_lines)
                    whole = objective_lines("".join(to_ascii(u) for u in runs))
                    if whole.strip():
                        rows.add((whole, "T", "objective"))
        elif fourcc == "ustr":
            if tag == f"ui\\shell\\solo_game\\player_help\\player_help_text_{name}":
                for units in ustr_strings(blob):
                    t = help_template(units)
                    if t.strip():
                        rows.add((t, "T", "help"))
            elif tag in (level + "custom_object_names", level + "custom object names"):
                for units in ustr_strings(blob):
                    for l in lines(to_ascii(units)):
                        rows.add((l, "T", "name"))
            elif tag == "ui\\hud\\hud_item_messages":
                prefix = [ord(c) for c in "Picked up "]
                for units in ustr_strings(blob):
                    t = to_ascii(units)
                    if t.strip():
                        rows.add((t, "H", "item"))
                    if len(units) > len(prefix) and units[:len(prefix)] == prefix:
                        for l in lines(to_ascii(units[len(prefix):])):
                            rows.add((l, "H", "name"))
            elif tag == "ui\\hud\\hud_icon_messages":
                for units in ustr_strings(blob):
                    t = to_ascii(units)
                    if t.strip() and not t.startswith("<"):   # string 0 is the tag author's "<need a string>": the runtime shows its fallback
                        for l in lines(t):
                            rows.add((l, "H", "name"))
    return rows


def is_text(t):
    """A word, and not a tag author's placeholder ("31 <something should go here>", "<need a string>")."""
    return bool(re.search(r"[A-Za-z]{2}", t)) and not re.search(r"<(something|need)", t)


def extract(assets):
    found = {}
    for name in MAPS:
        folder = assets / name
        if not (folder / "tags.pak").is_file() or not (folder / "tagindex.bin").is_file():
            raise FileNotFoundError(f"{folder}: no tags.pak / tagindex.bin (build the map first)")
        for text, blob, kind in map_rows(folder, name):
            if not is_text(text):
                continue
            r = found.setdefault(text, {"text": text, "blob": "", "maps": [], "kind": kind})
            if blob not in r["blob"]:
                r["blob"] = "".join(sorted(r["blob"] + blob, key="HT".index))
            if name not in r["maps"]:
                r["maps"].append(name)
            if kind in ("objective", "help", "item") and r["kind"] == "run":
                r["kind"] = kind
    rows = sorted(found.values(), key=lambda r: r["text"])
    for r in rows:
        if r["blob"] == "HT":
            r["blob"] = "H"   # a ui\ text a level tag repeats: the HUD table holds it once
        if r["blob"] == "H":
            del r["maps"]   # every map
        if r["kind"] == "item" and "%" in r["text"]:
            r["fmt"] = True   # the translation keeps the one %d (lang_strings.bake checks the conversions)
    return rows


def dump(rows):
    return "{\n  \"strings\": [\n" + ",\n".join("    " + json.dumps(r, ensure_ascii=False) for r in rows) + "\n  ]\n}\n"


def load():
    return json.loads(JSON.read_text(encoding="utf-8"))["strings"] if JSON.exists() else []


def main(argv):
    assets = ROOT / "assets_build"
    if "--assets" in argv:
        assets = Path(argv[argv.index("--assets") + 1])
    want = dump(extract(assets))
    if "--check" in argv:
        ok = JSON.exists() and JSON.read_text(encoding="utf-8") == want
        print("lang_tags_en.json up to date" if ok else "lang_tags_en.json is stale: python tools/lang_tags.py")
        return 0 if ok else 1
    JSON.write_text(want, encoding="utf-8", newline="\n")
    rows = json.loads(want)["strings"]
    for b in "HT":
        n = [r for r in rows if r["blob"] == b]
        print(f"{b}: {len(n)} texts, {sum(len(r['text'].encode('latin-1', 'replace')) + 1 for r in n)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
