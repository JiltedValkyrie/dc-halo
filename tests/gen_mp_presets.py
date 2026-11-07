"""Regenerates the rows of src/mp_presets.h from OpenCE game/game_engine.c (builders :5984-6858). Run: python tests/gen_mp_presets.py <OPENCE_SOURCE dir>; tests/test_mp_engine.py compares."""
import re, os, sys

ORDER = ["king", "crazy_king", "king_pro", "team_king", "slayer", "team_slayer", "elimination", "phantoms", "endurance", "rockets", "snipers", "slayer_pro",
         "oddball", "team_oddball", "reverse_tag", "accumulation", "juggernaut", "stalker", "ctf", "ctf_pro", "invasion", "iron_ctf",
         "race", "rally", "team_race", "team_rally"]
ENG = {"game_engine_slayer": "MP_MODE_SLAYER", "game_engine_king": "MP_MODE_KING", "game_engine_oddball": "MP_MODE_ODDBALL", "game_engine_ctf": "MP_MODE_CTF", "game_engine_race": "MP_MODE_RACE"}
RADAR = {"_radar_motion_tracker": 0, "_radar_nav_point": 1, "_radar_none": 2}
VEH = {"_game_engine_vehicles_default": 0, "_game_engine_vehicles_none": 1, "_game_engine_vehicles_warthog": 2, "_game_engine_vehicles_ghost": 3, "_game_engine_vehicles_tank": 4}
WPN = {"normal": 0, "pistols": 1, "assault_rifles": 2, "plasma_weapons": 3, "sniping": 4, "no_sniping": 5, "rocket_launchers": 6, "shotguns": 7, "short_range": 8, "human": 9, "no_grenades": 10}


def parse(os_dir):
    src = open(os.path.join(os_dir, "game", "game_engine.c"), encoding="utf-8", errors="replace").read().split("\n")
    d = {}
    cur = None
    first = next(i for i, l in enumerate(src) if re.search(r"struct game_variant \*build_game_variant_king\(", l))   # the builders run king ... team_rally; no fixed line window (it moved +168 with OpenCE 899219cc)
    last = next(i for i, l in enumerate(src) if re.search(r"struct game_variant \*build_game_variant_team_rally\(", l))
    last = next(i for i in range(last, len(src)) if src[i].startswith("}")) + 1
    for i in range(first, last):
        l = src[i]
        m = re.search(r"struct game_variant \*build_game_variant_(\w+)\(", l)
        if m:
            cur = m.group(1)
            d[cur] = {}
            continue
        if not cur:
            continue
        mm = re.match(r"\s*result\.([\w\.]+)\s*=\s*(.+?);", l)
        if mm:
            d[cur][mm.group(1)] = mm.group(2)
        sf = re.match(r"\s*SET_FLAG\(result\.universal_variant\.flags, _game_variant_(\w+)_bit, (TRUE|FALSE)\);", l)
        if sf:
            d[cur]["bit." + sf.group(1)] = sf.group(2)
    return d


def b(v):
    return 1 if v == "TRUE" else 0


def row(name, p):
    g = lambda k, dflt=0: p.get(k, dflt)
    u = "universal_variant."
    w = g(u + "weapon_set").replace("_game_engine_weapons_", "")
    return dict(
        mode=ENG[g("game_engine_index")], teams=b(g(u + "teams")), lives=int(g(u + "lives")), odd=b(g(u + "odd_man_out")),
        health=int(round(float(g(u + "health").rstrip("f")) * 10)), respawn=int(g(u + "respawn_time")), growth=int(g(u + "respawn_time_growth")),
        suicide=int(g(u + "suicide_penalty")), score=int(g(u + "score_to_win")), radar=RADAR[g(u + "goal_radar")], vehicle=VEH[g(u + "vehicle_set")],
        weapon=WPN[w], motion=b(g("bit.draw_object_in_motion_sensor")), navpoints=b(g("bit.allow_friendly_navpoints")), infgren=b(g("bit.infinite_grenades")),
        noshield=b(g("bit.no_shields")), invis=b(g("bit.always_invisible")), generic=b(g("bit.generic_starting_equipment")),
        nodeath=b(g("game_engine_variant.slayer.no_death_bonus")), nokill=b(g("game_engine_variant.slayer.no_kill_penalty")), inorder=b(g("game_engine_variant.slayer.kill_in_order")),
        moving=b(g("game_engine_variant.king.moving_hill")),
        btype=int(g("game_engine_variant.oddball.oddball_ball_type")), bcount=int(g("game_engine_variant.oddball.ball_spawn_count", 0)),
        bspeed=int(g("game_engine_variant.oddball.speed_with_ball")), bwith=int(g("game_engine_variant.oddball.trait_with_ball")),
        bwithout=int(g("game_engine_variant.oddball.trait_without_ball")), brandom=b(g("game_engine_variant.oddball.random_start")),
        assault=b(g("game_engine_variant.ctf.assault")), athome=b(g("game_engine_variant.ctf.flag_at_home_to_score")), mustreset=b(g("game_engine_variant.ctf.flag_must_reset")),
        single=int(g("game_engine_variant.ctf.single_flag_time")),
        rtype=int(g("game_engine_variant.race.race_type")), rscoring=int(g("game_engine_variant.race.team_scoring")))


FIELDS = ["mode", "teams", "lives", "odd", "health", "respawn", "growth", "suicide", "score", "radar", "vehicle", "weapon", "motion", "navpoints", "infgren", "noshield", "invis", "generic",
          "nodeath", "nokill", "inorder", "moving", "btype", "bcount", "bspeed", "bwith", "bwithout", "brandom", "assault", "athome", "mustreset", "single", "rtype", "rscoring"]


def main():
    d = parse(sys.argv[1])
    assert sorted(d) == sorted(ORDER), (sorted(set(d) ^ set(ORDER)))
    for n in ORDER:
        r = row(n, d[n])
        print("    /* %s */ { %s }," % (n, ", ".join(str(r[f]) for f in FIELDS)))


if __name__ == "__main__":
    main()
