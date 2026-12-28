"""Regression tests for PC portal BFS visibility worklist (`portal_walk_bfs` in src/level.c).

Verifies:
1. Synthetic Timberland spawn[31] disjoint-hull graph: old DFS bounding-box hull pruning drops
   cluster 22 behind the middle gap of hull(A, B), whereas iterative BFS hull propagation visits
   cluster 22 with its full screen rectangle.
2. Source gating in src/level.c: `portal_walk_bfs` is strictly gated behind DCE_MULTIPLAYER,
   WPN_PC_KINDS == 2, and level_map_is_pc(), leaving campaign and vanilla Xbox/H2 maps untouched.
3. Real built Timberland DCBS + DCV at spawn[31] (both pitch=-0.06 and pitch=0.0): BFS visits
   clusters 0, 1, 3, 4, 5, 18, 22, 38 with 0 drops and 0 overruns.

Run: python -m unittest tests.test_pc_portal_bfs
"""
import math
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _intersect(a, b):
    r = (max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3]))
    return None if (r[0] >= r[2] or r[1] >= r[3]) else r


def _old_dfs_synthetic(home, adj, pvs_set, walk_max=4096):
    cluster_rect = {}
    walks = 0

    def walk(ci, r, depth):
        nonlocal walks
        cr = cluster_rect.get(ci)
        if cr is not None and cr[0] <= r[0] and cr[1] <= r[1] and cr[2] >= r[2] and cr[3] >= r[3]:
            return
        if cr is None:
            cluster_rect[ci] = list(r)
        else:
            cr[0] = min(cr[0], r[0])
            cr[1] = min(cr[1], r[1])
            cr[2] = max(cr[2], r[2])
            cr[3] = max(cr[3], r[3])
        walks += 1
        if depth >= 16 or walks > walk_max:
            return
        for other, pr in adj.get(ci, ()):
            if other not in pvs_set:
                continue
            nr = _intersect(pr, r)
            if nr is not None:
                walk(other, nr, depth + 1)

    walk(home, (-1.0, -1.0, 1.0, 1.0), 0)
    return cluster_rect, walks


def _bfs_hull_synthetic(home, adj, pvs_set, walk_max=4096):
    cluster_rect = {home: [-1.0, -1.0, 1.0, 1.0]}
    q = [home]
    in_q = {home}
    qh = 0
    walks = 0
    incomplete = False
    while qh < len(q):
        ci = q[qh]
        qh += 1
        in_q.discard(ci)
        walks += 1
        if walks > walk_max:
            incomplete = True
            break
        r = tuple(cluster_rect[ci])
        for other, pr in adj.get(ci, ()):
            if other not in pvs_set:
                continue
            nr = _intersect(pr, r)
            if nr is None:
                continue
            cr = cluster_rect.get(other)
            widened = False
            if cr is None:
                cluster_rect[other] = list(nr)
                widened = True
            else:
                eps = 1e-5
                if nr[0] < cr[0] - eps:
                    cr[0] = nr[0]
                    widened = True
                if nr[1] < cr[1] - eps:
                    cr[1] = nr[1]
                    widened = True
                if nr[2] > cr[2] + eps:
                    cr[2] = nr[2]
                    widened = True
                if nr[3] > cr[3] + eps:
                    cr[3] = nr[3]
                    widened = True
            if widened and other not in in_q:
                q.append(other)
                in_q.add(other)
    return cluster_rect, walks, incomplete


def _view_basis(yaw, pitch):
    cy, sy = math.cos(yaw), math.sin(yaw)
    cp, sp = math.cos(pitch), math.sin(pitch)
    fwd = (cy * cp, sy * cp, sp)
    right = (sy, -cy, 0.0)
    up = (
        right[1] * fwd[2] - right[2] * fwd[1],
        right[2] * fwd[0] - right[0] * fwd[2],
        right[0] * fwd[1] - right[1] * fwd[0],
    )
    return right, up, fwd


