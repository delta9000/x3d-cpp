#!/usr/bin/env python3
"""Generate the Learn X3D lesson 11 walker world: a skinned H-Anim figure walking a circle.

The figure is authored here, so the world ships with no third-party assets:

- the body is a signed distance field of rounded primitives, polygonized by surface nets and
  projected onto the surface;
- each vertex starts owned by the joint of its nearest primitive, and the weights are then
  diffused over the mesh so the skin bends smoothly at every joint;
- the walk is a procedural gait (heel strike, flat foot, heel rise, swing) solved with two-bone
  leg IK so the stance foot moves backwards at exactly the walking speed, written as one
  HAnimMotion of Euler channels at 60 frames per second.

Usage: python3 examples/web/gen_walker.py docs/wiki/tutorials/learn-x3d/scenes
Writes 11-walker.x3d and 11-walker-floor.png there. Needs numpy and Pillow.
"""
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image

# ---------------------------------------------------------------- skeleton (rest pose, metres)
# HAnim faces +Z with +Y up; the figure's left side is +X. LOA 1 joints only.
J = {
    'humanoid_root': (0, 0.96, 0),
    'sacroiliac': (0, 0.96, 0),
    'l_hip': (0.094, 0.92, 0.0), 'r_hip': (-0.094, 0.92, 0.0),
    'l_knee': (0.094, 0.505, 0.012), 'r_knee': (-0.094, 0.505, 0.012),
    'l_talocrural': (0.098, 0.088, -0.012), 'r_talocrural': (-0.098, 0.088, -0.012),
    'l_metatarsophalangeal_2': (0.104, 0.03, 0.128), 'r_metatarsophalangeal_2': (-0.104, 0.03, 0.128),
    'vl5': (0, 1.07, -0.012),
    'skullbase': (0, 1.555, -0.012),
    'l_shoulder': (0.178, 1.425, -0.018), 'r_shoulder': (-0.178, 1.425, -0.018),
}
ABDUCT = math.radians(30)                                   # rest pose: arms this far out from the body
for s, sx in (('l', 1), ('r', -1)):
    sh = np.array(J[f'{s}_shoulder'])
    up_dir = np.array([sx * math.sin(ABDUCT), -math.cos(ABDUCT), 0.0])
    el = sh + 0.285 * up_dir + np.array([0, 0, -0.012])
    fore = np.array([sx * math.sin(ABDUCT * 0.7), -math.cos(ABDUCT * 0.7), 0.0])
    wr = el + 0.25 * fore + np.array([0, 0, 0.022])
    J[f'{s}_elbow'] = tuple(el)
    J[f'{s}_radiocarpal'] = tuple(wr)
J = {k: np.array(v, dtype=float) for k, v in J.items()}

PARENT = {
    'humanoid_root': None, 'sacroiliac': 'humanoid_root', 'vl5': 'humanoid_root',
    'l_hip': 'sacroiliac', 'l_knee': 'l_hip', 'l_talocrural': 'l_knee', 'l_metatarsophalangeal_2': 'l_talocrural',
    'r_hip': 'sacroiliac', 'r_knee': 'r_hip', 'r_talocrural': 'r_knee', 'r_metatarsophalangeal_2': 'r_talocrural',
    'skullbase': 'vl5', 'l_shoulder': 'vl5', 'l_elbow': 'l_shoulder', 'l_radiocarpal': 'l_elbow',
    'r_shoulder': 'vl5', 'r_elbow': 'r_shoulder', 'r_radiocarpal': 'r_elbow',
}
ORDER = list(PARENT)   # parents before children
CHILDREN = {j: [c for c in ORDER if PARENT[c] == j] for j in ORDER}

# ---------------------------------------------------------------- body: a smooth signed distance field
SKIN, SHIRT, PANTS, SHOE, HAIR, SOLE = range(6)
PALETTE = {SKIN: (0.86, 0.62, 0.48), SHIRT: (0.13, 0.45, 0.58), PANTS: (0.17, 0.19, 0.25),
           SHOE: (0.86, 0.84, 0.80), HAIR: (0.20, 0.13, 0.09), SOLE: (0.12, 0.12, 0.13)}


def ellipsoid(c, r):
    c, r = np.asarray(c, float), np.asarray(r, float)

    def f(p):
        q = (p - c) / r
        k0 = np.linalg.norm(q, axis=-1)
        k1 = np.linalg.norm(q / r, axis=-1)
        return k0 * (k0 - 1.0) / np.maximum(k1, 1e-9)
    return f


