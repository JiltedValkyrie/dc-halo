"""D2 T (F-LANG-TABLE, Refs #327): the tag text keys (tools/lang_tags.py -> src/tag_text_en.json) are the strings the runtime looks up, the bake splits
them per map, the runtime asks the level's tables at the three tag sites (help, item line, objective). The tag checks read the built maps
(assets_build/<map>, or DCE_ASSETS) and skip without them."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))
import lang_strings  # noqa: E402
import lang_tags  # noqa: E402
from test_hud_help import blobs  # noqa: E402

ASSETS = Path(os.environ.get("DCE_ASSETS") or ROOT / "assets_build")
HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud_help.h"
#include "hud_layout.h"
int main(int argc, char **argv) {
    if (argc < 2) {   /* hud_ascii_unit for every unit below 0x3000 */
        for (unsigned u = 0; u < 0x3000; u++) { char a[3]; const int n = hud_ascii_unit(u, a); printf("%04x %.*s\n", u, n, a); }
        return 0;
    }
    FILE *f = fopen(argv[1], "rb");
    uint8_t head[12];
    while (f && fread(head, 1, 12, f) == 12) {
        uint32_t size;
        memcpy(&size, head + 8, 4);
        uint8_t *b = malloc(size);
        if (!b || fread(b, 1, size, f) != size) return 1;
        const uint16_t *t;
        int n;
        for (int i = 0; head[0] == 0 && hud_string_get(b, size, i, &t, &n); i++) {   /* each help string's template, hex */
            char out[HUD_HELP_TEMPLATE];
            const int k = hud_help_template(t, n, out, sizeof(out));
            printf("%.7s %d ", (const char *)head + 1, i);
            for (int j = 0; j < k; j++) printf("%02x", (unsigned char)out[j]);
            printf("\n");
        }
        free(b);
    }
    return 0;
}
'''


def build(tmp):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
    c.write_text(HARNESS, encoding="utf-8")
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c),
                    *[str(ROOT / "src" / s) for s in ("hud_help.c", "hud_layout.c", "controls.c")], "-lm", "-o", str(exe)], check=True)
    return exe


def built_maps():
    dirs = [ASSETS / m for m in lang_tags.MAPS]
    if not all((d / "tags.pak").is_file() and (d / "tagindex.bin").is_file() for d in dirs):
        raise unittest.SkipTest("the built campaign maps' tags are missing (assets_build or DCE_ASSETS)")
    return dirs


class PortTests(unittest.TestCase):
    def test_ascii_unit_is_the_runtimes(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = subprocess.run([str(build(tmp))], capture_output=True, check=True).stdout.decode("latin-1").splitlines()
        for line in out:
            u = int(line[:4], 16)
            self.assertEqual(lang_tags.unit(u), line[5:], hex(u))

    def test_help_template_is_the_runtimes(self):
        dirs = built_maps()
        with tempfile.TemporaryDirectory() as tmp:
            exe = build(tmp)
            rec = Path(tmp) / "blobs.bin"
            want = []
            with rec.open("wb") as f:
                for d in dirs:
                    for kind, b in blobs(d):
                        f.write(struct.pack("<B7sI", kind, d.name.encode(), len(b)) + b)
                        if kind == 0:
                            want += [f"{d.name} {i} " + lang_tags.help_template(u).encode("latin-1").hex() for i, u in enumerate(lang_tags.ustr_strings(b))]
            got = subprocess.run([str(exe), str(rec)], capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertEqual(want, got)
        self.assertGreater(len(got), 20)

    def test_rows_are_the_built_tags(self):
        built_maps()
        self.assertEqual(lang_tags.dump(lang_tags.extract(ASSETS)), lang_tags.JSON.read_text(encoding="utf-8"), "python tools/lang_tags.py")


class RowTests(unittest.TestCase):
    rows = lang_tags.load()

    def test_rows(self):
        self.assertTrue(self.rows, "src/tag_text_en.json: python tools/lang_tags.py")
        for r in self.rows:
            self.assertIn(r["blob"], ("H", "T"), r)
            self.assertEqual("maps" in r, r["blob"] == "T", r)
            self.assertNotRegex(r["text"], r"<(something|need)", r)
            if r["kind"] == "objective":
                self.assertLess(len(r["text"]), 160, r)   # menu.h objective[160]
            if r["kind"] == "help":
                self.assertLess(len(r["text"]), lang_tags.HELP_TEMPLATE, r)
            if r["kind"] == "item":
                self.assertLess(len(r["text"]), 96, r)   # hud_game.c hud_game_item raw[96]
                self.assertLessEqual(r["text"].count("%"), 1, r)

    def test_each_map_table_is_small(self):   # Lead 2026-11-13: 1-3 KB a map
        for m in lang_tags.MAPS:
            n = sum(len(r["text"]) + 1 for r in self.rows if m in r.get("maps", ()))
            self.assertLess(n, 3 * 1024, m)

    def test_not_a_translation_file(self):   # build_map stage_lang_tables bakes every src/lang_*.json as a language
        self.assertFalse(lang_tags.JSON.name.startswith("lang_"))


class BakeTests(unittest.TestCase):
    english = [{"text": "Back", "files": ["src/menu.c"]},
               {"text": "Picked up %d rounds for pistol", "blob": "H", "kind": "item", "fmt": True},
               {"text": "Find the Captain", "blob": "T", "maps": ["a10"], "kind": "objective"},
               {"text": ">> Press %jump to jump.", "blob": "T", "maps": ["a10", "a30"], "kind": "help"}]

    def tr(self, help_tr=">> Aperte %jump para pular."):
        return {"lang": "pt-br", "strings": [{"text": "Back", "tr": "VOLTAR"}, {"text": "Find the Captain", "tr": "Encontre o Capitao"},
                                              {"text": ">> Press %jump to jump.", "tr": help_tr},
                                              {"text": "Picked up %d rounds for pistol", "tr": "Pegou %d balas de pistola"}]}

    def keys(self, data):
        return struct.unpack_from("<I", data, 4)[0] if data else 0

    def test_t_is_the_maps_rows(self):
        self.assertEqual(self.keys(lang_strings.bake(self.english, self.tr(), "pt-br", "T", "a10")), 2)
        self.assertEqual(self.keys(lang_strings.bake(self.english, self.tr(), "pt-br", "T", "a30")), 1)
        self.assertEqual(lang_strings.bake(self.english, self.tr(), "pt-br", "T", "c20"), b"")   # no row: no file
        self.assertEqual(self.keys(lang_strings.bake(self.english, self.tr(), "pt-br", "H")), 1)
        self.assertEqual(self.keys(lang_strings.bake(self.english, self.tr(), "pt-br", "M")), 1)

    def test_help_keeps_its_tokens(self):
        with self.assertRaisesRegex(ValueError, "control tokens"):
            lang_strings.bake(self.english, self.tr(">> Aperte %pulo para pular."), "pt-br", "T", "a10")

    def test_load_all_joins_the_tag_rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            en, tags = Path(tmp) / "en.json", Path(tmp) / "tags.json"
            en.write_text(json.dumps({"strings": [{"text": "Loading...", "files": ["src/a.c"]}]}), encoding="utf-8")
            tags.write_text(json.dumps({"strings": [{"text": "Loading...", "blob": "H", "kind": "item"}, {"text": "Go", "blob": "T", "maps": ["a10"], "kind": "run"}]}),
                            encoding="utf-8")
            rows = {r["text"]: r for r in lang_strings.load_all(en, tags)}
        self.assertEqual(rows["Loading..."]["blob"], "MH")
        self.assertEqual(rows["Go"]["maps"], ["a10"])


class RuntimeTests(unittest.TestCase):
    def test_the_three_tag_sites_ask_the_level_tables(self):
        game = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        item = game[game.index("void hud_game_item("):]
        self.assertLess(item.index("const char *tr = LH(raw);"), item.index('strstr(raw, "%d")'))   # before the count
        msg = game[game.index("int hud_game_message_text("):]
        self.assertLess(msg.index("objective_lines(out);"), msg.index("const char *tr = LH(out);"))   # the key is the joined objective
        helpc = (ROOT / "src/hud_help.c").read_text(encoding="utf-8")
        self.assertIn("return hud_help_expand_text(LH(t), map, out, cap);", helpc)
        self.assertIn("const char *p = LA(label);", helpc)

    def test_stage_writes_the_map_table(self):
        build_map = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        stage = build_map[build_map.index("def stage_map("):build_map.index("def stage_alpha_maps(")]
        self.assertIn("stage_lang_map(name, dst)", stage)
        self.assertIn('lang_strings.bake(english, json.loads(src.read_text(encoding="utf-8")), {"pt": "pt-br"}.get(code, code), "T", name)', build_map)
        lang = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        self.assertIn('snprintf(path[1], sizeof path[1], "%s/lang_%s.bin", map_dir ? map_dir : "/cd", lang_codes[lang_now]);', lang)


if __name__ == "__main__":
    unittest.main()
