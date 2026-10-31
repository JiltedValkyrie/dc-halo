#!/usr/bin/env python3
"""OUTPOST's authored lines: the text sources (tools/assets/outpost_lines/*.txt), their checks and the binary image outpost_lines.bin that src/outpost_chat.h reads
(docs/archive/outpost/OUTPOST.md 3.5 and section 4). Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots and no chat. Original text, 2554.

A source file is a list of lines. `#` starts a comment, a blank line is ignored, `@owner NAME` says who the next lines belong to: a callsign (REEF .. CINDER) or a VOICE
(`voice:STEADY`, the six registers shared by bots without lines of their own and by walk-in recruits). Every other line is

    TOPIC [tier] [option ...] | text

TOPIC: an event or reply situation of src/firefight_bots.h without the FFC_S_ (KILL, WAVE_START, R_THANKS, ...) or a chat topic of src/outpost_chat.h (GREETING, BACKSTORY, ...).
tier: 0 to 4, the affinity tier needed (default 0); the picker takes the deepest line the player has earned. Options: `fact=NAME` (the fact must be true), `not=NAME` (must be false),
`pm` / `pf` (player is male / female), `flirt` (needs the romance gate), `rel=KIND` (the line is about a bot that stands in this relation to the speaker), `target=CALLSIGN` (the line
is about that bot). text: printable ASCII, tokens %T (the player's TAG, or "Spartan"), %B (another bot), %M (an arena), %I (an interest), %H %J %S %W %L (the five backstory choices,
as short phrases). Worst case after the tokens are filled, a line is at most 38 characters (the chat panel). The word "Chief" is only ever the legend ("the Chief"), never the player.

    outpost_lines.py [-o outpost_lines.bin] [--stats] [dir]

Image (little endian): "OLN1", u16 count, u16 0, u32 pool offset; then count records of 8 bytes sorted by (owner, topic): owner u8, topic u8, tier u8, flags u8, flag_id u8, text offset
u24 into the pool; the pool is NUL terminated strings. Rows are read by binary search; nothing else is resident."""
import argparse
import re
import struct
import sys
from pathlib import Path

LINE_MAX = 38
BIN_NAME = "outpost_lines.bin"
DEFAULT_DIR = Path(__file__).resolve().parent / "outpost_lines"

CALLSIGNS = ["REEF", "KILN", "QUILL", "FLINT", "SALVE", "TORQUE", "SLOE", "HASP", "LANTERN", "BRIGAND", "TALLOW", "GANTRY", "BISCUIT", "HOLLER", "SPUD", "MOTHBALL", "NAILS", "PAPER",
             "JUNEBUG", "CINDER", "CHIEF (SIM)"]
VOICES = ["STEADY", "LOUD", "QUIET", "GENTLE", "CHEERY", "WIRED"]
VOICE_BASE = 32
# src/firefight_bots.h ffc_situation_t, in order (49): the events, then the replies
SITUATIONS = ["KILL", "HEADSHOT", "MULTIKILL", "BIG_ENEMY", "CARRIER", "WAVE_START", "WAVE_CLEAR", "WAVE_10", "PLAYER_LOW", "PLAYER_DOWN", "REVIVING", "GOT_REVIVED", "BOT_DOWN",
              "BOT_REVIVED", "FRIENDLY_FIRE", "PICKUP", "AMMO_OUT", "IDLE", "GAME_OVER", "VICTORY", "V_OFFER", "V_GET_IN", "V_HOLD_ON", "V_REFUSE", "V_NICE_SHOT", "V_CRASH", "V_ABANDON",
              "R_FOLLOW_TIGHT", "R_COVER", "R_AWAY", "R_HELP", "R_ATTACK", "R_HOLD", "R_FOLLOW", "R_AMMO", "R_WEAPON", "R_THANKS", "R_SORRY", "R_NICE", "R_WTF", "R_LOL", "R_HI", "R_WHO",
              "R_UNKNOWN", "R_DRIVE", "R_GET_IN", "R_GUNNER", "R_STOP", "R_GET_OUT"]