def round_cone(a, b, r1, r2):
    """Capsule from a (radius r1) to b (radius r2), linearly tapered."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    ab = b - a
    L2 = ab @ ab

    def f(p):
        t = np.clip(((p - a) @ ab) / L2, 0, 1)
        d = np.linalg.norm(p - (a + t[..., None] * ab), axis=-1)
        return d - (r1 + (r2 - r1) * t)
    return f


def rounded_box(c, half, rad, rot=None):
    c, half = np.asarray(c, float), np.asarray(half, float)

    def f(p):
        q = p - c
        if rot is not None:
            q = q @ rot          # world -> box frame (rot columns are the box axes)
        q = np.abs(q) - (half - rad)
        return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(axis=-1), 0) - rad
    return f


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def rot_y(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rot_z(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def lerp(a, b, t):
    return np.asarray(a) + (np.asarray(b) - np.asarray(a)) * t


# (sdf, owning joint, blend radius, colour)
PRIMS = []


def prim(f, joint, k, colour):
    PRIMS.append((f, joint, k, colour))


# Torso, pelvis, neck, head.
prim(ellipsoid((0, 0.945, -0.005), (0.158, 0.115, 0.108)), 'sacroiliac', 0.04, PANTS)
prim(ellipsoid((0, 1.105, -0.006), (0.138, 0.13, 0.094)), 'vl5', 0.05, SHIRT)
prim(ellipsoid((0, 1.29, -0.004), (0.168, 0.17, 0.106)), 'vl5', 0.05, SHIRT)
prim(ellipsoid((0, 1.355, 0.03), (0.135, 0.09, 0.07)), 'vl5', 0.04, SHIRT)        # chest
prim(round_cone((-0.15, 1.405, -0.02), (0.15, 1.405, -0.02), 0.055, 0.055), 'vl5', 0.05, SHIRT)
prim(round_cone((0, 1.42, -0.018), (0, 1.56, -0.006), 0.049, 0.043), 'skullbase', 0.03, SKIN)
prim(ellipsoid((0, 1.655, 0.012), (0.079, 0.1, 0.094)), 'skullbase', 0.035, SKIN)
prim(ellipsoid((0, 1.605, 0.038), (0.06, 0.05, 0.068)), 'skullbase', 0.035, SKIN)   # jaw
prim(ellipsoid((0, 1.64, 0.103), (0.012, 0.022, 0.016)), 'skullbase', 0.012, SKIN)  # nose
for sx in (1, -1):
    prim(ellipsoid((sx * 0.08, 1.645, 0.005), (0.012, 0.026, 0.018)), 'skullbase', 0.01, SKIN)  # ears
prim(ellipsoid((0, 1.69, -0.004), (0.085, 0.082, 0.098)), 'skullbase', 0.02, HAIR)

for s, sx in (('l', 1), ('r', -1)):
    hip, knee, ank, toe = J[f'{s}_hip'], J[f'{s}_knee'], J[f'{s}_talocrural'], J[f'{s}_metatarsophalangeal_2']
    sh, el, wr = J[f'{s}_shoulder'], J[f'{s}_elbow'], J[f'{s}_radiocarpal']
    # Legs.
    prim(round_cone(hip + (sx * 0.004, 0.02, 0), knee, 0.078, 0.052), f'{s}_hip', 0.018, PANTS)
    prim(round_cone(knee, ank + (0, 0.04, 0), 0.052, 0.037), f'{s}_knee', 0.03, PANTS)
    prim(ellipsoid(lerp(knee, ank, 0.3) + (0, 0, -0.022), (0.05, 0.11, 0.05)), f'{s}_knee', 0.04, PANTS)
    # Shoe: heel to ball, then the toe cap.
    prim(rounded_box((ank[0], 0.045, 0.035), (0.046, 0.045, 0.105), 0.035), f'{s}_talocrural', 0.03, SHOE)
    prim(ellipsoid((toe[0], 0.032, 0.17), (0.047, 0.032, 0.06)), f'{s}_metatarsophalangeal_2', 0.02, SHOE)
    prim(round_cone(ank + (0, 0.01, 0), ank + (0, 0.07, 0), 0.044, 0.04), f'{s}_talocrural', 0.02, SHOE)
    # Arms.
    prim(ellipsoid(sh + (sx * 0.012, -0.03, 0), (0.06, 0.07, 0.06)), f'{s}_shoulder', 0.03, SHIRT)
    prim(round_cone(sh, el, 0.05, 0.037), f'{s}_shoulder', 0.03, SHIRT)
    prim(round_cone(el, wr, 0.036, 0.027), f'{s}_elbow', 0.025, SKIN)
    d = (wr - el) / np.linalg.norm(wr - el)
    side = np.cross(d, (0, 0, 1)); side /= np.linalg.norm(side)
    fwd = np.cross(side, d)
    R = np.stack([side, d, fwd], axis=1)
    prim(rounded_box(wr + d * 0.06, (0.022, 0.058, 0.04), 0.02, R), f'{s}_radiocarpal', 0.02, SKIN)
    prim(round_cone(wr + d * 0.03 + fwd * 0.03, wr + d * 0.07 + fwd * 0.045, 0.013, 0.011),
         f'{s}_radiocarpal', 0.012, SKIN)   # thumb


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def sdf(p):
    d = None
    for f, _, k, _ in PRIMS:
        v = f(p)
        d = v if d is None else smin(d, v, k)
    return d


def owners(p):
    """Owning primitive of each point: the one nearest the surface there."""
    ds = np.stack([f(p) for f, *_ in PRIMS], axis=-1)
    return ds.argmin(axis=-1), ds


# ---------------------------------------------------------------- surface nets
def surface_nets(h):
    lo = np.array([-0.58, -0.02, -0.18]); hi = np.array([0.58, 1.82, 0.27])
    n = np.ceil((hi - lo) / h).astype(int) + 1
    axes = [lo[i] + h * np.arange(n[i]) for i in range(3)]
    P = np.stack(np.meshgrid(*axes, indexing='ij'), axis=-1)
    F = sdf(P.reshape(-1, 3)).reshape(P.shape[:3])
    inside = F < 0
    corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    cnt = sum(inside[i:n[0] - 1 + i, j:n[1] - 1 + j, k:n[2] - 1 + k].astype(int) for i, j, k in corners)
    active = (cnt > 0) & (cnt < 8)
    idx = -np.ones(active.shape, dtype=np.int64)
    cells = np.argwhere(active)
    idx[tuple(cells.T)] = np.arange(len(cells))
    # Vertex: the mean of the cell's edge crossings.
    acc = np.zeros((len(cells), 3)); num = np.zeros(len(cells))
    ci, cj, ck = cells.T
    for a, b in [((0, 0, 0), (1, 0, 0)), ((0, 1, 0), (1, 1, 0)), ((0, 0, 1), (1, 0, 1)), ((0, 1, 1), (1, 1, 1)),
                 ((0, 0, 0), (0, 1, 0)), ((1, 0, 0), (1, 1, 0)), ((0, 0, 1), (0, 1, 1)), ((1, 0, 1), (1, 1, 1)),
                 ((0, 0, 0), (0, 0, 1)), ((1, 0, 0), (1, 0, 1)), ((0, 1, 0), (0, 1, 1)), ((1, 1, 0), (1, 1, 1))]:
        fa = F[ci + a[0], cj + a[1], ck + a[2]]; fb = F[ci + b[0], cj + b[1], ck + b[2]]
        m = (fa < 0) != (fb < 0)
        t = np.where(m, fa / np.where(m, fa - fb, 1), 0)
        pa = P[ci + a[0], cj + a[1], ck + a[2]]; pb = P[ci + b[0], cj + b[1], ck + b[2]]
        acc += m[:, None] * (pa + (pb - pa) * t[:, None]); num += m
    verts = acc / num[:, None]
    # Quads: one per sign-changing grid edge, around the four cells that share it.
    quads = []
    for axis in range(3):
        u, v = [a for a in range(3) if a != axis]
        sl0 = [slice(None)] * 3; sl1 = [slice(None)] * 3
        sl0[axis] = slice(0, -1); sl1[axis] = slice(1, None)
        e = inside[tuple(sl0)] != inside[tuple(sl1)]
        for dim in (u, v):
            cut = [slice(None)] * 3; cut[dim] = slice(1, None)
            m = np.zeros_like(e); m[tuple(cut)] = e[tuple(cut)]
            e = m
        es = np.argwhere(e)
        def cell(du, dv):
            c = es.copy(); c[:, u] -= du; c[:, v] -= dv
            return idx[tuple(c.T)]
        q = np.stack([cell(1, 1), cell(0, 1), cell(0, 0), cell(1, 0)], axis=1)
        quads.append(q)
    quads = np.concatenate(quads)
    # Wind every quad counter-clockwise seen from outside: along the field's gradient.
    pq = verts[quads]
    n = np.cross(pq[:, 2] - pq[:, 0], pq[:, 3] - pq[:, 1])
    inward = (n * gradient(pq.mean(1))).sum(1) < 0
    quads[inward] = quads[inward][:, ::-1]
    return verts, quads


def gradient(p, eps=1e-4):
    g = np.zeros_like(p)
    for i in range(3):
        d = np.zeros(3); d[i] = eps
        g[:, i] = (sdf(p + d) - sdf(p - d)) / (2 * eps)
    return g


def relax(verts, quads, rounds=4):
    nbr = [[] for _ in verts]
    for q in quads:
        for i in range(4):
            nbr[q[i]] += [q[(i + 1) % 4], q[(i + 3) % 4]]
    rows = np.repeat(np.arange(len(verts)), [len(x) for x in nbr])
    cols = np.concatenate([np.array(x) for x in nbr])
    deg = np.bincount(rows, minlength=len(verts))
    for _ in range(rounds):
        mean = np.zeros_like(verts)
        np.add.at(mean, rows, verts[cols]); mean /= deg[:, None]
        n = gradient(verts); n /= np.linalg.norm(n, axis=1, keepdims=True)
        delta = mean - verts
        verts = verts + 0.5 * (delta - (delta * n).sum(1, keepdims=True) * n)   # tangential smoothing
        for _ in range(2):                                                        # back onto the surface
            g = gradient(verts)
            verts = verts - sdf(verts)[:, None] * g / np.maximum((g * g).sum(1, keepdims=True), 1e-9)
    return verts, rows, cols, deg


# ---------------------------------------------------------------- skin weights
def skin_weights(verts, rows, cols, deg):
    own, _ = owners(verts)
    names = ORDER
    W = np.zeros((len(verts), len(names)))
    W[np.arange(len(verts)), [names.index(PRIMS[o][1]) for o in own]] = 1
    for _ in range(22):          # diffuse across the mesh: about 6 cm of blend at each joint
        acc = np.zeros_like(W); np.add.at(acc, rows, W[cols])
        W = 0.5 * W + 0.5 * acc / deg[:, None]
    # A vertex follows only its owner and the joints next to it in the hierarchy, so weight
    # never leaks between surfaces that the polygonizer joined (the legs, an arm and the side).
    allow = np.zeros((len(names), len(names)), dtype=bool)
    for j in names:
        for k in [j, PARENT[j], *CHILDREN[j]]:
            if k: allow[names.index(j), names.index(k)] = True
    allow[names.index('sacroiliac'), names.index('vl5')] = allow[names.index('vl5'), names.index('sacroiliac')] = True
    W = W * allow[[names.index(PRIMS[o][1]) for o in own]]
    # Keep the four strongest influences per vertex and drop slivers.
    top = np.argsort(-W, axis=1)[:, :4]
    keep = np.zeros_like(W, dtype=bool); np.put_along_axis(keep, top, True, axis=1)
    W = np.where(keep & (W > 0.02), W, 0)
    return W / W.sum(1, keepdims=True), own


def colours(verts, own):
    c = np.array([PRIMS[o][3] for o in own])
    y = verts[:, 1]
    # Sleeves end at mid upper arm, trousers at the ankle, a darker sole under each shoe.
    for s, sx in (('l', 1), ('r', -1)):
        sh, el = J[f'{s}_shoulder'], J[f'{s}_elbow']
        d = (el - sh); t = ((verts - sh) @ d) / (d @ d)
        arm = np.isin(own, [i for i, p in enumerate(PRIMS) if p[1] == f'{s}_shoulder'])
        c[arm & (t > 0.55)] = SKIN
    c[(c == SHOE) & (y < 0.012)] = SOLE
    # Hairline: the hair primitive wins above the brow and at the back of the head.
    hair = (c == HAIR) & (y < 1.625) & (verts[:, 2] > 0.0)
    c[hair] = SKIN
    return c


# ---------------------------------------------------------------- the walk
FPS, CYCLE_FRAMES = 60, 66
T = CYCLE_FRAMES / FPS              # seconds per two steps
STRIDE = 1.26                       # metres per two steps
SPEED = STRIDE / T
RADIUS = 2.4
STANCE = 0.62
HEEL0 = np.array([0, 0.0, -0.065]) # heel and ball contacts, relative to the ankle in xz, on the ground
BALL0 = np.array([0, 0.0, 0.135])


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def foot_target(s, phase):
    """Ankle position (humanoid frame) and foot pitch (radians, + = toes up) at a gait phase."""
    sx = 1 if s == 'l' else -1
    a0 = J[f'{s}_talocrural']
    x = a0[0] - sx * 0.008
    heel_c = np.array([x, 0, a0[2] + HEEL0[2]]); ball_c = np.array([x, 0, a0[2] + BALL0[2]])
    rel_heel = a0 - np.array([a0[0], 0, a0[2] + HEEL0[2]])
    rel_ball = a0 - np.array([a0[0], 0, a0[2] + BALL0[2]])
    z0 = STRIDE * STANCE / 2 - 0.02          # foot origin offset at heel strike

    def stance(ph):
        t = ph * T
        dz = z0 - SPEED * t
        strike, roll = 12.0, -38.0
        if ph < 0.1:
            p = math.radians(strike) * (1 - smooth(ph / 0.1))
            R = rot_x(-p)
            return np.array([0, 0, dz]) + heel_c + R @ rel_heel, p
        if ph < 0.42 * STANCE / 0.62:
            return np.array([0, 0, dz]) + heel_c + rel_heel, 0.0
        u = (ph - 0.42 * STANCE / 0.62) / (STANCE - 0.42 * STANCE / 0.62)
        p = math.radians(roll) * u ** 1.6
        R = rot_x(-p)
        return np.array([0, 0, dz]) + ball_c + R @ rel_ball, p

    if phase < STANCE:
        return stance(phase)
    # Swing: a Hermite curve from toe-off to the next heel strike.
    u = (phase - STANCE) / (1 - STANCE)
    a, pa = stance(STANCE - 1e-6)
    b, pb = stance(0.0)
    dur = (1 - STANCE) * T
    va = np.array([0, 0.25, -SPEED * 0.4]) * dur; vb = np.array([0, -0.12, -SPEED * 0.6]) * dur
    h00, h10, h01, h11 = 2*u**3 - 3*u**2 + 1, u**3 - 2*u**2 + u, -2*u**3 + 3*u**2, u**3 - u**2
    pos = h00 * a + h10 * va + h01 * b + h11 * vb
    pos[1] += 0.045 * math.sin(math.pi * u) ** 2
    p = pa + (pb - pa) * smooth(u * 1.15)
    p += math.radians(-14) * math.sin(math.pi * min(u * 1.3, 1)) * (u < 0.77)
    return pos, p


def basis(b, n):
    b = b / np.linalg.norm(b)
    f = np.cross(n, b); f /= np.linalg.norm(f)
    return np.stack([b, f, np.cross(b, f)], axis=1)


def axis_angle(axis, ang):
    axis = np.asarray(axis, float); axis = axis / np.linalg.norm(axis)
    K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return np.eye(3) + math.sin(ang) * K + (1 - math.cos(ang)) * K @ K


def euler_zxy(R):
    """Degrees (z, x, y) with R = Rz(z) Rx(x) Ry(y): the listed order of 'Zrotation Xrotation Yrotation'."""
    b = math.asin(max(-1, min(1, R[2, 1])))
    c = math.atan2(-R[2, 0], R[2, 2])
    a = math.atan2(-R[0, 1], R[1, 1])
    assert np.allclose(rot_z(a) @ rot_x(b) @ rot_y(c), R, atol=1e-6)
    return [math.degrees(a), math.degrees(b), math.degrees(c)]


ANIMATED = ['l_hip', 'l_knee', 'l_talocrural', 'l_metatarsophalangeal_2',
            'r_hip', 'r_knee', 'r_talocrural', 'r_metatarsophalangeal_2',
            'vl5', 'skullbase', 'l_shoulder', 'l_elbow', 'l_radiocarpal',
            'r_shoulder', 'r_elbow', 'r_radiocarpal']


def frame(phase):
    """Root translation and every joint's local rotation at a gait phase (left heel strike at 0)."""
    w = 2 * math.pi * phase
    local = {}
    root_t = np.array([0.022 * math.cos(w - 2 * math.pi * 0.31),
                       -0.035 + 0.016 * math.cos(2 * w - 4 * math.pi * 0.31), 0.0])
    yaw = math.radians(-5.5) * math.cos(w)
    roll = math.radians(2.5) * math.cos(w - 2 * math.pi * 0.31)
    root_R = rot_y(yaw) @ rot_z(-roll) @ rot_x(math.radians(4))   # a slight forward lean
    local['humanoid_root'] = root_R
    G = {'humanoid_root': root_R}

    def place(j):
        """World position of joint j's centre under its parent's transform."""
        p = PARENT[j]
        return root_t + G_point(p, J[j])

    def G_point(j, x):
        # Joints have no translation, so each frame keeps its rest centre: x' = Rg (x - c_root) + c_root + t,
        # composed down the chain; with every centre a fixed point we only need the chain's rotation
        # and the parent joint's placed centre.
        if j == 'humanoid_root':
            c = J[j]; return G[j] @ (x - c) + c
        return G[j] @ (x - J[j]) + G_point(PARENT[j], J[j])

    local['sacroiliac'] = np.eye(3); G['sacroiliac'] = root_R
    fwd = root_R @ np.array([0, 0, 1.0])
    for s in ('l', 'r'):
        ph = (phase + (0.5 if s == 'r' else 0)) % 1.0
        A, pitch = foot_target(s, ph)
        H = place(f'{s}_hip')
        hip0, knee0, ank0 = J[f'{s}_hip'], J[f'{s}_knee'], J[f'{s}_talocrural']
        L1, L2 = np.linalg.norm(knee0 - hip0), np.linalg.norm(ank0 - knee0)
        d_vec = A - H; d = np.linalg.norm(d_vec)
        d = min(d, (L1 + L2) * 0.9995)
        u = d_vec / np.linalg.norm(d_vec)
        k_dir = fwd - (fwd @ u) * u; k_dir /= np.linalg.norm(k_dir)
        a = (L1 * L1 - L2 * L2 + d * d) / (2 * d); hk = math.sqrt(max(L1 * L1 - a * a, 0))
        K = H + a * u + hk * k_dir
        A = H + d * u
        n = np.cross(u, k_dir); n /= np.linalg.norm(n)
        n0 = np.cross(ank0 - hip0, (0, 0, 1)); n0 /= np.linalg.norm(n0)
        Qh = basis(K - H, n) @ basis(knee0 - hip0, n0).T
        Qk = basis(A - K, n) @ basis(ank0 - knee0, n0).T
        Qf = rot_y(yaw * 0.25) @ rot_x(-pitch)
        Qt = rot_y(yaw * 0.25) @ (rot_x(0) if pitch < 0 else rot_x(-pitch))
        for j, Q in ((f'{s}_hip', Qh), (f'{s}_knee', Qk), (f'{s}_talocrural', Qf), (f'{s}_metatarsophalangeal_2', Qt)):
            G[j] = Q; local[j] = G[PARENT[j]].T @ Q
    # Spine counter-rotates the shoulders; the head keeps looking ahead.
    local['vl5'] = rot_y(-2.2 * yaw) @ rot_x(math.radians(-3)) @ rot_z(roll * 0.8)
    G['vl5'] = root_R @ local['vl5']
    target_head = rot_y(0) @ rot_x(math.radians(-2) + 0.012 * math.cos(2 * w))
    local['skullbase'] = G['vl5'].T @ target_head; G['skullbase'] = target_head
    for s, sx in (('l', 1), ('r', -1)):
        swing = (1 if s == 'l' else -1) * math.cos(w)       # +1 = arm back
        sh = rot_x(math.radians(20 * swing - 3)) @ rot_z(sx * math.radians(-16))
        local[f'{s}_shoulder'] = sh
        fore = J[f'{s}_radiocarpal'] - J[f'{s}_elbow']; fore /= np.linalg.norm(fore)
        flex = math.radians(16 + 16 * max(0.0, -swing) + 4 * max(0.0, swing))
        local[f'{s}_elbow'] = axis_angle(np.cross(fore, (0, 0, 1)), flex)
        local[f'{s}_radiocarpal'] = rot_z(sx * math.radians(-6)) @ rot_x(math.radians(4 * swing))
    return root_t, local


