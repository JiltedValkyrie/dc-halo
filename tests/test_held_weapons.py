"""M2 held weapons: the stance table (anims.pak DCWC), the hand marker lookup and bind matrix copied from src/level.c, and the
64 px atlases of held weapons (impostors.pak)."""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build/a10"
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))   # opence_path lives in tests/


def compile_run(source, extra_sources=(), args=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
        c.write_text(source, encoding="utf-8")
        subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                        "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), str(c), *[str(ROOT / "src" / s) for s in extra_sources], str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                        "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, check=True).stdout


def perm_block():
    """F-HEAD-DEFAULTS: the seeded head pick region_permutation calls (perm_pick_resolve and its cache)."""
    source = (ROOT / "src/level.c").read_text(encoding="utf-8")
    return source[source.index("#define PERM_PICK_REGIONS 8"):source.index("static unsigned region_permutation(")]


def level_function(name):
    source = (ROOT / "src/level.c").read_text(encoding="utf-8")
    match = re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", source, re.M | re.S)
    if not match:
        raise AssertionError(f"{name} not found in level.c")
    return match.group()


class StanceTests(unittest.TestCase):
    def test_anim_stance_find(self):
        out = compile_run(r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "anim.h"
static unsigned char blob[8 + 3 * 20];
static void row(int i, const char *label, short idle, short move) {
    memset(blob + 8 + i * 20, 0, 16); memcpy(blob + 8 + i * 20, label, strlen(label));
    memcpy(blob + 8 + i * 20 + 16, &idle, 2); memcpy(blob + 8 + i * 20 + 18, &move, 2);
}
int main(void) {
    memcpy(blob, "DCWC", 4); unsigned short n = 3; memcpy(blob + 4, &n, 2);
    row(0, "ar", 151, 155); row(1, "hp", 126, 130); row(2, "", 55, 130);
    int16_t idle = -9, move = -9;
    assert(anim_stance_find(blob, sizeof(blob), "ar", 2, &idle, &move) == 0 && idle == 151 && move == 155);
    char label[4] = { 'H', 'P', 0, 0 };   /* wpn_def_t.label: case-insensitive like units.c:8192 */
    assert(anim_stance_find(blob, sizeof(blob), label, sizeof(label), &idle, &move) == 0 && idle == 126);
    char full[4] = { 'a', 'r', 'x', 'y' };   /* unterminated within its length */
    assert(anim_stance_find(blob, sizeof(blob), full, sizeof(full), &idle, &move) < 0);
    assert(anim_stance_find(blob, sizeof(blob), "", 0, &idle, &move) == 0 && idle == 55);   /* unarmed */
    assert(anim_stance_find(blob, sizeof(blob), "pp", 2, &idle, &move) < 0);
    assert(anim_stance_find(blob, sizeof(blob) - 1, "ar", 2, &idle, &move) < 0);   /* truncated */
    blob[0] = 'X';
    assert(anim_stance_find(blob, sizeof(blob), "ar", 2, &idle, &move) < 0);
    puts("stance ok");
    return 0;
}
''', ["anim.c"])
        self.assertIn("stance ok", out)

    def test_anim_stance_find_air_reads_both_layouts(self):
        """DCWC v1 (pad word 1): 22 B rows with the airborne clip; v0 (a10) keeps 20 B rows and reports -1"""
        out = compile_run(r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "anim.h"
static unsigned char v1[8 + 2 * 22], v0[8 + 20];
int main(void) {
    memcpy(v1, "DCWC", 4); unsigned short n = 2, one = 1; memcpy(v1 + 4, &n, 2); memcpy(v1 + 6, &one, 2);
    short r0[3] = { 151, 155, 160 }, r1[3] = { 55, 130, -1 };
    memcpy(v1 + 8, "ar", 2); memcpy(v1 + 24, r0, 6);
    memcpy(v1 + 30, "", 1); memcpy(v1 + 46, r1, 6);
    int16_t idle = -9, move = -9, air = -9;
    assert(anim_stance_find_air(v1, sizeof(v1), "ar", 2, &idle, &move, &air) == 0 && idle == 151 && move == 155 && air == 160);
    assert(anim_stance_find_air(v1, sizeof(v1), "", 0, &idle, &move, &air) == 0 && idle == 55 && air == -1);
    assert(anim_stance_find(v1, sizeof(v1), "ar", 2, &idle, &move) == 0 && move == 155);
    assert(anim_stance_find_air(v1, sizeof(v1) - 1, "ar", 2, &idle, &move, &air) < 0);   /* truncated */
    memcpy(v0, "DCWC", 4); n = 1; memcpy(v0 + 4, &n, 2);
    memcpy(v0 + 8, "ar", 2); short a[2] = { 151, 155 }; memcpy(v0 + 24, a, 4);
    air = -9;
    assert(anim_stance_find_air(v0, sizeof(v0), "ar", 2, &idle, &move, &air) == 0 && idle == 151 && air == -1);
    unsigned short two = 2; memcpy(v0 + 6, &two, 2);
    assert(anim_stance_find_air(v0, sizeof(v0), "ar", 2, &idle, &move, &air) < 0);   /* an unknown layout */
    puts("air ok");
    return 0;
}
''', ["anim.c"])
        self.assertIn("air ok", out)

    def test_bake_stances_airborne_column(self):
        import convert_anims as ca
        node = {"units": [{"label": "stand", "weapons": [
            {"weapon types": [{"label": "AR"}], "animations": [{"animation": i} for i in range(20)]}]}]}
        index = {i: i + 100 for i in range(20)}
        blob, rows = ca.bake_stances(node, index, airborne=True)
        self.assertEqual(rows, {"ar": (100, 108, 116)})
        self.assertEqual(struct.unpack_from("<HH", blob, 4), (1, 1))
        self.assertEqual((len(blob), struct.unpack_from("<hhh", blob, 24)), (8 + 22, (100, 108, 116)))
        blob0, rows0 = ca.bake_stances(node, index)   # the default is the old 20 B layout
        self.assertEqual((rows0, len(blob0), struct.unpack_from("<H", blob0, 6)[0]), ({"ar": (100, 108)}, 8 + 20, 0))
        short = {"units": [{"label": "stand", "weapons": [{"weapon types": [{"label": "ar"}], "animations": [{"animation": 3}]}]}]}
        self.assertEqual(ca.bake_stances(short, {3: 7}, airborne=True)[1], {"ar": (7, -1, -1)})   # a class with fewer slots: no move, no airborne clip

    def test_the_slot_is_the_opence_airborne_entry(self):
        """units.h weapon class list and units.c unit_animation_set_state: _unit_state_airborne reads slot _unit_weapon_class_animation_airborne"""
        import convert_anims as ca
        from opence_path import UNAVAILABLE, opence_file
        units_h = opence_file("units/units.h")
        if units_h is None:
            self.skipTest(UNAVAILABLE)
        text = units_h.read_text(encoding="utf-8", errors="replace")
        text = text[text.index("_unit_weapon_class_animation_idle = 0,"):]
        classes = re.findall(r"_unit_weapon_class_animation_(\w+)", text[:text.index("}")])
        self.assertEqual((classes.index("idle"), classes.index("moving_front"), classes.index("airborne")), (ca.STANCE_IDLE, ca.STANCE_MOVE, ca.STANCE_AIRBORNE))
        units_c = units_h.with_name("units.c").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(units_c, r"case _unit_state_airborne:\s*weapon_class_animation_index = _unit_weapon_class_animation_airborne;")

    @unittest.skipUnless((ASSETS / "anims.pak").exists(), "anims.pak not built")
    def test_baked_stance_rows(self):
        """The stand seat weapon classes of the a10 biped graphs (antr 239 marine/crewman, 2438 elite, 2664 grunt)."""
        data = (ASSETS / "anims.pak").read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        entries = {struct.unpack_from("<III", data, 8 + 12 * i)[0]: struct.unpack_from("<III", data, 8 + 12 * i)[1:]
                   for i in range(count)}

        def rows(antr):
            off, size = entries[0xC0000000 | antr]
            blob = data[off:off + size]
            self.assertEqual(blob[:4], b"DCWC")
            n = struct.unpack_from("<H", blob, 4)[0]
            return {blob[8 + 20 * i:24 + 20 * i].rstrip(b"\0").decode(): struct.unpack_from("<hh", blob, 24 + 20 * i)
                    for i in range(n)}

        marine = rows(239)
        self.assertEqual((marine["ar"], marine["hp"], marine[""]), ((125, 127), (107, 111), (47, 111)))   # the trimmed a10 graph renumbers (F116, regenerated on purpose): stand rifle idle / move-front, stand pistol idle / move-front, alert pistol idle
        self.assertEqual(rows(2438)["pr"], (49, 51))   # regenerated on purpose with the trimmed a10 graph (F116)
        self.assertEqual(rows(2664)["pp"], (42, 44))

        def names(antr):   # DCN2 clip names, to check the indices point at the class clips
            off, _ = entries[0x80000000 | antr]
            nn, na = struct.unpack_from("<HH", data, off + 4)
            table = off + 64 + ((nn * 2 + 3) & ~3)
            return [data[table + 48 * i: table + 48 * i + 32].split(b"\0")[0].decode() for i in range(na)]
        n239 = names(239)
        self.assertEqual((n239[125], n239[127], n239[107]), ("stand rifle idle", "stand rifle move-front", "stand pistol idle"))
        self.assertTrue("idle" in names(2438)[49] and "move-front" in names(2664)[44])   # "stand pistol idle%0": a permutation

    def test_custom_models_keeps_the_stance_key(self):
        """custom_models.apply drops anims.pak rows of imported model tags (< 0x40000000): the stance key is above that range."""
        self.assertGreaterEqual(0xC0000000 & 0xFFFFFFFF, 0x40000000)
        import convert_anims as ca
        self.assertEqual(ca.STANCE_KEY, 0xC0000000)


