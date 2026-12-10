"""OUTPOST roster data (Halo: DCE DEPARTURE, not OpenCE): tools/assets/outpost_roster.py (the 21 rows, outpost_roster.bin, src/outpost_roster_data.h), the plan's tables read back out of
docs/archive/outpost/OUTPOST.md (3.4 unlocks, section 8 bots), the host C test (tests/outpost_roster_test.c) and the staging beside the FIREFIGHT hosts (build_map.py)."""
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
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import outpost_roster as orr  # noqa: E402


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


PLAN = read("docs/archive/outpost/OUTPOST.md") if (ROOT / "docs/archive/outpost/OUTPOST.md").exists() else ""
ARENA_WORDS = {"LANDFALL": "LANDFALL", "SALT PAN": "SALT_PAN", "KESTREL YARD": "KESTREL_YARD", "VARGA RING": "VARGA_RING", "LOW CAIRN": "LOW_CAIRN", "DEAD LIGHT": "DEAD_LIGHT",
               "PURGATORY": "PURGATORY", "TERMINUS": "TERMINUS"}
WEAPON_WORDS = {"AR": "RIFLE", "shotgun": "SHOTGUN", "SMG-class": "PLASMA_RIFLE", "sniper": "SNIPER", "pistol": "PISTOL", "rocket": "ROCKET"}
DRIVE_WORDS = {"L": "LOVES", "N": "IF_NOBODY", "R": "REFUSES"}
SIDE_WORDS = {"flood": "FLOOD", "covenant": "COVENANT", "forerunner": "FORERUNNER"}


def plan_unlocks():
    """3.4's table: {(arena, side): what the first clear unlocks as text} for the 21 slots it lists (TERMINUS is one row, any side)."""
    out = {}
    for m in re.finditer(r"^\| ([A-Z ]+): (?:FLOOD|F) / (?:COVENANT|C) / (?:FORERUNNER|FR) \| (.+?) \|$", PLAN, re.M):
        arena = ARENA_WORDS[m.group(1)]
        items = [x.strip() for x in m.group(2).split(" / ")]
        assert len(items) == 3, m.group(0)
        for side, item in zip(orr.SIDES, items):
            out[(arena, side)] = item
    return out


def plan_bots():
    """Section 8's table: callsign -> (kind, armoured, gender, skill, weapon, drive, style, unlock text)."""
    start = PLAN.index("| # | callsign | kind | gender | body | skill | weapon | drive | style in one line | unlock |")
    rows = {}
    for line in PLAN[start:].splitlines()[2:]:
        if not line.startswith("|"):
            break
        c = [x.strip() for x in line.strip().strip("|").split("|")]
        assert len(c) == 10, line
        rows[c[1]] = ("MAR" if c[2].startswith("marine") else "SP", "(armoured)" in c[2], c[3], c[5], WEAPON_WORDS[c[6]], DRIVE_WORDS[c[7]], c[8], c[9])
    return rows


