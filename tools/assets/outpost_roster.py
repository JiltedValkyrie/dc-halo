#!/usr/bin/env python3
"""OUTPOST roster data (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no roster; docs/archive/outpost/OUTPOST.md 3.1, 3.4, section 8).

  python tools/assets/outpost_roster.py bin [PATH]      write outpost_roster.bin (default assets_build/outpost_roster.bin)
  python tools/assets/outpost_roster.py header [PATH]   write src/outpost_roster_data.h (the numbers of the same table; the text stays in the bin)
  python tools/assets/outpost_roster.py check           fail when src/outpost_roster_data.h is not what `header` writes

The 21 rows (20 recruitable bots + the reserved reward entry, roster id 21) are ROWS below, from the plan's section 8 table; their unlock sources are the plan's 3.4 table.
tests/test_outpost_roster.py reads both tables back out of the plan and fails when this file disagrees with it.

File layout (little endian), read by src/outpost_roster_data.h opr_parse:
  header 16 B   "OPRS", version u8 (1), count u8 (21), row_bytes u8 (40), strings u8 (9), pool_off u32, pool_size u32
  rows          count x 40 B: callsign[9] (A-Z, NUL padded), id u8 (1..21), kind u8, gender u8, age u8 (0 = not told), skill u8, pref_weapon u8 (weapon.h WPN_ order),
                drive_pref u8 (FFB_PREF_*), drive_skill u8 (0..3), voice_bank u8, talk u8 (1..4), flirt u8, interested_in u8 (bit 0 M, bit 1 F), unlock_arena u8,
                unlock_side u8, flags u8, argb u32, interests u16, text_off u16 (into the pool), 8 B reserved (zero)
  pool          per row, 9 NUL terminated printable ASCII strings in the order of STRING_FIELDS (the codex card); text_off is the first of them.

Card text: the three companions' (REEF, KILN, QUILL) is src/firefight_bots.h ffb_people, read here so the card has one source. The other 17 rows carry the plan's
one line style (shown as "how it shows in a fight") and the kind / skill / driving words until the authored text lands: tools/assets/outpost_roster_text.json (optional,
83's) overlays any row by callsign: {"version": 1, "cards": {"FLINT": {"full": ..., "age": 29, "talk": 1, "interests": ["SNIPING", "QUIET"], "flirt": 0, "interested_in": "MF",
"rank_role": ..., "hometown": ..., "relationship": ..., "driving": ..., "saying": ..., "fight_tell": ..., "backstory": ..., "namesake": ...}}}. A row whose card the overlay completes
(all nine strings) loses its TEXT_PENDING flag.
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BOTS_H = ROOT / "src" / "firefight_bots.h"
HEADER_OUT = ROOT / "src" / "outpost_roster_data.h"
OVERLAY = Path(__file__).resolve().parent / "outpost_roster_text.json"
BIN_NAME = "outpost_roster.bin"

MAGIC = b"OPRS"
VERSION = 1
HEADER_BYTES = 16
ROW_BYTES = 40
COUNT = 21
REWARD_ID = 21

KIND = ("SP", "MAR")                                   # Spartan class body / marine class body
GENDER = ("M", "F")
SKILLS = ("DRIVER", "GUNNER", "SNIPER", "MEDIC", "SHOTGUN", "RUNNER", "ANCHOR", "SCOUT", "DEMO", "ENGINEER", "RIFLEMAN", "MARKSMAN")   # plan 3.1: the 12 effects
WEAPONS = ("PISTOL", "RIFLE", "PLASMA_PISTOL", "PLASMA_RIFLE", "SNIPER", "SHOTGUN", "ROCKET", "NEEDLER")   # src/weapon.h WPN_ order (= firefight_record.h FFR_WEAPONS)
DRIVE = ("LOVES", "IF_NOBODY", "REFUSES")              # src/firefight_bots.h FFB_PREF_*
SIDES = ("FLOOD", "COVENANT", "FORERUNNER")            # plan 3.4: F / C / FR, the order of the contract slots
ARENAS = ("LANDFALL", "SALT_PAN", "KESTREL_YARD", "VARGA_RING", "LOW_CAIRN", "DEAD_LIGHT", "PURGATORY", "TERMINUS")   # plan 3.4: #1..#8
INTERESTS = ("VEHICLES", "SNIPING", "SHOTGUNS", "ROCKETS", "RUNNING", "TURRETS", "MUSIC", "COOKING", "MECHANICS", "SEA", "STARS", "BOOKS", "BOARD_GAMES", "DOGS", "OLD_WAR_STORIES", "QUIET")   # plan 3.3
VOICES = ("MARINE_TOUGH", "MARINE_SASSY", "MARINE_PEREZ", "MARINE_AUSSIE", "MARINE_TIMID", "MARINE_CROSS", "SGT_GRUFF", "SGT_CAUTIOUS", "CE_CHIEF_HURT")   # plan 2.3: 8 Halo 2 banks; 8 = the CE Chief's hurt / death only
STRING_FIELDS = ("full", "rank_role", "hometown", "relationship", "driving", "saying", "fight_tell", "backstory", "namesake")
NONE = 0xFF            # unlock_arena / unlock_side: no arena (the start); unlock_side: any side (the reward)
START = NONE
ANY_SIDE = NONE
UNLOCK_BASE = 0xF0     # opr_contract_unlock: the slot opens the BASE (plan 3.4, KESTREL YARD's third slot)
UNLOCK_UPGRADE = 0xF1  # ... a facility upgrade slot (PURGATORY's third)

F_FIXED_COLOUR = 1     # argb is the bot's colour (the companions and the reward); clear = seeded from the palette (src/outpost_bodies.h)
F_ARMOURED = 2         # the ODST type (NAILS, CINDER): a marine in armour, same marine body class
F_REWARD = 4           # roster id 21: granted by the TERMINUS clear, hidden until then, never recruited another way; chat name shows "(SIM)" after the callsign
F_TEXT_PENDING = 8     # the card text is the table's, not authored yet
SIM_ARGB = 0xff6b7d3a  # placeholder colour of the reward entry (his colour is for 83 / d2 to set)

# (callsign, kind, armoured, gender, skill, weapon, drive, drive_skill, voice, talk, interests, style, unlock_arena, unlock_side)
# plan section 8; drive_skill 0..3 and the voice banks, talk and interests of the 17 non-companions are DEFAULTS from the style line (O3 / 83 retune them):
# drive_skill: TORQUE the best driver 3, a bot that LOVES to drive 2, drives if nobody 1, refuses 0. SMG-class has no kind of its own among the 8 weapons: PLASMA_RIFLE (the fast burst).
ROWS = [
    ("REEF", "MAR", 0, "F", "ANCHOR", "RIFLE", "LOVES", 2, "MARINE_TOUGH", 4, ("SEA", "VEHICLES", "MUSIC", "MECHANICS"), "holds a point, calls the flank, hums", None, None),
    ("KILN", "SP", 0, "M", "GUNNER", "SHOTGUN", "IF_NOBODY", 1, "SGT_GRUFF", 2, ("TURRETS", "SHOTGUNS", "OLD_WAR_STORIES"), "short bursts, takes orders literally, prefers the turret", "LANDFALL", "FLOOD"),
    ("QUILL", "SP", 0, "F", "SCOUT", "PLASMA_RIFLE", "REFUSES", 0, "MARINE_SASSY", 3, ("BOOKS", "QUIET", "STARS"), "scribe, stays close, rides the gun", "LOW_CAIRN", "FLOOD"),
    ("FLINT", "SP", 0, "M", "SNIPER", "SNIPER", "REFUSES", 0, "MARINE_PEREZ", 1, ("SNIPING", "QUIET", "STARS"), "patient, far, one shot one call-out", "SALT_PAN", "FLOOD"),
    ("SALVE", "SP", 0, "F", "MEDIC", "PISTOL", "IF_NOBODY", 1, "MARINE_TOUGH", 2, ("QUIET", "DOGS", "BOOKS"), "heads for the downed first, calm", "LOW_CAIRN", "FORERUNNER"),
    ("TORQUE", "SP", 0, "M", "DRIVER", "RIFLE", "LOVES", 3, "MARINE_AUSSIE", 3, ("VEHICLES", "MECHANICS", "MUSIC"), "best driver, a crash is \"a bump\"", "KESTREL_YARD", "FLOOD"),
    ("SLOE", "SP", 0, "F", "RUNNER", "SHOTGUN", "IF_NOBODY", 1, "MARINE_SASSY", 2, ("RUNNING", "MUSIC", "SHOTGUNS"), "flanks and melees, never stands still", "SALT_PAN", "FORERUNNER"),
    ("HASP", "SP", 0, "M", "SHOTGUN", "SHOTGUN", "IF_NOBODY", 1, "MARINE_AUSSIE", 3, ("SHOTGUNS", "MUSIC", "BOARD_GAMES"), "breaches close, cheerful, bad at waiting", "VARGA_RING", "FLOOD"),
    ("LANTERN", "SP", 0, "F", "SCOUT", "RIFLE", "REFUSES", 0, "MARINE_TOUGH", 1, ("STARS", "QUIET", "BOOKS"), "spots and marks, quiet, afraid of the dark and says so", "DEAD_LIGHT", "FLOOD"),
    ("BRIGAND", "SP", 0, "M", "DEMO", "ROCKET", "IF_NOBODY", 1, "MARINE_PEREZ", 3, ("ROCKETS", "BOARD_GAMES", "OLD_WAR_STORIES"), "grenades first, laughs at his own plans", "PURGATORY", "FLOOD"),
    ("TALLOW", "SP", 0, "F", "ENGINEER", "RIFLE", "LOVES", 2, "MARINE_SASSY", 3, ("MECHANICS", "VEHICLES", "BOOKS"), "refills ammo, fixes the motor pool, talks to machines", "LANDFALL", "COVENANT"),
    ("GANTRY", "SP", 0, "M", "GUNNER", "ROCKET", "IF_NOBODY", 1, "SGT_GRUFF", 4, ("TURRETS", "ROCKETS", "DOGS"), "turret man, loud, loyal", "PURGATORY", "COVENANT"),
    ("BISCUIT", "MAR", 0, "M", "MARKSMAN", "PISTOL", "IF_NOBODY", 1, "MARINE_TIMID", 3, ("COOKING", "BOARD_GAMES", "DOGS"), "the squad cook, brings snacks to every briefing", "VARGA_RING", "FORERUNNER"),
    ("HOLLER", "MAR", 0, "M", "GUNNER", "RIFLE", "IF_NOBODY", 1, "MARINE_AUSSIE", 4, ("TURRETS", "MUSIC", "RUNNING"), "turret and noise, shouts every call-out", "KESTREL_YARD", "COVENANT"),
    ("SPUD", "MAR", 0, "M", "DRIVER", "RIFLE", "LOVES", 2, "MARINE_TIMID", 4, ("VEHICLES", "DOGS", "MUSIC"), "green driver, huge enthusiasm", "LANDFALL", "FORERUNNER"),
    ("MOTHBALL", "MAR", 0, "M", "SNIPER", "SNIPER", "REFUSES", 0, "SGT_CAUTIOUS", 1, ("SNIPING", "OLD_WAR_STORIES", "QUIET", "BOOKS"), "old, slow, careful, keeps a pocket photo", "SALT_PAN", "COVENANT"),
    ("NAILS", "MAR", 1, "M", "SHOTGUN", "SHOTGUN", "IF_NOBODY", 1, "MARINE_PEREZ", 2, ("SHOTGUNS", "OLD_WAR_STORIES", "BOARD_GAMES"), "ODST type, does not retreat", "VARGA_RING", "COVENANT"),
    ("PAPER", "MAR", 0, "M", "MEDIC", "PISTOL", "IF_NOBODY", 1, "MARINE_TIMID", 2, ("BOOKS", "QUIET", "COOKING"), "a medic who writes everything down", "LOW_CAIRN", "COVENANT"),
    ("JUNEBUG", "MAR", 0, "F", "RUNNER", "PLASMA_RIFLE", "IF_NOBODY", 1, "MARINE_SASSY", 3, ("RUNNING", "STARS", "MUSIC"), "small, fast, likes the flares", "DEAD_LIGHT", "FORERUNNER"),
    ("CINDER", "MAR", 1, "F", "DEMO", "ROCKET", "IF_NOBODY", 1, "MARINE_TOUGH", 2, ("ROCKETS", "RUNNING", "MUSIC"), "ODST type, grins before every launch", "DEAD_LIGHT", "COVENANT"),
    # roster id 21 (plan 3.4): the TERMINUS clear, any side. Chat name CHIEF (SIM), no lines of his own: talk 1, no flirt, the CE Chief's hurt / death clips only.
    ("CHIEF", "SP", 0, "M", "ANCHOR", "RIFLE", "LOVES", 2, "CE_CHIEF_HURT", 1, (), "a combat simulation of the Chief's recorded engagements", "TERMINUS", None),
]
COMPANIONS = ("REEF", "KILN", "QUILL")
# plan 3.4: the slots that open something other than a bot
NON_BOT_SLOTS = {("KESTREL_YARD", "FORERUNNER"): UNLOCK_BASE, ("PURGATORY", "FORERUNNER"): UNLOCK_UPGRADE}
SKILL_WORD = {"DRIVER": "Driver", "GUNNER": "Gunner", "SNIPER": "Sniper", "MEDIC": "Medic", "SHOTGUN": "Shotgun", "RUNNER": "Runner", "ANCHOR": "Anchor", "SCOUT": "Scout",
              "DEMO": "Demolitions", "ENGINEER": "Engineer", "RIFLEMAN": "Rifleman", "MARKSMAN": "Marksman"}
DRIVE_WORD = {"LOVES": "Loves to drive. Takes the wheel first.", "IF_NOBODY": "Drives if nobody else will.", "REFUSES": "Refuses to drive. Rides the gun."}   # the companions' own wording


def index(table, name):
    return table.index(name)


def contract(arena, side):
    """The contract slot (plan 3.4: 8 arenas x 3 sides = a 24 bit mask), arena * 3 + side. 77's missions header owns the mask: this is the bit order the plan's table has."""
    return index(ARENAS, arena) * 3 + index(SIDES, side)


def companion_card():
    """ffb_people of src/firefight_bots.h -> {callsign: {name, full, argb, talk, drive_pref, age, strings...}} (one source for the three cards)."""
    src = BOTS_H.read_text(encoding="utf-8")
    body = src[src.index("ffb_people[FFB_BOTS] = {"):]
    body = body[:body.index("\n};")]
    tok = re.compile(r'"((?:[^"\\]|\\.)*)"|(0x[0-9a-fA-F]+)u?|(FFB_PREF_\w+)|(\b\d+\b)')
    out = {}
    for block in re.split(r"\n    \{", body)[1:]:
        vals = []
        for m in tok.finditer(block):
            if m.group(1) is not None:
                vals.append(m.group(1).replace('\\"', '"').replace("\\\\", "\\"))
            elif m.group(2):
                vals.append(int(m.group(2), 16))
            elif m.group(3):
                vals.append(("LOVES", "IF_NOBODY", "REFUSES")[("FFB_PREF_LOVES", "FFB_PREF_IF_NOBODY", "FFB_PREF_REFUSES").index(m.group(3))])
            elif m.group(4):
                vals.append(int(m.group(4)))
        # name, full, argb, colour word, talk, drive_pref, age, rank_role, hometown, relationship, driving, saying, fight_tell, backstory, namesake
        # (the comment "/* bot 2, Blue */" holds a digit the tokenizer reads first: drop leading numbers before the name)
        while vals and not isinstance(vals[0], str):
            vals.pop(0)
        name, full, argb, _colour, talk, drive, age = vals[:7]
        strings = dict(zip(STRING_FIELDS[1:], vals[7:15]))
        strings["full"] = full
        out[name] = dict(argb=argb, talk=talk, drive=drive, age=age, strings=strings)
    return out


def overlay():
    if not OVERLAY.exists():
        return {}
    data = json.loads(OVERLAY.read_text(encoding="utf-8"))
    if data.get("version") != 1:
        raise ValueError("outpost_roster_text.json: version 1 expected")
    return data.get("cards", {})


def mask_of(names, table):
    m = 0
    for n in names:
        m |= 1 << index(table, n)
    return m


def build_rows():
    """The 21 rows as dicts (numbers and strings), companions and overlay applied."""
    comp = companion_card()
    over = overlay()
    rows = []
    for i, (call, kind, armoured, gender, skill, weapon, drive, dskill, voice, talk, interests, style, arena, side) in enumerate(ROWS):
        row = dict(callsign=call, id=i + 1, kind=index(KIND, kind), gender=index(GENDER, gender), age=0, skill=index(SKILLS, skill), pref_weapon=index(WEAPONS, weapon),
                   drive_pref=index(DRIVE, drive), drive_skill=dskill, voice_bank=index(VOICES, voice), talk=talk, flirt=0, interested_in=3,
                   unlock_arena=NONE if arena is None else index(ARENAS, arena), unlock_side=NONE if side is None else index(SIDES, side),
                   flags=F_ARMOURED if armoured else 0, argb=0, interests=mask_of(interests, INTERESTS))
        text = {k: "" for k in STRING_FIELDS}
        text["rank_role"] = f"{'Spartan' if kind == 'SP' else 'Marine'}{' (armoured)' if armoured else ''}. {SKILL_WORD[skill]}."
        text["driving"] = DRIVE_WORD[drive]
        text["fight_tell"] = style[0].upper() + style[1:] + "."
        pending = True
        if call in comp:
            c = comp[call]
            row.update(age=c["age"], argb=c["argb"], talk=c["talk"], drive_pref=index(DRIVE, c["drive"]), flags=row["flags"] | F_FIXED_COLOUR)
            text.update(c["strings"])
            pending = False
        if call == "CHIEF":
            row["flags"] |= F_REWARD | F_FIXED_COLOUR
            row["argb"] = SIM_ARGB
            text["full"] = "CHIEF (SIM)"
            text["rank_role"] = "A combat simulation of the Chief's recorded engagements."
        o = over.get(call)
        if o:
            for k in STRING_FIELDS:
                if k in o:
                    text[k] = o[k]
            for k in ("age", "talk", "flirt", "drive_skill"):
                if k in o:
                    row[k] = int(o[k])
            if "interests" in o:
                row["interests"] = mask_of(o["interests"], INTERESTS)
            if "interested_in" in o:
                row["interested_in"] = sum(1 << "MF".index(c) for c in o["interested_in"])
            if all(text[k] for k in STRING_FIELDS):
                pending = False
        if pending and call != "CHIEF":
            row["flags"] |= F_TEXT_PENDING
        row["text"] = text
        rows.append(row)
    return rows


def contract_table():
    """24 slots -> roster id, UNLOCK_BASE, UNLOCK_UPGRADE (plan 3.4); TERMINUS opens the reward on any side."""
    slots = [0] * 24
    for r in build_rows():
        if r["unlock_arena"] == NONE:
            continue
        arena = ARENAS[r["unlock_arena"]]
        sides = range(3) if r["unlock_side"] == ANY_SIDE else [r["unlock_side"]]
        for s in sides:
            slots[contract(arena, SIDES[s])] = r["id"]
    for (arena, side), what in NON_BOT_SLOTS.items():
        slots[contract(arena, side)] = what
    return slots


def check_text(s):
    if not all(0x20 <= ord(c) <= 0x7E for c in s):
        raise ValueError(f"card text must be printable ASCII: {s!r}")


def pack_row(r, text_off):
    call = r["callsign"].encode("ascii").ljust(9, b"\0")
    head = bytes([r["id"], r["kind"], r["gender"], r["age"], r["skill"], r["pref_weapon"], r["drive_pref"], r["drive_skill"], r["voice_bank"], r["talk"], r["flirt"],
                  r["interested_in"], r["unlock_arena"], r["unlock_side"], r["flags"]])
    out = call + head + struct.pack("<IHH", r["argb"], r["interests"], text_off) + b"\0" * 8
    assert len(out) == ROW_BYTES, len(out)
    return out


def roster_bytes():
    """outpost_roster.bin as bytes."""
    rows = build_rows()
    pool = bytearray()
    offs = []
    for r in rows:
        offs.append(len(pool))
        for k in STRING_FIELDS:
            s = r["text"][k]
            check_text(s)
            pool += s.encode("ascii") + b"\0"
    if len(pool) > 0xFFFF:
        raise ValueError("card text pool over 64 KB")
    body = b"".join(pack_row(r, o) for r, o in zip(rows, offs))
    head = MAGIC + bytes([VERSION, len(rows), ROW_BYTES, len(STRING_FIELDS)]) + struct.pack("<II", HEADER_BYTES + len(body), len(pool))
    assert len(head) == HEADER_BYTES
    return head + body + bytes(pool)


def header_text():
    rows = build_rows()
    L = []
    w = L.append
    w("/* GENERATED by tools/assets/outpost_roster.py header: do not edit. The numbers of the OUTPOST roster (docs/archive/outpost/OUTPOST.md 3.1, 3.4, section 8); the card text is in outpost_roster.bin.")
    w(" * Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no roster. Portable C (host tested, tests/outpost_roster_test.c): no Dreamcast headers. */")
    w("#ifndef DCE_OUTPOST_ROSTER_DATA_H")
    w("#define DCE_OUTPOST_ROSTER_DATA_H")
    w("")
    w("#include <stddef.h>")
    w("#include <stdint.h>")
    w("")
    w('#define OPR_FILE "outpost_roster.bin"   /* beside the host\'s tags (build_map.py FIREFIGHT_HOST_FILES, stage_map for c40 / d40 / b30) */')
    w(f"#define OPR_COUNT {len(rows)}                  /* 20 recruitable bots + the reserved reward entry */")
    w(f"#define OPR_RECRUITABLE {len(rows) - 1}")
    w(f"#define OPR_REWARD_ID {REWARD_ID}                /* roster id = row + 1; the TERMINUS reward */")
    w(f"#define OPR_HEADER_BYTES {HEADER_BYTES}")
    w(f"#define OPR_ROW_BYTES {ROW_BYTES}")
    w(f"#define OPR_STRINGS {len(STRING_FIELDS)}")
    w(f"#define OPR_VERSION {VERSION}")
    w(f"#define OPR_CONTRACTS {len(ARENAS) * len(SIDES)}                /* 8 arenas x 3 sides: a 24 bit mask, contract = arena * 3 + side */")
    w("")

    def enum(prefix, names, tail=None):
        items = ", ".join(f"{prefix}{n} = {i}" if i == 0 else f"{prefix}{n}" for i, n in enumerate(names))
        w(f"enum {{ {items}{', ' + tail if tail else ''} }};")

    w("/* kind: the body class (src/outpost_bodies.h); gender: voice and lines (the Spartan body is one for both only in the player; bots follow kind and gender) */")
    enum("OPR_KIND_", KIND)
    enum("OPR_GENDER_", GENDER)
    w("/* skill: the 12 effects of plan 3.1 (69's O3 table gives each its numbers) */")
    enum("OPR_SKILL_", SKILLS, "OPR_SKILLS")
    w("/* pref_weapon: weapon.h WPN_ order (a test pins it); SMG-class is PLASMA_RIFLE (the 8 kinds have no SMG) */")
    enum("OPR_WEAPON_", WEAPONS)
    w("/* drive_pref: firefight_bots.h FFB_PREF_* (the same values); drive_skill 0 (poor) .. 3 (best) */")
    enum("OPR_DRIVE_", DRIVE)
    w("/* contract side, the order of the plan's table (F / C / FR) */")
    enum("OPR_SIDE_", SIDES)
    w("/* arena, plan 3.4 order (this is not ff_arenas[] row order: 77's missions header maps it) */")
    enum("OPR_ARENA_", ARENAS, "OPR_ARENAS")
    w("/* interests: bit k = INTERESTS[k] (plan 3.3, the profile's 16) */")
    w("enum { " + ", ".join(f"OPR_INT_{n} = 1u << {i}" for i, n in enumerate(INTERESTS)) + " };")
    w("/* voice_bank: the 8 Halo 2 banks of plan 2.3, then the reward's (the CE Chief's hurt / death clips only). Women 0 and 1, men 2 to 7 (MARINE_CROSS last choice) */")
    enum("OPR_VOICE_", VOICES)
    w(f"#define OPR_NONE 0x{NONE:02X}u            /* unlock_arena: the start (REEF); unlock_side: any side (the reward) */")
    w("/* flags */")
    w(f"enum {{ OPR_F_FIXED_COLOUR = {F_FIXED_COLOUR}, OPR_F_ARMOURED = {F_ARMOURED}, OPR_F_REWARD = {F_REWARD}, OPR_F_TEXT_PENDING = {F_TEXT_PENDING} }};")
    w("/* card strings, in the pool's order */")
    enum("OPR_S_", [s.upper() for s in STRING_FIELDS], "OPR_S_COUNT")
    w(f"#define OPR_UNLOCK_BASE 0x{UNLOCK_BASE:02X}u         /* opr_contract_unlock: opens the BASE */")
    w(f"#define OPR_UNLOCK_UPGRADE 0x{UNLOCK_UPGRADE:02X}u      /* ... a facility upgrade slot */")
    w("")
    w("/* screen words (upper case ASCII, the menu's style): one table each, indexed by the enums above */")
    def names(var, table, words):
        w(f"static const char *const {var}[] = {{ " + ", ".join(f'"{x}"' for x in words) + " };")
    names("opr_kind_tag", KIND, KIND)
    names("opr_gender_tag", GENDER, GENDER)
    names("opr_skill_names", SKILLS, SKILLS)
    names("opr_weapon_names", WEAPONS, ("PISTOL", "ASSAULT RIFLE", "PLASMA PISTOL", "PLASMA RIFLE", "SNIPER RIFLE", "SHOTGUN", "ROCKET LAUNCHER", "NEEDLER"))
    names("opr_drive_names", DRIVE, ("LOVES TO DRIVE", "DRIVES IF NOBODY", "REFUSES TO DRIVE"))
    names("opr_side_names", SIDES, SIDES)
    names("opr_arena_names", ARENAS, [a.replace("_", " ") for a in ARENAS])
    names("opr_interest_names", INTERESTS, [a.replace("_", " ") for a in INTERESTS])
    w("")
    w("typedef struct {")
    w("    char callsign[9];       /* A-Z, at most 8 */")
    w("    uint8_t id;             /* 1..21 (row + 1) */")
    w("    uint8_t kind, gender, age;   /* age 0 = not told */")
    w("    uint8_t skill, pref_weapon, drive_pref, drive_skill, voice_bank, talk;   /* talk 1 (rarely) .. 4 (always first) */")
    w("    uint8_t flirt, interested_in;   /* flirt 1 = may use the flirt topic (ROMANCE FLAVOUR on, tier CLOSE); interested_in bit 0 M, bit 1 F */")
    w("    uint8_t unlock_arena, unlock_side, flags;")
    w("    uint32_t argb;          /* the armour colour when OPR_F_FIXED_COLOUR, else 0: seeded from the palette */")
    w("    uint16_t interests;     /* OPR_INT_* mask, 3 or 4 bits */")
    w("    uint16_t text_off;      /* pool offset of the row's first card string: set by opr_parse, 0 in opr_rows */")
    w("} opr_row_t;")
    w("")
    w("static const opr_row_t opr_rows[OPR_COUNT] = {")
    w("    /* callsign, id, kind, gender, age, skill, weapon, drive, dskill, voice, talk, flirt, into, arena, side, flags, argb, interests, text_off */")
    for r in rows:
        w(f'    {{ "{r["callsign"]}", {r["id"]}, {r["kind"]}, {r["gender"]}, {r["age"]}, {r["skill"]}, {r["pref_weapon"]}, {r["drive_pref"]}, {r["drive_skill"]}, {r["voice_bank"]}, '
          f'{r["talk"]}, {r["flirt"]}, {r["interested_in"]}, {r["unlock_arena"]}, {r["unlock_side"]}, {r["flags"]}, 0x{r["argb"]:08x}u, 0x{r["interests"]:04x}u, 0 }},')
    w("};")
    w("")
    w("/* The 24 contract slots (arena * 3 + side) -> what the first clear unlocks: a roster id, OPR_UNLOCK_BASE or OPR_UNLOCK_UPGRADE (plan 3.4). TERMINUS opens the reward on any side. */")
    w("static const uint8_t opr_contract_unlock[OPR_CONTRACTS] = {")
    slots = contract_table()
    for a in range(len(ARENAS)):
        w("    " + ", ".join(f"0x{slots[a * 3 + s]:02X}" if slots[a * 3 + s] >= 0xF0 else str(slots[a * 3 + s]) for s in range(3)) + f",   /* {ARENAS[a].replace('_', ' ')} */")
    w("};")
    w("")
    w("static inline unsigned opr_contract(unsigned arena, unsigned side) { return arena * 3u + side; }")
    w("static inline int opr_is_female(const opr_row_t *r) { return r->gender == OPR_GENDER_F; }")
    w("static inline int opr_is_spartan(const opr_row_t *r) { return r->kind == OPR_KIND_SP; }")
    w("/* the roster id a first clear of the contract unlocks (1..21), 0 for nothing, OPR_UNLOCK_BASE / OPR_UNLOCK_UPGRADE for a facility slot */")
    w("static inline unsigned opr_unlock_of(unsigned contract) { return contract < OPR_CONTRACTS ? opr_contract_unlock[contract] : 0u; }")
    w("")
    w("static inline unsigned opr_get16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }")
    w("static inline uint32_t opr_get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }")
    w("")
    w("/* Parses outpost_roster.bin (n bytes at d) into rows[OPR_COUNT] and the card pool (pool, pool_size point into d). Range checked: 0 on success, -1 when the file is short, the magic or version is")
    w(" * wrong, the counts differ, a callsign is not A-Z, an id is not row + 1, a value is out of its enum, a row's strings run off the pool, or the pool is not NUL terminated. */")
    w("static inline int opr_parse(const uint8_t *d, size_t n, opr_row_t *rows, const uint8_t **pool, size_t *pool_size) {")
    w("    if (n < OPR_HEADER_BYTES || d[0] != 'O' || d[1] != 'P' || d[2] != 'R' || d[3] != 'S' || d[4] != OPR_VERSION || d[5] != OPR_COUNT || d[6] != OPR_ROW_BYTES || d[7] != OPR_STRINGS) return -1;")
    w("    const uint32_t off = opr_get32(d + 8), size = opr_get32(d + 12);")
    w("    if (off != OPR_HEADER_BYTES + OPR_COUNT * OPR_ROW_BYTES || size > n || off > n - size || off + size != n) return -1;")
    w("    for (unsigned i = 0; i < OPR_COUNT; i++) {")
    w("        const uint8_t *p = d + OPR_HEADER_BYTES + i * OPR_ROW_BYTES;")
    w("        opr_row_t *r = &rows[i];")
    w("        unsigned k = 0;")
    w("        for (; k < 9 && p[k]; k++) { if (p[k] < 'A' || p[k] > 'Z') return -1; r->callsign[k] = (char)p[k]; }")
    w("        if (!k || k > 8) return -1;")
    w("        for (unsigned j = k; j < 9; j++) { if (p[j]) return -1; r->callsign[j] = 0; }")
    w("        r->id = p[9]; r->kind = p[10]; r->gender = p[11]; r->age = p[12]; r->skill = p[13]; r->pref_weapon = p[14]; r->drive_pref = p[15]; r->drive_skill = p[16];")
    w("        r->voice_bank = p[17]; r->talk = p[18]; r->flirt = p[19]; r->interested_in = p[20]; r->unlock_arena = p[21]; r->unlock_side = p[22]; r->flags = p[23];")
    w("        r->argb = opr_get32(p + 24); r->interests = (uint16_t)opr_get16(p + 28); r->text_off = (uint16_t)opr_get16(p + 30);")
    w("        if (r->id != i + 1 || r->kind > OPR_KIND_MAR || r->gender > OPR_GENDER_F || r->skill >= OPR_SKILLS || r->pref_weapon > OPR_WEAPON_NEEDLER || r->drive_pref > OPR_DRIVE_REFUSES")
    w("            || r->drive_skill > 3 || r->voice_bank > OPR_VOICE_CE_CHIEF_HURT || r->talk < 1 || r->talk > 4 || r->interested_in > 3 || r->flirt > 1")
    w("            || (r->unlock_arena != OPR_NONE && r->unlock_arena >= OPR_ARENAS) || (r->unlock_side != OPR_NONE && r->unlock_side > OPR_SIDE_FORERUNNER)) return -1;")
    w("        const uint8_t *s = d + off + r->text_off;")
    w("        if (r->text_off >= size) return -1;")
    w("        for (unsigned f = 0; f < OPR_S_COUNT; f++) {   /* nine NUL terminated strings must end inside the pool */")
    w("            while (s < d + n && *s) s++;")
    w("            if (s >= d + n) return -1;")
    w("            s++;")
    w("        }")
    w("    }")
    w("    *pool = d + off;")
    w("    *pool_size = size;")
    w("    return 0;")
    w("}")
    w("")
    w("/* The row's card string `field` (OPR_S_*) from the pool; \"\" when the field is out of range. Walks the NUL terminators from the row's text_off. */")
    w("static inline const char *opr_text(const uint8_t *pool, size_t pool_size, const opr_row_t *r, unsigned field) {")
    w("    static const char empty[1] = { 0 };")
    w("    if (field >= OPR_S_COUNT || r->text_off >= pool_size) return empty;")
    w("    const uint8_t *s = pool + r->text_off, *end = pool + pool_size;")
    w("    for (; field && s < end; field--) { while (s < end && *s) s++; if (s < end) s++; }")
    w("    return s < end ? (const char *)s : empty;")
    w("}")
    w("#endif")
    return "\n".join(L) + "\n"


def main(argv):
    cmd = argv[1] if len(argv) > 1 else ""
    if cmd == "bin":
        out = Path(argv[2]) if len(argv) > 2 else ROOT / "assets_build" / BIN_NAME
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(roster_bytes())
        print(f"{out}: {out.stat().st_size} B")
    elif cmd == "header":
        out = Path(argv[2]) if len(argv) > 2 else HEADER_OUT
        out.write_text(header_text(), encoding="utf-8", newline="\n")
        print(f"{out}: {out.stat().st_size} B")
    elif cmd == "check":
        if HEADER_OUT.read_text(encoding="utf-8") != header_text():
            print("src/outpost_roster_data.h is stale: run tools/assets/outpost_roster.py header")
            return 1
        print("outpost_roster_data.h is current")
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
