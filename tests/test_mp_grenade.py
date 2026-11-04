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
import mp_anims  # noqa: E402


class Metadata(unittest.TestCase):
    def fixture(self, key=6):
        ca = mp_anims.convert_anims
        field = ca.al.RF['animations'][0]
        offset = (field + 12 + 31) & ~31
        src = bytearray(offset + 3 * ca.al.ANIM_SIZE)
        struct.pack_into('<III', src, field, 3, offset, 0)
        names = [b'stand rifle idle', b'stand rifle throw-grenade', b'stand pistol throw-grenade%2']
        for i, name in enumerate(names):
            at = offset + i * ca.al.ANIM_SIZE
            src[at:at + len(name)] = name
            struct.pack_into('<h', src, at + ca.al.AF['key frame index'][0], [0, 8, key][i])
        # The bake dropped rifle, reordered the remainder and kept foot bytes.
        cooked = bytearray(64 + 2 * 48)
        cooked[:4] = b'DCN2'
        struct.pack_into('<HH', cooked, 4, 0, 2)
        for i, original in enumerate([2, 0]):
            at = 64 + i * 48
            name = names[original]
            cooked[at:at + len(name)] = name
            struct.pack_into('<H', cooked, at + 32, 24 if original == 2 else 10)
            cooked[at + 44:at + 46] = b'\x02\x09'
        return bytes(src), bytes(cooked)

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

    def test_invalid_key_is_not_silently_defaulted(self):
        for key in [-1, 0, 1, 2, 24, 256]:
            with self.subTest(key=key):
                src, cooked = self.fixture(key)
                with self.assertRaisesRegex(ValueError, 'release key'):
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
