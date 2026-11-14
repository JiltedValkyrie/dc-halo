"""Skip-and-log mode, static inlining and begin_random of the generic campaign compiler (vehicles spec D1, phase P-A2).

Fixture scripts only (no assets needed). `convert_campaign.Compiler(strict=False)` is the mode a30 uses; the default strict mode is
a10's and must keep failing closed.
"""
from pathlib import Path
import itertools
import random
import sys
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import campaign_maps
import convert_campaign as cc
from test_hsc_census import Builder

A30 = campaign_maps.load("a30")
A10 = campaign_maps.load("a10")


def build(scripts, **options):
    """scripts: ordered {name: (type, return type, body, parameters)} (body None: dummy). -> a Compiler over fixture nodes."""
    builder = Builder()
    expressions = [builder.script(n, body) for n, (_, _, body, _) in scripts.items()]
    inv = {"globals": [], "trigger volumes": [], "cutscene camera points": [{}] * 4,
           "scripts": [{"name": n, "script type": t, "return type": r, "parameters": p} for n, (t, r, _, p) in scripts.items()]}
    data = {"expressions": expressions, "nodes": builder.nodes, "automatic_entrypoints": []}
    options.setdefault("module", A30)
    return cc.Compiler(inv, data, **options)


def compiled(body, scripts=None, strict=False, **options):
    scripts = dict(scripts or {})
    scripts = {"main": ("startup", "void", body, []), **scripts}
    compiler = build(scripts, strict=strict, **options)
    compiler.owner = "main"
    compiler.statement(compiler.roots["main"]["root"])
    return compiler


def idx(scripts, name):
    return list(scripts).index(name)


def waits(compiler):
    return [(c[1], c[2], c[4]) for c in compiler.code if c[0] == cc.OPS["wait"]]


def condition_tokens(compiler, wait):
    names = {i: n for n, i in cc.PRED.items()}
    return [(names[op], value) for op, _, value in compiler.pred[wait[0]:wait[0] + wait[1]]]