# src/outpost_chat.h oct_topic_t after the situations (28)
CHAT_TOPICS = ["GREETING", "HOW_ARE_YOU", "WHO_ARE_YOU", "BACKSTORY", "FAMILY", "WHY_JOIN", "FAV_WEAPON", "DRIVING", "FEARS", "INTERESTS", "LIKE_X", "ABOUT_BOT", "PLATOON", "LAST_MISSION",
               "MAP_HISTORY", "ADVICE", "SKILL", "YOU", "THANKS", "SORRY", "JOKE", "MUSIC", "COMPLIMENT", "FLIRT", "GOODBYE", "HELP", "UNKNOWN", "SMALL_TALK"]
TOPICS = SITUATIONS + CHAT_TOPICS
TOPIC_ID = {n: i for i, n in enumerate(TOPICS)}
FACTS = (["TOLD_WHO", "TOLD_BACKSTORY", "TOLD_FAMILY", "TOLD_JOIN", "TOLD_FEARS", "ASKED_INTEREST", "TOLD_FAV", "TOLD_SKILL", "SECRET", "FLIRTED", "JOKED", "THANKED", "TALKED_MISSION",
          "TALKED_PLATOON", "GREETED", "BF_SPARE"] +
         ["FIRST_REVIVE", "FIRST_LOSS", "FIRST_TERMINUS_TRY", "BOT_DOWNED", "SIM_ONLINE", "WON_RUN", "LOST_RUN", "WON_TERMINUS"] + ["GF_SPARE%d" % i for i in range(8)] +
         ["LOSS_REAL", "SERVICE_RING", "WHY_CHIEF", "WHY_STORY", "LAST_WIN", "LAST_LOSS", "LAST_NONE", "SIDE_FLOOD", "SIDE_COVENANT", "SIDE_FORERUNNER", "SHARED_INTEREST", "CLEARED_ANY",
          "WALKIN"] + ["ARENA%d" % i for i in range(8)])
FACT_ID = {n: i for i, n in enumerate(FACTS)}
RELS = ["NEUTRAL", "FRIEND", "RIVAL", "MENTOR", "STUDENT", "KIN", "PARTNER", "ESTRANGED"]
F_FACT, F_NOT, F_FLIRT, F_PM, F_PF, F_REL, F_TARGET = 1, 2, 4, 8, 16, 32, 64
# the longest a token can fill to (the C test measures the real tables; these bounds are what the checker assumes)
TOKEN_MAX = {"T": 7, "B": 8, "M": 12, "I": 15, "H": 16, "J": 14, "S": 14, "W": 16, "L": 9}


class LineError(Exception):
    pass


def owner_id(name):
    if name.startswith("voice:"):
        v = name[6:]
        if v not in VOICES:
            raise LineError("unknown voice %r" % name)
        return VOICE_BASE + VOICES.index(v)
    if name not in CALLSIGNS:
        raise LineError("unknown owner %r" % name)
    return CALLSIGNS.index(name)


def parse_line(text):
    head, bar, body = text.partition("|")
    if not bar:
        raise LineError("no '|' in %r" % text)
    words = head.split()
    if not words:
        raise LineError("no topic in %r" % text)
    topic = words[0]
    if topic not in TOPIC_ID:
        raise LineError("unknown topic %r" % topic)
    tier, flags, flag_id = 0, 0, 0
    for w in words[1:]:
        if w.isdigit():
            tier = int(w)
            if tier > 4:
                raise LineError("tier %d" % tier)
        elif w == "pm":
            flags |= F_PM
        elif w == "pf":
            flags |= F_PF
        elif w == "flirt":
            flags |= F_FLIRT
        elif w.startswith("fact=") or w.startswith("not="):
            n = w.split("=", 1)[1]
            if n not in FACT_ID:
                raise LineError("unknown fact %r" % n)
            if flags & (F_FACT | F_NOT | F_REL | F_TARGET):
                raise LineError("one condition of fact / rel / target a line: %r" % text)
            flags |= F_FACT if w.startswith("fact=") else F_NOT
            flag_id = FACT_ID[n]
        elif w.startswith("rel="):
            n = w[4:]
            if n not in RELS or flags & (F_FACT | F_NOT | F_REL | F_TARGET):
                raise LineError("bad rel in %r" % text)
            flags |= F_REL
            flag_id = RELS.index(n)
        elif w.startswith("target="):
            n = w[7:]
            if n not in CALLSIGNS or flags & (F_FACT | F_NOT | F_REL | F_TARGET):
                raise LineError("bad target in %r" % text)
            flags |= F_TARGET
            flag_id = CALLSIGNS.index(n)
        else:
            raise LineError("unknown option %r in %r" % (w, text))
    return TOPIC_ID[topic], tier, flags, flag_id, body.strip()


