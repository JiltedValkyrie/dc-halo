"""MULTIPLAYER game engine (src/mp_engine.h, docs/archive/multiplayer/MP_PORT_PLAN.md S1): host test of the Slayer / Team Slayer rules against OpenCE's numbers
(game/game_engine.c, game/game_engine_slayer.c, game/players.c), strict and with the Dreamcast math flags, plus the source pins. No assets needed.
Run: python -m unittest tests.test_mp_engine"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from opence_path import UNAVAILABLE, opence_file  # noqa: E402


def active_cpp_guards(text, end):
    """Track enclosing branches, so nested feature guards cannot hide an escape."""
    stack = []
    for line in text[:end].splitlines():
        directive = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        if not directive:
            continue
        kind, condition = directive.groups()
        if kind in ("if", "ifdef", "ifndef"):
            stack.append((kind, condition.strip()))
        elif kind in ("else", "elif"):
            stack[-1] = (kind, condition.strip())
        else:
            stack.pop()
    return stack


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class MpEngineHost(unittest.TestCase):
    def run_c(self, flags, test="mp_engine_test.c", tag="mp_engine", sources=()):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/SH4DER-PVR/third_party/sh4zam or SH4ZAM)")
        flags = list(flags)
        if "-ffast-math" in flags:
            version = subprocess.check_output([CC, "--version"], text=True, timeout=30).lower()
            if "clang" in version:
                # SH4ZAM's unused complex helpers name INFINITY. Retain fast-math
                # and Werror; suppress only Clang's warning for that declaration.
                flags.append("-Wno-nan-infinity-disabled")
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests" / test), *(str(ROOT / s) for s in sources), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(f"{tag}: 0 failures", run.stdout)

    def test_rules_strict(self):
        self.run_c([])

    def test_rules_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_death_drops(self):   # src/mp_drops.h, issue 30
        self.run_c([], "mp_drops_test.c", "mp_drops")
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="surrogateescape")
        self.assertIn("else if(mp_mode) { if(dead) mp_level_death_drops(dead,drop_delay,pos); }", level)
        self.assertIn("mp_drops_expired(&mp_drops, gameplay.tick)", level)

    def test_match_placements_euler(self):   # issue 16
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="surrogateescape")
        self.assertIn("        euler_ce_rotation(f[3], f[4], f[5], 0.0f, p->r);", level)   # #16 now fixes all placements, including MP

    def test_king_of_the_hill(self):   # src/mp_king.h, docs/archive/multiplayer/MP_MODE_KING.md
        self.run_c([], "mp_king_test.c", "mp_king")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_king_test.c", "mp_king")

    def test_capture_the_flag(self):   # src/mp_ctf.h, docs/archive/multiplayer/MP_MODE_CTF.md
        self.run_c([], "mp_ctf_test.c", "mp_ctf")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_ctf_test.c", "mp_ctf")

    def test_oddball_family(self):   # src/mp_oddball.h, docs/archive/multiplayer/MP_MODE_ODDBALL.md
        self.run_c([], "mp_oddball_test.c", "mp_oddball")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_oddball_test.c", "mp_oddball")

    def test_race_family(self):   # src/mp_race.h, docs/archive/multiplayer/MP_MODE_RACE.md
        self.run_c([], "mp_race_test.c", "mp_race")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_race_test.c", "mp_race")

    def test_settings_and_presets(self):   # src/mp_presets.h + src/mp_settings.h + the engine reads of lives / odd man out / friendly fire
        self.run_c([], "mp_settings_test.c", "mp_settings")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_settings_test.c", "mp_settings")

    def test_presets_are_opence(self):   # the 26 rows are generated from OpenCE's builders (game/game_engine.c build_game_variant_*)
        src = opence_file("game/game_engine.c")
        if src is None:
            self.skipTest(UNAVAILABLE)
        sys.path.insert(0, str(ROOT / "tests"))
        import gen_mp_presets as gen
        d = gen.parse(str(src.parents[1]))
        want = [gen.row(n, d[n]) for n in gen.ORDER]
        text = (ROOT / "src/mp_presets.h").read_text(encoding="utf-8")
        rows = re.findall(r"/\* (\w+) \*/ \{ (.*?) \},", text)
        self.assertEqual([n for n, _ in rows], gen.ORDER)
        for (name, vals), w in zip(rows, want):
            self.assertEqual([x.strip() for x in vals.split(",")], [str(w[f]) for f in gen.FIELDS], name)

    def test_king_cuts_the_slayer_score_by_mode_only(self):   # the shared gate: mode 0 (Slayer, Team Slayer) scores a kill, the other types do not
        text = (ROOT / "src/mp_engine.h").read_text(encoding="utf-8")
        self.assertIn("uint8_t mode;", text)
        self.assertIn("if (killer != MP_NONE && g->v.mode == MP_MODE_SLAYER) {", text)
        level = (ROOT / "src/mp_level.h").read_text(encoding="utf-8")
        self.assertIn("mp_match_begin_variant(mp_match_t *m, const mp_variant_t *variant", level)
        self.assertIn("mp_variant_slayer(&v, teams);" + chr(10) + "    mp_match_begin_variant(m, &v,", level)

    def test_nav_routes(self):   # S3 src/mp_nav.h
        self.run_c([], "mp_nav_test.c", "mp_nav")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_nav_test.c", "mp_nav")

    def test_match_glue(self):   # S5 src/mp_level.h + src/mp_video.h (video_apply_preset: menu.c and what it links)
        src = ("src/menu.c", "src/lang.c", "src/settings.c", "src/controls.c", "src/map.c")
        self.run_c([], "mp_level_test.c", "mp_level", src)
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_level_test.c", "mp_level", src)

    def test_bot_brain(self):   # S3 src/mp_bot.h
        self.run_c([], "mp_bot_test.c", "mp_bot")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_test.c", "mp_bot")

    def test_bot_shut_links(self):   # src/mp_bot.h: a BLOCKED route link is skipped until death
        self.run_c([], "mp_bot_shut_test.c", "mp_bot_shut")

    def test_bot_style(self):   # #169 S2 src/mp_bot_style.h + src/mp_bot.h: the style rows, pickup styles, VULTURE anchor, dwell
        self.run_c([], "mp_bot_style_test.c", "mp_bot_style")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_style_test.c", "mp_bot_style")

    def test_bot_quirks(self):   # F-MP-BOT-QUIRKS src/mp_bot.h: teabag, walk, hop, zerg, coward hold, clown notice and blind; docs/archive/multiplayer/MP_BOT_QUIRKS_DESIGN.md
        self.run_c([], "mp_bot_quirk_test.c", "mp_bot_quirk")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_quirk_test.c", "mp_bot_quirk")

    def test_bot_quirks_wiring(self):   # the brain stays pure (no print), the body uses the existing crouch bits and the mover, the hop checks its room, carry comes from the mode state
        brain = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        self.assertNotIn("printf", brain)
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        mp = lv[lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"'):]
        act = mp[mp.index("static void mp_level_bot_act(mp_run_t *r, int p) {"):]
        act = act[:act.index("\n}\n")]
        self.assertIn("a->dcrouch |= (uint8_t)(GP_DCROUCH_HELD | GP_DCROUCH_DOWN)", act)   # the existing defensive crouch path, no new physics
        self.assertIn("mp_bot_speed_pct(&r->bot[b])", act)
        self.assertIn("mp_level_hop_room(a, o)", act)
        self.assertIn("amove_moved((unsigned)s, a->pos)", act)
        room = mp[mp.index("static int mp_level_hop_room("):]
        room = room[:room.index("\n}\n")]
        self.assertIn("if (!amove_on()) return 0;", room)                   # the old mover re-grounds by snapping: no hop
        self.assertIn("if (!ff_bot_los(NULL, top, hi)) return 0;", room)    # head room
        self.assertIn("if (ff_bot_los(NULL, from, to)) return 0;", room)    # a floor ahead, no ledge
        self.assertIn("sf->carry = (uint8_t)mp_level_bot_carries(r, b + 1);", mp)
        self.assertIn("mp_bot_killed(&r->bot[credited - 1], r->body[credited].pos, r->body[p].pos,", mp)

    def test_bot_angle(self):   # her ask 2026-11-03: does a bot shoot a target off its facing (field of view, turn, react), tests/mp_bot_angle_test.c prints the table
        self.run_c([], "mp_bot_angle_test.c", "mp_bot_angle")

    def test_mp_map_table(self):   # S7 src/map_mp.h + src/map.c MP rows (the MP ELF's -D)
        self.run_c(["-DDCE_MULTIPLAYER=1", "-Wundef"], "map_mp_test.c", "map_mp", ("src/map.c",))

    def test_netgame_items(self):   # src/mp_items.h: spots, periods, refill ticks, random_item
        self.run_c(["-Wundef"], "mp_items_test.c", "mp_items")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_items_test.c", "mp_items")

    def test_mp_menu_page(self):   # S7 the MULTIPLAYER row and PAGE_MP through the real menu.c (the MP ELF's -D)
        self.run_c(["-DDCE_MULTIPLAYER=1", "-Wundef"], "mp_menu_test.c", "mp_menu", ("src/menu.c", "src/lang.c", "src/controls.c", "src/map.c"))

    def test_mp_net_pages(self):   # F-NET-JOIN-UI: HOST / JOIN / LEAVE MULTIPLAYER through the real menu.c and src/net/menu_net.c over the mock link
        src = ("src/menu.c", "src/lang.c", "src/controls.c", "src/map.c", "src/net/menu_net.c", "src/net/pubaddr.c", "tests/directory_runtime_mock.c")
        self.run_c(["-DDCE_MULTIPLAYER=1", "-Wundef"], "mp_net_menu_test.c", "mp_net_menu", src)
        self.run_c(["-DDCE_MULTIPLAYER=1", "-Wundef", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_net_menu_test.c", "mp_net_menu", src)

    def test_mp_net_pages_console_setup(self):   # owner 11-09: the same pages with console setup on (modem and web builds); RENEW now has an action
        src = ("src/menu.c", "src/lang.c", "src/controls.c", "src/map.c", "src/net/menu_net.c", "src/net/pubaddr.c", "tests/directory_runtime_mock.c")
        self.run_c(["-DDCE_MULTIPLAYER=1", "-DDIRECTORY_CONSOLE_SETUP=1", "-Wundef"], "mp_net_menu_test.c", "mp_net_menu", src)
        self.run_c(["-DDCE_MULTIPLAYER=1", "-DDIRECTORY_CONSOLE_SETUP=1", "-Wundef", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_net_menu_test.c", "mp_net_menu", src)

    def test_bot_actor(self):   # S5b bot actor as data (Lead ruling 2026-11-03 A1) on a built MP weapons.bin: assets_build/<map>/weapons.bin or DCE_MP_WEAPONS_BIN
        bins = [Path(p) for p in os.environ.get("DCE_MP_WEAPONS_BIN", "").split(os.pathsep) if p]
        bins += [ROOT / "assets_build" / m / "weapons.bin" for m in ("bloodgulch", "hangemhigh")]
        bins = [b for b in bins if b.exists()]
        inc = sh4zam_include()
        if not CC or not inc or not bins:
            self.skipTest("needs a host compiler, SH4ZAM and a built MP weapons.bin (DCE_MP_WEAPONS_BIN)")
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests/mp_bot_actor_test.c"), *(str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")), "-lm", "-o", str(exe)], check=True)
            for b in bins:
                run = subprocess.run([str(exe), str(b)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, f"{b}: {run.stdout}{run.stderr}")
                self.assertIn("mp_bot_actor: 0 failures", run.stdout)
            solo = [Path(p) for p in os.environ.get("DCE_SOLO_WEAPONS_BIN", "").split(os.pathsep) if p] + [ROOT / "assets_build/a30/weapons.bin"]
            solo_exe = Path(tmp) / "solo.exe"   # the campaign's file has no Halo 2 rows: it needs the build without the multiplayer kinds
            subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests/mp_bot_actor_test.c"), *(str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")), "-lm", "-o", str(solo_exe)], check=True)
            for b in [b for b in solo if b.exists()][:1]:   # Senior note 4: a weapons.bin without the bots' row must not pass as linked
                run = subprocess.run([str(solo_exe), str(b), "solo"], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, f"{b}: {run.stdout}{run.stderr}")
                self.assertIn("mp_bot_actor solo: 0 failures", run.stdout)

    def test_hud(self):   # S6 HUD src/mp_hud.h: kill feed, state / score line, place, sound queue
        self.run_c([], "mp_hud_test.c", "mp_hud")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_hud_test.c", "mp_hud")

    def test_bot_trigger(self):   # B7 src/mp_bot_gun.h (Lead ruling 2026-11-03, Senior's shape)
        self.run_c([], "mp_bot_gun_test.c", "mp_bot_gun")
        self.run_c(["-DDCE_MULTIPLAYER=1"], "mp_bot_gun_test.c", "mp_bot_gun")   # the Halo 2 kinds
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_gun_test.c", "mp_bot_gun")

    def test_bot_inventory(self):   # F-MP-BOT-AMMO / F-MP-BOT-TAKE src/mp_bot_inv.h: two guns, dry swap, ammo and weapon take
        self.run_c([], "mp_bot_inv_test.c", "mp_bot_inv")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_inv_test.c", "mp_bot_inv")

    def test_bot_trigger_source(self):   # pure, no player singleton path, refusals named
        t = (ROOT / "src/mp_bot_gun.h").read_text(encoding="utf-8")
        self.assertNotRegex(t, r"#include <(kos|dc/|arch/)")
        self.assertNotRegex(t, r'#include "(weapon|level|gameplay|hud\w*|camera\w*)\.h"')
        self.assertIn("DEPARTURE, no OpenCE source", t)
        for word in ("heat_per_round > 0.0f", "charging_ticks", "zoom_levels >= 2"):
            self.assertIn(word, t)


class HeldFollow(MpEngineHost):
    """A body that drew no opaque triangle keeps its held weapons until its translucent pass.

    The list in src/held_follow.h is checked by tests/held_follow_test.c. The level.c wiring is
    checked by the tests below."""

    def test_pending_list(self):
        self.run_c([], test="held_follow_test.c", tag="held_follow")

    def test_wiring_in_level(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("held_follow.count = 0;", lv)
        self.assertIn("held_follow_drew(&held_follow, placement_order[k].i);", lv)
        draw_cards = lv[lv.index("static void draw_cards(void) {"):]
        self.assertIn("held_follow_hide();", draw_cards[:200])


class MpCamo(MpEngineHost):
    """F15.k (her camo check: shooting reveals the player over a gradient): src/mp_camo.h on the host (game_engine.c:5512-5551, units.c:5657-5706), the MP-only
    wiring in gameplay.c / level.c, and tools/assets/mp_weapons.py's mpcamo.bin rows (retail maps, HALO_XISO; skipped without them)."""

    def test_ding_and_regrowth(self):
        self.run_c([], test="mp_camo_test.c", tag="mp_camo")

    def test_ding_and_regrowth_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], test="mp_camo_test.c", tag="mp_camo")

    def test_wiring_is_mp_only(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        at = gp.index("mp_camo_grow(&p->camo, &p->camo_cause, p->camo_regrowth);")
        self.assertIn("#if DCE_MULTIPLAYER", gp[gp.rindex("\n#", 0, at):at])
        self.assertIn("p->camo += 1.0f / 120.0f;", gp)   # the campaign line kept, verbatim, in the #else
        gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n    float camo_regrowth;", gh)   # above gameplay.h's default: -Wundef clean
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        fired = lv[lv.index("static void mp_level_human_fired(void) {"):]
        fired = fired[:fired.index("\n}\n")]
        self.assertIn("mp_camo_decrease(", fired)   # the ding of the weapon in hand
        self.assertIn("d ? d->flags : 0u", fired)   # _weapon_does_not_depower_active_camo_bit from weapons.bin
        self.assertIn("#define MP_HUMAN_FIRED() mp_level_human_fired()", lv)
        self.assertIn("gameplay.player.camo_regrowth = weapon.kind < WPN_TYPES ? r->camo_rate[weapon.kind] : 0.0f;", lv)
        self.assertIn('mp_level_read("mpcamo.bin", &len)', lv)
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('table["weapons"] = [T + "mp_weapons.py"] + table["weapons"][1:]', bm)
        self.assertIn('"mpcamo.bin"', bm)   # staged to disc 3

    def test_bot_camo_wiring(self):   # F15.camo: a bot that reaches the camouflage spot wears it (players.c:3919-3946, units.c:5648-5706), MP ELF only
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        mp = lv[lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"'):]
        tick = mp[mp.index("static void mp_bots_camo_tick(mp_run_t *r) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("if (s < 0) { r->bot_camo[b] = 0.0f; r->bot_camo_ticks[b] = 0; r->bot_camo_cause[b] = 0; continue; }", tick)   # a dead body: none
        self.assertIn("else if (bot_row && !r->bot_camo_ticks[b] && r->items_bound)", tick)   # players.c:3931: a camouflaged unit takes no second; a guest takes its camo in mp_level_remote_pickup (#68)
        self.assertIn("if (gameplay.over_charging[s] & 2u)", tick)   # #68: a guest that took the camouflage
        self.assertIn("if (bot_row) mp_bot_take(r, b, s);", tick)
        self.assertIn("mp_bot_item_is_camo(weapon_item(models[pl->model].tag))", tick)
        self.assertIn("mp_bot_item_reach(gameplay.actors[s].pos, r->ng.item[sp->item].pos)", tick)
        self.assertIn("r->bot_camo_ticks[b] = GP_CAMO_TICKS;", tick)   # the human's 45 s
        self.assertIn("mp_item_take((uint32_t)sp->placement, pl);", tick)
        self.assertIn("mp_camo_tick(&r->bot_camo[b], &r->bot_camo_ticks[b], &r->bot_camo_cause[b]", tick)
        self.assertIn("mp_bot_take(r, b, s);", tick)   # F-MP-BOT-TAKE: health, ammo and guns, after the camouflage
        take = mp[mp.index("static void mp_item_take(uint32_t i, placement_t *p) {"):]
        take = take[:take.index("\n}\n")]
        self.assertIn("p->hidden = 1;", take)   # the spot is used up whole, as the human's
        self.assertIn("gameplay.pickups[k].occupied = 0;", take)
        self.assertIn("    mp_items_tick(r);   /* the netgame items: refilled every period (game_engine_update_item_spawn) */\n    mp_bots_camo_tick(r);", mp)
        self.assertIn("b->camo = mp_player_camo(r, p) > 0.5f;", mp)   # the other bots' eyes (actor_perception.c:4066)
        self.assertIn("return invisible ? 1.0f : r->bot_camo[i - 1];", mp)   # the names (hud.c:1158) read the same value
        self.assertIn("mp_camo_fired(&r->bot_camo[b], &r->bot_camo_cause[b], mp_camo_decrease(", mp)   # a bot's shot dings it
        self.assertIn("if ((depower >> (b + 1) & 1u) && r->bot_camo[b] > 0.5f) r->bot_camo[b] = 0.5f;", mp)
        self.assertIn("r->bot_camo[p - 1] = 0.0f; r->bot_camo_ticks[p - 1] = 0;", mp)   # a new unit
        self.assertNotIn("bot_camo", lv[:lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"')])   # nothing in the campaign half

    def test_bot_take_wiring(self):   # F-MP-BOT-TAKE / F-MP-BOT-AMMO: the bots take health, ammo and guns as the human would, MP ELF only
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        mp = lv[lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"'):]
        take = mp[mp.index("static void mp_bot_take(mp_run_t *r, int b, int s) {"):]
        take = take[:take.index("\n}\n")]
        self.assertIn("(human_here && mp_bot_item_reach(gameplay.player_pos, at))", take)   # the human first when he stands in reach too
        self.assertIn("if (a->health < a->max_body) { a->health = a->max_body; took = 1; }", take)   # damage.c:521 object_restore_body: refused at full
        self.assertIn("mp_inv_take_ammo(&r->inv[b], &r->trig[b], r->guns, WPN_TYPES, wi->weapon_kind,", take)
        self.assertIn("mp_inv_take_weapon(&r->inv[b], &r->trig[b], r->guns, WPN_TYPES, pr ? pr->pref : NULL, wi->weapon_kind,", take)
        self.assertIn("if (rows < 16)", take)   # BOTTAKE rows are capped
        self.assertLess(take.index("if (!took) continue;"), take.index("mp_item_take((uint32_t)sp->placement, pl);"))   # a refused take leaves the spot
        self.assertNotIn("WPN_ITEM_SHIELD", take)   # the over shield is not taken (ruling B)
        self.assertNotIn("bot_take", lv[:lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"')])   # nothing in the campaign half
        inv = (ROOT / "src/mp_bot_inv.h").read_text(encoding="utf-8")
        self.assertNotRegex(inv, r"#include <(kos|dc/|arch/)")
        self.assertIn("mp_inv_usable((uint8_t)kind, guns, kinds)", inv)   # refused kinds are never taken
        self.run_c([], test="mp_bot_inv_test.c", tag="mp_bot_inv")

    def test_bot_cloak_draw_and_hits(self):   # F15.camo: the cloaked body on the translucent list (ENEMY HIDE veil) and units.c:7086, MP ELF only
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        veil = lv[lv.index("static float placement_veil(const placement_t *pl) {"):]
        veil = veil[:veil.index("\n}\n")]
        at = veil.index("mp_camo_cloak_alpha(mp_body_camo(pl->actor))")
        self.assertIn("#if DCE_MULTIPLAYER", veil[:at])            # the campaign's veil is unchanged
        self.assertIn("if (mp_mode && pl->actor >= 0 && pl->actor < GP_MAX_ACTORS)", veil[:at])
        self.assertIn("if (cloak < a) a = cloak;", veil[at:])      # it only lowers the veil's alpha
        self.assertIn("\n#endif\n", veil[at:])
        body = lv[lv.index("static float mp_body_camo(int slot) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("a->state == GP_DEAD", body)                 # a dead body is the corpse path's
        self.assertIn("a->id >= (uint32_t)MP_LEVEL_BOTS", body)
        self.assertIn("return mp_player_camo(mp_run, (int)a->id + 1);", body)
        tick = lv[lv.index("static void mp_bots_camo_tick(mp_run_t *r) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("mp_camo_hit(&r->bot_camo[b], r->bot_camo_ticks[b], gameplay.actor_camo_damage[s]);", tick)
        self.assertIn("gameplay.actor_camo_damage[s] = 0.0f;", tick)
        self.assertLess(tick.index("mp_camo_hit("), tick.index("mp_camo_tick("))
        self.assertIn("gameplay.actor_camo_damage[slot] = 0.0f;", lv[lv.index("static int mp_level_bot_spawn("):])
        gc = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        at = gc.index("g->actor_camo_damage[body] += def->camo_damage;")
        self.assertIn("#if DCE_MULTIPLAYER", gc[gc.rindex("\n#", 0, at):at])
        self.assertIn("def->camo_damage > 0.0f && body >= 0 && body < GP_MAX_ACTORS", gc[at - 120:at])
        gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n    uint8_t over_charging[GP_MAX_ACTORS];", gh)   # #68: a guest's over shield / camouflage taken
        self.assertIn("    float actor_camo_damage[GP_MAX_ACTORS];", gh)
        ch = (ROOT / "src/mp_camo.h").read_text(encoding="utf-8")
        self.assertEqual(ch.count("CLOAK_MIN_ALPHA 0.20f"), 1)     # ONE constant (Cortana 11-05), no player setting
        self.assertNotIn("CLOAK_MIN_ALPHA", lv.replace("mp_camo.h CLOAK_MIN_ALPHA", ""))   # level.c only names it in a comment

    def test_mpcamo_rows(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import mp_weapons
        self.assertEqual(mp_weapons.pack([(160, 0.25, 0.04)]), b"DCMC" + bytes([1, 0, 0, 0]) + __import__("struct").pack("<Iff", 160, 0.25, 0.04))
        try:
            import halotags as ht
            m = ht.load_map("bloodgulch")
        except (Exception, SystemExit):
            self.skipTest("needs the retail maps (HALO_XISO)")
        rows = {m.tags[t].path: (d, r) for t, d, r in mp_weapons.camo_rows(m)}
        self.assertEqual(len(rows), 8)
        ar = rows["weapons\\assault rifle\\assault rifle"]
        self.assertAlmostEqual(ar[0], 0.25, places=5)
        self.assertAlmostEqual(ar[1], 0.04, places=5)
        self.assertAlmostEqual(rows["weapons\\pistol\\pistol"][0], 0.65, places=5)


class MpBotDrive(MpEngineHost):
    """#209: src/mp_bot_drive.h (a bot's pad at the wheel) through the guest's own mapping (src/net/mp_net_vehicles.c mp_nv_control)."""
    FLAGS = ["-Wno-unused-function", "-Wno-missing-field-initializers"]

    def test_pad(self):
        self.run_c(self.FLAGS + ["-DDCE_MULTIPLAYER=1"], test="mp_bot_drive_test.c", tag="mp_bot_drive", sources=("src/net/mp_net_vehicles.c",))

    def test_pad_dreamcast_math(self):
        self.run_c(self.FLAGS + ["-DDCE_MULTIPLAYER=1", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], test="mp_bot_drive_test.c", tag="mp_bot_drive", sources=("src/net/mp_net_vehicles.c",))


class MpBotItems(MpEngineHost):
    """F15.r wiring: src/mp_bot_items.h (the bots' item rows, the persona of a name) on the host, and level.c's use of it."""

    def test_rows_and_persona(self):
        self.run_c([], test="mp_bot_items_test.c", tag="mp_bot_items")

    def test_rows_and_persona_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], test="mp_bot_items_test.c", tag="mp_bot_items")

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("w.item = r->bot_item; w.item_count = r->items_bound ? mp_level_bot_items(r) : 0;", lv)
        self.assertIn("r->bot[b].persona = mp_bot_persona_of(mp_hud_name(&r->match.game, b + 1), mp_hud_bot_names, MP_BOT_NAME_ROWS);", lv)
        self.assertIn("mp_hud_bot_draw(&r->match.game, online ? online->match.seed : r->rng);", lv)   # #169 S0: the same seven on every console
        self.assertEqual(lv.count("r->bot[p - 1].persona = (uint8_t)mp_hud_bot_row(&r->match.game, wire ? wire - 1u : me - 1u);"), 2)   # match start + rejoin
        # Lead ruling B: a bot takes nothing; the brain's mask (mp_bot.h items_done) is cleared when the spot refills
        self.assertIn("#define MP_LEVEL_BOT_ITEM_GOALS 1", lv)
        refill = lv[lv.index("static void mp_item_refill(mp_run_t *r, unsigned s) {"):]
        refill = refill[:refill.index("\n}\n")]
        self.assertIn("mp_bots_item_refill(r->bot, MP_LEVEL_BOTS, (int)s);", refill)
        self.assertNotIn("items_done", lv)   # the level never sets the bits: the brain does


class MpVideo(unittest.TestCase):
    """F15.d (her b3 items 1 + 2): a match draws at 90 % (level.c video_apply_options, MP ELF only), and the MP ELF's VIDEO tabs list no row
    that changes nothing in a match (menu.c, Cortana's list). The campaign tables and notes stay as they are (SH-4 compared)."""

    def test_fixed_profile(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define MP_DRAW_OPTION VIDEO_DRAW_MP", lv)
        self.assertIn("#if DCE_MULTIPLAYER\n    if (mp_mode) scenery_option = MP_DRAW_OPTION;", lv)   # before DYNAMIC is read: no DYNAMIC in a match
        self.assertLess(lv.index("if (mp_mode) scenery_option = MP_DRAW_OPTION;"), lv.index("    dd_on = video_draw_dynamic(scenery_option) && !firefight_mode;"))
        menu = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("#define VIDEO_DRAW_MP VIDEO_DRAW_INDEX(100)", menu)   # a fixed value, never VIDEO_DRAW_DYNAMIC*: dd_on 0, so S2 / S3 never step (dd_frame returns)
        # her order 11-07: no dynamic stepping at all in a match: S1 (FRAME FAR) off whatever OBJECT DETAIL says, after the line that reads it
        at = lv.index("    frame_far_on = video && video_object_dynamic(video->object_detail);")
        self.assertIn("#if DCE_MULTIPLAYER\n    if (mp_mode) frame_far_on = 0;", lv[at:at + 400])
        self.assertEqual(1, lv.count("frame_far_on = video && video_object_dynamic"))   # the one place that turns it on
        self.assertIn("if (!frame_far_on) { if (ff_ctl.ready) frame_far_level_reset(); return; }", lv)   # off: no step, nothing far
        self.assertIn("#if DCE_MULTIPLAYER\n    if (mp_mode) bump_screen_far = 0.0f;", lv)   # F-BUMP-REMOVE: no bump on the a10 screen in a match (it is no a10 there); pinned positively
        # Parity 11-03: no player hidden by range in a match (veil: alpha 0 and no reticle / shot / melee / projectile, gameplay.c:1391, :1416, :2518, :3048)
        self.assertIn("veil_on = campaign_mode && !cinema_mode && !firefight_mode && !mp_mode && !hide_off;", lv)   # #265: at every OBJECT DISTANCE, still never in a match
        self.assertIn("gameplay_set_awake_range(campaign_mode && !firefight_mode && !mp_mode &&", lv)   # nor asleep
        rule = lv[lv.index("static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) {"):]
        rule = rule[:rule.index("\n}\n")]
        veh = rule[rule.index("    if (pl->vehicle) {"):rule.index("    if (pl->seated) return far_gameplay;")]
        self.assertIn("#if DCE_MULTIPLAYER\n        if (mp_mode) return far_gameplay;", veh)   # Cortana 11-03: no vehicle culled by range in a match
        self.assertLess(veh.index("if (mp_mode) return far_gameplay;"), veh.index("*fades = 1;"))

    def test_mp_rows(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        a = menu.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n/* The MULTIPLAYER ELF (F15.d")
        mp = menu[a:menu.index("#else\n", menu.index("const int video_tab_row_count", a) + 200)]
        rows = mp[mp.index("video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS] = {"):mp.index("};")]
        for gone in ("VROW_DRAW_DISTANCE", "VROW_BUMP,", "VROW_CUTSCENE_DETAIL", "VROW_AGE", "VROW_SHADER_GRASS", "VROW_SHADER_SNOW", "VROW_SHADER_WATER", "VROW_TOOL_THEATRE", "VROW_TOOL_LOOK_DIAG", "VROW_TOOL_DIRECT_FX", "VROW_CMP_HIDE", "VROW_FLASHLIGHT_SENS"):
            self.assertNotIn(gone, rows, gone)
        for kept in ("VROW_WEAPON_SHAKE", "VROW_OBJECT_DISTANCE"):   # FLASHLIGHT and OBJECT LIGHTING have no row now (her decision 2026-11-12)
            self.assertIn(kept, rows, kept)
        # INFO gets FAST CACHE WRITES on a PARITYTEST image only (XF_INFO_ROWS / XF_INFO_N, #438 / #436); the counts below are a release image's
        self.assertIn("VROW_DEBUG_LADDER XF_INFO_ROWS },", rows)
        mp = mp.replace("7 + XF_INFO_N,", "7,")
        # each count is its row list's length (both SHADERS_TEST builds)
        lists = re.findall(r"^    \{ (VROW_[^}]*) \},", rows, re.M)
        shaders_test = [len(re.findall(r"VROW_\w+", l)) for l in lists[:4] + [lists[4]] + lists[6:]]   # DISPLAY, CAMERA (#307), DISTANCE, OBJECTS (no LIGHTING tab since her decision 2026-11-12), then EFFECTS
        shaders_off = [len(re.findall(r"VROW_\w+", l)) for l in lists[:4] + [lists[5]] + lists[6:]]
        counts = re.findall(r"const int video_tab_row_count\[VIDEO_TABS_ALL\] = \{ ([\d, ]+) \};", mp)
        self.assertEqual([[int(x) for x in c.split(",")] for c in counts], [shaders_test, shaders_off])
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for note in ("Sets all but resolution and AGE. In a match: 100% distance.", "Sets every tab, AGE aside. In a match: 100% distance."):   # Gouache + Scholar 11-03 (AGE and the XTREME question as the campaign line)
            self.assertIn(note, draw)
            self.assertLessEqual(len(note), 100)


class MpCarnage(MpEngineHost):
    """F15.e (her b3 item 6): the match's CARNAGE REPORT (src/mp_carnage.h, OpenCE game/game_engine.c:2724-2953), the pause's first row and the postgame screen."""

    def test_report(self):
        self.run_c([], test="mp_carnage_test.c", tag="mp_carnage", sources=("src/menu_widgets.c", "src/lang.c"))
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], test="mp_carnage_test.c", tag="mp_carnage", sources=("src/menu_widgets.c", "src/lang.c"))

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (action == MP_PAUSE_LAUNCH_CARNAGE) { pause_menu->launch_level = 0; mp_carnage_open = 1; mp_carnage_prev = ~0u; return 0; }", lv)
        self.assertIn("    if (mp_carnage_open) return;   /* the report went in at the head of the list with its own dim (mp_carnage_first) */\n    rect(0, 0, 640, 480, 0xb0000810);", lv)   # the pause's dim once: with the report when it is open
        self.assertIn("if (mp_carnage_open && hud_text_ready()) { rect(0, 0, 640, 480, 0xb0000810); mp_carnage_frame_draw(1); }", lv)   # ... drawn before the report
        self.assertIn("} else if (mp_live) mp_carnage_frame_draw(0);", lv)
        # the markers and the jump flash (same z as the dim and the rects) are not drawn under a report that went in first
        self.assertIn("if (!mp_pause_open && !mp_report_up() && !spec_clean()) mp_markers_draw();", lv)
        self.assertIn("if (!mp_report_up() && !spec_clean()) mp_tele_flash_draw();", lv)
        self.assertIn("MULTIPLAYER REPORT up (%s): TA vertex buffer %u of %u KB last frame, TR budget left %u", lv)   # once per open: her next boot proves the cause
        self.assertIn("if (up && frames == 2 && said < 40) {", lv)   # the 2nd frame the report is up: the counter then holds the report's quads
        self.assertNotIn("mp_report_full", lv)   # one condition for the report, the markers and the flash
        # her b10 play: the report's rows were the tail of the translucent list and the TA lost them; it is submitted at the head (with the HUD messages), never after the world
        self.assertLess(lv.index("hud_game_messages_first();   /* MSGFIRST"), lv.index("if(!pause_active) mp_carnage_first();"))
        self.assertLess(lv.index("if(!pause_active) mp_carnage_first();"), lv.index("    draw_space_detail();\n    draw_nebula_flare();\n    draw_sun();"))   # #152: the nebula flare between the sky detail and the sun
        self.assertEqual(lv.count("mp_carnage_frame_draw(0)"), 1)   # only mp_carnage_first draws the scoreboard / postgame report
        self.assertIn("if (mp_start_tap(&cin, dt) && walk_mode && code_progress != 10) mp_pause_toggle();", lv)   # START: a tap the pause, a hold the scoreboard
        self.assertIn("if(mp_mode && !mp_pause_open && mp_end_frame()) mp_leave=1;", lv)   # the report waits for A / B (game_engine.c:5349-5369)
        self.assertIn("if (mp_mode == 2) { mp_net_close_joins(&r->online.ticket); if (++r->end_ticks >= MP_LEVEL_END_TICKS) mp_leave = 1; return; }\n        if (r->end_ticks < MP_LEVEL_PROMPT_TICKS) r->end_ticks++;", lv)   # offline: no timeout; a network match leaves by itself
        self.assertIn("#define MP_LEVEL_POSTGAME_DELAY_TICKS 210\n", lv)   # game_engine.c:5852-5855: postgame_timer 7 s
        body = lv[lv.index("static void mp_pause_close(void) {"):]
        self.assertIn("mp_carnage_open = 0;", body[:body.index("\n}\n")])
        for at in ("static uint8_t mp_carnage_open;", "static void mp_carnage_frame_draw(int in_pause) {"):
            i = lv.index(at)
            self.assertIn(("if", "DCE_MULTIPLAYER"), active_cpp_guards(lv, i))   # MP ELF only
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('mp_labels[MP_PAUSE_ROWS] = { "CARNAGE REPORT", "RESUME GAME", "SETTINGS", "QUIT MATCH" };', draw)
        text = (ROOT / "src/mp_carnage.h").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r"^static (?!inline)", text, re.M), "no static data")

    def test_table_frozen_after_the_end(self):   # Parity 11-03: the end hold is 17 s now; nothing may change a score, kill or death under the report
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        step = lv[lv.index("static void mp_level_step(mp_run_t *r) {"):]
        step = step[:step.index("\n}\n")]
        over = step.index("    if (m->game.over) {")
        ret = step.index("        return;\n    }\n", over)
        for after in ("mp_level_died(r, 0);", "mp_level_died(r, p);", "mp_bots_think(", "mp_tick(&m->game);"):
            self.assertGreater(step.index(after), ret, after)   # after the end's early return: no death is scored, no bot thinks or fires
        self.assertNotIn("mp_level_died(r, 0);", step[over:ret])
        # the only scoring path: mp_player_killed <- mp_match_died <- mp_level_died <- mp_level_step (those two calls)
        self.assertEqual(lv.count("mp_level_died("), 3)   # the definition and the two calls above
        self.assertEqual(lv.count("mp_match_died("), 1)
        self.assertEqual(lv.count("mp_player_killed("), 0)
        mpl = (ROOT / "src/mp_level.h").read_text(encoding="utf-8")
        self.assertEqual(mpl.count("mp_player_killed("), 1)
        hook = lv[lv.index("static void mp_level_on_damage(void *user, int victim, int attacker, float amount) {"):]
        hook = hook[:hook.index("\n}\n")]
        for stat in ("kills", "deaths", "score"):
            self.assertNotIn(stat, hook)   # a hit after the end only records the attacker (mp_match_on_damage)
        eng = (ROOT / "src/mp_engine.h").read_text(encoding="utf-8")
        self.assertIn("if (!p->in_game || g->over) return 0;", eng)   # mp_should_spawn: no respawn after the end
        self.assertIn("    if (g->over) return;", eng)   # mp_tick


class MpVehicles(MpEngineHost):
    """F15.v (her b3 item 13): src/mp_vehicles.h (game_engine.c:7750-7790, :7617-7648) on the host, level.c's MP-only filter, and the MP vehicle maps' bake steps."""

    def test_sets_and_names(self):
        self.run_c([], test="mp_vehicles_test.c", tag="mp_vehicles")

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define MP_VEH_OK(pi) 1\n#endif", lv)   # the campaign ELF: no filter
        self.assertIn("(pl->bsp_mask >> loading_bsp & 1) && MP_VEH_OK(p);", lv)   # only the set's types' models load
        self.assertIn("int want = exists && MP_VEH_OK(pi)", lv)
        any_distance = ("&& (mp_mode || vehicle_fixed_wanted(&vehicles, &vehicle_defs, pl,"
                        " live >= 0));")
        self.assertIn(any_distance, lv)   # a match: any distance
        self.assertIn("if (mp_mode) mp_vehicles_filter();", lv)
        filt = lv[lv.index("static void mp_vehicles_filter(void) {"):]
        filt = filt[:filt.index("\n}\n")]
        self.assertIn("if (!name) { unnamed++; continue; }", filt)   # closed: a missing name never places the Default set
        self.assertIn("mp_vehicle_set_slayer(", filt)
        # the turret on a Halo 2 arena only
        self.assertIn("mp_vehicle_arena_allowed(online_set, type, h2_arena)", filt)

    def test_bake_steps(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import build_map
        self.assertEqual(
            build_map.MP_VEHICLE_MAPS,
            ("bloodgulch", "sidewinder", "dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland"),
        )
        for name in build_map.MP_VEHICLE_MAPS:
            s = build_map.steps(name)
            for step in ("vehicles", "vehicle-collision", "vehicle-audio"):
                self.assertIn(step, s, f"{name}: {step}")
            self.assertIn("--vehicle-lod", s["models"])
            self.assertIn("--vehicles", s["anims"])
        self.assertNotIn("vehicles", build_map.steps("hangemhigh"))


class MpLoadout(unittest.TestCase):
    """Her b3 note 15 (no way back to the assault rifle after the pistol): src/mp_loadout.h through the real weapon.c over a match map's weapons.bin."""

    def test_two_slot_cycle(self):
        inc = sh4zam_include()
        maps = [p for p in (ROOT / "assets_build/bloodgulch/weapons.bin", ROOT / "assets_build/hangemhigh/weapons.bin") if p.exists()]
        if not CC or not inc or not maps:
            self.skipTest("needs a host compiler, SH4ZAM and a baked MP map's weapons.bin")
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests/mp_loadout_test.c"), str(ROOT / "src/weapon.c"), str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            for m in maps:
                run = subprocess.run([str(exe), str(m)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, f"{m}: {run.stdout}{run.stderr}")
                self.assertIn("mp_loadout: 0 failures", run.stdout)

    def test_level_uses_it(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = lv[lv.index("static void mp_level_human_loadout(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertNotIn("weapon.kind =", body)   # the bug: the rifle in hand with its slot never owned


class MpSeparate(MpEngineHost):
    """GitHub issue #18 (bots stand inside each other and the human): src/mp_separate.h on the host, level.c applies it through the walls' probe, and a hunt stops at melee reach."""

    def test_push_math(self):
        self.run_c([], test="mp_separate_test.c", tag="mp_separate")

    def test_push_math_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], test="mp_separate_test.c", tag="mp_separate")

    def test_level_applies_it_through_the_probe_and_only_to_bots(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        sep = lv[lv.index("static void mp_level_separate("):]
        sep = sep[:sep.index("\n}\n")]
        self.assertIn("body[0].fixed = 1;", sep)                      # the human is never moved by this
        self.assertIn("body[p].fixed = (a->ai_flags & GP_AI_REMOTE_HUMAN) != 0;", sep)   # #88: nor an online guest's body (its own move is the guest's); mp_separate_test covers fixed
        self.assertIn("bip_probe(&who, u->pos, delta, NULL);", sep)   # the walls, props and doors still stop the push (firefight_separate's path)
        self.assertIn("amove_airborne(", sep)
        self.assertNotIn("printf", sep)                                # no per-frame serial
        self.assertNotIn("gameplay.player_pos[", sep)                  # the human's position is only read (memcpy out), never written
        self.assertEqual(1, len(re.findall(r"^    mp_level_separate\(r, n\);$", lv, re.M)))
        self.assertRegex(lv, r"mp_level_bot_act\(r, p\);\n    mp_level_separate\(r, n\);\n    if \(mp_mode != 2 \|\| mp_level_mode_online\(r\)\) mp_level_mode_tick\(")
        start = lv.index("static void mp_level_separate(")
        self.assertGreater(start, lv.index("static void mp_level_bot_act("))   # in the MP block, after the bots' own walk

    def test_hunt_stops_at_melee_reach(self):
        bot = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8").replace("\r\n", "\n")
        engage = bot[bot.index("static inline void mp_bot_engage("):]
        engage = engage[:engage.index("\n}\n")]
        hunt = "if (d > MP_BOT_MELEE_WU && w->tick >= b->wall_until) mp_bot_go(b, w, b->known, o);"
        self.assertEqual(1, engage.count(hunt))   # the hunt
        # the charge, and a bot with the sword, stop at their own reach
        self.assertIn("const float stop = sword ? MP_BOT_SWORD_WU : MP_BOT_MELEE_WU;", engage)
        self.assertIn("if (d > stop && w->tick >= b->wall_until)", engage)
        # a charger inside its rocket's splash backs off
        self.assertIn("const int rocket = mp_bot_kind_ce(b->gun[0]) == WPN_ROCKET;", engage)
        self.assertIn("const int in_splash = rocket && d < MP_BOT_ROCKET_MIN_WU;", engage)
        self.assertIn("if ((sword || mp_bot_q(b, MP_Q_CHARGE)) && !in_splash) {", engage)


class MpBody(MpEngineHost):
    """Her b3 note 4 (bots hold no weapon, run forward while strafing): src/mp_body.h on the host, and level.c's bot spawn / tick use it."""

    def test_move_dir_and_weapon(self):
        self.run_c([], test="mp_body_test.c", tag="mp_body")

    def test_move_dir_dreamcast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast"], test="mp_body_test.c", tag="mp_body")

    def test_level_uses_it(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        spawn = lv[lv.index("static int mp_level_bot_spawn("):]
        spawn = spawn[:spawn.index("\n}\n")]
        self.assertNotIn("a->weapon = GP_NO_WEAPON", spawn)              # the bug: an unarmed body (no held weapon, the unarmed class)
        act = lv[lv.index("static void mp_level_bot_act("):]
        act = act[:act.index("\n}\n")]
        self.assertIn("a->move_dir = mp_body_move_dir(delta[0], delta[1], a->yaw);", act)   # bipeds.c:3597-3625
        held = lv[lv.index("static void capture_held("):]
        held = held[:held.index("\n}\n")]
        self.assertIn('mp_mode && model_hand_lazy((model_t *)m, "right hand")', held)   # objects.c:4126: the class's hand marker
        text = (ROOT / "src/mp_body.h").read_text(encoding="utf-8")
        self.assertIn("sh4zam/shz_sh4zam.h", text)
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf)\(", text), "SH4ZAM first")
        self.assertIsNone(re.search(r"^static (?!inline)", text, re.M), "no static data")


class MpHearing(unittest.TestCase):
    """The bots hear a shot (OpenCE actor_perception.c:2601 actor_audibility_at_point; src/mp_bot.h mp_bot_hears, tests/mp_bot_test.c): level.c hands the brain the
    hearing distance and each body's gun noise (its first trigger's firing_noise, weapons.c:2870)."""

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("w.hearing = r->hearing;", lv)
        self.assertIn("r->hearing = pc && pc->hearing_distance > 0.0f ? pc->hearing_distance : MP_BOT_HEARING_WU;", lv)
        bodies = lv[lv.index("static void mp_level_bodies(mp_run_t *r) {"):]
        bodies = bodies[:bodies.index("\n}\n")]
        local = bodies[bodies.index("if (p == 0) {"):bodies.index("const int s = mp_level_bot_slot(p);")]
        remote = bodies[bodies.index("const int s = mp_level_bot_slot(p);"):]
        self.assertIn("b->noise = mp_level_noise(weapon.kind);", local)   # the local human's held weapon
        self.assertIn("continue;", local)
        self.assertIn("b->noise = mp_level_noise(o ? o->arms.weapon.kind : r->inv[p - 1].kind[0]);", remote)   # remote human or each bot's held inventory weapon
        noise = lv[lv.index("static uint8_t mp_level_noise(unsigned kind) {"):]
        noise = noise[:noise.index("\n}\n")]
        self.assertIn("kind < WPN_TYPES ? weapon_trigger(kind, 0) : NULL;", noise)
        self.assertIn("return t ? t->firing_noise : (uint8_t)MP_SOUND_SILENT;", noise)
        bot = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        self.assertIn("#define MP_BOT_HEARING_WU 40.0f", bot)   # docs/archive/feature/PERCEPTION.md: every shipped infantry actr
        self.assertNotIn("hear_range", bot + lv)


class MpBotGrenade(unittest.TestCase):
    """The bots throw frags (Lead phase 1 A, 2026-11-03): the brain asks (band, cooldown, OpenCE try_to_throw's 30 degree facing and no body damage,
    actions.c:3311-3331; tests/mp_bot_test.c), the level counts them (the human's spawn count) and releases one on the cyborg's throw clock (grenade_throw.h)
    through gameplay_mp_bot_throw, MP ELF only (campaign gameplay.o unchanged)."""

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("mp_kit_grenades(&start, count, &r->gren[p - 1], &r->plasma[p - 1]);", lv)
        self.assertIn("sf->grenades = gthrow_busy(&r->gthrow[b]) ? 0 : "
                      "(uint8_t)(r->gren[b] + r->plasma[b]);", lv)
        self.assertIn("sf->hurt = a->current_body_damage > 0.0f;", lv)
        self.assertNotIn("sf->grenades = 0;", lv)
        act = lv[lv.index("static void mp_level_bot_act(mp_run_t *r, int p) {"):]
        act = act[:act.index("\n}\n")]
        self.assertIn("r->gthrow[b].state = GTHROW_IDLE;\n        return;\n    }", act)   # a death in the wind-up cancels
        # #573 #577: a carrier never throws
        self.assertIn("if (o->grenade && !held && stock && !gthrow_busy(gt)) {", act)
        self.assertIn("gameplay_mp_bot_throw(&gameplay, s, eye, to, type)", act)
        self.assertIn("o->fire && !throwing", act)   # the weapon is busy during the throw
        bodies = lv[lv.index("static void mp_level_bodies(mp_run_t *r) {"):]
        self.assertIn("|| gthrow_busy(&r->gthrow[p - 1]);", bodies[:bodies.index("\n}\n")])
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        at = gp.index("int gameplay_mp_bot_throw(")
        self.assertNotIn("#endif", gp[gp.rindex("#if DCE_MULTIPLAYER", 0, at):at])   # MP ELF only
        bot = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        self.assertIn("#define MP_BOT_GRENADE_COS 0.8660254f", bot)
        self.assertIn("!s->hurt", bot)
        kit = (ROOT / "src/mp_loadout.h").read_text(encoding="utf-8")   # weapon-rule flags
        self.assertIn('{ "midship", WPN_H2_PLASMA_RIFLE, MP_START_NONE, MP_GRENADES_PLASMA }', kit)
        self.assertIn('{ "gemini", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_PLASMA }', kit)
        self.assertIn('{ "backwash", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_NONE }', kit)


class MpFrameSkip(unittest.TestCase):
    """A hitch in a match keeps the game time (her ask 2026-11-03, Lead phase 1 D; OpenCE game_time.c:433-434, up to 7 ticks a frame on a local game; :414-417 a network game, TICKS_PER_SECOND): the MP ELF runs up to 6 ticks a frame and the
    match every tick gameplay ran, the frame's walk / look covers the same 200 ms; the campaign keeps 2 and 0.1 s."""

    def test_caps(self):
        gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        cap = gh[gh.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n/* MP ELF only; the campaign ELF keeps 2"):]
        cap = cap[:cap.index("#endif")]
        self.assertIn("#define GP_MAX_STEPS 6\n#else\n#define GP_MAX_STEPS 2\n", cap)
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#if DCE_MULTIPLAYER\n        dt = shz_fminf(dt, GP_STEP * gameplay_step_cap);", lv)   # F-FRAMETIME-CATCHUP: the cap in force (GP_MAX_STEPS at rest, half while the frames are sustained-slow)
        self.assertIn("#else\n        if (dt > 0.1f) dt = 0.1f;\n#endif\n        fps_acc += dt; fps_frames++;", lv)
        tick = lv[lv.index("static void mp_level_tick(void) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("if (due > GP_MAX_STEPS) due = 1u;", tick)
        self.assertNotIn("due > 4u", tick)
        self.assertIn('printf("MP HITCH: ', tick)
        self.assertIn("r->hitch_said = 1;", tick)   # once a match


class MpAudioOrder(unittest.TestCase):
    """F15.a (her b5 log, 2026-11-04): SIDEWINDER lost ambl0 (81 KB refused, 115 KB free: the 48 KB lazy headroom held back, not fragmentation) and BLOOD GULCH lost vehh1 + 8 clips
    (the vehicle loops loaded last, after 193 KB of variety). In a match the ambience takes the whole budget and the vehicle loops load first; the campaign is unchanged (mp_mode is 0)."""

    def test_order(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("sfx_set_preload_headroom(mp_mode ? 0u : AICA_LAZY_HEADROOM);", lv)
        self.assertIn("sfx_set_preload_headroom(mp_mode ? 0u : AICA_DETAIL_HEADROOM);", lv)
        self.assertIn("campaign_mode && !firefight_mode && (vehicle_ready || mp_level_vehicles_present())", lv)
        early = lv.index("camp_vs_early = 1;")
        self.assertLess(early, lv.index("sfx_set_preload_headroom(mp_mode ? 0u : AICA_LAZY_HEADROOM);"))   # the loops before the ambience
        self.assertIn("#define mp_level_vehicles_present() 0", lv)   # the campaign ELF: no code
        fn = lv[lv.index("static int mp_level_vehicles_present(void) {"):]
        self.assertIn('fopen(mp_vehicles_file(), "rb")', fn[:200])


class MpTeleporters(unittest.TestCase):
    """F15.tele (Lead 2026-11-04: Chiron TL-34 and Boarding Action need them): OpenCE game_engine.c:4502-4709 game_engine_update_teleporter, every player every
    game tick: the 0.5 wu source sphere, the first target of the same team index, the facing turn, teleporter_index cleared past 1 wu, blocked message every 120
    ticks, the local player's sound and 1 s green flash. MP ELF only."""

    def test_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        tp = lv[lv.index("static void mp_level_teleport(mp_run_t *r) {"):]
        tp = tp[:tp.index("\n}\n")]
        self.assertIn("> 1.0f) r->tele_idx[p] = -1;", tp)   # :4416-4425 cleared more than 1 wu (squared) from that flag
        self.assertIn("> 0.25f) k++;", tp)                  # :4428 find_netgame_flags radius 0.5 (squared)
        self.assertIn("r->tele_from[k] == r->tele_idx[p]", tp)
        self.assertIn("r->tele_blocked_delay = 120;", tp)
        self.assertIn("mp_hud_text(MP_STR_TELEPORTER_BLOCKED)", tp)
        self.assertIn("mp_level_sound(r, MP_SOUND_TELEPORTER_ACTIVATE);", tp)
        self.assertIn("const float turn = dst->facing - src->facing;", tp)
        self.assertIn("<= 1.0f) land = r->tele_from[j];", tp)   # :4585 find_netgame_flag(position, 1.0, source)
        self.assertIn("r->tele_blocking |= (mp_player_mask_t)(1u << blocked);", tp)   # a bit per game slot (16 in a crossplay image)   # :4508-4509 is_blocking_teleporter, telefrag_timeout++
        self.assertIn("if (r->tele_frag[p] < MP_TELEFRAG_TICKS || !r->body[p].alive) {", tp)   # players.c:5169 telefrag_ticks >= 90: unit_kill
        self.assertIn("#define MP_TELEFRAG_TICKS 90", lv)
        self.assertIn("if (r->tele_frag[p]) r->tele_frag[p]--;", tp)   # :5033-5034 not blocking: one down
        self.assertEqual(re.sub(r"#if SERIAL_VERBOSE.*?#endif", "", tp, flags=re.S).count("printf("), 1)   # no per-tick row: the one failure row, once a match (the #227 BOT teleport row is PARITYTEST only)
        self.assertIn('if (!r->tele_failed_said) { r->tele_failed_said = 1; printf("MP teleport: flag %d has no target', tp)
        build = lv[lv.index("static void mp_level_tele_build(mp_run_t *r) {"):]
        self.assertIn("mp_netgame_teleport_to(&r->ng, i)", build[:build.index("\n}\n")])
        self.assertIn('printf("MP teleporters: %u pairs', build[:build.index("\n}\n")])
        step = lv[lv.index("static void mp_level_step(mp_run_t *r) {"):]
        step = step[:step.index("\n}\n")]
        self.assertLess(step.index("mp_level_teleport(r);"), step.index("mp_match_respawns("))
        self.assertLess(step.index("mp_bots_think("), step.index("mp_level_tele_steer(r, base, bots);"))
        self.assertLess(step.index("mp_level_tele_steer(r, base, bots);"), step.index("mp_level_bot_act(r, p);"))
        self.assertIn("#define MP_TELE_FLASH_TICKS 30", lv)
        self.assertIn("alpha << 24 | 0x59ff59u", lv)   # 0.35, 1.0, 0.35
        hud = (ROOT / "src/mp_hud.h").read_text(encoding="utf-8")
        self.assertIn("MP_SOUND_TELEPORTER_ACTIVATE = 27", hud)   # _multiplayer_sound_teleporter_activate 0x1B
        self.assertIn('/* 101 */ "Teleporter is blocked",', hud)


class MpFemale(unittest.TestCase):
    """The female Spartan (her yes 2026-11-03; mp_loadout.h, tools/assets/mp_spartan_f.py): level.c loads spartan_f.bin in the MP ELF only and a female bot's
    actor draws it on the player body's nodes (campaign level.o compared on SH-4 by objdump -dr: identical). The mask: tests/mp_loadout_test.c."""

    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for at in (lv.index("static int mp_player_female(int p)"), lv.index("static void mp_female_load(void) {"), lv.index("static const model_t *mp_body_pick("),
                   lv.index("    if (mp_mode) { mp_female_load(); mp_h2body_load(); }"), lv.index("static void mp_h2body_load(void) {"), lv.index("    mp_female_free();\n#endif\n    placed_decals_free();")):
            self.assertIn(("if", "DCE_MULTIPLAYER"), active_cpp_guards(lv, at))   # MP ELF only
        # each match, after the bots' personas
        self.assertGreater(lv.index("mp_female_players = mp_loadout_female_mask("),
                           lv.index("static int level_multiplayer_body("))
        # F-MP-HUMAN-GENDER part A (2026-11-03): the human's bit from main.c, the OUTPOST profile's gender (set on CUSTOMISE, UI-09, 11-04)
        self.assertIn("int32_t score_to_win, int human_female, int human_armour) {", lv)
        self.assertIn("mp_loadout_female_mask(human_female != 0, persona, r->match.game.count - 1);", lv)
        self.assertIn("int32_t score_to_win, int human_female, int human_armour);", (ROOT / "src/level_mp.h").read_text(encoding="utf-8"))
        self.assertIn("menu_mp_score(menu.mp_type,menu.mp_score),\n                                      menu_mp_female(&menu),menu_mp_armour(&menu));",
                      (ROOT / "src/main.c").read_text(encoding="utf-8"))
        load = lv[lv.index("static void mp_female_load(void) {"):]
        load = load[:load.index("\n}\n")]
        self.assertIn('map_file("spartan_f.bin")', load)
        self.assertIn("if (!(mp_female_players & (mp_player_mask_t)~1u)) return;", load)   # a match with no female BOT keeps the 36 KB (the human's bit is the death voice only)
        self.assertIn("x->nodes != body->nodes", load)   # posed with the body's own skin: the same node count or no mesh
        self.assertIn("XFAR_RAM_MARGIN", load)
        self.assertIn(".tier = MODEL_TIER_PAK_ARENA", load)   # never the F85 slice: the blob is already lod0 + lod1
        pick = lv[lv.index("static int mp_body_player("):]
        end = pick.index("static const model_t *mp_body_pick(")
        pick = pick[:pick.index("\n}\n", end)]
        self.assertIn("pl->actor < 0", pick)   # actors only
        self.assertIn("return (int)c->actor_id + 1;", pick)   # a corpse keeps its player
        self.assertIn("female && mp_female_mesh && m->tag == mp_female_tag", pick)   # the player body's placements
        self.assertIn("!female && mp_h2_body_mesh && m->tag == mp_h2_body_tag && mp_h2body_map_ok()", pick)   # #558: a male player on a Halo 2 arena
        self.assertIn("+ lazy_reserve) return 0;", lv[lv.index("static int mp_h2body_map_ok(void) {"):lv.index("static const model_t *mp_body_pick(")])   # its map keeps the lazy reserve
        self.assertIn("return (int)a->id + 1;", pick)   # actor row b is match player b + 1
        self.assertIn("#else\n#define mp_dm m   /* the campaign ELF", lv)   # a macro: no new declaration in draw_models (SH-4: lamp_bake_apply moved with one)
        self.assertIn("build_ctx(sx_dm, pl, posed ? skin : NULL, lightmap_lit ? light : NULL);", lv)
        self.assertIn("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent,\n"
                      "                     pl_variant_key(pl), 1);", lv)
        self.assertIn("const int pose_skip = pose_cull_setup(sx_dm, pl);", lv)
        # #43 (Cortana's shot: a pale male rim round her outline): the detail layer and the planar fog pass lie on the mesh the opaque pass drew, MP ELF only
        for fn in ("static void draw_model_detail(int heroes) {", "static void draw_planar_fog(void) {"):
            body = lv[lv.index(fn):]
            body = body[:body.index("\n}\n")]
            pick = "#if DCE_MULTIPLAYER\n        const model_t *m = sxfar_mesh(mp_body_pick(&models[pl->model], pl), q->placement, q->lod);"   # #265 SUPER XFAR over it
            self.assertIn(pick, body, fn)
            self.assertIn("#else\n        const model_t *m = sxfar_mesh(&models[pl->model], q->placement, q->lod);", body[body.index(pick):], fn)

    def test_bake_step(self):
        import importlib
        sys.path.insert(0, str(ROOT / "tools/assets"))
        sys.path.insert(0, str(ROOT / "tools"))   # verify_build_inputs
        import mp_maps
        build_map = importlib.import_module("build_map")
        for name in mp_maps.MP_MAPS:
            self.assertEqual(build_map.steps(name)["models"][0], "tools/assets/mp_models.py", name)
        for name in build_map.BUILDABLE:
            self.assertEqual(build_map.steps(name)["models"][0], "tools/assets/convert_models.py", name)
        text = (ROOT / "tools/assets/mp_models.py").read_text(encoding="utf-8")
        self.assertIn("mp_spartan_f.add_row(name)", text)
        import verify_build_inputs as vbi
        self.assertNotIn("tools/assets/mp_models.py", vbi.GALLERY_SOURCES)
        self.assertNotIn("tools/assets/mp_spartan_f.py", vbi.GALLERY_SOURCES)
        self.assertIn('"spartan_f.bin"', (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8"))   # staged beside models.pak


class MpItemObjects(unittest.TestCase):
    """export_weapons.mp_item_objects (netgame items): a CE multiplayer map's empty palettes get the objects its item collections name; a solo map nothing.
    Reads the retail maps (HALO_XISO in config/config.local); skipped without them."""

    def setUp(self):
        cfg = ROOT / "config/config.local"
        xiso = next((l.split("=", 1)[1].strip() for l in cfg.read_text(encoding="utf-8").splitlines() if l.startswith("HALO_XISO=")), "") if cfg.exists() else ""
        xiso = os.environ.get("HALO_XISO") or xiso
        if not xiso or not Path(xiso).exists():
            self.skipTest("needs HALO_XISO (config/config.local)")
        os.environ["HALO_XISO"] = xiso
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import halotags
        import export_weapons
        if not Path(halotags.DEFS).exists():
            self.skipTest("needs the invader tag definitions (third_party/invader)")
        self.ht, self.ew = halotags, export_weapons

    def hosted_targets(self, host, maps=None):
        """The Halo CE paths that a host's Halo 2 maps swap their items onto, in table order."""
        import export_netgame_h2
        import mp_maps
        targets = export_netgame_h2.H2_MAP_TARGETS
        common = export_netgame_h2.H2_COMMON_TARGETS
        hosted = [h2 for h2, h in mp_maps.MP_H2_HOSTED.items() if h == host]
        if maps is not None:
            hosted = [h2 for h2 in hosted if h2 in maps]
        return list(dict.fromkeys(t for h2 in hosted for t in targets.get(h2, common)))

    def test_blood_gulch_and_solo(self):
        import mp_maps
        w, e = self.ew.mp_item_objects(self.ht.load_map("bloodgulch"))
        # Empty without the Map Pack.
        pack = set(self.hosted_targets("bloodgulch", mp_maps.MP_H2_PACK))
        # With Zanzibar's needler and Burial Mounds' plasma pistol (#52, H2_MAP_TARGETS).
        retail_w = sorted([
            "weapons\\shotgun\\shotgun",
            "weapons\\assault rifle\\assault rifle",
            "weapons\\plasma rifle\\plasma rifle",
            "weapons\\pistol\\pistol",
            "weapons\\rocket launcher\\rocket launcher",
            "weapons\\sniper rifle\\sniper rifle",
            "weapons\\needler\\needler",
            "weapons\\plasma pistol\\plasma pistol",
        ])
        # With the hosted maps' sniper ammo.
        retail_e = sorted([
            "powerups\\active camouflage",
            "powerups\\over shield",
            "powerups\\health pack",
            "weapons\\frag grenade\\frag grenade",
            "weapons\\plasma grenade\\plasma grenade",
            "powerups\\rocket launcher ammo\\rocket launcher ammo",
            "powerups\\sniper rifle ammo\\sniper rifle ammo",
        ])
        got_w = {d.path for d in w}
        got_e = {d.path for d in e}
        self.assertLessEqual(set(retail_w), got_w)
        self.assertLessEqual(set(retail_e), got_e)
        want = set(retail_w) | set(retail_e) | pack
        self.assertEqual(sorted(got_w | got_e), sorted(want))
        self.assertEqual(self.ew.mp_item_objects(self.ht.load_map("a30")), ([], []))   # solo: weapons.bin byte for byte

    def test_host_gets_its_hosted_maps_swapped_items(self):   # MIDSHIP in hangemhigh: its plasma pistol row (MP bake 2026-11-03, 20 of 21 spots before)
        import export_netgame_h2
        import mp_maps
        bg = [x.path for x in self.ew.mp_hosted_item_tags(self.ht.load_map("bloodgulch"))]   # its hosted maps' paths only, camo included, none of hangemhigh's others
        hosted = [h2 for h2, host in mp_maps.MP_H2_HOSTED.items() if host == "bloodgulch"]
        retail = ["zanzibar", "burial_mounds", "coagulation", "headlong", "waterworks"]
        self.assertEqual([h2 for h2 in hosted if h2 in retail], retail)   # Map Pack maps join when installed
        targets = export_netgame_h2.H2_MAP_TARGETS
        want = [t for h2 in hosted for t in targets.get(h2, export_netgame_h2.H2_COMMON_TARGETS)]
        self.assertEqual(bg, list(dict.fromkeys(want)))
        heh = self.ht.load_map("hangemhigh")
        hosted = [t.path for t in self.ew.mp_hosted_item_tags(heh)]
        self.assertIn("weapons\\plasma pistol\\plasma pistol", hosted)
        # Every swap target is a real weap / eqip path of the host
        # (mp_hosted_item_tags raises on a miss).
        self.assertEqual(hosted, self.hosted_targets("hangemhigh"))
        w, e = self.ew.mp_item_objects(heh)
        self.assertIn("weapons\\plasma pistol\\plasma pistol", [d.path for d in w])
        self.assertEqual(len({d.tag.index for d in w + e}), len(w) + len(e))   # each object once


class MpEngineSource(unittest.TestCase):
    def setUp(self):
        self.text = (ROOT / "src/mp_engine.h").read_text(encoding="utf-8")

    def test_cites_opence(self):
        for cite in ("game_engine.c:6214 build_game_variant_slayer", "game_engine.c:5089 game_engine_player_killed", "game_engine.c:9514 game_engine_should_spawn_player",
                     "players.c:1279 find_best_starting_location_index", "game_engine_slayer.c", "game_statistics.c", "game_engine.c:9045 game_engine_update_item_spawn"):
            self.assertIn(cite, self.text)

    def test_pure_and_sh4zam(self):
        self.assertNotIn("#include <kos", self.text)
        self.assertIn("sh4zam/shz_sh4zam.h", self.text)
        self.assertIsNone(re.search(r"\b(sqrtf|powf)\(", self.text), "SH4ZAM first: shz_sqrtf / shz_powf")

    def test_no_resident_state(self):
        self.assertIsNone(re.search(r"^static (?!inline)", self.text, re.M), "header holds no static data: the game state is the caller's (heap in an MP run)")


class MpHudSource(unittest.TestCase):
    """S6 HUD: src/mp_hud.h is pure, holds no state but OpenCE's words, and its words are OpenCE's (text/text_group.c fallback table, when OPENCE_SOURCE is set)."""

    def setUp(self):
        self.text = (ROOT / "src/mp_hud.h").read_text(encoding="utf-8")

    def test_pure(self):
        self.assertNotRegex(self.text, r"#include <(kos|dc/|arch/)")
        self.assertNotRegex(self.text, r'#include "(level|gameplay|hud\w*|sfx)\.h"')
        statics = [re.sub(r"\s*/\*.*", "", t) for t in re.findall(r"^static (?!inline|__attribute__)(.*)", self.text, re.M)]
        self.assertEqual(statics, ["const char *const mp_hud_strings[MP_HUD_TEXT_LAST - MP_HUD_TEXT_FIRST + 1] = {",
                         "const char *const mp_hud_bot_names[MP_BOT_NAME_ROWS] = { MP_BOT_NAME_LIST };"],
                         "only the words and the names are static data; every state is the caller's")
        self.assertIn('#define MP_HUD_HUMAN_NAME "Spartan"', self.text)   # Scholar's pick, docs/archive/multiplayer/MP_BOT_NAMES.md
        for cite in ("text/text_group.c fallback_multiplayer_game_text_strings", "game/game_engine.c:5224-5327", "game/game_engine.c:9404 game_engine_get_state_message",
                     "game_engine_generate_title_string", "game/game_engine_multiplayer_sounds.c", "DEPARTURES", "MP_BOT_NAMES.md"):
            self.assertIn(cite, self.text)

    def test_words_are_opence(self):
        src = opence_file("text/text_group.c")
        if src is None:
            self.skipTest(UNAVAILABLE)
        theirs = dict((int(i), s) for i, s in re.findall(r'/\* (\d+) \*/ L"([^"]*)"', src.read_text(encoding="utf-8", errors="replace")))
        ours = dict((int(i), s) for i, s in re.findall(r'/\* (\d+) \*/ "([^"]*)"', self.text))
        self.assertEqual(sorted(ours), list(range(36, 179)))
        for i, s in ours.items():
            self.assertEqual(s, theirs.get(i), f"string {i}")
        self.assertIn("#define FIRST_FALLBACK_MULTIPLAYER_GAME_TEXT_STRING 36", src.read_text(encoding="utf-8", errors="replace"))


class MpBotSource(unittest.TestCase):
    """S3: bots have no distance cap (her rule) and stay pure; the campaign gates they skip are named in the header (plan section 5)."""

    def setUp(self):
        self.bot = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        self.nav = (ROOT / "src/mp_nav.h").read_text(encoding="utf-8")

    def test_skill_notes_follow_the_code(self):   # S7 BOT SKILL card: the seconds are react_ticks / 30 of mp_bot_skill (Parity: numbers only because the code uses them)
        ticks = {k: int(v) for k, v in re.findall(r"case MP_SKILL_(EASY|HEROIC|LEGENDARY):\s+s\.react_ticks = (\d+);", self.bot)}
        ticks["NORMAL"] = int(re.search(r"default:\s+s\.react_ticks = (\d+);", self.bot).group(1))
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for name in ("EASY", "NORMAL", "HEROIC", "LEGENDARY"):
            sec = f"{ticks[name] / 30:.2f}".rstrip("0").rstrip(".")
            self.assertIn(f"Bots react in {sec} s", draw, name)

    def test_pure_and_sh4zam(self):
        for text in (self.bot, self.nav):
            self.assertNotIn("#include <kos", text)
            self.assertIn("sh4zam/shz_sh4zam.h", text)
            self.assertIsNone(re.search(r"\b(sqrtf|powf|sinf|cosf)\(", text), "SH4ZAM first")
            self.assertIsNone(re.search(r"^static (?!inline)", text, re.M), "no static data: bot and search state are the caller's")

    def test_no_distance_cap(self):
        code = "\n".join(l.split("/*")[0] for l in self.bot.splitlines() if not l.lstrip().startswith("*"))
        for gate in ("AI_AWAKE_RANGE", "awake_range", "tick_dormancy", "FFA_SIGHT_WU", "FFA_ENGAGE_WU", "GP_SENSE_BUDGET", "perception_max_distance", "perception_on"):
            self.assertFalse(gate in code, f"campaign distance gate {gate} in the bot code")
        for named in ("AI_AWAKE_RANGE (level.c)", "tick_dormancy (gameplay.c)", "18 wu", "GP_SENSE_BUDGET 4 (gameplay.c)", "FFA_SIGHT_WU / FFA_ENGAGE_WU 30"):
            self.assertIn(named, self.bot, "the header names the gate it skips")
        self.assertIn("interface/motion_sensor.c:1011 should_draw_object", self.bot)
        self.assertIn("ai/action_fight.c:84-93", self.bot)


class GameplayMatchHook(unittest.TestCase):
    """S2: the match hook in gameplay.c is NULL outside a match (campaign relations untouched); behaviour in tests/gameplay_test.c multiplayer_teams."""

    def setUp(self):
        self.gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")

    def test_hook_default_null_and_cold(self):
        self.assertIn("static const gameplay_mp_t *mp_match;", self.gp)
        self.assertIn("if (__builtin_expect(mp_match != NULL, 0)) return mp_hostile(a, b);", self.gp)
        self.assertIn("static __attribute__((noinline, cold)) int mp_hostile(", self.gp)
        self.assertIn("if (mp_match && mp_match->damage) mp_match->damage(mp_match->user, body, d->attacker, total);", self.gp)

    def test_mp_factions_past_campaign_factions(self):
        # the campaign's GP_FACTIONS (save bits, allegiance rows: level.c static asserts) must not move
        self.assertIn("enum { GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL, GP_UNUSED6, GP_PLAYER, GP_FACTIONS };", self.gh)
        self.assertIn("#define GP_MP_FACTION0 8", self.gh)
        self.assertIn("multiplayer_teams();", (ROOT / "tests/gameplay_test.c").read_text(encoding="utf-8"), "the behaviour test runs from main")


class LevelMatchWiring(unittest.TestCase):
    """S5: level.c's match switches. mp_mode is the constant 0 in the campaign ELF (DCE_MULTIPLAYER 0, gameplay.h's default): the campaign level.o text was compared byte for
    byte against the base on SH-4 (2026-11-03, plan S5 row); these pins keep the shape that makes that true."""

    def setUp(self):
        self.lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.ml = (ROOT / "src/mp_level.h").read_text(encoding="utf-8")

    def test_netgame_items_wiring(self):   # src/mp_items.h in level.c: MP ELF only, the items are placements (load_models), refilled each tick of a match
        early = self.lv[self.lv.index('#if DCE_MULTIPLAYER\n#include "mp_level.h"'):self.lv.index("#else\n#define mp_mode 0")]
        self.assertIn('#include "mp_items.h"', early)
        self.assertIn("static uint32_t mp_item_rows(const uint32_t *table, uint32_t mcount, uint8_t *rows);", early)
        ring = self.lv.index("if (firefight_mode) pcount = ff_scenery + firefight_ring_rows(")
        block = self.lv[ring:self.lv.index("#endif", ring)]
        self.assertIn("#if DCE_MULTIPLAYER\n    if (mp_mode) {", block)
        self.assertIn("pcount += mp_item_rows(table, mcount, rows + (size_t)pcount * PL_ROW_BYTES)", block)
        step = self.lv[self.lv.index("static void mp_level_step(mp_run_t *r) {"):]
        self.assertLess(step.index("mp_items_tick(r);"), step.index("mp_level_died(r, 0)"))   # after the game-over return: no refill once the match is over
        self.assertLess(step.index("if (m->game.over) {"), step.index("mp_items_tick(r);"))
        self.assertIn("mp_items_resolve(r);", self.lv)
        self.assertIn('_Static_assert(MP_ITEMS_MAX + MP_BOT_FLIP_ROWS <= MP_BOT_ITEM_BITS,', self.lv)   # every spot and #207 flip row has a bit in the bot brain's item mask
        self.assertIn("((size_t)pcount + MP_ITEMS_MAX + 2) * PL_ROW_BYTES", self.lv)   # the .pl rows follow the cap
        self.assertIn("mp_grenade_pickup_kept((unsigned)r->match.game.count, mp_item_real_roll(&r->rng))", self.lv)   # game_engine_remap_equipment

    def test_item_cap_covers_every_baked_map(self):   # F-MP-ZANZIBAR (#52) + PC maps: vanilla MP_ITEMS_MAX is 72 (Zanzibar 65), PC (WPN_PC_KINDS >= 2) is 112 (Ice Fields 104, Infinity 77)
        items_h = (ROOT / "src/mp_items.h").read_text(encoding="utf-8")
        bot_h = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        caps = [int(m) for m in re.findall(r"#define MP_ITEMS_MAX (\d+)", items_h)]
        bits_list = [int(m) for m in re.findall(r"#define MP_BOT_ITEM_BITS (\d+)", bot_h)]
        self.assertIn(72, caps)
        self.assertIn(112, caps)
        cap_vanilla, cap_pc = min(caps), max(caps)
        self.assertEqual((cap_vanilla, cap_pc), (72, 112))
        self.assertIn(96, bits_list)
        self.assertIn(128, bits_list)
        for b in bits_list:
            self.assertEqual(b % 32, 0)
        self.assertGreaterEqual(max(bits_list), cap_pc)
        files = sorted((ROOT / "assets_build").glob("*/mpgame*.bin"))
        if not files:
            self.skipTest("no baked mpgame*.bin")
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import export_netgame as en
        pc_maps = {"dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland"}
        for f in files:
            items = en.unpack(f.read_bytes())[2]
            slayer = [x for x in items if x[6] >= 0 and en.match_game_type(en.GT_SLAYER, x[2])]
            limit = cap_pc if f.parent.name in pc_maps else cap_vanilla
            self.assertLessEqual(len(slayer), limit, f.name)
            if f.name == "mpgame_zanzibar.bin":
                self.assertEqual(len(slayer), 65)

    def test_human_camouflage_reaches_the_bots(self):   # item 14 (her b3 note: "enemy still sees you"), Senior 2026-11-03: the human's camo into the bodies the bots sense
        body = self.lv[self.lv.index("static void mp_level_bodies(mp_run_t *r) {"):]
        body = body[:body.index("\n}\n")]
        human = body[body.index("if (p == 0) {"):body.index("continue;")]
        self.assertIn("b->camo = gameplay.player.camo > 0.5f;", human)   # actor_perception.c:4066; mp_bot_sees misses it at any range (:4183 prop->enemy), tests/mp_bot_test.c
        self.assertEqual(body.count("b->camo"), 2)   # F15.camo: and a bot body carries its own (the pickup, the variant, the ball trait), the next line
        self.assertIn("b->camo = mp_player_camo(r, p) > 0.5f;", body)

    def test_match_pause_never_stops_the_match(self):   # her b3 note 7: OpenCE's multiplayer pause pauses nothing (ui_widget.c:3803-3806), only its player's input is cleared (player_control.c:611-626, :655-659)
        lv = self.lv
        start = lv.index("if (mp_mode && pause_menu && pause_draw) {")
        self.assertLess(start, lv.index("if (firefight_mode && pause_menu && pause_draw) {   /* FIREFIGHT: START's tap"))
        self.assertIn("mp_pause_toggle();\n            } else\n#endif\n            if (firefight_mode && pause_menu && pause_draw)", lv)   # a match never reaches resident_pause
        self.assertIn("if(mp_pause_open) dce_memset(&co,0,sizeof(co));", lv)
        self.assertIn('if(mp_pa==1) { mp_leave_by="pause quit";paused=6;break; }', lv)
        self.assertIn("    mp_pause_draw();", lv)
        body = lv[lv.index("static void mp_pause_close(void) {"):lv.index("static void mp_pause_draw(void) {")]
        for stall in ("pause_active", "hud_game_silence", "ambient_set_paused", "render_drain", "settings_save", "pvr_wait_ready"):
            self.assertNotIn(stall, body)   # none of resident_pause: the world, the bots, the sound and the clock run on
        self.assertIn("mp_mode = native_probe ? 3 : online ? 2 : 1;\n"
                      "    mp_leave = 0;\n    mp_pause_open = 0;", lv)
        for ifdef in ("static uint8_t mp_pause_open;", "static void mp_pause_close(void) {"):
            at = lv.index(ifdef)
            self.assertGreater(at, lv.rindex("#if DCE_MULTIPLAYER", 0, at))
            self.assertLess(lv.rindex("#if DCE_MULTIPLAYER", 0, at), at)
            self.assertIn(("if", "DCE_MULTIPLAYER"), active_cpp_guards(lv, at))   # inside the MP ELF's block: the campaign level.o is as it was

    def test_game_types_are_wired(self):   # F15.mode*: the GAME TYPE row -> level_multiplayer -> the type's tick, begin, death hook, bot goals, sounds
        lv = self.lv
        self.assertIn("int level_multiplayer(const controls_t *controls, const video_t *video, unsigned mp_index, int type, int team,", lv)
        # Team Slayer loads its team CTF starts; a Halo 2 arena keeps starts of every type
        self.assertIn("mp_match_load_starts_forced(&r->match, &r->ng, start_type, forced)", lv)
        self.assertIn("mp_match_load_starts_any_type(&r->match, &r->ng)", lv)
        self.assertIn("mp_match_begin_variant(&r->match, &variant, bots, team & 1, score_to_win);", lv)
        step = lv[lv.index("static void mp_level_step(mp_run_t *r) {"):]
        step = step[:step.index("\n}\n")]
        self.assertLess(step.index("mp_level_mode_tick(r, "), step.rindex("mp_tick(&m->game);"))      # the type's rules, then the clock (the first mp_tick is the network branch, which returns before the modes)
        self.assertLess(step.index("mp_bots_think("), step.index("mp_level_mode_goal(r, "))         # the objective overrides the roam, not a fight (o->fire)
        self.assertLess(step.index("mp_level_mode_goal(r, "), step.index("mp_level_tele_steer("))
        died = lv[lv.index("static void mp_level_died(mp_run_t *r, int p) {"):]
        self.assertIn("mp_level_mode_died(r, p, credited);", died[:died.index("\n}\n")])
        for mode, call in (("KING", "mp_king_tick("), ("CTF", "mp_ctf_tick("), ("ODDBALL", "mp_oddball_tick("), ("RACE", "mp_race_tick(")):
            self.assertIn("case MP_MODE_%s:" % mode, lv)
            self.assertIn(call, lv)
        loads = lv.index("if (mp_mode) mp_level_sounds_load();")   # the announcer MUST set right after the vehicle loops, before the footsteps and the weapon tiers (Parity 11-04)
        self.assertLess(lv.index('load_sound_row("vehicle loops");'), loads)
        self.assertLess(loads, lv.index('load_sound_row("footsteps");'))
        self.assertEqual(lv.count("if (mp_mode) mp_level_sounds_load();"), 1)
        self.assertEqual(lv.count("mp_ctf_flush(c);"), 1)
        self.assertEqual(lv.count("mp_oddball_flush(o);"), 1)
        self.assertEqual(lv.count("mp_race_flush(rc);"), 1)
        # F15.mode9 art: the flag / ball models load from a parked row, the objects are appended each frame before the vehicles, the type is offered only when its art is
        self.assertIn('"weapons\\\\flag\\\\flag"', lv)
        self.assertIn('"weapons\\\\ball\\\\ball"', lv)
        self.assertIn("pcount += mp_art_rows(table, mcount, rows + (size_t)pcount * PL_ROW_BYTES);", lv)
        shot = lv[lv.index("static int mp_fire_as_actor("):]
        shot = shot[:shot.index("\n}\n")]
        self.assertIn("world_sound(origin, t->effects[0].fire_sound, 200);", shot)   # a bot's gun is heard: the trigger's firing effect sound, once a shot (b6 played none)
        self.assertLess(shot.index("world_sound("), shot.index("for (int i = 0; i < n; i++)"))
        self.assertIn("case MP_MODE_SLAYER: set = teams ? set_slayer_team : set_slayer;", lv)   # Slayer and Team Slayer announce too (kill streaks 14-18, name 21 / 35, game over 1)
        self.assertIn('named_tag("edom", path[k])', lv)   # the MODEL tag keys models.pak: the weap tag of the same path made b6 log 'no flag / ball on this map' and draw nothing
        self.assertLess(lv.index("    mp_art_sync();   /* MULTIPLAYER"), lv.index("    sync_vehicle_placements();   /* P-B3"))
        self.assertIn("(mp_mode ? MP_ART_PLACE : 0)", lv)
        self.assertLessEqual(lv.count("mp_art_sync()"), 4)

    def test_campaign_build_has_no_match(self):
        at = self.lv.index("static int mp_mode;")
        block = self.lv[self.lv.rindex("#if DCE_MULTIPLAYER", 0, at):at]
        self.assertIn('#include "mp_level.h"', block)
        self.assertIn('#include "menu_mp_opt.h"', block)
        self.assertIn('#include "mp_net.h"', block)
        self.assertIn('#include "mp_motion.h"', block)
        self.assertIn(("if", "DCE_MULTIPLAYER"), active_cpp_guards(self.lv, at))
        self.assertIn("#else\n#define mp_mode 0\n#define mp_leave 0\n#define MP_LEAVE_STATUS 6\n#define MP_HUMAN_FIRED() ((void)0)\nstatic inline void mp_level_tick(void) {}\n"
                      "#define mp_level_vehicles_present() 0\n#define mp_level_sounds_load() ((void)0)", self.lv)   # a macro: an inline stub moved lamp_bake_apply's code (SH-4, S6)
        self.assertIn("static inline void mp_hook_attach(void) {}\n#define MP_VEH_OK(pi) 1\n#endif", self.lv)   # F15.v: no vehicle filter in the campaign ELF
        self.assertEqual(self.lv.count('#include "mp_level.h"'), 1)

    def test_one_default_switch(self):   # Lead 2026-11-03: DCE_MULTIPLAYER defaults to 0 in ONE header both level.c and gameplay.c see (-Wundef clean)
        gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("#ifndef DCE_MULTIPLAYER\n#define DCE_MULTIPLAYER 0 ", gh)
        self.assertLess(self.lv.index('#include "gameplay.h"'), self.lv.index("#if DCE_MULTIPLAYER"))
        # map.c does not include gameplay.h: it tests the -D itself (defined() first, so -Wundef stays clean) and map.h stays byte for byte
        mc = (ROOT / "src/map.c").read_text(encoding="utf-8")
        self.assertIn('#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER', mc)
        self.assertNotIn("#if DCE_MULTIPLAYER", mc)
        self.assertNotIn("MULTIPLAYER", (ROOT / "src/map.h").read_text(encoding="utf-8"))
        for f in (ROOT / "src").glob("*.[ch]"):
            if f.name != "gameplay.h":
                self.assertNotIn("define DCE_MULTIPLAYER", f.read_text(encoding="utf-8", errors="replace"), f.name)

    def test_fire_as_actor_is_projectile_spawn_only(self):   # B7 Senior shape: no player singleton state in a bot's shot
        start = self.lv.index("static int mp_fire_as_actor(")
        body = self.lv[start:self.lv.index("\n}\n", start)]
        pre = self.lv[:start]
        self.assertGreater(pre.rindex("#if DCE_MULTIPLAYER"), pre.rindex("#endif"))   # MP ELF only
        for banned in ("weapon.", "&weapon", "cam[", "aim_cur", "aim_has", "zoom_level", "add_tracer", "sfx_", "player_hand_muzzle"):
            self.assertNotIn(banned, body, banned)
        for used in ("weapon_shot_directions(&w,", "gameplay_hitscan_def(&gameplay, t->projectile_def, origin, dirs[i], slot,", "gameplay_fire_projectile_from(&gameplay, t->projectile_def, origin, dirs[i], slot,"):
            self.assertIn(used, body)

    def test_no_distance_cap_in_a_match(self):   # her rule: AI_AWAKE_RANGE off in a match (plan section 5 gate table)
        self.assertIn("gameplay_set_awake_range(campaign_mode && !firefight_mode && !mp_mode && !cinema_mode", self.lv)

    def test_hook_after_every_gameplay_init(self):   # gameplay_init clears the hook (gameplay.c); the match's level start puts it back at once
        self.assertIn("gameplay_init(&gameplay,difficulty,7);pickups_physics_reset();aifire_map_reset();if(mp_mode) mp_hook_attach();", self.lv)   # F-PICKUP-STALE-PHYS between, no MP state
        self.assertIn("if (mp_live && gameplay_mp_get() != &mp_live->hook) printf(", self.lv)

    def level_block(self):   # the match level: the file's last MP block (after level_firefight)
        start = self.lv.rindex("#if DCE_MULTIPLAYER")
        self.assertGreater(start, self.lv.index("int level_firefight("))
        self.assertTrue(self.lv.rstrip().endswith("#endif"))
        return self.lv[start:]

    def test_level_view_sites_fold_in_the_campaign(self):   # S5b: every level_view site tests mp_mode (the constant 0 there)
        self.assertIn("if(!firefight_mode && !mp_mode && death_timer_expired(&death_clock,", self.lv)   # a match respawns, never reverts
        self.assertIn("if(mp_mode) {   /* MULTIPLAYER: the match's ticks", self.lv)
        self.assertIn("PROFILE_JOB(FP_SCRIPT, mp_level_tick());\n                if(mp_leave) { paused=MP_LEAVE_STATUS;break; }", self.lv)
        self.assertIn("if(mp_mode) MP_HUMAN_FIRED();", self.lv)

    def test_bot_actor_per_ruling(self):   # Lead ruling 2026-11-03 "A1 as data": gameplay.c untouched, the variant row, no campaign AI, the level's mover
        body = self.level_block()
        for used in ("campaign_synth_unit(&campaign, row, r->model_tag, MP_BOT_VARIANT_TAG, GP_MARINE, GP_HUMAN, st->pos, st->facing, 1);",
                     "a->faction = (uint8_t)mp_faction_of(p);\n    gameplay_set_actor_variant(&gameplay, slot, 0);",
                     "a->ai_flags |= GP_AI_BRAINDEAD;", "a->target = -2; a->last_seen = 0.0f;", "actor_move_slot(NULL, s, a->pos, delta);",
                     "mp_inv_step(&r->inv[b], &r->trig[b], r->guns, WPN_TYPES, o->fire && !throwing, r->match.game.tick);", "mp_fire_as_actor(gk, 0, eye, dir, s,",
                     "mp_bots_think(", "mp_match_respawns(", "if (mp_bot_row_linked(wpn_variant_at(0), a->vlink)) printf(\"MP bot variant linked:",
                     "printf(\"MP bot variant NOT linked (vlink", "r->row_checked = 0;", "mp_match_bind(&r->match, p, slot);", "campaign_begin_state(1)",
                     "gameplay.friendly_damage = r->match.game.v.friendly_fire;", "game/game_engine.c:4260-4262"):
            self.assertIn(used, body)
        for banned in ("gameplay_set_spartan_actors", "gameplay_set_waypoints", "GP_AI_OBEY", "a->goal_valid = 1", "gameplay_spawn("):
            self.assertNotIn(banned, body, banned)
        self.assertLess(body.index("gameplay_mp_set(NULL);"), body.index("free(r->ng_buf); free(r->nav_buf); free(r);"))   # the hook goes before the struct
        self.assertNotIn("__attribute__((unused))   /* until the bot tick", self.lv)

    def test_bot_variant_tag_matches_export(self):   # the C row tag and the bake's are one number
        ew = (ROOT / "tools/assets/export_weapons.py").read_text(encoding="utf-8")
        py = int(re.search(r"^MP_BOT_VARIANT_TAG = (\d+)", ew, re.M).group(1))
        c = int(re.search(r"#define MP_BOT_VARIANT_TAG (\d+)u", self.ml).group(1))
        self.assertEqual(py, c)

    def test_mp_entry_headers_mp_only(self):   # level.h / hud_game.h stay byte for byte; the radar accessor is last in hud_game.c, MP only
        self.assertNotIn("MULTIPLAYER", (ROOT / "src/level.h").read_text(encoding="utf-8"))
        self.assertEqual((ROOT / "src/hud_game.h").read_text(encoding="utf-8").count("MULTIPLAYER"), 2)   # only the dual wield fields of the frame (#530)
        hg = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        gate = hg.index('#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n#include "level_mp.h"')
        self.assertGreater(gate, hg.index("void hud_game_diag_row("))
        self.assertTrue(hg.rstrip().endswith("#endif"))
        self.assertEqual(self.lv.count('#include "level_mp.h"'), 1)
        self.assertGreater(self.lv.index('#include "level_mp.h"'), self.lv.index("int level_firefight("))

    def test_hud_wiring(self):   # S6 HUD: the level feeds mp_hud.h's words to the message log and the state line, the sounds through OpenCE's queue
        body = self.level_block()
        self.assertIn("if (mp_mode) mp_level_sounds_load();", self.lv)   # the level's sound preload, after the HUD sounds
        for used in ('named_tag("gtam", "globals\\\\globals")', "b + 0x164", "b + info_off + 0x5C", "preload_sound(t);", "mp_level_kill_feed(r, &msgs, p, credited);",
                     "if (dead == 0 && mp_hud_kill_text(", "if (killer == 0 && mp_hud_kill_text(", "mp_sound_queue_init(&r->sq);",
                     "mp_level_sound_start(r, mp_sound_queue_update(&r->sq));", "if (sound == MP_SND_COUNTDOWN) mp_level_sound(r, MP_SOUND_COUNTDOWN_FOR_RESPAWN);",
                     "else if (sound == MP_SND_RESPAWN) mp_level_sound(r, MP_SOUND_PLAYER_RESPAWN);", "hud_game_mp_state(state);"):
            self.assertIn(used, body)
        self.assertLess(body.index("hud_game_mp_state(NULL);\n    mp_live = NULL;"), body.index("free(r->ng_buf); free(r->nav_buf); free(r);"))
        self.assertEqual(self.lv.count('#include "mp_hud.h"'), 1)
        self.assertGreater(self.lv.index('#include "mp_hud.h"'), self.lv.index("int level_firefight("))
        hg = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        draw = hg[hg.index("static void draw_messages(int now) {"):hg.index("void hud_game_swap_prompt(")]
        self.assertIn("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n    if (!message[0] && mp_state_text[0]) {", draw)   # MP ELF only, under no action prompt
        tail = hg[hg.index('#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n#include "level_mp.h"'):]
        for fn in ("void hud_game_print(const char *text) {", "void hud_game_mp_state(const char *text) {"):
            self.assertIn(fn, tail)

    def test_glue_is_pure(self):
        self.assertNotRegex(self.ml, r"#include <(kos|dc/|arch/)")
        self.assertIn("game_engine.c:3670", self.ml)
        self.assertIn("game_engine.c:7907", self.ml)


class MpGuestPowerupReset(unittest.TestCase):   # #68 (Parity S3): a new body starts with no over shield fill / camo taken, on its own slot
    def test_spawn_clears_the_new_slot(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        spawn = lv[lv.index("static int mp_level_bot_spawn(mp_run_t *r, int p, const mp_start_t *st) {"):]
        spawn = spawn[:spawn.index("\n}\n")]
        self.assertLess(spawn.index("gameplay.over_charging[slot] = 0;"), spawn.index("mp_match_bind(&r->match, p, slot);"))
        self.assertNotIn("over_charging[mp_level_bot_slot(", lv)   # the old body's slot before the bind
        self.assertNotIn("const int s = mp_level_bot_slot(p); if (s >= 0) gameplay.over_charging[s] = 0;", spawn)


class MpHeadshot(unittest.TestCase):   # #67 (PR55 S2-4, the dev's 0786da49): damage.c:1240-1259, game_engine_running() kills players too
    def test_headshot_rule(self):
        gc = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        at = gc.index("if ((a || mp_match) && damage_amount > 0.0f && head && def) {")
        rule = gc[gc.rindex("#if DCE_MULTIPLAYER", 0, at):gc.index("#endif", at)]
        self.assertIn("if (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS) killed_instantly = 1;", rule)
        self.assertIn("else if (mp_match && (def->flags & WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS)) actual *= 2.0f;", rule)
        self.assertLess(at, gc.index("if (max_body > 0.0f) { body_loss = actual;", at))   # x2 lands in body_loss
        self.assertIn("#else\n        if (a && damage_amount > 0.0f && head && def && (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS)) killed_instantly = 1;\n#endif", gc)   # the campaign keeps its line


if __name__ == "__main__":
    unittest.main()