class SkipModeTests(unittest.TestCase):
    def test_strict_mode_still_fails_closed(self):
        with self.assertRaisesRegex(ValueError, "unsupported REQUIRED action"):
            compiled(["bogus_action", 1.0], strict=True)
        with self.assertRaisesRegex(ValueError, "unsupported REQUIRED predicate"):
            compiled(["sleep_until", ["bogus_pred"], 1.0], strict=True)

    def test_unsupported_action_emits_nothing_and_is_logged(self):
        c = compiled(["begin", ["bogus_action", 1.0], ["sleep", 5.0]])
        self.assertEqual([cc.OPS["delay"]], [row[0] for row in c.code])   # only the sleep survives
        self.assertEqual([("main", "bogus_action", "action", "emits nothing", "none")],
                         [(k["script"], k["op"], k["kind"], k["behaviour"], k["polarity"]) for k in c.skips])

    def test_a_failed_statement_leaves_no_partial_code(self):
        # the if compiles its guard, then its body fails: the body is skipped, the if stays well formed
        c = compiled(["if", ["game_all_quiet"], ["bogus_action"], ["sleep", 5.0]])
        self.assertEqual(["branch", "jump", "delay"], [next(n for n, i in cc.OPS.items() if i == row[0]) for row in c.code])
        self.assertEqual(2, c.code[0][3])   # the else part starts after the (empty) then part and its jump

    def test_polarity_of_a_gating_predicate(self):
        c = compiled(["begin",
                      ["sleep_until", ["bogus_pred"], 1.0],
                      ["sleep_until", ["not", ["bogus_pred"]], 1.0],
                      ["sleep_until", ["not", ["not", ["bogus_pred"]]], 1.0],
                      ["sleep_until", ["and", ["bogus_pred"], ["not", ["bogus_pred"]]], 1.0],
                      ["sleep_until", ["or", ["bogus_pred"], ["game_all_quiet"]], 1.0],
                      ["sleep_until", ["<", 0.0, ["bogus_value"]], 1.0]])
        w = waits(c)
        self.assertEqual([("const", 1.0)], condition_tokens(c, w[0]))
        self.assertEqual([("const", 0.0), ("not", 0.0)], condition_tokens(c, w[1]))
        self.assertEqual([("const", 1.0), ("not", 0.0), ("not", 0.0)], condition_tokens(c, w[2]))
        self.assertEqual([("const", 1.0), ("const", 0.0), ("not", 0.0), ("and", 0.0)], condition_tokens(c, w[3]))
        self.assertEqual("quiet", condition_tokens(c, w[4])[1][0])
        self.assertEqual(1.0, condition_tokens(c, w[4])[0][1])
        self.assertEqual([("const", 0.0), ("const", 0.0), ("<", 0.0)], condition_tokens(c, w[5]))   # a value: the table constant 0
        polarity = [k["polarity"] for k in c.skips]
        self.assertEqual(["gate-even", "gate-odd", "gate-even", "gate-even", "gate-odd", "gate-even", "value"], polarity)

    def test_a_predicate_outside_a_wait_takes_the_table_constant(self):
        c = compiled(["if", ["not", ["bogus_pred"]], ["sleep", 5.0]])
        self.assertEqual([("const", 0.0), ("not", 0.0)], [(n, v) for n, v in condition_tokens(c, (0, 2))])
        self.assertEqual(["value"], [k["polarity"] for k in c.skips])

    def test_gated_wait_report(self):
        c = compiled(["begin",
                      ["sleep_until", ["bogus_pred"], 1.0],
                      ["sleep_until", ["<", 0.0, ["bogus_value"]], 1.0],
                      ["sleep_until", ["<", 0.0, ["bogus_value"]], 1.0, 90.0],
                      ["sleep_until", ["or", ["bogus_pred"], ["game_all_quiet"]], 1.0],   # reads the world: not made only of skipped predicates
                      ["sleep_until", ["game_all_quiet"], 1.0]])
        self.assertEqual([(True, False), (False, True), (False, False)], [(g["passes"], g["deadlock_risk"]) for g in c.gated])
        self.assertEqual([None, None, 3.0], [g["timeout"] for g in c.gated])
        self.assertEqual([["bogus_pred"], ["bogus_value"], ["bogus_value"]], [g["predicates"] for g in c.gated])

    def test_skipped_rows_fold_by_site(self):
        c = compiled(["begin", ["bogus_action"], ["bogus_action"], ["bogus_other"]])
        rows = {r["op"]: r["count"] for r in c.skipped_rows()}
        self.assertEqual({"bogus_action": 2, "bogus_other": 1}, rows)

    def test_cinematic_skip_pattern_belongs_to_maps_with_movies(self):
        scripts = {"cinematic_skip_start": ("static", "boolean", ["begin", True], []), "skipper": ("static", "void", ["sleep", 7.0], [])}
        body = ["if", ("script", 1, "cinematic_skip_start"), ("script", 2, "skipper")]
        c = compiled(body, scripts)
        self.assertEqual(["branch", "delay", "jump"][:2], [next(n for n, i in cc.OPS.items() if i == row[0]) for row in c.code][:2])
        self.assertEqual([], c.skips)   # a30: an ordinary if over the approximated-true predicate, the skip body is compiled
        with self.assertRaisesRegex(ValueError, "unexpected cinematic body"):
            compiled(body, scripts, strict=True, module=A10)


def built(scripts, threads=("main",), strict=False):
    """A fixture map built end to end: its tracks are `threads`, the dormant scripts they wake follow (spec D2)."""
    module = types.SimpleNamespace(**{k: v for k, v in vars(A30).items() if not k.startswith("__")})
    module.threads = lambda inventory, data: tuple((name, 0) for name in threads)
    compiler = build({name: spec for name, spec in scripts.items()}, strict=strict, module=module)
    compiler.build(0)
    return compiler


def op_name(row):
    return next(n for n, i in cc.OPS.items() if i == row[0])


def wake_rows(compiler):
    return [row for row in compiler.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["wake"]]