class Rows(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = orr.build_rows()

    def test_shape(self):
        r = self.rows
        self.assertEqual(len(r), 21)
        self.assertEqual([x["id"] for x in r], list(range(1, 22)))
        self.assertEqual(len({x["callsign"] for x in r}), 21)
        for x in r:
            self.assertRegex(x["callsign"], r"^[A-Z]{1,8}$")
        self.assertEqual(r[20]["callsign"], "CHIEF")
        self.assertTrue(r[20]["flags"] & orr.F_REWARD)

    def test_eight_women_twelve_men(self):
        bots = self.rows[:20]
        women = [b["callsign"] for b in bots if b["gender"] == 1]
        self.assertEqual(sorted(women), sorted(["REEF", "QUILL", "SALVE", "SLOE", "LANTERN", "TALLOW", "JUNEBUG", "CINDER"]))
        self.assertEqual((len(women), len(bots) - len(women)), (8, 12))
        spartans = [b for b in bots if b["kind"] == 0]
        self.assertEqual((len(spartans), sum(b["gender"] for b in spartans)), (11, 5))   # plan 8: Spartans 11 (5 F), marines 9 (3 F)
        self.assertEqual(sum(b["gender"] for b in bots if b["kind"] == 1), 3)

    def test_voice_follows_gender(self):
        for b in self.rows[:20]:
            if b["gender"]:
                self.assertIn(orr.VOICES[b["voice_bank"]], ("MARINE_TOUGH", "MARINE_SASSY"), b["callsign"])
            else:
                self.assertIn(orr.VOICES[b["voice_bank"]], ("MARINE_PEREZ", "MARINE_AUSSIE", "MARINE_TIMID", "SGT_GRUFF", "SGT_CAUTIOUS"), b["callsign"])   # CROSS is the last choice
        self.assertEqual(orr.VOICES[self.rows[20]["voice_bank"]], "CE_CHIEF_HURT")

    def test_interests_are_three_or_four(self):
        for b in self.rows[:20]:
            self.assertIn(bin(b["interests"]).count("1"), (3, 4), b["callsign"])
        self.assertEqual(self.rows[20]["interests"], 0)

    def test_no_flirt_by_default_and_the_companions_keep_their_numbers(self):
        for b in self.rows:
            self.assertEqual(b["flirt"], 0)   # 83's overlay sets it: the three existing bios have partners, the rest are not authored
        bots = read("src/firefight_bots.h")
        for name, argb, talk, pref, age in (("REEF", "0xff4f8cffu", 4, "FFB_PREF_LOVES", 34), ("KILN", "0xffe05050u", 2, "FFB_PREF_IF_NOBODY", 41), ("QUILL", "0xfff0f0f0u", 3, "FFB_PREF_REFUSES", 24)):
            self.assertRegex(bots, rf'"{name}", "[A-Za-z ]+", {argb}, "[A-Z]+", {talk}, {pref}, {age},')
            row = next(b for b in self.rows if b["callsign"] == name)
            self.assertEqual((row["argb"], row["talk"], row["drive_pref"], row["age"]), (int(argb[:-1], 16), talk, orr.DRIVE.index(pref[9:]), age))
            self.assertTrue(row["flags"] & orr.F_FIXED_COLOUR)
            self.assertFalse(row["flags"] & orr.F_TEXT_PENDING)
        self.assertTrue(all(b["flags"] & orr.F_TEXT_PENDING for b in self.rows[3:20]))
        self.assertTrue(all(b["argb"] == 0 for b in self.rows[3:20]))   # seeded colours (outpost_bodies.h), never the companions'

    def test_companion_cards_are_the_ffb_people_text(self):
        card = orr.companion_card()
        self.assertEqual(sorted(card), ["KILN", "QUILL", "REEF"])
        for name in card:
            for k in orr.STRING_FIELDS:
                self.assertTrue(card[name]["strings"][k], (name, k))
        self.assertIn("marine sergeant", card["REEF"]["strings"]["backstory"])
        self.assertIn("Tamsin Ouko", card["REEF"]["strings"]["full"])


@unittest.skipUnless(PLAN, "docs/archive is git-ignored")
class PlanTables(unittest.TestCase):
    """The data is the plan's: parse both tables out of docs/archive/outpost/OUTPOST.md."""

    def test_section_8_table(self):
        plan = plan_bots()
        self.assertEqual(len(plan), 20)
        rows = {r["callsign"]: r for r in orr.build_rows()}
        for call, (kind, armoured, gender, skill, weapon, drive, style, _unlock) in plan.items():
            r = rows[call]
            self.assertEqual(orr.KIND[r["kind"]], kind, call)
            self.assertEqual(bool(r["flags"] & orr.F_ARMOURED), armoured, call)
            self.assertEqual(orr.GENDER[r["gender"]], gender, call)
            self.assertEqual(orr.SKILLS[r["skill"]], skill, call)
            self.assertEqual(orr.WEAPONS[r["pref_weapon"]], weapon, call)
            self.assertEqual(orr.DRIVE[r["drive_pref"]], drive, call)
            if call in orr.COMPANIONS:
                continue
            style_row = next(x for x in orr.ROWS if x[0] == call)[11]
            self.assertEqual(style_row, style, call)

    def test_section_8_unlock_column_and_3_4_table(self):
        plan = plan_bots()
        slots = plan_unlocks()
        self.assertEqual(len(slots), 21)   # 7 arenas x 3 sides: TERMINUS is "any" in its own row
        # 3.4 -> the bots: every callsign it names, at its (arena, side)
        by_slot = {}
        for slot, item in slots.items():
            if re.fullmatch(r"[A-Z]+", item):
                by_slot[slot] = item
        self.assertEqual(len(by_slot), 19)   # 21 slots - the 2 facility slots: the 19 bots the first clears unlock (REEF is the start, the reward is TERMINUS)
        rows = {r["callsign"]: r for r in orr.build_rows()}
        for (arena, side), call in by_slot.items():
            r = rows[call]
            self.assertEqual((orr.ARENAS[r["unlock_arena"]], orr.SIDES[r["unlock_side"]]), (arena, side), call)
        # section 8's own unlock column says the same
        for call, (*_rest, unlock) in plan.items():
            r = rows[call]
            if unlock == "start":
                self.assertEqual((r["unlock_arena"], r["unlock_side"]), (orr.NONE, orr.NONE), call)
            else:
                m = re.fullmatch(r"([A-Z ]+) / (flood|covenant|forerunner)", unlock)
                self.assertTrue(m, unlock)
                self.assertEqual((orr.ARENAS[r["unlock_arena"]], orr.SIDES[r["unlock_side"]]), (ARENA_WORDS[m.group(1)], SIDE_WORDS[m.group(2)]), call)
        # the two facility slots
        self.assertIn("BASE", slots[("KESTREL_YARD", "FORERUNNER")])
        self.assertIn("facility upgrade", slots[("PURGATORY", "FORERUNNER")])

    def test_every_id_has_exactly_one_unlock_source(self):
        rows = orr.build_rows()
        table = orr.contract_table()
        self.assertEqual(len(table), 24)
        for r in rows:
            if r["unlock_arena"] == orr.NONE:
                sources = [i for i, t in enumerate(table) if t == r["id"]]
                self.assertEqual((r["callsign"], sources), ("REEF", []))   # the start
            elif r["unlock_side"] == orr.ANY_SIDE:
                sources = [i for i, t in enumerate(table) if t == r["id"]]
                self.assertEqual(sources, [orr.contract(orr.ARENAS[r["unlock_arena"]], s) for s in orr.SIDES], r["callsign"])   # TERMINUS, any side
                self.assertEqual(r["callsign"], "CHIEF")
            else:
                self.assertEqual([i for i, t in enumerate(table) if t == r["id"]], [orr.contract(orr.ARENAS[r["unlock_arena"]], orr.SIDES[r["unlock_side"]])], r["callsign"])
        self.assertEqual(sum(1 for t in table if t == orr.UNLOCK_BASE), 1)
        self.assertEqual(sum(1 for t in table if t == orr.UNLOCK_UPGRADE), 1)
        self.assertEqual(sum(1 for t in table if 1 <= t <= 20), 19)   # 19 bots from first clears + REEF at the start = the 20 recruitable
        self.assertEqual([t for t in table[21:]], [21, 21, 21])
        self.assertNotIn(0, table)   # every slot opens something

    def test_weapon_order_is_weapon_h(self):
        enum = re.search(r"enum \{ (WPN_PISTOL.*?), WPN_TYPES \};", read("src/weapon.h")).group(1)
        self.assertEqual([x.strip()[4:] for x in enum.split(",")], list(orr.WEAPONS))
        self.assertIn(f"FFR_WEAPONS {len(orr.WEAPONS)}", read("src/firefight_record.h"))

    def test_weapon_words_are_the_records(self):
        rec = re.search(r"ffr_weapon_names\[FFR_WEAPONS\] = \{ (.*?) \};", read("src/firefight_record.h")).group(1)
        words = re.findall(r'"([^"]+)"', rec)
        header = re.search(r"opr_weapon_names\[\] = \{ (.*?) \};", read("src/outpost_roster_data.h")).group(1)
        self.assertEqual(re.findall(r'"([^"]+)"', header), words)

    def test_drive_order_is_the_bots_header(self):
        m = re.search(r"enum \{ FFB_PREF_LOVES, FFB_PREF_IF_NOBODY, FFB_PREF_REFUSES \}", read("src/firefight_bots.h"))
        self.assertTrue(m)
        self.assertEqual(orr.DRIVE, ("LOVES", "IF_NOBODY", "REFUSES"))

    def test_interest_list_is_the_plans(self):
        m = re.search(r"\*\*INTERESTS\*\* pick up to 3 of 16 \(a bit mask: ([A-Z ,]+)", PLAN)
        self.assertEqual([x.strip().replace(" ", "_") for x in m.group(1).split(",")], list(orr.INTERESTS))


class Files(unittest.TestCase):
    def test_bin_layout(self):
        d = orr.roster_bytes()
        self.assertEqual(d[:4], b"OPRS")
        version, count, row_bytes, strings, pool_off, pool_size = struct.unpack_from("<BBBBII", d, 4)
        self.assertEqual((version, count, row_bytes, strings), (1, 21, 40, 9))
        self.assertEqual(pool_off, 16 + 21 * 40)
        self.assertEqual(pool_off + pool_size, len(d))
        self.assertLess(len(d), 16 * 1024)   # plan 4: about 9 KB with the authored text; this one has 83's text still to come
        pool = d[pool_off:]
        self.assertTrue(pool.endswith(b"\0"))
        self.assertTrue(all(0x20 <= c <= 0x7E or c == 0 for c in pool))
        row = d[16:16 + 40]
        self.assertEqual(row[:9], b"REEF\0\0\0\0\0")
        self.assertEqual(row[9], 1)
        self.assertEqual(struct.unpack_from("<I", row, 24)[0], 0xff4f8cff)
        self.assertEqual(row[32:], b"\0" * 8)
        text_off = struct.unpack_from("<H", row, 30)[0]
        self.assertEqual(pool[text_off:].split(b"\0")[0], b"Tamsin Ouko")

    def test_header_is_current(self):
        self.assertEqual(read("src/outpost_roster_data.h"), orr.header_text(), "run: python tools/assets/outpost_roster.py header")

    def test_overlay_fills_a_card(self):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "t.json"
            card = {k: f"text {k}" for k in orr.STRING_FIELDS}
            card.update(age=29, talk=1, interests=["SNIPING", "QUIET", "STARS"], flirt=1, interested_in="F")
            f.write_text(json.dumps({"version": 1, "cards": {"FLINT": card, "NAILS": {"hometown": "Somewhere."}}}), encoding="utf-8")
            old = orr.OVERLAY
            orr.OVERLAY = f
            try:
                rows = {r["callsign"]: r for r in orr.build_rows()}
                d = orr.roster_bytes()
            finally:
                orr.OVERLAY = old
        self.assertEqual((rows["FLINT"]["age"], rows["FLINT"]["flirt"], rows["FLINT"]["interested_in"]), (29, 1, 2))
        self.assertFalse(rows["FLINT"]["flags"] & orr.F_TEXT_PENDING)   # all nine strings
        self.assertTrue(rows["NAILS"]["flags"] & orr.F_TEXT_PENDING)    # one string only
        self.assertEqual(rows["NAILS"]["text"]["hometown"], "Somewhere.")
        self.assertIn(b"text backstory\0", d)

    def test_non_ascii_text_is_refused(self):
        with self.assertRaises(ValueError):
            orr.check_text("café")

    def test_c_header_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            bin_path = Path(tmp) / "outpost_roster.bin"
            bin_path.write_bytes(orr.roster_bytes())
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_roster_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(bin_path)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_roster_test: ok", out.stdout)
        self.assertIn("full Tamsin Ouko | Dov Reznik | Sorrel Aldana", out.stdout)


class Staging(unittest.TestCase):
    def test_the_hosts_file_list_and_staging(self):
        import build_map
        self.assertIn("outpost_roster.bin", build_map.FIREFIGHT_HOST_FILES)
        self.assertEqual(orr.BIN_NAME, "outpost_roster.bin")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            src.mkdir()
            (src / "models.pak").write_bytes(b"x")
            disc = Path(tmp) / "disc"
            # no roster in the source: the staged host still gets the tool's file
            self.assertGreater(build_map.stage_firefight_host(disc, src), 0)
            self.assertEqual((disc / build_map.FIREFIGHT_HOST_FOLDER / "outpost_roster.bin").read_bytes(), orr.roster_bytes())
            # a roster beside the host's files wins (a hand-built one)
            (src / "outpost_roster.bin").write_bytes(b"mine")
            build_map.stage_firefight_host(disc, src)
            self.assertEqual((disc / build_map.FIREFIGHT_HOST_FOLDER / "outpost_roster.bin").read_bytes(), b"mine")
            self.assertEqual(build_map.stage_firefight_host(Path(tmp) / "none", Path(tmp) / "empty"), 0)   # no models.pak: nothing made

    def test_stage_map_hosts_only(self):
        src = read("tools/assets/build_map.py")
        self.assertIn("if name in FIREFIGHT_HOSTS:", src)
        self.assertIn("outpost_roster.BIN_NAME", src)
        self.assertEqual(set(orr.ARENAS), set(ARENA_WORDS.values()))


if __name__ == "__main__":
    unittest.main()
