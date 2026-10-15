"""Impostor cards placed exactly as src/level.c draw_cards + src/impostor.c impostor_card / impostor_pick / impostor_uv do.

Pure numpy and vectorised over every placement of one card (one model): no GL, so tests can pin it against the C maths.

Per card (view space: x right, y up, z forward, origin at the eye, as level.c's right_axis / up_axis / fwd_axis):
  centre = pos + R * card.centre * scale        (world)
  cel    = argmax(card.directions . R^T (eye - centre))        impostor_pick
  right/up of the cel rotated by R, expressed in view space (vr, vu)
  screen_up = normalise(vu.xy) (when |vu.xy|^2 < 0.09 the view's up points along the eye ray: use (-vr.y, vr.x) instead,
              or (0, 1) when that is degenerate), screen_right = (screen_up.y, -screen_up.x)
  pulled toward the eye by k = (dist - min(bias, dist / 2)) / dist, bias = CARD_BIAS * half, half = card.half * scale
  corners TL, TR, BL, BR = centre' + (+-screen_right +- screen_up) * half * k at the pulled depth (camera-facing quad)
"""
import numpy as np

CARD_BIAS = 0.5   # level.c CARD_BIAS: cards are pulled this much of their half size toward the eye


def card_quads(eye, axes, card, positions, rotations, scales, near=0.02, bias=CARD_BIAS):
    """-> corners (n,4,3) world (TL, TR, BL, BR), cel (n,) int, uv rects (n,4) (u0, v0, u1, v1; v down), valid (n,) bool.

    eye (3,); axes = (right, up, forward) unit world vectors of the camera; card = catalog.CardData; positions (n,3);
    rotations (n,3,3) model-to-world rotations (no scale); scales (n,). `valid` is False for a card whose pulled centre is
    not in front of the near plane (impostor_card returns 0 and draw_cards skips it)."""
    eye = np.asarray(eye, np.float64)
    right, up, fwd = (np.asarray(a, np.float64) for a in axes)
    pos = np.asarray(positions, np.float64).reshape(-1, 3)
    rot = np.asarray(rotations, np.float64).reshape(-1, 3, 3)
    scale = np.asarray(scales, np.float64).reshape(-1)
    n = len(pos)
    centre_model = np.asarray(card.centre, np.float64)
    centre = pos + np.einsum("nij,j->ni", rot, centre_model) * scale[:, None]
    offset = eye - centre
    to_model = np.einsum("nji,nj->ni", rot, offset)             # R^T (eye - centre)
    cel = np.argmax(to_model @ np.asarray(card.directions, np.float64).T, axis=1)
    card_right = np.einsum("nij,nj->ni", rot, np.asarray(card.right, np.float64)[cel])
    card_up = np.einsum("nij,nj->ni", rot, np.asarray(card.up, np.float64)[cel])
    basis = np.stack([right, up, fwd])                          # world -> view
    view = (centre - eye) @ basis.T
    vr = card_right @ basis.T
    vu = card_up @ basis.T
    # screen up: the cel's up seen on screen, or its right rotated a quarter turn when up points along the eye ray
    len2 = vu[:, 0] ** 2 + vu[:, 1] ** 2
    right2 = vr[:, 0] ** 2 + vr[:, 1] ** 2
    su = np.zeros((n, 2))
    use_up = len2 >= 0.09
    su[use_up] = vu[use_up, :2] / np.sqrt(len2[use_up])[:, None]
    use_right = ~use_up & (right2 >= 1e-8)
    su[use_right] = np.stack([-vr[use_right, 1], vr[use_right, 0]], axis=1) / np.sqrt(right2[use_right])[:, None]
    degenerate = ~use_up & ~use_right
    su[degenerate] = (0.0, 1.0)
    sr = np.stack([su[:, 1], -su[:, 0]], axis=1)
    half = float(card.half) * scale
    dist = np.linalg.norm(view, axis=1)
    k = np.ones(n)
    pull = bias * half
    ok = (pull > 0.0) & (dist > 1e-6)
    k[ok] = (dist[ok] - np.minimum(pull[ok], dist[ok] * 0.5)) / dist[ok]
    centre_v = view * k[:, None]
    h = half * k
    valid = centre_v[:, 2] > near
    signs = ((-1.0, 1.0), (1.0, 1.0), (-1.0, -1.0), (1.0, -1.0))   # TL, TR, BL, BR = (sx, sy) of impostor_card's i & 1, i & 2
    corners = np.empty((n, 4, 3))
    for i, (sx, sy) in enumerate(signs):
        o = (sr * sx + su * sy) * h[:, None]
        cv = np.stack([centre_v[:, 0] + o[:, 0], centre_v[:, 1] + o[:, 1], centre_v[:, 2]], axis=1)
        corners[:, i] = eye + cv[:, 0:1] * right + cv[:, 1:2] * up + cv[:, 2:3] * fwd
    grid = int(card.grid)
    cell = 1.0 / grid
    u0 = (cel % grid) * cell
    v0 = (cel // grid) * cell
    rects = np.stack([u0, v0, u0 + cell, v0 + cell], axis=1)
    return corners, cel, rects, valid