class WakeModelTests(unittest.TestCase):
    """Vehicles spec D2 (P-A3): `wake` is the CAMP_WAKE event on a dormant track, never a counter in the global table."""

    def scripts(self, main, **others):
        order = {"main": ("startup", "void", main, [])}
        order.update({name: ("dormant", "void", body, []) for name, body in others.items()})
        return order

    def test_wake_is_an_event_naming_the_dormant_track(self):
        scripts = self.scripts(None, first=["begin", ["sleep", 5.0]], second=["begin", ["sleep", 6.0]])
        scripts["main"] = ("startup", "void", ["begin", ["wake", ("ref", 10, idx(scripts, "first"))], ["wake", ("ref", 10, idx(scripts, "second"))],
                                               ["wake", ("ref", 10, idx(scripts, "first"))]], [])
        c = built(scripts)
        self.assertEqual(["main", "first", "second"], [t[3] for t in c.tracks])
        self.assertEqual([0, cc.TRACK_DORMANT, cc.TRACK_DORMANT], [t[2] for t in c.tracks])
        self.assertEqual([1, 2, 1], [row[2] for row in wake_rows(c)])                 # the track indices, patched after every track exists
        self.assertEqual(0, sum(row[0] == cc.OPS["set"] for row in c.code))             # no wake counter in the global table any more
        first = c.tracks[1]
        self.assertEqual(["delay", "end"], [op_name(row) for row in c.code[first[0]:first[0] + first[1]]])   # no start-up wait: dormancy is the track's gate bit
        self.assertEqual(3, len(c.dormant_names) + 1)

    def test_a_woken_script_may_wake_another(self):
        scripts = self.scripts(None, a=None, b=["sleep", 1.0])
        scripts["a"] = ("dormant", "void", ["wake", ("ref", 10, idx(scripts, "b"))], [])
        scripts["main"] = ("startup", "void", ["wake", ("ref", 10, idx(scripts, "a"))], [])
        c = built(scripts)
        self.assertEqual(["main", "a", "b"], [t[3] for t in c.tracks])
        self.assertEqual([1, 2], [row[2] for row in wake_rows(c)])

    def test_waking_a_running_thread_script_is_a_note_not_an_event(self):
        scripts = self.scripts(None)
        scripts["other"] = ("startup", "void", ["sleep", 4.0], [])
        scripts["main"] = ("startup", "void", ["wake", ("ref", 10, idx(scripts, "other"))], [])
        c = built(scripts, threads=("main", "other"))
        self.assertEqual([], wake_rows(c))
        self.assertEqual(["main", "other"], [t[3] for t in c.tracks])
        self.assertIn("already a running track", c.audit[-1]["adaptation"])

    def test_sleep_forever_is_a_wait_only_a_wake_ends(self):
        scripts = self.scripts(["begin", ["sleep", -1.0], ["sleep", 5.0]], later=["begin", ["sleep", -1.0], ["sleep", 5.0]])
        for strict in (False, True):
            c = built(scripts, strict=strict)
            for script in (c.tracks[0], ):
                rows = c.code[script[0]:script[0] + script[1]]
                self.assertEqual(["wait", "delay", "end"], [op_name(row) for row in rows])
                self.assertEqual(-1.0, rows[0][4])                                    # no timeout
                self.assertEqual([("const", 0.0)], condition_tokens(c, (rows[0][1], rows[0][2])))   # a condition that is never true

    def test_a_rolled_back_wake_leaves_no_event_and_no_track(self):
        scripts = self.scripts(None, ghost=["sleep", 3.0])
        scripts["main"] = ("startup", "void", ["wake", ("ref", 10, idx(scripts, "ghost"))], [])
        c = build(scripts, strict=False)
        c.owner = "main"
        real = c._statement
        def failing(datum):
            real(datum)
            raise ValueError("unsupported after the wake")
        c._statement = failing
        c.statement(c.roots["main"]["root"])
        self.assertEqual(([], [], []), (c.code, c.wake_patches, c.dormant_names))
        self.assertEqual(1, len(c.skips))

    def test_conversations_up_to_the_runtime_table_compile(self):
        self.assertEqual(64, cc.MAX_CONVERSATIONS)
        self.assertEqual(192, cc.MAX_TRACKS)
        self.assertEqual(0x100, cc.TRACK_DORMANT)