def motion_values():
    vals = []
    for f in range(CYCLE_FRAMES):
        root_t, local = frame(f / CYCLE_FRAMES)
        vals += list(root_t) + euler_zxy(local['humanoid_root'])
        for j in ANIMATED:
            vals += euler_zxy(local[j])
    return vals


# ---------------------------------------------------------------- floor texture
def floor_png(path):
    n = 256
    y, x = np.mgrid[0:n, 0:n] / n
    tile = 4
    fx, fy = (x * tile) % 1, (y * tile) % 1
    edge = np.minimum(np.minimum(fx, 1 - fx), np.minimum(fy, 1 - fy))
    grout = np.clip(edge / 0.012, 0, 1) ** 0.8
    ix, iy = np.floor(x * tile).astype(int), np.floor(y * tile).astype(int)
    rng = np.random.default_rng(7)
    shade = rng.uniform(0.94, 1.04, (tile, tile))[iy, ix]
    grain = rng.normal(0, 0.008, (n, n))
    v = (0.66 * shade + grain) * (0.55 + 0.45 * grout)
    rgb = np.stack([v * 1.0, v * 0.97, v * 0.92], axis=-1)
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(path)


# ---------------------------------------------------------------- the world
def disk(radius, y, repeat, segments=128):
    """A flat disk facing up, as an IndexedFaceSet: rounder than a Cylinder's tessellation."""
    ang = np.linspace(0, 2 * math.pi, segments, endpoint=False)
    ring = np.stack([radius * np.cos(ang), np.full(segments, y), -radius * np.sin(ang)], 1)
    pts = np.vstack([[0, y, 0], ring])
    faces = ' '.join(f'0 {i + 1} {(i + 1) % segments + 1} -1' for i in range(segments))
    tex = ''
    if repeat:
        uv = (pts[:, [0, 2]] * [1, -1] / (2 * radius) + 0.5) * repeat
        tex = f'<TextureCoordinate point="{nums(uv, 4)}"/>'
    return (f'<IndexedFaceSet solid="true" coordIndex="{faces}"><Coordinate point="{nums(pts, 4)}"/>'
            f'<Normal vector="0 1 0"/>{tex}</IndexedFaceSet>').replace('<Normal vector="0 1 0"/>', '')


