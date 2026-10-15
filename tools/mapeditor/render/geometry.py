"""Camera geometry in numpy: frustum culling, projection to pixels, box helpers. No GL, no Qt."""
import numpy as np


def frustum_planes(view_projection):
    """Six unit planes (6,4) (a, b, c, d: inside when a*x + b*y + c*z + d >= 0) of a STANDARD OpenGL projection * view matrix
    (float, column vectors, row-major numpy). Pass the non-reverse-Z matrix."""
    m = np.asarray(view_projection, np.float64)
    planes = np.stack([m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[3] + m[2], m[3] - m[2]])
    length = np.linalg.norm(planes[:, :3], axis=1, keepdims=True)
    return planes / np.maximum(length, 1e-12)


def spheres_visible(planes, centres, radii):
    """Boolean (n,) of spheres not entirely outside any plane."""
    c = np.asarray(centres, np.float64).reshape(-1, 3)
    d = c @ planes[:, :3].T + planes[:, 3]
    return (d >= -np.asarray(radii, np.float64).reshape(-1, 1)).all(axis=1)


def aabbs_visible(planes, mins, maxs):
    """Boolean (n,) of boxes not entirely outside any plane (the 'positive vertex' test)."""
    lo = np.asarray(mins, np.float64).reshape(-1, 3)
    hi = np.asarray(maxs, np.float64).reshape(-1, 3)
    ok = np.ones(len(lo), bool)
    for plane in planes:
        p = np.where(plane[:3] >= 0.0, hi, lo)
        ok &= (p @ plane[:3] + plane[3]) >= 0.0
    return ok


def project_points(view_projection, points, width, height, x0=0.0, y0=0.0):
    """World points (n,3) -> (n,3) of (x px, y px with y DOWN, clip w). Points behind the camera have w <= 0.
    The matrix is the standard (not reverse-Z) projection * view."""
    m = np.asarray(view_projection, np.float64)
    p = np.asarray(points, np.float64).reshape(-1, 3)
    clip = np.concatenate([p, np.ones((len(p), 1))], axis=1) @ m.T
    w = clip[:, 3]
    safe = np.where(np.abs(w) < 1e-12, 1e-12, w)
    x = x0 + (clip[:, 0] / safe * 0.5 + 0.5) * width
    y = y0 + (0.5 - clip[:, 1] / safe * 0.5) * height
    return np.stack([x, y, w], axis=1)


def box_corners(bmin, bmax):
    """The 8 corners of an axis aligned box, bit 0 = x, bit 1 = y, bit 2 = z of the index."""
    lo, hi = np.asarray(bmin, np.float64), np.asarray(bmax, np.float64)
    return np.array([[(hi if i & 1 else lo)[0], (hi if i & 2 else lo)[1], (hi if i & 4 else lo)[2]] for i in range(8)])


BOX_EDGES = ((0, 1), (2, 3), (4, 5), (6, 7), (0, 2), (1, 3), (4, 6), (5, 7), (0, 4), (1, 5), (2, 6), (3, 7))


def letterbox_rect(width, height, aspect=4.0 / 3.0):
    """Largest centred rectangle of `aspect` in width x height -> (x, y, w, h), origin bottom left (the Dreamcast's 640x480)."""
    if width / max(height, 1) > aspect:
        w, h = int(round(height * aspect)), int(height)
    else:
        w, h = int(width), int(round(width / aspect))
    return (int((width - w) // 2), int((height - h) // 2), max(w, 1), max(h, 1))


def transform_points(matrix4, points):
    m = np.asarray(matrix4, np.float64)
    p = np.asarray(points, np.float64).reshape(-1, 3)
    return p @ m[:3, :3].T + m[:3, 3]