class StaticInlineTests(unittest.TestCase):
    def test_a_static_script_is_compiled_at_every_call_site(self):
        scripts = {"helper": ("static", "void", ["begin", ["sleep", 5.0], ["sleep", 6.0]], [])}
        c = compiled(["begin", ("script", 1, "helper"), ("script", 1, "helper")], scripts, strict=True)
        self.assertEqual(4, sum(row[0] == cc.OPS["delay"] for row in c.code))
        self.assertEqual([], c.skips)

    def test_a_value_script_is_inlined_into_a_predicate(self):
        scripts = {"player_count": ("static", "short", ["begin", ["list_count", ["players"]]], [])}
        c = compiled(["sleep_until", ["<", 0.0, ("script", 1, "player_count")], 1.0], scripts, strict=True)
        self.assertEqual([("const", 0.0), ("const", 1.0), ("<", 0.0)], condition_tokens(c, waits(c)[0]))
        self.assertTrue(any(a["operation"] == "list_count" for a in c.audit))

    def test_list_count_of_another_list_is_refused(self):
        with self.assertRaisesRegex(ValueError, "list_count"):
            compiled(["sleep_until", ["<", 0.0, ["list_count", ["ai_actors", ("ref", 17, 0)]]], 1.0], strict=True)

    def test_recursion_and_depth(self):
        scripts = {"loop": ("static", "void", ["begin", ["sleep", 1.0], ("script", 1, "loop")], [])}
        c = compiled(("script", 1, "loop"), scripts)
        self.assertEqual(1, len(c.skips))
        self.assertIn("recurses", c.skips[0]["reason"])
        chain = {f"s{i}": ("static", "void", ("script", i + 2, f"s{i + 1}") if i < 6 else ["sleep", 1.0], []) for i in range(7)}
        c = compiled(("script", 1, "s0"), chain)
        self.assertEqual(1, len(c.skips))   # s0 .. s4 nest five bodies: the fifth is one too many
        self.assertEqual(0, sum(row[0] == cc.OPS["delay"] for row in c.code))
        shallow = {f"s{i}": ("static", "void", ("script", i + 2, f"s{i + 1}") if i < 3 else ["sleep", 1.0], []) for i in range(4)}
        c = compiled(("script", 1, "s0"), shallow, strict=True)
        self.assertEqual(1, sum(row[0] == cc.OPS["delay"] for row in c.code))

    def test_parameters_are_refused_not_guessed(self):
        scripts = {"with_param": ("static", "void", ["sleep", 1.0], [{"name": "x", "type": "short"}])}
        c = compiled(("script", 1, "with_param"), scripts)
        self.assertIn("has parameters", c.skips[0]["reason"])

    def test_the_map_can_skip_a_static(self):
        scripts = {"cutscene_bridge": ("static", "void", ["sleep", 99.0], [])}
        module = campaign_maps.load("a30")
        saved = module.SKIPPED_STATICS
        module.SKIPPED_STATICS = {"cutscene_bridge": "in-level cutscene (spec D3b)"}   # a30 plays cutscene_bridge as a baked scene since C3: the mechanism is tested with the name it used to skip
        try:
            c = compiled(("script", 1, "cutscene_bridge"), scripts)
        finally:
            module.SKIPPED_STATICS = saved
        self.assertEqual([], c.code)
        self.assertEqual(["cutscene_bridge"], [k["op"] for k in c.skips])
        self.assertIn("D3b", c.skips[0]["reason"])

    def test_an_optional_staging_name_is_not_inlined(self):
        # a10 compat: a script named like an omitted staging op stays a noted omission (cinematic_skip_stop is a static script in a30)
        scripts = {"cinematic_skip_stop": ("static", "void", ["sleep", 99.0], [])}
        c = compiled(("script", 1, "cinematic_skip_stop"), scripts, strict=True, module=A10)
        self.assertEqual([], c.code)
        self.assertEqual(["cinematic_skip_stop"], [a["operation"] for a in c.audit])
        # work item F: a map with skippable bodies (a30) turns the call into the window's close, CAMP_CAMERA_SKIP 0, and still never inlines the body (the sleep 99)
        c = compiled(("script", 1, "cinematic_skip_stop"), scripts, strict=True)
        self.assertEqual([[cc.OPS["event"], cc.EVENT["camera"], 0, 3, 0.0]], c.code)


