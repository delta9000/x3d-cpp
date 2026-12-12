"""Arithmetic the spec models share: float32 rounding, vectors, rotations, HSV.

Written from the definitions in ISO/IEC 19775-1 clause 5 (field types) and the
references the clauses cite. It shares no code with the runtime.
"""

from __future__ import annotations

import math
import operator
import struct


def f32(x: float) -> float:
    """The value an SFFloat holds after a parser reads `x`."""
    return struct.unpack("f", struct.pack("f", x))[0]


def fmt32(x: float) -> str:
    """Text that reads back as the same float32."""
    return f"{f32(x):.9g}"


def fmt64(x: float) -> str:
    return repr(float(x))


# ------------------------------------------------------------------ vectors


def add(a, b):
    return tuple(map(operator.add, a, b))


def sub(a, b):
    return tuple(map(operator.sub, a, b))


def scale(a, s):
    return tuple(x * s for x in a)


def dot(a, b):
    return sum(map(operator.mul, a, b))


def norm(a):
    return math.sqrt(dot(a, a))


def lerp(a, b, s):
    return tuple(x + (y - x) * s for x, y in zip(a, b))


def normalize(a):
    n = norm(a)
    return tuple(x / n for x in a)


def slerp_unit(p, q, s):
    """The point at fraction `s` of the shortest great-circle arc from p to q.

    Both are unit vectors of any dimension. Equal steps of `s` give arcs of
    equal length.
    """
    c = max(-1.0, min(1.0, dot(p, q)))
    angle = math.acos(c)
    if angle < 1e-9:
        return tuple(p)
    sin = math.sin(angle)
    a = math.sin((1 - s) * angle) / sin
    b = math.sin(s * angle) / sin
    return tuple(a * x + b * y for x, y in zip(p, q))


# ---------------------------------------------------------------- rotations
# An SFRotation is an axis and an angle in radians, right-handed (5.3.13).
# A unit quaternion (w, x, y, z) is the working form.


def quat(rotation):
    x, y, z, angle = rotation
    n = math.sqrt(x * x + y * y + z * z)
    if n == 0:
        return (1.0, 0.0, 0.0, 0.0)
    s = math.sin(angle / 2) / n
    return (math.cos(angle / 2), x * s, y * s, z * s)


def quat_mul(a, b):
    aw, ax, ay, az = a
    bw, bx, by, bz = b
    return (
        aw * bw - ax * bx - ay * by - az * bz,
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
    )


def quat_conj(q):
    return (q[0], -q[1], -q[2], -q[3])


def quat_slerp(a, b, s):
    """Shortest-path spherical interpolation between two orientations."""
    if dot(a, b) < 0:  # q and -q are the same orientation; take the near one
        b = scale(b, -1.0)
    return slerp_unit(a, b, s)


def quat_matrix(q):
    """Row-major 3x3 rotation matrix of a unit quaternion."""
    w, x, y, z = normalize(q)
    return (
        1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
        2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
        2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y),
    )


def rotation_matrix(rotation):
    return quat_matrix(quat(rotation))


def rotation_between(a, b) -> float:
    """The angle of the rotation that takes orientation a to orientation b."""
    c = abs(dot(a, b))
    return 2 * math.acos(max(-1.0, min(1.0, c)))


def rotate(q, v):
    m = quat_matrix(q)
    return (
        m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
        m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
        m[6] * v[0] + m[7] * v[1] + m[8] * v[2],
    )


# ---------------------------------------------------------------------- HSV
# The hexcone model the standard cites for ColorInterpolator [FOLEY]. Hue is a
# fraction of the circle in [0, 1).


def rgb_to_hsv(rgb):
    r, g, b = rgb
    v = max(r, g, b)
    span = v - min(r, g, b)
    s = 0.0 if v == 0 else span / v
    if span == 0:
        return (0.0, s, v)
    if v == r:
        h = ((g - b) / span) % 6
    elif v == g:
        h = (b - r) / span + 2
    else:
        h = (r - g) / span + 4
    return (h / 6, s, v)


def hsv_to_rgb(hsv):
    h, s, v = hsv
    h = (h % 1.0) * 6
    i = int(h)
    f = h - i
    p, q, t = v * (1 - s), v * (1 - s * f), v * (1 - s * (1 - f))
    return ((v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q))[i % 6]