@unittest.skipUnless((ASSETS / "models.pak").exists(), "models.pak not built")
class HandMarkerTests(unittest.TestCase):
    def test_hand_markers_on_the_real_models(self):
        """level.c model_marker / model_node_bind against models.pak: the stand class hand markers of the a10 actors."""
        harness = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "anim.h"
typedef struct { uint8_t *data; uint16_t nodes, markers, regions, perms; uint32_t off[9]; uint8_t perm_choice; } model_t;
''' + perm_block() + "\n" + level_function("region_permutation") + "\n" + level_function("model_marker") + "\n" + level_function("model_node_bind") + r'''
static uint8_t *pak; static long pak_size;
static int load(uint32_t tag, model_t *m) {
    uint32_t count; memcpy(&count, pak + 4, 4);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t row[3]; memcpy(row, pak + 8 + 12 * i, 12);
        if (row[0] != tag) continue;
        m->data = pak + row[1];
        memcpy(&m->nodes, m->data + 4, 2); memcpy(&m->markers, m->data + 6, 2);
        memcpy(&m->regions, m->data + 8, 2); memcpy(&m->perms, m->data + 10, 2);
        memcpy(m->off, m->data + 36, 36);
        return 1;
    }
    return 0;
}
/* cinematic_mount's bind[] over every node, the reference for model_node_bind */
static void bind_all(const model_t *m, unsigned node, anim_mat_t *out) {
    anim_mat_t bind[ANIM_MAX_NODES], local;
    for (unsigned k = 0; k < m->nodes; k++) {
        const uint8_t *n = m->data + m->off[0] + 44 * k;
        int16_t parent; memcpy(&parent, n, 2);
        float q[4], t[3]; memcpy(t, n + 8, 12); memcpy(q, n + 20, 16);
        anim_mat_from(q, t, &local);
        if (parent >= 0 && parent < (int)k) anim_mat_mul(&bind[parent], &local, &bind[k]); else bind[k] = local;
    }
    *out = bind[node];
}
static void check(uint32_t tag, const char *name, unsigned want) {
    model_t m; assert(load(tag, &m));
    unsigned node; anim_mat_t mk, bind, ref, hand;
    assert(model_marker(&m, name, 0, &node, &mk) && node == want);
    model_node_bind(&m, node, &bind); bind_all(&m, node, &ref);
    for (int i = 0; i < 12; i++) assert(fabsf(bind.elem[i] - ref.elem[i]) < 1e-4f);
    anim_mat_mul(&bind, &mk, &hand);
    printf("%lu %s node %u hand %.3f %.3f %.3f\n", (unsigned long)tag, name, node, hand.elem[9], hand.elem[10], hand.elem[11]);
    assert(fabsf(hand.elem[9]) < 1.0f && fabsf(hand.elem[10]) < 1.0f && hand.elem[11] > 0.1f && hand.elem[11] < 1.3f);
    assert(!model_marker(&m, "no such marker", 0, &node, &mk));
}
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); assert(f && argc == 2);
    fseek(f, 0, SEEK_END); pak_size = ftell(f); fseek(f, 0, SEEK_SET);
    pak = malloc(pak_size); assert(fread(pak, 1, pak_size, f) == (size_t)pak_size); fclose(f);
    check(420, "right hand", 19);         /* marine */
    check(208, "RIGHT HAND", 19);         /* crewman, case-insensitive like models.c:768 */
    check(2415, "right hand elite", 21);  /* elite */
    check(2651, "right hand", 16);        /* grunt */
    puts("hands ok");
    return 0;
}
'''
        out = compile_run(harness, ["anim.c"], [ASSETS / "models.pak"])
        self.assertIn("hands ok", out, out)

    @unittest.skipUnless((ASSETS / "weapons.json").exists(), "weapons.json not built")
    def test_every_armed_variant_has_its_hand_marker(self):
        data = (ASSETS / "models.pak").read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        blobs = {struct.unpack_from("<I", data, 8 + 12 * i)[0]: struct.unpack_from("<II", data, 12 + 12 * i) for i in range(count)}

        def markers(tag):
            off, _ = blobs[tag]
            n = struct.unpack_from("<H", data, off + 6)[0]
            at = off + struct.unpack_from("<9I", data, off + 36)[3]
            return {data[at + 68 * i: at + 68 * i + 32].split(b"\0")[0].decode().lower() for i in range(n)
                    if data[at + 68 * i + 34] != 0xFF}
        # the a10 actor variants' unit models, by the character folder of the variant path
        model_of = {"crewman": 208, "marine": 420, "elite": 2415, "grunt": 2651, "captain": 402}
        info = json.loads((ASSETS / "weapons.json").read_text(encoding="utf-8"))
        weapons = {w["tag"] for w in info["weapons"] if not w.get("missing")}   # a kind the map lacks has tag NONE
        armed = [v for v in info["variants"] if v["weapon"] in weapons]
        self.assertEqual(len(armed), 8)   # security crewman, marine and its major, three elites, grunt and its major
        for v in armed:
            folder = v["path"].split("\\")[1]
            model = next(m for k, m in model_of.items() if folder.startswith(k))
            self.assertIn(v["hand"].lower(), markers(model), v["path"])


class HeldModelTests(unittest.TestCase):
    """A weapon that is no weapons.bin kind still goes in the hand (the lead's go 2026-10-26, her report that the sword elites hold nothing):
    the variant record carries the weapon's third person model (wpn_variant_t.held_model, was pad), OpenCE units.c:7675
    unit_ready_desired_weapon attaching every variant weapon at its hand marker. b30's elite commander holds the energy sword."""

    def test_the_variant_record_carries_the_held_model(self):
        import export_weapons as ew
        self.assertEqual(ew.VARIANT, "<6I2H3f2H2f2H6IHHf24s32s")
        self.assertEqual(struct.calcsize(ew.VARIANT), 144)
        self.assertEqual(struct.calcsize(ew.VARIANT[:ew.VARIANT.index("HHf") + 1]), 82)   # held_model at +82, after ai_trigger

    def test_held_model_rule(self):
        import export_weapons as ew

        class Tag:
            def __init__(self, index, node=None, path="t"):
                self.index, self.node, self.path = index, node or {}, path

        class Dep:
            def __init__(self, tag):
                self.tag = tag
        sword = Dep(Tag(2829, {"model": Dep(Tag(2830))}))
        self.assertEqual(ew.held_model_of(sword, "right hand elite"), 2830)
        self.assertEqual(ew.held_model_of(sword, ""), 0xFFFF)          # an integrated weapon (hunter, sentinel): nothing in a hand
        self.assertEqual(ew.held_model_of(None, "right hand"), 0xFFFF)  # unarmed
        self.assertEqual(ew.held_model_of(Dep(Tag(1, {"model": None})), "right hand"), 0xFFFF)

    def test_the_baker_gives_variant_held_models_the_held_atlas(self):
        import bake_impostors as bi
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "weapons.json").write_text(json.dumps({"weapons": [{"model": 171}, {}],
                                                             "variants": [{"held_model": 2830}, {"held_model": 0xFFFF}, {"held_model": 171}, {}]}))
            self.assertEqual(bi.held_weapon_models(Path(tmp)), {171, 2830})

    def test_b30_sword_elite_holds_the_sword(self):
        path = ROOT / "assets_build/b30/weapons.json"
        if not path.exists():
            self.skipTest("b30 not built")
        info = json.loads(path.read_text(encoding="utf-8"))
        if "held_model" not in info["variants"][0]:
            self.skipTest("b30 weapons.json predates held_model (export_weapons.py --map b30)")
        kinds = {w["tag"] for w in info["weapons"] if "tag" in w}
        sword = next(v for v in info["variants"] if v["path"].endswith("elite commander energy sword"))
        self.assertNotIn(sword["weapon"], kinds)   # no weapons.bin kind: the held_model path
        self.assertEqual((sword["weapon"], sword["held_model"], sword["hand"]), (2829, 2830, "right hand elite"))
        for v in info["variants"]:   # every variant with a hand marker and a weapon holds a model; an integrated weapon none
            self.assertEqual(v["held_model"] != 0xFFFF, bool(v["hand"]) and v["weapon"] != 0xFFFFFFFF, v["path"])


class HeldExtraRuntimeTests(unittest.TestCase):
    """level.c held_extra_*: a variant weapon that is no WPN_* kind is held by its held_model (OpenCE units.c:7675); the energy sword's
    additive blade makes it a mesh (held_mesh). The functions are copied from src/level.c and run against stubs."""

    def test_variant_record_field(self):
        header = (ROOT / "src/weapon.h").read_text(encoding="utf-8")
        self.assertIn("uint16_t held_model;", header)
        self.assertIn("#define WPN_HELD_NONE 0xFFFFu", header)

    def test_held_extra_functions(self):
        funcs = "\n".join(level_function(n) for n in ("held_extra_tag", "held_extra_model", "held_extra_add", "actor_held_model"))
        out = compile_run(r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "weapon.h"
#include "gameplay.h"
typedef struct { unsigned shaders; uint8_t *kind; uint8_t held_mesh; } model_t;
static model_t models[4];
static int16_t held_models[WPN_TYPES] = { -1, -1, -1, -1, -1, -1, -1, -1 };
#define HELD_EXTRA_MAX 4
static struct { uint16_t tag; int16_t model; } held_extra[HELD_EXTRA_MAX];
static unsigned held_extra_count;
static int skull_spoils_on(void) { return 0; }   /* #473 SPOILS: off here, the lookup is the plain held_models one */
static int spoils_held_alt(unsigned kind) { (void)kind; return -1; }
static wpn_variant_t variants[2];
int weapon_kind_for_tag(uint32_t tag) { return tag == 300 ? 1 : -1; }
const wpn_variant_t *wpn_variant_at(unsigned i) { return i < 2 ? &variants[i] : NULL; }
''' + funcs + r'''
int main(void) {
    static uint8_t sword_kinds[3] = { 0, 2, 2 }, gun_kinds[1] = { 0 };
    models[2].shaders = 3; models[2].kind = sword_kinds; models[3].shaders = 1; models[3].kind = gun_kinds;
    variants[0].weapon_tag = 2829; variants[0].held_model = 2830; strcpy(variants[0].hand_marker, "right hand elite");
    variants[1].weapon_tag = 300; variants[1].held_model = 171; strcpy(variants[1].hand_marker, "right hand");
    assert(held_extra_tag(&variants[0]) == 2830);
    assert(held_extra_tag(&variants[1]) == 0);               /* a kind: its record's model, not held_extra */
    variants[0].hand_marker[0] = 0; assert(held_extra_tag(&variants[0]) == 0); strcpy(variants[0].hand_marker, "right hand elite");
    variants[0].held_model = 0; assert(held_extra_tag(&variants[0]) == 0);   /* an older weapons.bin: pad 0 */
    variants[0].held_model = WPN_HELD_NONE; assert(held_extra_tag(&variants[0]) == 0);
    variants[0].held_model = 2830;
    gameplay_actor_t a; memset(&a, 0, sizeof(a));
    a.weapon = GP_WEAPON_UNKNOWN; a.vlink = GP_VLINK_LINKED; a.variant = 0;
    assert(actor_held_model(&a) == -1);                      /* not loaded in this BSP yet: counted, drawn as nothing */
    held_extra_add(2830, 2);
    assert(actor_held_model(&a) == 2 && models[2].held_mesh == 1);   /* the additive blade: its mesh */
    held_extra_add(2830, 3); assert(held_extra_count == 1);  /* once per tag */
    held_extra_add(1923, 3); assert(models[3].held_mesh == 0);       /* the fuel rod gun: a card */
    a.vlink = GP_VLINK_NONE; assert(actor_held_model(&a) == -2);
    a.weapon = GP_NO_WEAPON; assert(actor_held_model(&a) == -2);
    a.weapon = 1; held_models[1] = 3; assert(actor_held_model(&a) == 3);   /* a kind as before */
    puts("held extra ok");
    return 0;
}
''')
        self.assertIn("held extra ok", out)

    def test_capture_held_takes_the_variant_model(self):
        body = level_function("capture_held")
        self.assertIn("int w = actor_held_model(a);", body)
        self.assertIn("if (w == -2 || a->state == GP_DEAD || held_count >= GP_MAX_ACTORS) return;", body)
        self.assertIn("m->held_mesh", level_function("draw_held_cards"))
        self.assertIn("else held_extra_add((uint16_t)weapon_model, loaded_as[slot]);", level_function("hold_weapon"))


