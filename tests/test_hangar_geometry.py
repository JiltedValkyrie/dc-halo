"""Converted hangar must retain original surfaces, positions and UVs."""
from pathlib import Path
import struct
import sys
import unittest
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import convert_bsp as cb
import halotags as ht


def signatures(vertices, triangles):
    return {tuple(sorted(tuple(corner) for corner in np.round(vertices[t, :5], 6)))
            for t in triangles}


class HangarGeometryTests(unittest.TestCase):
    def convert_hangar(self, split_depth, capture=None):
        old = cb.CAPTURE, cb.RATIO, cb.SPLIT_DEPTH, cb.OVERRIDE.copy()
        try:
            cb.RATIO = cb.BSP_RATIO.get('x10hangar', 1.0)
            cb.SPLIT_DEPTH = split_depth
            cb.OVERRIDE.clear()
            cb.CAPTURE = capture
            m = ht.load_map('a10')
            entry = next(e for e in m.find('scnr')[0].node['structure bsps']
                         if e['structure bsp'].path.endswith('x10hangar'))
            blob, _, _ = cb.convert(m, entry, m.by_id, False)
        finally:
            cb.CAPTURE, cb.RATIO, cb.SPLIT_DEPTH = old[:3]
            cb.OVERRIDE.clear(); cb.OVERRIDE.update(old[3])
        return blob

    @staticmethod
    def blob_signatures(data):
        counts = struct.unpack_from('<7I', data, 8)
        offsets = struct.unpack_from('<7I', data, 64)
        vertices = np.frombuffer(data, '<f4', counts[3]*8, offsets[3]).reshape(-1, 8)
        indices = np.frombuffer(data, '<u2', counts[4], offsets[4])
        actual = set()
        for i in range(counts[2]):
            _, _, fi, ni, fv, nv = struct.unpack_from('<HH4I', data, offsets[2]+i*48)
            actual.update(signatures(vertices[fv:fv+nv], cb.strip_triangles(indices[fi:fi+ni])))
        return actual

    def test_owned_hangar_surface_and_uv_preservation(self):
        """With the lightmap split off the converter keeps Halo's own triangles: no decimation, no UV stretch."""
        if not (ROOT / 'assets_build/a10/bsp/x10hangar.dcb').exists():
            self.skipTest('owned hangar unavailable')
        source = set()
        blob = self.convert_hangar(0, lambda ci, mi, mat, v, idx: source.update(signatures(v, idx)))
        self.assertEqual(source, self.blob_signatures(blob))

    def test_owned_hangar_matches_converter(self):
        """The staged hangar is what the converter makes today (lightmap split at the default depth, deterministic)."""
        path = ROOT / 'assets_build/a10/bsp/x10hangar.dcb'
        if not path.exists():
            self.skipTest('owned hangar unavailable')
        self.assertEqual(self.blob_signatures(self.convert_hangar(cb.SPLIT_DEPTH)), self.blob_signatures(path.read_bytes()))
