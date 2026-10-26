"""menu_draw.c: a text buffer that a card (card_t c; c.note = buf; c.value = buf ...) points at must still be alive when card_draw(p, &c) runs. A `char buf[N]` declared inside an inner block dies at that block's
closing brace; a card drawn after it reads a dangling pointer, undefined behaviour that -O2 turns into garbage (the PLAYERS note of outpost_bot_count v1). A host build cannot see it without an address sanitizer
(MinGW has none), so this reads the source: every non-static local `char name[...]` declared in an inner block and stored in a struct field (`.field = name;`) must reach a card_draw( before its block closes.
Run: python tests/test_menu_scope.py"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DECL = re.compile(r"(static\s+)?\bchar\s+([^;()]*?\[[^;]*?);")   # char a[12], b[24], c[360];   (a static buffer lives on)
FIELD = re.compile(r"\.\w+\s*=\s*(\w+)\s*;")
NAME = re.compile(r"(\w+)\s*\[")
NL = chr(10)


def strip(text):
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)
    text = re.sub(r"'(?:\\.|[^'\\\n])+'", "' '", text)
    return re.sub(r"//[^\n]*", "", text)


def delta(line):
    return line.count("{") - line.count("}")


def offenders(source):
    """(name, line) of every non-static inner-block char buffer whose address is stored in a struct field and whose block closes before the card is drawn."""
    lines = strip(source).split(NL)
    depth, decls, found = 0, {}, []
    for number, line in enumerate(lines, 1):
        for m in DECL.finditer(line):
            if depth > 1 and not m.group(1):   # depth 0 is file scope, 1 the function body
                for name in NAME.findall(m.group(2)):
                    decls[name] = depth
        for m in FIELD.finditer(line):
            name = m.group(1)
            if name not in decls:
                continue
            level, drawn = depth + delta(line), False
            for later in lines[number:]:
                if "card_draw(" in later:   # drawn inside the buffer's block: fine
                    drawn = True
                    break
                level += delta(later)
                if level < decls[name]:     # the block closed first: dangling
                    break
            if not drawn:
                found.append((name, number))
        depth += delta(line)
        decls = {name: d for name, d in decls.items() if d <= depth}
    return found


class Scope(unittest.TestCase):
    def test_the_checker_sees_the_old_bug(self):
        broken = NL.join(["static void page(void) {", "    char value[24];", "    if (x) {", "        char note[200];", '        snprintf(note, sizeof(note), "a");',
                          "        c.note = note;", "    }", "    card_draw(p, &c);", "}", ""])
        fixed = broken.replace("    char value[24];", "    char value[24], note[200];").replace("        char note[200];" + NL, "")
        inside = broken.replace("    }" + NL + "    card_draw(p, &c);", "        card_draw(p, &c);" + NL + "    }")
        static = broken.replace("char note[200];", "static char note[200];")
        self.assertEqual([name for name, _ in offenders(broken)], ["note"])
        self.assertEqual(offenders(fixed), [])
        self.assertEqual(offenders(inside), [])   # drawn while the buffer is alive
        self.assertEqual(offenders(static), [])   # a static buffer outlives the block

    def test_menu_draw_buffers_outlive_their_card(self):
        self.assertEqual(offenders((ROOT / "src/menu_draw.c").read_text(encoding="utf-8")), [])


if __name__ == "__main__":
    unittest.main()