@unittest.skipUnless((ASSETS / "impostors.json").exists(), "impostors.json not built")
class HeldAtlasTests(unittest.TestCase):
    def test_held_weapons_get_64px_cells(self):
        rows = {r["tag"]: r for r in json.loads((ASSETS / "impostors.json").read_text(encoding="utf-8"))}
        for tag in (29, 1165, 2513, 2748):   # pistol, assault rifle, plasma rifle, plasma pistol third person models
            self.assertEqual(rows[tag].get("side"), 512, tag)
            self.assertTrue(rows[tag].get("held"), tag)

    def test_held_rule_is_outside_the_cache_fingerprint(self):
        """bake_scripted_impostors hashes bake_impostors.py above the command line marker: the held rule lives below it."""
        source = (ROOT / "tools/assets/bake_impostors.py").read_text(encoding="utf-8")
        above = source.split("# --- command line")[0]
        self.assertNotIn("weapons.json", above)
        self.assertNotIn("held", above)


class AlwaysVisibleTests(unittest.TestCase):
    """Weapons and grenades are never silently dropped (user ruling 2026-10-21): the card, else the mesh (src/level.c)."""
    source = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def test_held_atlases_keep_a_small_reserve(self):
        reserve = int(re.search(r"#define CARD_VRAM_RESERVE \((\d+)u \* 1024u\)", self.source).group(1))
        held = int(re.search(r"#define CARD_VRAM_RESERVE_HELD \((\d+)u \* 1024u\)", self.source).group(1))
        self.assertLess(held, reserve)
        self.assertIn("m->held_card && !cinema_mode ? CARD_VRAM_RESERVE_HELD : CARD_VRAM_RESERVE", self.source)

    def test_a_held_weapon_is_captured_without_its_card(self):
        body = level_function("capture_held")
        self.assertNotIn("card_mem", body)
        self.assertIn("if (w < 0) { held_no_model++; return; }", body)   # (counted for the HELD console row, held weapons piece a)

    def test_cards_fall_back_to_the_mesh(self):
        held = level_function("draw_held_cards")
        self.assertIn("draw_weapon_mesh(h->model, h->pos, h->r, h->lod, h->scale);", held)
        self.assertIn("im->half * h->scale", held)   # #96: a scaled cutscene weapon's card shrinks with it
        self.assertIn("DROPPED_WEAPON_REACH * DROPPED_WEAPON_REACH", held)
        self.assertIn("define DROPPED_WEAPON_REACH 60.0f", self.source)
        grenade = level_function("draw_grenade_card")
        self.assertIn("draw_weapon_mesh(w, head, r, PLACEMENT_LOD_AUTO, 1.0f);", grenade)
        self.assertIn("h->scale = pl->scale;", level_function("capture_cine_held"))
        self.assertIn("tmp.scale = scale;", level_function("draw_weapon_mesh"))
        mesh = level_function("draw_weapon_mesh")
        self.assertIn("draw_fade = 0.996f;", mesh)   # draw_regions draws every part on the translucent list while a fade is set
        self.assertIn("draw_regions(m,", mesh)

    def test_a_carded_actor_still_holds_its_weapon(self):
        body = level_function("draw_models")
        self.assertIn("capture_held_card(m, pl);", body)
        self.assertLess(body.index("capture_held_card(m, pl);"), body.index("pose_cull.on = 0;"))


