#!/usr/bin/env python3
"""The Halo 2 Chief's hands for DREAMCAST MAGIC and for playing as him (the user's review, 2026-10-24): the fingers baked into his grip, rigid on the hand.

Why a bake. Halo 2 skins the middle, ring AND pinky fingers to ONE chain (ring1 -> ring2: there is no pinky or middle bone). Posing that chain (her AIM grip:
ring1 85 degrees, ring2 72) turns all three fingers about the RING finger's knuckles; the pinky sits 1-2 cm across the palm and splays about 20 degrees, so it
swung off its own knuckle and tore (finger triangles up to 8.3x their length, 26-27 flipped a hand). Halo 1's skeleton (the play rig) has no finger bones at
all. So the grip is baked once into the bind mesh and every finger bone folds into its hand:
  - the index and thumb chains (one finger each) keep Halo's own linear blend skinning;
  - the ring chain is split into its three fingers by connectivity (vertices > 0.5 on the chain); each finger turns by the chain's rotations turned onto its
    own direction, about its own root (its lowest core ring) and its own middle joint (the centre of its ring1 0.5 / ring2 0.5 ring), rotations blended by
    Halo's weights (a position blend pinched the joints: her picks, top-level verts 448 / 470);
  - a hand-weighted vertex on the finger past its root ramps into the turn over FINGER_RAMP (the pinky's base row is hand 0.8 in Halo); one on the palm
    side keeps SEAM_SHARE of its weight (Halo: all of it; it collapsed the palm edge's thin triangles into slivers);
  - CURL: the share of her AIM grip's chain curl (the full curl drove the fingertips through the palm: "something is inside here").
Result (finger triangles, both hands): worst stretch 1.97x on the top level, 2.25x on level 4; level 3 and below have no finger bones (mitts).

Hands per tier (her picks 2026-10-24): every tier keeps a Halo 2 hand of the game's own (no decimation): the top level's on HIGH, level 4's on level 4
("medium hand good") and on the Balanced cut (transplant_hands), level 3's mitts on the low.

  grip(level, names, W2, A)      -> the level with gripped positions / normals, finger bones folded into the hands
  transplant_hands(dst, src)     -> dst with its hand triangles replaced by src's (all corners hand / finger skinned > HAND_SHARE)"""
from __future__ import annotations

import numpy as np

CURL = 0.75          # share of the AIM grip's ring chain curl
SEAM_SHARE = 0.0     # a hand-weighted seam vertex on the palm side follows this part of its chain weight
FINGER_RAMP = 0.006  # wu: a hand-weighted vertex on the finger, past its root, ramps into the finger's turn over this
HAND_SHARE = 0.5     # transplant_hands: a triangle is the hand's when every corner's hand + finger weight is above this
FINGERS = ("_index1", "_index2", "_ring1", "_ring2", "_thumb1", "_thumb2")


def axis_slerp(R: np.ndarray, s: float) -> np.ndarray:
    """The rotation R scaled to s of its angle about its own axis."""
    ang = np.arccos(np.clip((np.trace(R) - 1) / 2, -1, 1))
    if ang < 1e-7:
        return np.eye(3)
    ax = np.array([R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1]]) / (2 * np.sin(ang))
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    a = ang * s
    return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