class VM:
    """Just enough of the campaign instruction set to run a begin_random: set / branch / jump / event / end and the predicate tokens."""
    def __init__(self, compiler, draws):
        self.c, self.draws, self.g, self.spawned, self.masks = compiler, iter(draws), {}, [], {}
        self.names = {i: n for n, i in cc.PRED.items()}

    def value(self, start, length):
        stack = []
        for op, arg, value in self.c.pred[start:start + length]:
            name = self.names[op]
            if name == "const": stack.append(value)
            elif name == "global": stack.append(self.g.get(arg, 0.0))
            elif name == "random_int":
                high, low = stack.pop(), stack.pop()
                draw = next(self.draws)
                assert low <= draw < high
                stack.append(float(draw))
            elif name == "random_pick":   # src/campaign.c random_pick: the draw is next(draws), the walk and the site's mask as the VM's
                site, n = arg, int(value)
                draw = next(self.draws)
                assert 0 <= draw < n
                for index in range(n):
                    child = (draw + index) % n
                    if not self.masks[site] >> child & 1:
                        self.masks[site] |= 1 << child; stack.append(float(child)); break
                else:
                    self.masks[site] = 0; stack.append(float(n))
            else:
                b, a = stack.pop(), stack.pop()
                stack.append({"=": float(a == b), "!=": float(a != b), "or": float(bool(a) or bool(b)), "+": a + b}[name])
        assert len(stack) == 1
        return stack[0]

    def run(self):
        pc, steps = 0, 0
        while pc < len(self.c.code):
            op, a, b, c, _ = self.c.code[pc]
            steps += 1
            assert steps < 10000
            if op == cc.OPS["end"]: break
            if op == cc.OPS["set"]: self.g[a] = self.value(b, c)
            elif op == cc.OPS["branch"] and not self.value(a, b):
                pc = c
                continue
            elif op == cc.OPS["jump"]:
                pc = a
                continue
            elif op == cc.OPS["switch"]:
                if self.c.code[pc][4]: self.masks[self.c.pred[a][1]] = 0   # the site's first entry clears its mask
                k = int(self.value(a, b))
                row = self.c.pred[c + k // 2]
                assert row[0] == cc.PRED["jump_table"]
                pc = row[1] >> (16 * (k & 1)) & 0xffff
                continue
            elif op == cc.OPS["event"] and a == cc.EVENT["spawn"]: self.spawned.append(b)
            pc += 1
        return self.spawned


def opence_order(n, draws):
    """hs_runtime.c hs_evaluate_begin_random: each entry runs the first child not yet run from (draw + index) % n."""
    done, order = set(), []
    for draw in draws:
        for index in range(n):
            child = (draw + index) % n
            if child not in done:
                done.add(child); order.append(child)
                break
    return order


class BeginRandomTests(unittest.TestCase):
    """#359: every site gets the exact rule through CAMP_P_RANDOM_PICK; each entry draws, the last one (all children run) too, as OpenCE's."""
    def body(self, n):
        return ["begin_random"] + [["ai_place", ("ref", 17, k)] for k in range(n)]

    def run_draws(self, c, draws):
        vm = VM(c, tuple(draws) + (0,))   # the entry that finds every child run draws once more
        order = vm.run()
        self.assertEqual([], list(vm.draws))
        return order

    def test_every_draw_sequence_matches_the_opence_rule(self):
        for n in range(1, 6):
            c = compiled(self.body(n), strict=True)
            self.assertEqual(1, c.random_sites)
            for draws in itertools.product(range(n), repeat=n):
                self.assertEqual(opence_order(n, draws), self.run_draws(c, draws), (n, draws))

    def test_up_to_sixteen_children(self):
        rng = random.Random(359)
        for n in (8, 14, cc.RANDOM_EXACT_MAX):
            c = compiled(self.body(n), strict=True)
            for _ in range(50):
                draws = [rng.randrange(n) for _ in range(n)]
                self.assertEqual(opence_order(n, draws), self.run_draws(c, draws), (n, draws))

    def test_the_cyclic_start_is_not_a_uniform_permutation(self):
        # draw 0,0 runs child 0 then child 1; draw 0,1 runs child 0 then child 1 too: the second pick walks forward from the draw
        c = compiled(self.body(3), strict=True)
        self.assertEqual([0, 1, 2], self.run_draws(c, (0, 0, 0)))
        self.assertEqual([0, 2, 1], self.run_draws(c, (0, 2, 0)))
        self.assertEqual([2, 0, 1], self.run_draws(c, (2, 2, 1)))

    def test_each_site_has_its_own_mask_and_a_nested_one_too(self):
        nested = ["begin_random", ["ai_place", ("ref", 17, 0)], self.body(2)]
        c = compiled(["begin", self.body(2), self.body(3), nested], strict=True)
        self.assertEqual(4, c.random_sites)
        picks = [(c.pred[r[1]][1], r[4]) for r in c.code if r[0] == cc.OPS["switch"]]
        self.assertEqual(sorted({site for site, _ in picks}), [0, 1, 2, 3])
        self.assertEqual([1, 1, 1, 1], [sum(1 for s, i in picks if s == site and i) for site in range(4)])   # one initializing entry per site
        self.assertEqual([], c.audit)
        # site 0: draws 0 0 + done; site 1: 2 1 0 + done; site 2 draws 1 (the nested site 3: 1 0 + done), then 0 (its child 0) + done
        vm = VM(c, (0, 0, 0, 2, 1, 0, 0, 1, 1, 0, 0, 0, 0)); order = vm.run()
        self.assertEqual([], list(vm.draws))
        self.assertEqual([0, 1, 2, 1, 0, 1, 0, 0], order)

    def test_seventeen_children_run_once_each_in_order(self):
        c = compiled(self.body(cc.RANDOM_EXACT_MAX + 1), strict=False)
        self.assertEqual(0, c.random_sites)
        self.assertEqual(list(range(cc.RANDOM_EXACT_MAX + 1)), VM(c, ()).run())
        self.assertEqual(1, sum("in order" in a["adaptation"] for a in c.audit))

    def test_strict_mode_refuses_what_does_not_fit(self):
        with self.assertRaisesRegex(ValueError, "run masks"):
            compiled(self.body(cc.RANDOM_EXACT_MAX + 1), strict=True)

    def test_the_sites_match_the_runtime(self):
        header = (ROOT / "src" / "campaign.h").read_text(encoding="utf-8")
        self.assertIn(f"#define CAMPAIGN_RANDOM_SITES {cc.RANDOM_SITES} ", header)
        self.assertIn(f"#define CAMPAIGN_RANDOM_CHILDREN {cc.RANDOM_EXACT_MAX} ", header)
        self.assertIn(f"#define CAMP_P_RANDOM_PICK (CAMP_P_NONSWARM + {cc.PRED['random_pick'] - cc.PRED['nonswarm']})", header)
        self.assertIn(f"#define CAMP_P_JUMP_TABLE (CAMP_P_NONSWARM + {cc.PRED['jump_table'] - cc.PRED['nonswarm']})", header)

    def test_no_scratch_global_and_one_row_a_child(self):
        # the pick goes through CAMP_OP_SWITCH: no global is set, and a site of n children costs n + 1 switches and (n + 2) // 2 table rows
        for n in (1, 4, 14):
            c = compiled(self.body(n), strict=True)
            self.assertEqual([], [r for r in c.code if r[0] == cc.OPS["set"]])
            self.assertEqual(n + 1, sum(1 for r in c.code if r[0] == cc.OPS["switch"]))
            self.assertEqual([], [r for r in c.code if r[0] == cc.OPS["jump"]])
            self.assertEqual((n + 2) // 2, sum(1 for p in c.pred if p[0] == cc.PRED["jump_table"]))   # two 16-bit targets a row


if __name__ == "__main__":
    unittest.main()