def _load_timberland_portals(dcb_path, dcv_path):
    data = dcb_path.read_bytes()
    counts = struct.unpack_from("<7I", data, 8)
    offsets = struct.unpack_from("<7I", data, 64)
    n_clusters = counts[1]
    n_portals = counts[5]
    n_pverts = counts[6]
    p_off = offsets[5]
    pv_off = offsets[6]

    pverts = [struct.unpack_from("<3f", data, pv_off + i * 12) for i in range(n_pverts)]
    portals = []
    adj = [[] for _ in range(n_clusters)]
    for pi in range(n_portals):
        front, back, first_v, vcount = struct.unpack_from("<hhII", data, p_off + pi * 28)
        portals.append((front, back, first_v, vcount))
        if 0 <= front < n_clusters:
            adj[front].append(pi)
        if 0 <= back < n_clusters and back != front:
            adj[back].append(pi)

    dcv = dcv_path.read_bytes()
    pvs_count, pvs_words = struct.unpack_from("<II", dcv, 4)
    pvs_words_data = struct.unpack_from(f"<{pvs_count * pvs_words}I", dcv, 12)
    return n_clusters, portals, pverts, adj, pvs_count, pvs_words, pvs_words_data


def _bfs_real_bsp(home, cam, yaw, pitch, n_clusters, portals, pverts, adj, pvs_set):
    right, up, fwd = _view_basis(yaw, pitch)
    focal = 320.0 / 0.70020753821
    project_x = focal * (1.0 / 320.0)
    project_y = focal * (1.0 / 240.0)
    near_z = 0.05

    def xform(v):
        dx, dy, dz = v[0] - cam[0], v[1] - cam[1], v[2] - cam[2]
        return (
            dx * right[0] + dy * right[1] + dz * right[2],
            dx * up[0] + dy * up[1] + dz * up[2],
            dx * fwd[0] + dy * fwd[1] + dz * fwd[2],
        )

    def proj_rect(qs):
        r0 = r1 = 1e30
        r2 = r3 = -1e30
        for q in qs:
            if q[2] < near_z:
                return None
            iz = 1.0 / q[2]
            x = q[0] * iz * project_x
            y = q[1] * iz * project_y
            if x < r0: r0 = x
            if y < r1: r1 = y
            if x > r2: r2 = x
            if y > r3: r3 = y
        return (r0, r1, r2, r3)

    cluster_rect = {home: [-1.0, -1.0, 1.0, 1.0]}
    q = [home]
    in_q = {home}
    qh = 0
    walks = 0
    incomplete = False
    while qh < len(q):
        ci = q[qh]
        qh += 1
        in_q.discard(ci)
        walks += 1
        if walks > 4096:
            incomplete = True
            break
        r = tuple(cluster_rect[ci])
        for pi in adj[ci]:
            front, back, fv, vc = portals[pi]
            other = back if front == ci else front
            if other < 0 or other >= n_clusters or other not in pvs_set or fv + vc > len(pverts):
                continue
            n = min(vc, 16)
            qs = [xform(pverts[fv + k]) for k in range(n)]
            if 3 <= vc <= 16 and all(qpt[2] < 0.0 for qpt in qs):
                continue
            if vc < 3:
                nr = (-1.0, -1.0, 1.0, 1.0)
            elif vc > 16:
                nr = r
            else:
                pr = proj_rect(qs)
                if pr is None:
                    nr = r
                else:
                    nr = _intersect(pr, r)
                    if nr is None:
                        continue
            cr = cluster_rect.get(other)
            widened = False
            if cr is None:
                cluster_rect[other] = list(nr)
                widened = True
            else:
                eps = 1e-5
                if nr[0] < cr[0] - eps:
                    cr[0] = nr[0]
                    widened = True
                if nr[1] < cr[1] - eps:
                    cr[1] = nr[1]
                    widened = True
                if nr[2] > cr[2] + eps:
                    cr[2] = nr[2]
                    widened = True
                if nr[3] > cr[3] + eps:
                    cr[3] = nr[3]
                    widened = True
            if widened and other not in in_q:
                q.append(other)
                in_q.add(other)
    return cluster_rect, walks, incomplete


