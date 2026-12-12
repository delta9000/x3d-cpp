"""Polygon and smoothing calculations shared by the Geometry3D mesh models."""

from __future__ import annotations

import math

from . import x3dmath as xm
from .geometry import newell_normal


def polygon_concave(points: list[tuple]) -> bool:
    n = newell_normal(points)
    for i in range(len(points)):
        a, b, c = points[i - 1], points[i], points[(i + 1) % len(points)]
        turn = xm.dot(n, _cross(xm.sub(b, a), xm.sub(c, b)))
        if turn < -1e-9:
            return True
    return False


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _clusters_mean(normals, weights, members, focus, crease):
    """The mean of the members' normals within crease of focus, or None when the
    crease does not split them into a clean group."""
    def angle(a, b):
        return math.acos(max(-1.0, min(1.0, xm.dot(normals[a], normals[b]))))
    for a in members:
        for b in members:
            if a < b and abs(angle(a, b) - crease) < 1e-3:
                return None
    group = [g for g in members if angle(focus, g) < crease]
    rest = [g for g in members if g not in group]
    if any(angle(a, b) >= crease for a in group for b in group) or \
            any(angle(a, b) < crease for a in group for b in rest):
        return None
    out = []
    for w in weights:
        total = (0.0, 0.0, 0.0)
        for g in group:
            total = xm.add(total, xm.scale(normals[g], w(g)))
        if xm.norm(total) < 1e-9:
            return None
        out.append(xm.normalize(total))
    return out