def nums(a, nd):
    out = []
    for v in np.asarray(a).ravel():
        s = f'{v:.{nd}f}'
        if nd:
            s = s.rstrip('0').rstrip('.')
        out.append('0' if s in ('-0', '') else s)
    return ' '.join(out)


def wrap(text, width=110, indent='  '):
    words, lines, cur = text.split(' '), [], ''
    for w in words:
        if len(cur) + len(w) + 1 > width:
            lines.append(cur); cur = w
        else:
            cur = f'{cur} {w}' if cur else w
    lines.append(cur)
    return ('\n' + indent).join(lines)


def main(out_dir):
    out = Path(out_dir)
    verts, quads = surface_nets(0.013)
    verts, rows, cols, deg = relax(verts, quads)
    normals = gradient(verts); normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    W, own = skin_weights(verts, rows, cols, deg)
    col = colours(verts, own)
    print(f'{len(verts)} vertices, {len(quads)} quads', file=sys.stderr)
    floor_png(out / '11-walker-floor.png')

    lap = 2 * math.pi * RADIUS / SPEED
    joint_xml = {}
    for j in ORDER:
        jw = W[:, ORDER.index(j)]
        sel = np.nonzero(jw)[0]
        attrs = f'name="{j}" center="{nums(J[j], 4)}"'
        if len(sel):
            attrs += (f'\n  skinCoordIndex="{wrap(nums(sel, 0))}"'
                      f'\n  skinCoordWeight="{wrap(nums(jw[sel], 2))}"')
        joint_xml[j] = attrs

    def joint_tree(j, depth):
        pad = '  ' * depth
        body = joint_xml[j].replace('\n  ', '\n' + pad + '  ')
        kids = ''.join(joint_tree(c, depth + 1) for c in CHILDREN[j])
        ctr = ' containerField="skeleton"' if j == 'humanoid_root' else ''
        if kids:
            return f'{pad}<HAnimJoint DEF="{j}"{ctr} {body}>\n{kids}{pad}</HAnimJoint>\n'
        return f'{pad}<HAnimJoint DEF="{j}"{ctr} {body}/>\n'

    channels = '6 Xposition Yposition Zposition Zrotation Xrotation Yrotation ' + ' '.join(
        '3 Zrotation Xrotation Yrotation' for _ in ANIMATED)
    joints = ' '.join(['humanoid_root'] + ANIMATED)
    values = motion_values()
    # Triangles, split along each quad's shorter diagonal, in Shapes of at most 3,700 faces: the
    # Immersive profile's per-node limits (15,000 coordIndex entries, 5,000 faces).
    d02 = np.linalg.norm(verts[quads[:, 0]] - verts[quads[:, 2]], axis=1)
    d13 = np.linalg.norm(verts[quads[:, 1]] - verts[quads[:, 3]], axis=1)
    a, b, c, d = quads.T
    tris = np.where((d02 <= d13)[:, None, None],
                    np.stack([np.stack([a, b, c], 1), np.stack([a, c, d], 1)], 1),
                    np.stack([np.stack([a, b, d], 1), np.stack([b, c, d], 1)], 1)).reshape(-1, 3)
    order = np.argsort(own[tris[:, 0]], kind='stable')      # keep each body part together
    tris = tris[order]
    chunks = np.array_split(tris, math.ceil(len(tris) / 3700))
    print(f'{len(tris)} triangles in {len(chunks)} shapes', file=sys.stderr)
    rgb = np.array([PALETTE[c] for c in col])

    skin_shapes = ''
    for i, ch in enumerate(chunks):
        face = ' '.join(f'{a} {b} {c} -1' for a, b, c in ch)
        app = ('<Appearance DEF="SkinLook"><PhysicalMaterial baseColor="1 1 1" roughness="0.62" metallic="0"/></Appearance>'
               if i == 0 else '<Appearance USE="SkinLook"/>')
        colour = (f'<Color DEF="SkinColour" color="{wrap(nums(rgb, 3), indent="                ")}"/>'
                  if i == 0 else '<Color USE="SkinColour"/>')
        skin_shapes += f'''          <Shape containerField="skin">
            {app}
            <IndexedFaceSet solid="true" coordIndex="{wrap(face, indent='              ')}">
              <Coordinate USE="SkinCoord"/>
              <Normal USE="SkinNormal"/>
              {colour}
            </IndexedFaceSet>
          </Shape>
'''
    x3d = f'''<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE X3D PUBLIC "ISO//Web3D//DTD X3D 4.0//EN" "https://www.web3d.org/specifications/x3d-4.0.dtd">
<X3D profile="Immersive" version="4.0">
  <head>
    <component name="HAnim" level="3"/>
    <meta name="description" content="A skinned H-Anim figure walking a circle: LOA 1 skeleton, one skin mesh weighted to its joints, and a 60 frame per second HAnimMotion walk cycle."/>
    <meta name="generator" content="examples/web/gen_walker.py"/>
    <meta name="license" content="Apache-2.0"/>
  </head>
  <Scene>
    <WorldInfo title="H-Anim walker"/>
    <NavigationInfo type='"EXAMINE" "ANY"' headlight="false"/>
    <Background skyAngle="0.9 1.45 1.57" skyColor="0.30 0.46 0.70 0.46 0.62 0.82 0.74 0.82 0.90 0.86 0.88 0.88" groundAngle="1.57" groundColor="0.42 0.41 0.39 0.86 0.88 0.88"/>
    <DirectionalLight DEF="Sun" direction="-0.45 -0.8 -0.4" color="1 0.96 0.9" intensity="2.1" shadows="true" shadowIntensity="0.6"/>
    <DirectionalLight DEF="Sky" direction="0.4 -0.6 0.7" color="0.75 0.85 1" intensity="0.55"/>
    <DirectionalLight DEF="Bounce" direction="0 1 0" color="0.9 0.85 0.75" intensity="0.18"/>
    <Shape DEF="Floor">
      <Appearance>
        <PhysicalMaterial baseColor="1 1 1" roughness="0.85" metallic="0">
          <ImageTexture containerField="baseTexture" url='"11-walker-floor.png"'/>
        </PhysicalMaterial>
      </Appearance>
      {disk(3.6, 0.0, 2.4)}
    </Shape>
    <Shape>
      <Appearance><PhysicalMaterial baseColor="0.40 0.37 0.34" roughness="0.9" metallic="0"/></Appearance>
      {disk(3.8, -0.012, None)}
    </Shape>
    <Transform translation="0 0.02 0">
      <Shape DEF="Plinth">
        <Appearance><PhysicalMaterial baseColor="0.78 0.76 0.72" roughness="0.55" metallic="0"/></Appearance>
        <Cylinder radius="0.7" height="0.36"/>
      </Shape>
      <Transform translation="0 0.62 0">
        <Shape>
          <Appearance><PhysicalMaterial baseColor="0.95 0.62 0.25" roughness="0.25" metallic="0.9"/></Appearance>
          <Sphere radius="0.42"/>
        </Shape>
      </Transform>
    </Transform>
    <Transform DEF="Lap">
      <Transform translation="{-RADIUS} 0 0">
        <Viewpoint DEF="Follow" description="Walk alongside" position="-1.9 1.25 3.3" orientation="-0.1689 -0.9846 -0.0452 0.5302" centerOfRotation="0 0.95 0"/>
        <Viewpoint DEF="Side" description="Side" position="-3.2 1.0 0.4" orientation="0 1 0 -1.45" centerOfRotation="0 0.95 0"/>
        <HAnimHumanoid DEF="Walker" name="walker" version="2.0" loa="1" skeletalConfiguration="BASIC" info='"authorName=x3d-cpp" "copyright=Apache-2.0"'>
          <Coordinate DEF="SkinCoord" containerField="skinCoord" point="{wrap(nums(verts, 4), indent='            ')}"/>
          <Normal DEF="SkinNormal" containerField="skinNormal" vector="{wrap(nums(normals, 6), indent='            ')}"/>
{skin_shapes}{joint_tree('humanoid_root', 5)}          {''.join(f'<HAnimJoint USE="{j}" containerField="joints"/>' for j in ORDER)}
          <HAnimMotion DEF="Walk" containerField="motions" name="walk" description="Walk cycle" loop="true" enabled="true"
            frameDuration="{1 / FPS:.6f}" joints="{joints}"
            channels="{channels}"
            values="{wrap(nums(values, 3), indent='              ')}"/>
        </HAnimHumanoid>
      </Transform>
    </Transform>
    <Viewpoint DEF="Overview" description="Overview" position="0 2.4 7.4" orientation="1 0 0 -0.26" centerOfRotation="0 0.9 0"/>
    <TimeSensor DEF="LapClock" cycleInterval="{lap:.4f}" loop="true"/>
    <OrientationInterpolator DEF="Turn" key="0 0.25 0.5 0.75 1" keyValue="0 1 0 0 0 1 0 1.5708 0 1 0 3.1416 0 1 0 4.7124 0 1 0 6.2832"/>
    <ROUTE fromNode="LapClock" fromField="fraction_changed" toNode="Turn" toField="set_fraction"/>
    <ROUTE fromNode="Turn" fromField="value_changed" toNode="Lap" toField="set_rotation"/>
  </Scene>
</X3D>
'''
    (out / '11-walker.x3d').write_text(x3d)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'docs/wiki/tutorials/learn-x3d/scenes')
