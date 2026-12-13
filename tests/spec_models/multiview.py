"""Apply the §23 single-view oracles to several views of one tick via the C binding."""
from __future__ import annotations

import random

from .framework import Clock, encode
from .grouping import BillboardFacing
from .navigation import LodLevels


def stereo_cases():
    """Two eyes straddle a range. Each child's X translation identifies its level."""
    rng = random.Random(230403)
    for _ in range(24):
        lod = LodLevels(rng, Clock(60, 0, 1))
        if lod.levels < 2:
            continue
        boundary = rng.choice(lod.ranges[:lod.levels - 1])
        children = "".join(f'<Transform translation="{i} 0 0"><Shape><Box/></Shape></Transform>'
                           for i in range(lod.levels))
        xml = (f'<X3D profile="Full" version="4.0"><Scene>'
               f'<Viewpoint position="0 0 {boundary}"/>'
               f'<LOD DEF="L" range="{encode("MFFloat", lod.ranges)}">{children}</LOD>'
               f'</Scene></X3D>')
        eyes = (boundary - 0.032, boundary + 0.032)
        yield xml, eyes, [lod.level(z)[0] for z in eyes], lod.level(boundary)[0]


def wall_cases():
    """Compare a box's placement on two walls with the turn predicted by §23.4.1."""
    rng = random.Random(230401)
    for _ in range(24):
        model = BillboardFacing(rng, Clock(60, 0, 12))
        xml = f'<X3D profile="Full" version="4.0"><Scene>{model.xml("N")}</Scene></X3D>'
        eyes = (model.v1, model.v2)
        yield xml, eyes, [model.box_at(eye, 0) for eye in eyes]