def align(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """The shortest rotation taking unit vector a onto b."""
    v = np.cross(a, b)
    c, sn = float(a @ b), float(np.linalg.norm(v))
    if sn < 1e-9:
        return np.eye(3)
    k = v / sn
    K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
    return np.eye(3) + sn * K + (1 - c) * K @ K


def components(P, T, mask):
    """Connected groups of the masked vertices (triangles whose corners are all masked; split vertices joined by position)."""
    par = {}

    def find(x):
        while par.setdefault(x, x) != x:
            par[x] = par[par[x]]
            x = par[x]
        return x
    seen = {}
    for v in np.where(mask)[0]:
        k = tuple(np.round(P[v], 5))
        if k in seen:
            par[find(v)] = find(seen[k])
        else:
            seen[k] = v
    for t in T:
        if mask[t].all():
            par[find(t[0])] = find(t[1])
            par[find(t[1])] = find(t[2])
    groups = {}
    for v in np.where(mask)[0]:
        groups.setdefault(find(v), []).append(int(v))
    return sorted(groups.values(), key=len, reverse=True)


def grip(level: dict, names, W2: np.ndarray, A: np.ndarray) -> dict:
    """level: positions (n, 3), normals, uvs, bones (n, 3), weights (n, 3), triangles (t, 3), materials (a model_levels() level). names / W2: the H2 nodes and
    their bind worlds; A: the grip pose's node frames (h2_chief.pose_frames of AIM). -> a copy with gripped positions and normals, finger bones -> hand."""
    P = np.asarray(level["positions"], float)
    N = np.asarray(level["normals"], float)
    B = np.asarray(level["bones"])
    WT = np.asarray(level["weights"], float)
    WT = WT / np.maximum(WT.sum(1, keepdims=True), 1e-9)
    T = np.asarray(level["triangles"])
    n = len(P)
    out, rot = P.copy(), np.tile(np.eye(3), (n, 1, 1))
    # the index and thumb chains: Halo's own skinning, the hand held at bind
    D = np.tile(np.eye(4), (len(names), 1, 1))
    for side in "lr":
        h = names.index(side + "_hand")
        for nm in ("_index1", "_index2", "_thumb1", "_thumb2"):
            i = names.index(side + nm)
            D[i] = W2[h] @ np.linalg.inv(A[h]) @ A[i] @ np.linalg.inv(W2[i])
    ring_ids = [names.index(s + n_) for s in "lr" for n_ in ("_ring1", "_ring2")]
    ph = np.c_[P, np.ones(n)]
    other, other_rot, wsum = np.zeros((n, 3)), np.zeros((n, 3, 3)), np.zeros(n)
    for k in range(3):
        m = ~np.isin(B[:, k], ring_ids)
        w = WT[:, k] * m
        other += w[:, None] * np.einsum("nij,nj->ni", D[B[:, k]], ph)[:, :3]
        other_rot += w[:, None, None] * D[B[:, k]][:, :3, :3]
        wsum += w
    ring_w = 1.0 - wsum
    plain = ring_w <= 0.05
    out[plain] = other[plain] / np.maximum(wsum[plain], 1e-9)[:, None]
    rot[plain] = other_rot[plain] / np.maximum(wsum[plain], 1e-9)[:, None, None]
    for side in "lr":
        h, r1, r2, i1 = (names.index(side + s) for s in ("_hand", "_ring1", "_ring2", "_index1"))
        G1 = W2[h] @ np.linalg.inv(A[h]) @ A[r1] @ np.linalg.inv(W2[r1])
        G2 = W2[h] @ np.linalg.inv(A[h]) @ A[r2] @ np.linalg.inv(W2[r2])
        R1 = G1[:3, :3]
        R2 = R1.T @ G2[:3, :3]
        R1, R2 = axis_slerp(R1, CURL), axis_slerp(R2, CURL)
        J1 = W2[r1][:3, 3]
        d = J1 - W2[h][:3, 3]
        d /= np.linalg.norm(d)
        across = J1 - W2[i1][:3, 3]
        across -= d * (across @ d)
        across /= np.linalg.norm(across)
        w1 = sum(WT[:, k] * (B[:, k] == r1) for k in range(3))
        w2 = sum(WT[:, k] * (B[:, k] == r2) for k in range(3))
        wh = sum(WT[:, k] * (B[:, k] == h) for k in range(3))
        sel = np.where((w1 + w2) > 0.05)[0]
        if not len(sel):
            continue   # level 3 and below: no finger bones
        groups = components(P, T, (w1 + w2) > 0.5)
        groups = [g for g in groups if len(g) >= 6][:3] or [list(sel)]
        groups.sort(key=lambda g: float(((P[g] - J1) @ across).mean()))
        member = {v: j for j, g in enumerate(groups) for v in g}
        fingers = []
        for j, g in enumerate(groups):
            g = np.array(g)
            along = (P[g] - J1) @ d
            q = max(3, len(g) // 6)
            K = P[g[np.argsort(along)[:q]]].mean(0)                     # its root: its lowest core ring
            dirf = P[g[np.argsort(along)[-q:]]].mean(0) - K
            dirf /= max(np.linalg.norm(dirf), 1e-9)
            jm = g[(np.abs(w1[g] - 0.5) < 0.15) & (np.abs(w2[g] - 0.5) < 0.15)]
            M = P[jm].mean(0) if len(jm) >= 3 else K + dirf * float(np.linalg.norm(W2[r2][:3, 3] - J1))
            fingers.append((K, M, dirf))
        ring_dir = fingers[len(fingers) // 2][2]
        roots = np.array([float((f[0] - J1) @ across) for f in fingers])

        def knuckle_at(x):   # the knuckle line through the fingers' roots, at lateral x (clamped)
            if len(fingers) == 1 or x <= roots[0]:
                return fingers[0][0]
            if x >= roots[-1]:
                return fingers[-1][0]
            i = int(np.searchsorted(roots, x)) - 1
            f = (x - roots[i]) / max(roots[i + 1] - roots[i], 1e-9)
            return fingers[i][0] * (1 - f) + fingers[i + 1][0] * f
        for v in sel:
            j = member.get(int(v))
            if j is None:   # a seam vertex: the nearest finger
                j = int(np.argmin([np.min(np.linalg.norm(P[g] - P[v], axis=1)) for g in groups]))
            K, M, dirf = fingers[j]
            U = align(ring_dir, dirf)
            R1f, R2f = U @ R1 @ U.T, U @ R2 @ U.T
            share = w1[v] + w2[v]
            Kv = K
            if share < 0.5:
                past = float((P[v] - K) @ dirf)
                if past > 0:
                    share = max(share, min(1.0, past / FINGER_RAMP))
                else:
                    share *= SEAM_SHARE
                    Kv = knuckle_at(float((P[v] - J1) @ across))
            Ra = axis_slerp(R1f, share)
            p = (P[v] - Kv) @ Ra.T + Kv
            Rv = Ra
            if w2[v] > 0 and share > 0:
                Mq = (M - K) @ Ra.T + K
                Rd = Ra @ axis_slerp(R2f, min(1.0, w2[v] / share)) @ Ra.T
                p = (p - Mq) @ Rd.T + Mq
                Rv = Rd @ Ra
            s_all = w1[v] + w2[v] + wh[v]   # the hand (held at bind) is part of this blend: its own term leaves `other`
            out[v] = (other[v] - wh[v] * P[v]) + p * s_all
            rot[v] = (other_rot[v] - wh[v] * np.eye(3)) + Rv * s_all
    Nn = np.einsum("nij,nj->ni", rot, N)
    Nn /= np.maximum(np.linalg.norm(Nn, axis=1, keepdims=True), 1e-9)
    B2 = B.copy()
    for side in "lr":
        h = names.index(side + "_hand")
        for nm in FINGERS:
            B2[B2 == names.index(side + nm)] = h
    res = dict(level)
    res.update(positions=out, normals=Nn, bones=B2, weights=WT)
    return res


def hand_share(level: dict, names) -> np.ndarray:
    ids = [names.index(s + n_) for s in "lr" for n_ in ("_hand",) + FINGERS]
    B, W = np.asarray(level["bones"]), np.asarray(level["weights"], float)
    return sum(W[:, k] * np.isin(B[:, k], ids) for k in range(3))


def transplant_hands(dst: dict, src: dict, names) -> dict:
    """dst with its hand triangles (every corner hand / finger skinned > HAND_SHARE) replaced by src's (her pick: a game hand on every tier). Both levels in the
    same bind pose and per-vertex layout (positions, normals, uvs, bones, weights; triangles, materials). The wrist seam is welded by position (open edges
    0 before and 0 after on level 4 and the Balanced cut) and lies under the gauntlet cuff."""
    hd, hs = hand_share(dst, names), hand_share(src, names)
    Td, Ts = np.asarray(dst["triangles"]), np.asarray(src["triangles"])
    keep = ~(hd[Td] > HAND_SHARE).all(1)
    take = (hs[Ts] > HAND_SHARE).all(1)
    used = np.unique(Ts[take])
    remap = -np.ones(len(src["positions"]), np.int64)
    remap[used] = len(dst["positions"]) + np.arange(len(used))
    out = {}
    for key in ("positions", "normals", "uvs", "bones", "weights"):
        out[key] = np.concatenate([np.asarray(dst[key]), np.asarray(src[key])[used]])
    out["triangles"] = np.concatenate([Td[keep], remap[Ts[take]]])
    out["materials"] = np.concatenate([np.asarray(dst["materials"])[keep], np.asarray(src["materials"])[take]])
    return out
