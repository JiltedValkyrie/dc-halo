"""MP-only release metadata and recovery; synthetic tags, no asset conversion."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import mp_anims   # noqa: E402
else:
    mp_anims = None


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Metadata(unittest.TestCase):
    def packed_fixture(self, entries, retained):
        ca = mp_anims.convert_anims
        field = ca.al.RF['animations'][0]
        offset = (field + 12 + 31) & ~31
        src = bytearray(offset + len(entries) * ca.al.ANIM_SIZE)
        struct.pack_into('<III', src, field, len(entries), offset, 0)
        for i, (name, key, frames) in enumerate(entries):
            at = offset + i * ca.al.ANIM_SIZE
            src[at:at + len(name)] = name
            struct.pack_into('<h', src, at + ca.al.AF['key frame index'][0], key)
            struct.pack_into('<h', src, at + ca.al.AF['frame count'][0], frames)
        cooked = bytearray(64 + len(retained) * 48)
        cooked[:4] = b'DCN2'
        struct.pack_into('<HH', cooked, 4, 0, len(retained))
        for i, original in enumerate(retained):
            at = 64 + i * 48
            name, _, frames = entries[original]
            cooked[at:at + len(name)] = name
            struct.pack_into('<H', cooked, at + 32, frames)
            cooked[at + 44:at + 46] = b'\x02\x09'
        return bytes(src), bytes(cooked)

    def fixture(self, key=6, first_person_key=None):
        entries = [(b'stand rifle idle', 0, 10), (b'stand rifle throw-grenade', 8, 38),
                   (b'stand pistol throw-grenade%2', key, 24)]
        # The bake dropped rifle, reordered the remainder and kept foot bytes.
        retained = [2, 0]
        if first_person_key is not None:
            entries.append((b'first-person throw-grenade', first_person_key, 37))
            retained.append(3)
        return self.packed_fixture(entries, retained)

    def with_classes(self, source, pairs):
        blob = bytearray(source)
        sc = mp_anims.ht.schema()

        def block(parent, kind, field, count):
            offset, _, definition = sc.fields(kind)[field]
            child = definition['struct']
            at, stride = len(blob), sc.struct_size(child)
            blob.extend(bytes(count * stride))
            struct.pack_into('<III', blob, parent + offset, count, at, 0)
            return at, stride, child

        seat, _, seat_kind = block(0, 'ModelAnimations', 'units', 1)
        label = seat + sc.fields(seat_kind)['label'][0]
        blob[label:label + 5] = b'stand'
        classes, stride, class_kind = block(seat, seat_kind, 'weapons', len(pairs))
        for i, (idle, throw) in enumerate(pairs):
            slots, step, _ = block(classes + i * stride, class_kind, 'animations', 21)
            for j in range(21):
                struct.pack_into('<h', blob, slots + j * step, idle if j == 0 else throw if j == 20 else -1)
        return bytes(blob)

    def shared_class_fixture(self, retained=(1, 4, 3, 0, 2), key=8):
        # Retail cyborg stand rifle/pistol/missile class slot 20 all references
        # the one rifle-named throw. Names alone cannot reconstruct this.
        entries = [(b'stand rifle idle', 0, 10), (b'stand pistol idle', 0, 10),
                   (b'stand missile idle', 0, 10), (b'stand rifle throw-grenade', key, 38),
                   (b'first-person throw-grenade', 0, 37)]
        src, cooked = self.packed_fixture(entries, retained)
        return self.with_classes(src, [(0, 3), (1, 3), (2, 3)]), cooked

    def test_metadata_only_changes_spare_bytes(self):
        src, cooked = self.fixture()
        calls = []
        def base(blob, *args, **kw):
            calls.append((blob, args, kw))
            return cooked, 2, ['root']
        result, count, nodes = mp_anims.with_grenade_keys(base)(src, None, keep={0, 2})
        self.assertEqual((count, nodes), (2, ['root']))
        self.assertEqual(calls, [(src, (None,), {'keep': {0, 2}})])
        self.assertEqual(len(result), len(cooked))
        expected = bytearray(cooked)
        struct.pack_into('<H', expected, 64 + 46, 7)
        self.assertEqual(result, expected)

    def test_first_person_presentation_does_not_supply_release_key(self):
        # Retail Blood Gulch assault-rifle FP has key 0 / 37 frames. Even an
        # authored FP key must not replace the unit class's release metadata.
        for fp_key in [0, 8]:
            with self.subTest(fp_key=fp_key):
                src, cooked = self.fixture(first_person_key=fp_key)
                result, count, nodes = mp_anims.with_grenade_keys(lambda *_: (cooked, 3, ['root']))(src)
                expected = bytearray(cooked)
                struct.pack_into('<H', expected, 64 + 46, 7)
                self.assertEqual((count, nodes), (3, ['root']))
                self.assertEqual(result, expected)

    def test_invalid_key_is_not_silently_defaulted(self):
        for key in [-1, 0, 1, 2, 24, 256]:
            with self.subTest(key=key):
                src, cooked = self.fixture(key)
                with self.assertRaisesRegex(ValueError, 'release key'):
                    mp_anims.with_grenade_keys(lambda *_: (cooked, 2, []))(src)

    def test_shared_class_targets_survive_reordering_without_growth(self):
        src, cooked = self.shared_class_fixture()
        result, count, names = mp_anims.with_grenade_keys(lambda *_: (cooked, 5, []))(src)
        expected = bytearray(cooked)
        for idle in [0, 3, 4]:
            struct.pack_into('<H', expected, 64 + idle * 48 + 46, 0x8003)
        struct.pack_into('<H', expected, 64 + 2 * 48 + 46, 9)
        self.assertEqual((count, names), (5, []))
        self.assertEqual(result, expected)

    def test_required_shared_class_target_must_exist_and_have_valid_key(self):
        for retained, key in [((1, 4, 0, 2), 8), ((1, 4, 3, 0, 2), 0)]:
            with self.subTest(retained=retained, key=key):
                src, cooked = self.shared_class_fixture(retained, key)
                with self.assertRaisesRegex(ValueError, 'MP grenade'):
                    mp_anims.with_grenade_keys(lambda *_: (cooked, len(retained), []))(src)

    def test_conflicting_shared_idle_is_rejected(self):
        src, cooked = self.fixture()
        src = self.with_classes(src, [(0, 1), (0, 2)])
        with self.assertRaisesRegex(ValueError, 'ambiguous MP grenade class idle'):
            mp_anims.with_grenade_keys(lambda *_: (cooked, 2, []))(src)

    def test_scope_and_restoration(self):
        ca = mp_anims.convert_anims
        base_pair, base_bake = ca.placed_biped_graphs, ca.bake_graph
        class Map:
            def find(self, _):
                return [type('Tag', (), {'node': {}})()]
        for extra in [{}, {1: 2}]:
            def run(_):
                self.assertEqual(ca.bake_graph is base_bake, not extra)
                raise RuntimeError('synthetic bake failure')
            with patch.object(mp_anims.ht, 'load_map', return_value=Map()), \
                    patch.object(mp_anims, 'mp_player_unit_pairs', return_value=extra), \
                    patch.object(ca, 'main', side_effect=run):
                with self.assertRaisesRegex(RuntimeError, 'synthetic bake failure'):
                    mp_anims.main(['--map', 'synthetic'])
            self.assertIs(ca.placed_biped_graphs, base_pair)
            self.assertIs(ca.bake_graph, base_bake)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Recovery(unittest.TestCase):
    def test_online_timing_and_legacy_regression(self):
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        self.assertIsNotNone(cc)
        with tempfile.TemporaryDirectory(prefix='mp-grenade-') as tmp:
            for source in ['grenade_throw_test.c', 'mp_grenade_test.c']:
                exe = Path(tmp) / (source + '.exe')
                subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
                                '-DDCE_MULTIPLAYER=1', '-Isrc', 'tests/' + source,
                                '-o', str(exe)], cwd=ROOT, check=True)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == '__main__':
    unittest.main()
