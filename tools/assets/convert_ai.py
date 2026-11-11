#!/usr/bin/env python3
"""The scenario's AI data the Dreamcast runtime needs: command lists, squads, platoons and firing positions.

  python tools/assets/convert_ai.py [--map a10]      (also run by convert_campaign.py)

Input:  assets_build/<map>/campaign/inventory.json
Output: assets_build/<map>/campaign/ai.bin ('DCAI', src/ai.h)

OpenCE sources: ai/ai_scenario_definitions.h (atom, modifier and squad definitions), ai/action_obey.c (command list executor),
ai/actor_firing_position.c and ai/encounters.c (firing groups and platoons). Layout (little endian):

  'DCAI' | version u32 = 2 (1: no gates table) | list_count | atom_count | point_count | encounter_count | squad_count | platoon_count | position_count |
           spawn_count | conversation_count | participant_count
  lists:      list_count x   { first_atom u32, atom_count u32, first_point u32, point_count u32 }                      16 bytes
  atoms:      atom_count x   { type u8, modifier u8, command i16, point1 i16, point2 i16, parameter1 f32, parameter2 f32 }  16 bytes
  points:     point_count x  { x f32, y f32, z f32 }                                                                  12 bytes
  encounters: encounter_count x { first_squad u32, squad_count u32, first_platoon u32, platoon_count u32,
                                  first_position u32, position_count u32, flags u32, pad u32 }                      32 bytes
  squads:     squad_count x  { platoon i16, maneuver_to i16, flags u32, delay f32, initial u8, return u8, pad u16,
                               mask[7] u32 (attacking, attacking search, attacking guard, defending, defending search,
                               defending guard, pursuing) }                                                         44 bytes
  platoons:   platoon_count x { flags u32, defend_rule u8, maneuver_rule u8, pad u16 }                                8 bytes
  positions:  position_count x { x f32, y f32, z f32, group u8, pad u8, cluster i16 }                                 16 bytes
  spawn lists: spawn_count x i16  the command list a campaign spawn row (DCAM spawn id) starts with when placed, -1 none  2 bytes
  conversations: conversation_count x { first_participant u32, participant_count u32 }                                8 bytes
  participants:  participant_count x { encounter u32 (0xffffffff: a disembodied voice), flags u8 (bit 0 optional), pad u8[3] }  8 bytes
  gates (version 2):  conversation_count x { flags u32 (the conversation's scenario flags: bit 6 keep trying to play), trigger_distance f32 (ai_communication.c:4155 begin held
                      while the nearest participant is farther from the player), run_to_player_dist f32 (action_converse.c: how close the participants run to the player; 0 none) }  12 bytes

A command list is addressed by its scenario index; an encounter, squad and platoon by their scenario indices (the order of
inventory.json, which is the order of the DCAM spawn rows' `encounter`, `squad` and `platoon` fields).
"""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# ai_scenario_definitions.h order of atom types; src/ai.h AI_ATOM_*. Unknown names get 255 (the runtime skips them).
ATOMS = ("pause", "go to", "go to and face", "move in direction", "look", "animation mode", "crouch", "shoot", "grenade", "vehicle",
         "running jump", "targeted jump", "script", "animate", "recording", "action", "vocalize", "targeting", "initiative", "wait",
         "loop", "die", "move immediate", "look random", "look player", "look object", "set radius", "teleport")
STATES = {"none": 0, "searching": 1, "guarding at guard position": 2, "fleeing": 3}
# ai_scenario_definitions.h :57 platoon_rule order
RULES = {"never": 0, "75 strength": 1, "50 strength": 2, "25 strength": 3, "anybody dead": 4, "25 dead": 5, "50 dead": 6, "75 dead": 7,
         "all but one dead": 8, "all dead": 9}
SQUAD_MASKS = ("attacking", "attacking search", "attacking guard", "defending", "defending search", "defending guard", "pursuing")
HEADER = "<4s11I"
LIST_ROW, ATOM_ROW, POINT_ROW, ENCOUNTER_ROW, SQUAD_ROW, PLATOON_ROW, POSITION_ROW = (
    "<4I", "<BBhhhff", "<3f", "<8I", "<hhIfBBH7I", "<IBBH", "<3fBBh")
CONVERSATION_ROW, PARTICIPANT_ROW = "<2I", "<IB3x"