class CutsceneHeldWeaponTests(unittest.TestCase):
    """User ruling 2026-10-22 (cutscenes only; "this is already true for gameplay"): a baked scene's weapon in a non-hero's hand is the gameplay held card
    (level.c capture_cine_held -> held_cards -> draw_held_cards). The gameplay functions are pinned: a later change to them is a decision, not a side effect."""

    # capture_held: 9c P2 (b6d2c20) added the seated-rider guard (a seat that cannot use the weapon puts it away, units.c:3117-3139); gameplay riders only, no cutscene change
    # held weapons pieces a + b: capture_held counts the armed bodies (the HELD console row) and also hands the weapon's `primary trigger` muzzle to gameplay (tests/test_held_muzzle.py); the card, its matrix and the cutscene path are unchanged
    # held weapons that are no kind (the energy sword, 2026-10-26): hold_weapon loads the variant's held_model, capture_held takes it through
    # actor_held_model, draw_held_cards draws a held_mesh model (an additive blade) as its mesh; the kinds' path and the cutscene path are unchanged
    # 2026-10-26 SH4DER-DC (docs/archive/graphics/SH4DER_DC.md (e)): capture_held records the holder (held_card_t.actor), draw_held_cards hands its phase to the sword's glow
    # 2026-10-27 her boot (FIREFIGHT / OUTPOST hands still a placeholder): draw_held_cards draws held_cards[0 .. held_mesh_upto) as the mesh; held_mesh_upto is 0 outside FIREFIGHT
    # 2026-10-27 her ruling ("don't fall back to the hip"): capture_held hands the muzzle through held_muzzle_capture (a posed hand only; no marker: past the hand along the weapon)
    # 2026-10-27 her ask (loot clutter): draw_held_cards skips a faded enemy-loot drop (ff_loot_hidden, the last 2 s blink of a 30 s loot item; src/ff_loot.h)
    # 2026-10-27 NO GUN CARDS (her decision): draw_held_cards stops a campaign gun mesh at FF_HELD_MESH_REACH too (the rocket launcher has no low geometry); gameplay only
    # 2026-10-28 her follow-up: held_card_t.lod, the carrier's map editor LOD (capture_held / capture_cine_held), passed to draw_weapon_mesh
    # 2026-11-08 #132 SH4ZAM sweep: draw_held_cards' 4 reach gates and draw_weapon_mesh's near gate spelled shz_vec2_magnitude_sqr / shz_mag_sqr3f (same terms, same order: float code identical, kos-cc objdump)
    # 2026-11-03 F15.h 90a7252b: capture_held takes the cyborg right hand for a match bot (mp_mode only, campaign object identical); the pin stays a decision (Parity)
    # 2026-11-09 #214: capture_held holds the Oddball ball at a carrier bot's hand in place of its gun, no muzzle (DCE_MULTIPLAYER only, campaign object identical)
    # 2026-11-14 #350: capture_held hands an integrated weapon's muzzle (the Hunter: no weapon model, no hand marker) from the BODY's `primary trigger` (body_muzzle_capture,
    #   OpenCE weapons.c:1897-1908 + :2452); no card, the held weapons and the cutscene path are unchanged
    # 2026-11-16 #385: capture_held also records the left hand for a grenade throw (4c6998b1, its duplicate declaration fixed ce42a3b1); the held weapons unchanged
    GAMEPLAY = {"capture_held": "872b04c5ab35ef5c", "capture_held_card": "d541028585941c5a", "draw_held_cards": "1bbf6998c5c64ab4",
                "hold_weapon": "e9564e35d7957750", "draw_weapon_mesh": "a9dc6f442a1049bd"}   # 2026-11-07 #96: held_card_t.scale (1 for every gameplay card; a cutscene weapon's own object_set_scale) and draw_weapon_mesh's scale argument; 2026-10-28 her b7 boot: a campaign gun is its lowest geometry at every distance; draw_held_cards 2026-10-29 (185ca1b): a dead unit's grenades show their equipment model

    def test_the_gameplay_held_weapon_code_is_unchanged(self):
        import hashlib
        for name, digest in self.GAMEPLAY.items():
            body = level_function(name).replace("\r\n", "\n")
            self.assertEqual(hashlib.sha256(body.encode()).hexdigest()[:16], digest, name)

    def test_only_a_baked_scene_sets_or_reads_cine_held(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        writes = re.findall(r"[\w>.-]+cine_held\s*=[^=]", source)
        self.assertEqual(len(writes), 1, writes)                                       # cinematic_models alone; gameplay placements are memset to 0
        self.assertIn("cine_held=(uint8_t)cine_held_card_test", source)
        draw = level_function("draw_models")
        self.assertEqual(draw.count("pl->cine_held"), 1)
        self.assertIn("if (pl->cine_held) {", draw)
        self.assertEqual(source.count("capture_cine_held("), 2)                        # the definition and the one call
        self.assertEqual(source.count("cinematic_set_held_card_test("), 1)             # preload_scene_models alone (a baked scene): gameplay never asks cinematic_model_uses

    def test_the_hero_holders_keep_their_meshes(self):
        rule = level_function("cine_held_card_test")
        self.assertIn("weapon_def(k)", rule)                                           # a weapon model of weapons.bin, the models hold_weapon / capture_held already draw as cards
        self.assertIn(r'"characters\\captain\\captain"', rule)
        self.assertIn("is_cortana_model_name(name)", rule)                            # both retail Cortanas (a10 / d40 cortana, b40 / c40 halo_enhanced)


if __name__ == "__main__":
    unittest.main()