class PcPortalBfsTests(unittest.TestCase):
    def test_disjoint_hull_synthetic_timberland_spawn31(self):
        """Old DFS drops cluster 22 behind hull(A, B); BFS reaches it with full rect."""
        # Exact Timberland spawn[31] topology:
        #   home(103) -> right(47) -> 81  with A = [+0.5, -0.2, +0.7, 1.0]
        #   home(103) -> left(74)  -> 81  with B = [-0.7, -0.25, -0.48, 1.0]
        #   home(103) -> mid(114)  -> 81  with M = [-0.7, -0.25, +0.7, 1.0]
        #   81 -> 22 via center portal    C = [-0.2, -0.2, +0.2, 0.5]
        A = (0.5, -0.2, 0.7, 1.0)
        B = (-0.7, -0.25, -0.48, 1.0)
        M = (-0.7, -0.25, 0.7, 1.0)
        C = (-0.2, -0.2, 0.2, 0.5)
        adj = {
            103: [(47, A), (74, B), (114, M)],
            47: [(81, A)],
            74: [(81, B)],
            114: [(81, M)],
            81: [(22, C)],
            22: [],
        }
        pvs = {103, 47, 74, 114, 81, 22}

        dfs_rects, _ = _old_dfs_synthetic(103, adj, pvs)
        self.assertNotIn(22, dfs_rects, "Expected old DFS hull pruning bug to drop cluster 22")

        bfs_rects, walks, incomplete = _bfs_hull_synthetic(103, adj, pvs)
        self.assertFalse(incomplete)
        self.assertIn(22, bfs_rects)
        for got, exp in zip(bfs_rects[22], C):
            self.assertAlmostEqual(got, exp, places=5)
        self.assertLess(walks, 32)

    def test_level_c_pc_gating(self):
        """portal_walk_bfs must be strictly gated behind DCE_MULTIPLAYER, WPN_PC_KINDS == 2, and level_map_is_pc()."""
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        m_def = re.search(
            r"#if defined\(DCE_MULTIPLAYER\) && DCE_MULTIPLAYER && WPN_PC_KINDS == 2[\s\S]{0,400}static void portal_walk_bfs\(",
            src,
        )
        self.assertIsNotNone(m_def, "portal_walk_bfs definition missing DCE_MULTIPLAYER && WPN_PC_KINDS == 2 gate")
        m_call = re.search(
            r"#if defined\(DCE_MULTIPLAYER\) && DCE_MULTIPLAYER && WPN_PC_KINDS == 2\s+if \(level_map_is_pc\(\)\)\s+portal_walk_bfs\(home, pvs_set\);\s+else\s+#endif\s+portal_walk\(home, screen, 0, pvs_set\);",
            src,
        )
        self.assertIsNotNone(m_call, "compute_visibility dispatch must gate portal_walk_bfs on level_map_is_pc()")

    def test_real_timberland_spawn31_visits_valley_clusters(self):
        """Real built timberland.dcb/.dcv at spawn[31] visits clusters 0,1,3,4,5,18,22,38 with 0 overruns."""
        dcb = ROOT / "assets_build" / "timberland" / "bsp" / "timberland.dcb"
        dcv = ROOT / "assets_build" / "timberland" / "bsp" / "timberland.dcv"
        if not dcb.is_file() or not dcv.is_file():
            self.skipTest("timberland.dcb / timberland.dcv not staged in assets_build")

        n_clusters, portals, pverts, adj, pvs_count, pvs_words, pvs_data = _load_timberland_portals(dcb, dcv)
        home = 103
        pvs_set = {home}
        for o in range(pvs_count):
            if (pvs_data[home * pvs_words + (o >> 5)] >> (o & 31)) & 1:
                pvs_set.add(o)

        cam = (14.67, 29.56, -15.65)
        yaw = -1.7258
        required = (0, 1, 3, 4, 5, 18, 22, 38)
        for pitch in (-0.06, 0.0):
            rects, walks, incomplete = _bfs_real_bsp(
                home, cam, yaw, pitch, n_clusters, portals, pverts, adj, pvs_set
            )
            self.assertFalse(incomplete, f"BFS overrun at pitch={pitch} (walks={walks})")
            for clu in required:
                self.assertIn(clu, rects, f"Cluster {clu} dropped at spawn[31] pitch={pitch}")


if __name__ == "__main__":
    unittest.main()