MAJOR_UPGRADES = {"normal": 0, "few": 1, "many": 2, "none": 3, "all": 4}   # ai/ai_scenario_definitions.h actor_major_upgrade; the squad pad stores it + 1

def group_index(letter):
    """A firing position's group letter a..z -> 0..25 (the bit of a squad mask)."""
    if isinstance(letter, int):
        return letter
    return ord(str(letter)[0].lower()) - ord("a")


def ai_table(inv, spawn_lists, bombard=None):
    """spawn_lists: the command list of every spawn row in id order (-1 none). bombard: (firing actv tag, range, super ballistic range) of the map's bombarding variant (version 4, #272), None: version 2 as before."""
    lists, atoms, points = [], [], []
    for command_list in inv["command lists"]:
        first_atom, first_point = len(atoms), len(points)
        for pt in command_list["points"]:
            points.append(struct.pack(POINT_ROW, *pt["position"]))
        for a in command_list["commands"]:
            name = str(a["atom type"])
            kind = ATOMS.index(name) if name in ATOMS else 255
            modifier = a["atom modifier"] if 0 <= a["atom modifier"] < 255 else 255
            atoms.append(struct.pack(ATOM_ROW, kind, modifier, a["command"], a["point 1"], a["point 2"],
                                     float(a["parameter1"]), float(a["parameter2"])))
        lists.append(struct.pack(LIST_ROW, first_atom, len(command_list["commands"]), first_point, len(command_list["points"])))
    encounters, squads, platoons, positions = [], [], [], []
    for e in inv["encounters"]:
        first_squad, first_platoon, first_position = len(squads), len(platoons), len(positions)
        for p in e["platoons"]:
            platoons.append(struct.pack(PLATOON_ROW, int(p["flags"]), RULES.get(p["change attacking defending state when"], 0),
                                        RULES.get(p["maneuver when"], 0), 0))
        for s in e["squads"]:
            squads.append(struct.pack(SQUAD_ROW, s["platoon"], s["maneuver to squad"], int(s["flags"]), float(s["squad delay time"]),
                                      STATES.get(s["initial state"], 0), STATES.get(s["return state"], 0), MAJOR_UPGRADES.get(str(s["major upgrade"]), -1) + 1,
                                      *[int(s[m]) & 0xffffffff for m in SQUAD_MASKS]))
        for fp in e["firing positions"]:
            positions.append(struct.pack(POSITION_ROW, *fp["position"], group_index(fp["group index"]), 0, fp["cluster index"]))
        encounters.append(struct.pack(ENCOUNTER_ROW, first_squad, len(e["squads"]), first_platoon, len(e["platoons"]),
                                      first_position, len(e["firing positions"]), int(e["flags"]), 0))
    conversations, participants = [], []
    for conversation in inv["ai conversations"]:
        conversations.append(struct.pack(CONVERSATION_ROW, len(participants), len(conversation["participants"])))
        for p in conversation["participants"]:
            encounter = p["encounter index"]
            participants.append(struct.pack(PARTICIPANT_ROW, 0xffffffff if encounter < 0 or encounter > 0xfffffff0 else encounter, int(p["flags"]) & 1))
    counts = (len(lists), len(atoms), len(points), len(encounters), len(squads), len(platoons), len(positions), len(spawn_lists),
              len(conversations), len(participants))
    gates = [struct.pack("<I2f", int(c["flags"]) & 0xffffffff, float(c["trigger distance"]), float(c["run to player dist"])) for c in inv["ai conversations"]]
    return (struct.pack(HEADER, b"DCAI", 4 if bombard else 2, *counts) + b"".join(lists + atoms + points + encounters + squads + platoons + positions) +
            b"".join(struct.pack("<h", n) for n in spawn_lists) + b"".join(conversations + participants + gates) +
            (struct.pack("<Iff", *bombard) if bombard else b""))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    args = parser.parse_args(argv)
    source = ROOT / "assets_build" / args.map / "campaign"
    inv = json.loads((source / "inventory.json").read_text(encoding="utf-8"))
    data = ai_table(inv, [])   # standalone: no spawn rows (convert_campaign.py writes the real table)
    (source / "ai.bin").write_bytes(data)
    print(f"{source / 'ai.bin'}: {len(data):,} bytes")


if __name__ == "__main__":
    sys.exit(main())