def worst_len(text):
    n = 0
    i = 0
    while i < len(text):
        if text[i] == "%":
            if i + 1 >= len(text) or text[i + 1] not in TOKEN_MAX:
                raise LineError("bad token in %r" % text)
            n += TOKEN_MAX[text[i + 1]]
            i += 2
        else:
            n += 1
            i += 1
    return n


def check_text(text):
    if not text:
        raise LineError("empty text")
    for ch in text:
        if not (0x20 <= ord(ch) < 0x7F) or ch == "|":
            raise LineError("character %r in %r" % (ch, text))
    if worst_len(text) > LINE_MAX:
        raise LineError("%d characters filled (max %d): %r" % (worst_len(text), LINE_MAX, text))
    if re.search(r"\bchief\b", text, re.I) and not re.search(r"\b(the|master) chief\b", text, re.I):
        raise LineError("\"Chief\" must be the legend (\"the Chief\"), the player is %%T: %r" % text)


def load(directory):
    """-> list of (owner, topic, tier, flags, flag_id, text), in file order"""
    rows = []
    for path in sorted(Path(directory).glob("*.txt")):
        owner = None
        for no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            s = raw.strip()
            if not s or s.startswith("#"):
                continue
            try:
                if s.startswith("@owner "):
                    owner = owner_id(s[7:].strip())
                    continue
                if owner is None:
                    raise LineError("a line before any @owner")
                topic, tier, flags, flag_id, text = parse_line(s)
                check_text(text)
                rows.append((owner, topic, tier, flags, flag_id, text))
            except LineError as e:
                raise LineError("%s:%d: %s" % (path.name, no, e))
    seen = set()
    for r in rows:
        if r in seen:
            raise LineError("a line twice: %r" % (r,))
        seen.add(r)
    return rows


def pack(rows):
    rows = sorted(rows, key=lambda r: (r[0], r[1], r[2]))
    pool = bytearray()
    offs = {}
    for r in rows:
        if r[5] not in offs:
            offs[r[5]] = len(pool)
            pool += r[5].encode("ascii") + b"\0"
    if len(pool) >= 1 << 24:
        raise LineError("pool too large")
    head = struct.pack("<4sHHI", b"OLN1", len(rows), 0, 12 + 8 * len(rows))
    body = b"".join(struct.pack("<BBBBB", r[0], r[1], r[2], r[3], r[4]) + offs[r[5]].to_bytes(3, "little") for r in rows)
    return head + body + bytes(pool)


def lines_bytes():
    """the image of the repo's lines (what the build stages beside the FIREFIGHT hosts)"""
    return pack(load(DEFAULT_DIR))


def stats(rows):
    per = {}
    for r in rows:
        k = "voice:" + VOICES[r[0] - VOICE_BASE] if r[0] >= VOICE_BASE else CALLSIGNS[r[0]]
        per[k] = per.get(k, 0) + 1
    return per


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("dir", nargs="?", default=str(Path(__file__).resolve().parent / "outpost_lines"))
    ap.add_argument("-o", "--out")
    ap.add_argument("--stats", action="store_true")
    a = ap.parse_args(argv)
    rows = load(a.dir)
    blob = pack(rows)
    if a.out:
        Path(a.out).write_bytes(blob)
    if a.stats or not a.out:
        per = stats(rows)
        print("%d lines, %d bytes (%d unique strings)" % (len(rows), len(blob), len({r[5] for r in rows})))
        for k in sorted(per):
            print("  %-14s %d" % (k, per[k]))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except LineError as e:
        print("outpost_lines: %s" % e, file=sys.stderr)
        sys.exit(1)
