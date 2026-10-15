"""Synthetic campaign inspection fixtures; no disc/game assets needed."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
from inspect_campaign import Syntax, NONE, PackedMap, closure, cstring, expression_text


def syntax(nodes, strings=b"begin\0"):
    header = bytearray(56)
    struct.pack_into("<HH", header, 32, len(nodes), 20)
    return Syntax(bytes(header) + b"".join(struct.pack("<4H3I", *n) for n in nodes), strings)


class CampaignTests(unittest.TestCase):
    def test_expression_and_signed_literal(self):
        tree = syntax([(1, 0, 4, 0, NONE, 0, 0x20001),
                       (2, 0, 2, 1, 0x30002, 0, 0),
                       (3, 7, 7, 1, NONE, 99999, 0xFFFFFFFF)])
        ids = tree.walk(0x10000)
        records = {i: tree.record(i) for i in ids}
        self.assertEqual(expression_text(0x10000, records, {}), '(begin -1)')
        # Numeric source offsets need not point into the string table.
        self.assertNotIn('text', records[0x30002])

    def test_stale_datum_and_bad_index(self):
        tree = syntax([(1, 7, 7, 1, NONE, 0, 0)])
        for datum in (0x20000, 0x10001, 0):
            with self.assertRaises(ValueError):
                tree.walk(datum)

    def test_cycle_rejected(self):
        tree = syntax([(1, 7, 7, 1, 0x10000, 0, 0)])
        with self.assertRaisesRegex(ValueError, 'cycle'):
            tree.walk(0x10000)

    def test_truncation_and_string_bounds(self):
        with self.assertRaises(ValueError):
            Syntax(b'\0' * 55, b'')
        for offset in (-1, 4):
            with self.assertRaises(ValueError):
                cstring(b'abc\0', offset)
        with self.assertRaises(ValueError):
            cstring(b'abc', 0)

    def test_blob_reflexive_checked_before_allocation(self):
        blob = struct.pack('<III', 0xFFFFFFFF, 12, 0)
        with self.assertRaises(ValueError):
            PackedMap(blob, {}).decode(dict(type='TagReflexive', struct='ScenarioScript'), 0)

    def test_ai_scope_not_confused_with_squad_index(self):
        inventory = {'encounters': [{'name': 'fight', 'platoons': [{'name': 'group'}],
                                     'squads': [{'name': 'squad'}]}]}
        for value, expected in [(0, 'fight'), (0x40000000, 'fight/group'), (0x80000000, 'fight/squad')]:
            record = dict(flags=1, type_id=17, data=value)
            self.assertEqual(expression_text(1, {1: record}, inventory), expected)

    def test_closure_follows_calls_and_separates_extra_entrypoints(self):
        def script(index, name, refs, **functions):
            return dict(category='script', index=index, name=name, script_references=refs, functions=functions)
        inventory = {'scripts': [{'name': n, 'script type': t} for n, t in
                                 [('root', 'startup'), ('child', 'static'), ('flavor', 'continuous'), ('unused', 'static')]]}
        scripts = {'expressions': [script(0, 'root', [1], sleep=1), script(1, 'child', [0], game_won=1),
                                   script(2, 'flavor', [], print=1, sleep=2), script(3, 'unused', [], ai_kill=1),
                                   dict(category='global', index=0, name='g', functions={'print': 1, 'players': 1})],
                   'automatic_entrypoints': [0, 2]}
        result = closure(inventory, scripts, 'root')  # cycle root<->child must terminate
        self.assertEqual([s['name'] for s in result['scripts']], ['child', 'root'])
        self.assertEqual(result['opcodes'], {'game_won': 1, 'sleep': 1})
        self.assertEqual([s['name'] for s in result['extra_entrypoint_scripts']], ['flavor'])
        self.assertEqual(result['extra_entrypoint_opcodes'], {'print': 1})
        self.assertEqual(result['global_initializer_opcodes'], {'players': 1})
        with self.assertRaises(ValueError):
            closure(inventory, scripts, 'missing')


if __name__ == '__main__':
    unittest.main()
