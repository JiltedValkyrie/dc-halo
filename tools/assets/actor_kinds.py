#!/usr/bin/env python3
"""The campaign actor kind and faction of a unit (src/gameplay.h GP_* kinds and factions): ONE rule for convert_campaign.py (spawn rows)
and export_weapons.py (weapons.bin aifire gp_kind), so the two can never disagree.

Kind: the first token found in the lower-cased unit (bipd) tag path.  The Flood, sentinel and monitor tokens come before the Covenant and
human ones ("characters\\floodcombat elite\\floodcombat elite" also contains "elite": before this rule it became a covenant elite, and
"floodcombat_human" a friendly crewman).

Faction (OpenCE ai/actors.c:3687 / 3820, units/units.c:2631): an actor's team is its encounter's team (encounters.c:2559), and an
encounter that says "default by unit" takes the team of the unit tag (`default team`, units/unit_definitions.h:127).  The port has no
separate player team: the player and the marines are GP_HUMAN.  That tag rule is used for the Flood, sentinel and monitor kinds; the older
kinds (crew .. hunter) keep the kind rule they were compiled with, EXCEPT the unused6 team (characters\\marine_suicidal, c10): OpenCE leaves unused6
friendly to itself only (game_allegiance.c:142), so it is the sixth port faction GP_UNUSED6 (CAMPAIGN_VERSION 6), hostile to everybody.  A team the port
still has no faction for (default, unused7..9) falls back to the old kind rule (human below kind 2, covenant from kind 2).

Dreamcast adaptation, one row of the table below: the monitor (343 Guilty Spark, `default team` sentinel) is GP_NEUTRAL, a non-combatant:
nobody targets it, it is not damaged by the player and it never fights.  OpenCE keeps it on the sentinel team and decides by the allegiance
the mission script makes (c10 and c20 ai_allegiance the player and the sentinels); the port has no AI for a character that has no weapon
and no scripted direction, so the neutral faction is the smallest stand-in.
"""
import sys
from pathlib import Path

# src/gameplay.h
(GP_CREW, GP_MARINE, GP_GRUNT, GP_JACKAL, GP_ELITE, GP_HUNTER,
 GP_FLOODCOMBAT, GP_INFECTION, GP_CARRIER, GP_SENTINEL_K, GP_MONITOR) = range(11)
GP_KIND_LAST = GP_MONITOR
GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL, GP_UNUSED6 = range(6)

# Order matters: a Flood unit path also holds "elite" / "marine", a sentinel none, so those tokens are tried first.
KIND_TOKENS = (("floodcombat", GP_FLOODCOMBAT), ("flood_infection", GP_INFECTION), ("floodcarrier", GP_CARRIER),
               ("sentinel", GP_SENTINEL_K), ("monitor", GP_MONITOR),
               ("hunter", GP_HUNTER), ("elite", GP_ELITE), ("jackal", GP_JACKAL), ("grunt", GP_GRUNT), ("marine", GP_MARINE))

# The kind rule before the Flood, sentinel and monitor kinds existed (convert_campaign.py, a10..b30 packages): what a10, a30, a50 and b30
# were compiled with.  tests/test_actor_kinds.py proves the new rule gives the same row for every unit of those maps.
LEGACY_TOKENS = (("hunter", GP_HUNTER), ("elite", GP_ELITE), ("jackal", GP_JACKAL), ("grunt", GP_GRUNT), ("marine", GP_MARINE))

# game.h _game_team_*: default 0, player 1, human 2, covenant 3, flood 4, sentinel 5 (unused6..9 follow)
TEAM_NAMES = ("default", "player", "human", "covenant", "flood", "sentinel", "unused6", "unused7", "unused8", "unused9")
FACTION_OF_TEAM = {"player": GP_HUMAN, "human": GP_HUMAN, "covenant": GP_COVENANT, "flood": GP_FLOOD, "sentinel": GP_SENTINEL, "unused6": GP_UNUSED6}
FACTION_OF_KIND = {GP_FLOODCOMBAT: GP_FLOOD, GP_INFECTION: GP_FLOOD, GP_CARRIER: GP_FLOOD, GP_SENTINEL_K: GP_SENTINEL, GP_MONITOR: GP_NEUTRAL}


def unit_kind(path, tokens=KIND_TOKENS):
    """The GP_* kind of a unit tag path (any case; the first token that occurs); 0 (GP_CREW) when none does."""
    path = path.lower()
    return next((kind for token, kind in tokens if token in path), GP_CREW)


def legacy_kind_faction(path):
    """(kind, faction) as convert_campaign.py computed them before the Flood kinds."""
    kind = unit_kind(path, LEGACY_TOKENS)
    return kind, 2 if kind >= 2 else 1


def team_name(team):
    """A team given as the tag's option string, a game.h index or None -> the lower-case name ('default' for none)."""
    if team is None:
        return "default"
    if isinstance(team, int):
        return TEAM_NAMES[team] if 0 <= team < len(TEAM_NAMES) else "default"
    text = str(team).strip().lower()
    return "default" if text.startswith("default") else text


def unit_faction(kind, unit_team=None, encounter_team=None):
    """The GP_* faction of an actor: the monitor is neutral (module docstring); else the encounter's team, and for 'default by unit' the
    unit tag's `default team`; a team without a port faction falls back to the old kind rule.  The kinds that existed before the Flood
    kinds (crew .. hunter) keep the old kind rule and nothing else: a10, a30, a50 and b30 were compiled with it, and applying the tag rule
    to them would change b30's engineer (kind 0, team covenant in the tag, a friendly crewman in the port) and nothing else."""
    team = team_name(encounter_team)
    if team == "default":
        team = team_name(unit_team)
    if team == "unused6" and kind != GP_MONITOR:
        return GP_UNUSED6   # marine_suicidal (c10): hostile to every other team in OpenCE; no map before c10 has a unit on this team
    if kind < GP_FLOODCOMBAT:
        return 2 if kind >= 2 else 1
    if kind == GP_MONITOR:
        return GP_NEUTRAL
    if team in FACTION_OF_TEAM:
        return FACTION_OF_TEAM[team]
    if kind in FACTION_OF_KIND:
        return FACTION_OF_KIND[kind]
    return 2 if kind >= 2 else 1


def spawn_kind_faction(path, unit_team=None, encounter_team=None):
    """(kind, faction) of a spawn row from the unit tag path, the unit's `default team` and the encounter's `team index`."""
    kind = unit_kind(path)
    return kind, unit_faction(kind, unit_team, encounter_team)


def main(argv):
    """python tools/assets/actor_kinds.py MAP...: the unit table of the maps' actor palettes (path, kind, faction, default team)."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    for name in argv or ["a10"]:
        m = ht.load_map(name)
        seen = {}
        for entry in m.by_id[m.scenario_id].node["actor palette"]:
            dep = entry["reference"]
            unit = dep.tag.node["unit"] if dep else None
            if unit and unit.tag.path not in seen:
                seen[unit.tag.path] = unit.tag.node["default team"]
        print("==", name)
        for path, team in sorted(seen.items()):
            kind, faction = spawn_kind_faction(path, team)
            old = legacy_kind_faction(path)
            print(f"  {path:55} kind {kind:2} faction {faction} team {team:10}" + ("" if old == (kind, faction) else f"   (was {old})"))


if __name__ == "__main__":
    main(sys.argv[1:])
