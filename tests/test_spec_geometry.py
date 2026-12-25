"""The geometry spec models' rules, generators and mesh comparison (no C++ build needed)."""

from __future__ import annotations

import math
import random
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_suite as suite
from tests import spec_models
from tests.spec_models import framework as fw
from tests.spec_models import bounding_boxes, cad_structure, geospatial
from tests.spec_models import geometry as geo
from tests.spec_models import geometry2d
from tests.spec_models import geometry3d_extrusion as extrusion
from tests.spec_models import geometry3d_indexed_faces as indexed_faces
from tests.spec_models import geometry3d_primitives as primitives
from tests.spec_models import geospatial_placement as placement
from tests.spec_models import nurbs_closed
from tests.spec_models import nurbs_surfaces as nrb
from tests.spec_models import rendering
from tests.spec_models import shader_fields, shape, texture_sampling
from tests.spec_models import x3dmath as xm

REPO = Path(__file__).resolve().parent.parent
UOM = REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"
MODELS = spec_models.all_geometry_models()


@pytest.fixture(scope="module")
def node_fields() -> dict[str, set[str]]:
    return {
        node.get("name"): {f.get("name") for f in node.findall("InterfaceDefinition/field")}
        for node in ET.parse(UOM).findall(".//ConcreteNodes/ConcreteNode")
    }


@pytest.mark.parametrize("name", sorted(MODELS))
def test_model_names_real_fields_and_clauses(name: str, node_fields) -> None:
    cls = MODELS[name]
    assert cls.node in node_fields, name
    for fname in cls.covers:
        assert fname in node_fields[cls.node], f"{name}: covers unknown field {fname}"
    for node, fields in cls.also_covers.items():
        for fname in fields:
            assert fname in node_fields[node], f"{name}: covers unknown field {node}.{fname}"
    assert cls.rules, name
    for rid, rule in cls.rules.items():
        assert rule.clause in suite.known_clauses(), f"{name}.{rid}: no clause {rule.clause}"
        assert rule.kind in ("determined", "reading", "open"), f"{name}.{rid}"
        assert rule.text.endswith("."), f"{name}.{rid}: state the rule as a sentence"


def test_every_geometry_model_is_registered_once() -> None:
    listed = [cls.__name__ for module in spec_models.GEOMETRY_MODULES for cls in module.MODELS]
    assert len(listed) == len(set(listed)) == len(MODELS)
    assert not set(MODELS) & set(spec_models.all_models())
    nodes = [cls.node for cls in MODELS.values() if not cls.further]
    assert len(nodes) == len(set(nodes)), "two models for one node"


@pytest.mark.parametrize("name", sorted(MODELS))
def test_generation_is_deterministic(name: str) -> None:
    def text(seed: int) -> str:
        models = geo.build_cases(MODELS[name], seed, 6)
        return geo.scene_text([(f"N{i}", m) for i, m in enumerate(models)])

    assert text(3) == text(3)
    assert text(3) != text(4)
    ET.fromstring(text(3))


@pytest.mark.parametrize("name", sorted(MODELS))
def test_predictions_use_declared_rules(name: str) -> None:
    cls = MODELS[name]
    for seed in range(4):
        for model in geo.build_cases(cls, seed, 10):
            p = model.predict()
            again = model.predict()
            assert (repr(p.primitives), repr(p.checks), p.open_rule, p.extra_rule) == (
                repr(again.primitives), repr(again.checks), again.open_rule,
                again.extra_rule), "predict() must not change the model"
            assert [(s.name, s.rule, s.value_rules) for s in p.surface] == [
                (s.name, s.rule, s.value_rules) for s in again.surface]
            surface_rules = [x.rule for x in p.surface] + [r for x in p.surface
                                                           for r in x.value_rules]
            for rule in [c.rule for c in p.checks] + [x.rule for x in p.primitives] + \
                    surface_rules:
                assert rule in cls.rules, rule
            for prim in p.primitives:
                if cls.rules[prim.rule].kind == "open":
                    assert prim.presence == fw.MAY, f"{name}: open rule {prim.rule} decides"
                for corner in prim.corners:
                    for attr, spec in corner.values.items():
                        assert attr in geo.ATTRIBUTES
                        if spec is not None:
                            assert spec[1] in cls.rules and cls.rules[spec[1]].kind != "open"


# ------------------------------------------------------------ hand values


def test_fans_and_strips_form_the_figure_triangles() -> None:
    # 11.4.13 Figure 11.4: a fan turns around its first vertex.
    assert rendering.fan([4, 5, 6, 7], 0) == [((4, 5, 6), 0), ((4, 6, 7), 0)]
    # 11.4.15: a strip alternates its order so every triangle faces one way.
    assert rendering.strip([0, 1, 2, 3, 4], 1) == [((0, 1, 2), 1), ((2, 1, 3), 1), ((2, 3, 4), 1)]


def test_default_texture_coordinates_follow_the_bounding_box() -> None:
    # 13.3.6: X is the longest side (4), Z the next (2); T uses the same scale.
    box = rendering.default_texcoords([(0.0, 0.0, 0.0), (4.0, 1.0, 2.0), (2.0, 0.5, 1.0)])
    assert box[(4.0, 1.0, 2.0)] == (1.0, 0.5)
    assert box[(2.0, 0.5, 1.0)] == (0.5, 0.25)
    # Ties go X, then Y, then Z.
    tie = rendering.default_texcoords([(0.0, 0.0, 0.0), (2.0, 2.0, 2.0)])
    assert tie[(2.0, 2.0, 2.0)] == (1.0, 1.0)
    assert rendering.default_texcoords([(1.0, 1.0, 1.0)]) is None


def test_orientation_key_tells_facing_apart() -> None:
    a, b, c = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)
    assert geo.orientation_key([a, b, c], False) == geo.orientation_key([b, c, a], False)
    assert geo.orientation_key([a, b, c], False) != geo.orientation_key([a, c, b], False)
    assert geo.orientation_key([a, b, c], False) == geo.orientation_key([a, c, b], True)
    # A collapsed triangle has no facing.
    assert geo.orientation_key([a, a, b], False) == geo.orientation_key([a, b, a], True)


def fold_fan() -> rendering.TriangleFanSet:
    """A fan of two triangles folded along the X axis: (v0,v1,v2) faces -Y and
    (v0,v2,v3) faces +Z."""
    model = rendering.TriangleFanSet(random.Random("fold"))
    model.points = [(0.0, 0.0, 0.0), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
    model.counts = [4]
    model.ccw, model.solid, model.npv, model.cpv = True, True, True, False
    model.color_kind, model.colors = "Color", [(0.0, 0.0, 0.0), (0.25, 0.0, 0.0),
                                               (0.5, 0.0, 0.0), (0.75, 0.0, 0.0)]
    model.normals = model.texcoords = None
    return model


def mesh_item(corners: list[tuple], normals: list[tuple], colors: list[tuple], ccw=True) -> dict:
    # 13.3.6 on the fold's unit box: S is X and T is Y (ties go X, Y, Z).
    return {"topology": "TRIANGLES", "ccw": ccw, "solid": True,
            "positions": [x for p in corners for x in p],
            "indices": list(range(len(corners))),
            "normals": [x for n in normals for x in n],
            "colors": [x for c in colors for x in c],
            "texcoordSets": [[x for p in corners for x in p[:2]]]}


def test_fan_prediction_averages_on_the_fold_and_colours_each_vertex() -> None:
    model = fold_fan()
    p = model.predict()
    assert [x.rule for x in p.primitives] == ["triangles", "triangles"]
    h = math.sqrt(0.5)
    by_position = {c.position: c for x in p.primitives for c in x.corners}
    want, rule, _ = by_position[(0.0, 0.0, 0.0)].values["normal"]
    assert rule == "smooth-normal"
    assert want.accepts("SFVec3f", (0.0, -h, h))          # unit and area means agree here
    want, rule, _ = by_position[(0.0, 0.0, -1.0)].values["normal"]
    assert rule == "flat-normal" and want.accepts("SFVec3f", (0.0, -1.0, 0.0))
    # colorPerVertex FALSE is ignored: each vertex keeps its own colour.
    want, rule, _ = by_position[(1.0, 0.0, 0.0)].values["color"]
    assert rule == "color-node" and want.accepts("SFColorRGBA", (0.5, 0.0, 0.0, 1.0))


def test_mesh_comparison_reports_wrong_colours_and_flipped_triangles() -> None:
    model = fold_fan()
    p = model.predict()
    h = math.sqrt(0.5)
    v0, v1, v2, v3 = model.points
    right = mesh_item([v0, v1, v2, v0, v2, v3],
                      [(0, -h, h), (0, -1, 0), (0, -h, h), (0, -h, h), (0, -h, h), (0, 0, 1)],
                      [(0, 0, 0, 1), (0.25, 0, 0, 1), (0.5, 0, 0, 1)] +
                      [(0, 0, 0, 1), (0.5, 0, 0, 1), (0.75, 0, 0, 1)])
    out, hits = geo.compare_mesh(model, p, right)
    assert out == [] and hits["color-node"] == 6 and hits["smooth-normal"] == 4
    assert hits["default-texcoord"] == 6
    per_fan = dict(right, colors=[0, 0, 0, 1] * 6)            # one colour for the whole fan
    out, _ = geo.compare_mesh(model, model.predict(), per_fan)
    assert {m.rule for m in out} == {"color-node"}
    flipped = dict(right, ccw=False)                          # every triangle faces away
    out, _ = geo.compare_mesh(model, model.predict(), flipped)
    assert {m.rule for m in out} == {"triangles"}


def test_breaking_a_rule_moves_its_predictions() -> None:
    model = fold_fan()
    for rule in ("triangles", "color-node", "smooth-normal", "flat-normal", "solid"):
        p = model.predict()
        assert geo.break_mesh_rule(model, p, rule) > 0, rule
        assert repr(p) != repr(model.predict()), rule


def test_a_unit_normal_is_unit() -> None:
    rng = random.Random(1)
    for _ in range(20):
        assert abs(xm.norm(geo.random_unit(rng)) - 1.0) < 1e-12


# ------------------------------------------------------------ IndexedFaceSet

CUBE = [(-1.0, -1.0, -1.0), (1.0, -1.0, -1.0), (1.0, 1.0, -1.0), (-1.0, 1.0, -1.0),
        (-1.0, -1.0, 1.0), (1.0, -1.0, 1.0), (1.0, 1.0, 1.0), (-1.0, 1.0, 1.0)]
CUBE_INDEX = [4, 5, 6, 7, -1, 1, 0, 3, 2, -1, 0, 4, 7, 3, -1,
              5, 1, 2, 6, -1, 3, 7, 6, 2, -1, 0, 1, 5, 4, -1]


def face_set(points, coord_index, crease=0.0, npv=True) -> indexed_faces.IndexedFaceSet:
    model = indexed_faces.IndexedFaceSet(random.Random("ifs"))
    model.points, model.coord_index = points, coord_index
    model.faces = indexed_faces.faces_of(coord_index)
    model.ccw, model.solid, model.convex, model.crease = True, True, True, crease
    model.cpv, model.npv = True, npv
    model.color_kind, model.colors, model.color_index = "none", [], []
    model.normals, model.normal_index = None, []
    model.texcoords, model.tex_index = None, []
    return model


def normal_at(p: geo.MeshPrediction, position: tuple):
    for prim in p.primitives:
        for corner in prim.corners:
            if corner.position == position:
                return corner.values["normal"]
    raise KeyError(position)


def test_index_lists_split_into_faces() -> None:
    assert indexed_faces.faces_of([0, 1, 2, -1, 2, 3, 0]) == [[0, 1, 2], [2, 3, 0]]
    assert indexed_faces.faces_of([0, 1, 2, -1]) == [[0, 1, 2]]
    assert indexed_faces.matches_markers([5, 5, 5, -1, 1, 1, 1], [0, 1, 2, -1, 2, 3, 0])
    assert not indexed_faces.matches_markers([5, 5, -1, 5, 1, 1, 1], [0, 1, 2, -1, 2, 3, 0])
    assert not indexed_faces.matches_markers([5, 5, 5, -1], [0, 1, 2, -1, 2, 3, 0])


def test_crease_angle_splits_a_cube_corner() -> None:
    corner = (1.0, 1.0, 1.0)
    d = 1 / math.sqrt(3)
    # 11.2.3: faces at 90 degrees are smooth when the crease angle exceeds it ...
    want, rule, _ = normal_at(face_set(CUBE, CUBE_INDEX, crease=2.0).predict(), corner)
    assert rule == "crease-normal" and want.accepts("SFVec3f", (d, d, d))
    # ... faceted below it, and undecided within a whisker of it.
    assert normal_at(face_set(CUBE, CUBE_INDEX, crease=1.0).predict(), corner)[1] == "flat-normal"
    assert normal_at(face_set(CUBE, CUBE_INDEX, crease=math.pi / 2).predict(), corner) is None
    # 11.3.2: with normalPerVertex FALSE each face keeps its own normal.
    want, rule, _ = normal_at(face_set(CUBE, CUBE_INDEX, crease=2.0, npv=False).predict(), corner)
    assert rule == "face-normal"


def square_item(triangles: list[list[tuple]]) -> dict:
    corners = [q for t in triangles for q in t]
    return {"topology": "TRIANGLES", "ccw": True, "solid": True,
            "positions": [x for q in corners for x in q], "indices": list(range(len(corners))),
            "normals": [0.0, 0.0, 1.0] * len(corners), "colors": None,
            "texcoordSets": [[x for q in corners for x in q[:2]]]}


def test_a_polygon_must_be_tiled_by_its_own_corners() -> None:
    # A unit square in the XY plane facing +Z; default texture coordinates are X, Y.
    a, b, c, d = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 1.0, 0.0), (0.0, 1.0, 0.0)
    model = face_set([a, b, c, d], [0, 1, 2, 3, -1])

    def rules(triangles):
        out, _ = geo.compare_mesh(model, model.predict(), square_item(triangles))
        return {m.rule for m in out}

    assert rules([[a, b, c], [a, c, d]]) == set()
    assert rules([[b, c, d], [b, d, a]]) == set()
    assert rules([[a, b, c], [a, c, d], [a, c, c]]) == set()     # a sliver covers nothing
    assert rules([[a, b, c], [a, b, d]]) == {"faces"}            # overlap and gap, same area
    assert rules([[a, b, c], [a, d, c]]) == {"faces"}            # one faces away
    assert rules([[a, b, c]]) == {"faces"}                       # half the square


# ------------------------------------------------------- lines and points


def test_polylines_join_consecutive_vertices_and_colour_per_line() -> None:
    model = rendering.IndexedLineSet(random.Random("ils"))
    model.points = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 1.0, 0.0), (0.0, 1.0, 0.0)]
    model.coord_index = [0, 1, 2, -1, 3, 0]
    model.cpv, model.color_index, model.normals = False, [], None
    model.color_kind, model.colors = "Color", [(1.0, 0.0, 0.0), (0.0, 0.0, 1.0)]
    p = model.predict()
    segments = [tuple(c.position for c in prim.corners) for prim in p.primitives]
    assert segments == [((0.0, 0.0, 0.0), (1.0, 0.0, 0.0)), ((1.0, 0.0, 0.0), (1.0, 1.0, 0.0)),
                        ((0.0, 1.0, 0.0), (0.0, 0.0, 0.0))]
    # 11.4.6: colorPerVertex FALSE gives the second polyline the second colour.
    want, rule, _ = p.primitives[2].corners[0].values["color"]
    assert rule == "color-line" and want.accepts("SFColorRGBA", (0.0, 0.0, 1.0, 1.0))
    # 11.2.2.5: without a Normal node the lines are unlit, so the mesh has no normals.
    assert [c.rule for c in p.checks if c.name == "normals"] == ["unlit"]


def test_a_line_set_takes_its_counts_from_consecutive_coordinates() -> None:
    model = rendering.LineSet(random.Random("ls"))
    model.points = [(float(i), 0.0, 0.0) for i in range(5)]
    model.counts = [3, 2]
    assert model.segments()[0] == [(0, 1), (1, 2), (3, 4)]
    model.counts = [3, 1]
    assert model.segments()[3] is False          # 11.4.10: a count below two is an error


# ---------------------------------------------------------------- Extrusion


def test_a_collinear_spine_rotates_plus_y_onto_its_first_segment() -> None:
    # 13.3.5.4.3: +Y to +Z is 90 degrees about +X, so Z goes to -Y.
    frames, _ = extrusion.scp_frames([(0.0, 0.0, 0.0), (0.0, 0.0, 4.0)])
    (x, y, z), rules = frames[0]
    assert rules == {"spine-collinear"}
    for got, want in ((x, (1, 0, 0)), (y, (0, 0, 1)), (z, (0, -1, 0))):
        assert all(abs(a - b) < 1e-12 for a, b in zip(got, want))
    # Along -Y: 180 degrees about Z.
    (x, y, z), _ = extrusion.scp_frames([(0.0, 0.0, 0.0), (0.0, -2.0, 0.0)])[0][0]
    assert x == (-1.0, 0.0, 0.0) and z == (0.0, 0.0, 1.0)
    # One distinct point: nothing is drawn.
    assert extrusion.scp_frames([(1.0, 1.0, 1.0)] * 3) == ("none", None)


def test_a_bent_spine_flips_z_to_follow_the_previous_point() -> None:
    spine = [(0.0, 0.0, 0.0), (0.0, 2.0, 0.0), (2.0, 2.0, 0.0), (2.0, 4.0, 0.0)]
    frames, _ = extrusion.scp_frames(spine)
    zs = [f[0][2] for f in frames]
    # The raw cross products at the two bends point opposite ways; step 7 flips the second.
    assert zs[1] == zs[2] == (0.0, 0.0, -1.0)
    assert zs[0] == zs[1] and zs[3] == zs[2]        # open ends copy their neighbour


def test_the_default_extrusion_is_a_box_with_outward_faces() -> None:
    model = extrusion.Extrusion(random.Random("ext"))
    model.cross = [(1.0, 1.0), (1.0, -1.0), (-1.0, -1.0), (-1.0, 1.0), (1.0, 1.0)]
    model.spine = [(0.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
    model.scales = model.orientations = None
    model.begin_cap = model.end_cap = model.ccw = model.convex = True
    model.crease = 0.0
    p = model.predict()
    assert [prim.rule for prim in p.primitives] == ["sides"] * 4 + ["begin-cap", "end-cap"]
    for prim in p.primitives:
        centre = [sum(c.position[k] for c in prim.corners) / len(prim.corners) for k in range(3)]
        out = geo.newell_normal([c.position for c in prim.corners])
        assert xm.dot(out, (centre[0], centre[1] - 0.5, centre[2])) > 0     # faces outward
    # 13.3.5.6: the begin cap's normal is -Y and its texture S, T follow X, Z.
    cap = p.primitives[4]
    corner = next(c for c in cap.corners if c.position == (1.0, 0.0, 1.0))
    assert corner.values["normal"][0].accepts("SFVec3f", (0.0, -1.0, 0.0))
    assert corner.values["texcoord"][0].accepts("SFVec2f", (1.0, 1.0))


# ------------------------------------------------- tessellated primitives


def _cylinder_item(slices=8, drop=None, double=None, flip=None) -> dict:
    """A side-only unit cylinder mesh as the runner would dump it."""
    pos, idx = [], []

    def at(j, y):
        a = 2 * math.pi * j / slices
        return [round(math.sin(a), 7) + 0.0, y, round(math.cos(a), 7) + 0.0]
    tris = []
    for j in range(slices):
        b0, b1, t0, t1 = at(j, -1.0), at(j + 1, -1.0), at(j, 1.0), at(j + 1, 1.0)
        tris += [(b0, b1, t1), (b0, t1, t0)]
    if drop is not None:
        tris.pop(drop)
    if double is not None:
        tris.append(tris[double])
    if flip is not None:
        a, b, c = tris[flip]
        tris[flip] = (a, c, b)
    for tri in tris:
        for q in tri:
            idx.append(len(pos) // 3)
            pos += q
    return {"topology": "TRIANGLES", "ccw": True, "solid": True, "positions": pos,
            "indices": idx, "normals": None, "texcoordSets": []}


def _side_only_cylinder() -> primitives.Cylinder:
    model = primitives.Cylinder(random.Random("cyl"))
    model.radius, model.height = 1.0, 2.0
    model.side, model.top, model.bottom = True, False, False
    model.position_tol = model.tol()
    return model


def test_a_tessellated_surface_must_cover_its_part_once_facing_out() -> None:
    model = _side_only_cylinder()

    def coverage(**kw):
        out, _ = geo.compare_mesh(model, model.predict(), _cylinder_item(**kw))
        return {m.what for m in out if m.rule == "side"}
    assert coverage() == set()
    assert coverage(drop=3) == {"side coverage"}                  # a hole
    assert coverage(double=3) == {"side coverage"}                # drawn twice
    assert "side triangle" in coverage(flip=3)                    # facing inward


def test_wrap_s_starts_at_the_back_and_turns_counter_clockwise_from_above() -> None:
    s = lambda x, z: primitives.wrap_s(x, z, 1e-6)
    assert s(0.0, -1.0) == (0.0, 1.0)                             # the seam
    assert s(-1.0, 0.0) == pytest.approx((0.25,))                 # then -X
    assert s(0.0, 1.0) == pytest.approx((0.5,))
    assert s(1.0, 0.0) == pytest.approx((0.75,))
    assert s(0.0, 0.0) is None                                    # on the axis


# ------------------------------------------------------------- Geometry2D


def _arc_item(angles, pairs=None) -> dict:
    """Line segments joining points of the radius-2 circle at the given angles."""
    pts = [[2 * math.cos(a), 2 * math.sin(a), 0.0] for a in angles]
    pairs = pairs if pairs is not None else [(k, k + 1) for k in range(len(pts) - 1)]
    pos, idx = [], []
    for a, b in pairs:
        for q in (pts[a], pts[b]):
            idx.append(len(pos) // 3)
            pos += q
    return {"topology": "LINES", "ccw": True, "solid": False, "positions": pos,
            "indices": idx, "normals": None, "texcoordSets": []}


def _quarter_arc() -> geometry2d.Arc2D:
    model = geometry2d.Arc2D(random.Random("arc"))
    model.radius, model.start, model.end, model.defaults = 2.0, 0.0, math.pi / 2, False
    model.position_tol = 1e-4 * model.radius
    return model


def test_an_arc_must_join_its_points_in_order_from_end_to_end() -> None:
    model = _quarter_arc()
    steps = [k * math.pi / 8 for k in range(5)]

    def found(item):
        out, _ = geo.compare_mesh(model, model.predict(), item)
        return {m.what for m in out if m.rule == "arc"}
    assert found(_arc_item(steps)) == set()
    assert found(_arc_item(steps[:-1])) == {"arc ends"}                     # stops short
    assert found(_arc_item(steps, [(0, 1), (2, 3), (3, 4)])) == {"arc coverage"}   # a gap
    assert found(_arc_item(steps, [(0, 2), (1, 2), (2, 3), (3, 4)])) == {"arc coverage"}
    assert "segment" in found(_arc_item([-k * math.pi / 8 for k in range(1, 5)]))   # clockwise


def test_arcclose2d_reads_angles_counter_clockwise_and_full_turns_as_a_disc() -> None:
    model = geometry2d.ArcClose2D(random.Random("pie"))
    model.radius, model.closure, model.default_closure = 1.0, "CHORD", False
    model.start, model.end = 3 * math.pi / 2, -3 * math.pi / 8
    p = model.predict()
    assert p.extra_rule == "chord"
    part = p.surface[0]
    on = lambda a: part.on((math.cos(a), math.sin(a), 0.0))
    assert on(3 * math.pi / 2 + 0.1) and not on(3 * math.pi / 2 - 0.1)   # pi/8 counter-clockwise
    model.start, model.end = 15 * math.pi / 8, -2 * math.pi
    assert model.predict().extra_rule == "full"


def test_a_clockwise_triangleset2d_triangle_is_predicted_facing_plus_z() -> None:
    model = geometry2d.TriangleSet2D(random.Random("tri"))
    model.vertices, model.solid = [(0.0, 0.0), (0.0, 1.0), (1.0, 0.0)], True
    (prim,) = model.predict().primitives
    a, b, c = (corner.position for corner in prim.corners)
    assert geo.face_normal(a, b, c)[2] > 0
    assert prim.also == ("front-z",)


def test_nurbs_rational_graph_and_patch_at_midpoint():
    graph = nrb.Graph(((0, 0, 0), (0.5, 0, 1), (2, 0, 0)),
                      (1, 1.5, 2), (-1, -1, -1, 2, 2, 2), 3)
    # At t=1/2 the coefficients are 1/4, 1/2, 1/4, so W=3/2 and Z=1/2.
    point, derivative = graph.at(0.5)
    assert point == pytest.approx((0.5, 0, 1 / 3))
    assert derivative == pytest.approx((1, 0, -2 / 9))
    patch = nrb.NurbsPatchSurface(random.Random(0))
    patch.graph, patch.depth, patch.slope = graph, 2, 0.5
    surface, normal = patch.at(0.5, 0.25)
    assert surface == pytest.approx((0.5, 0.5, 11 / 24))
    assert normal == pytest.approx(xm.normalize((4 / 9, -0.5, 2)))


def ring(kind: str, order: int) -> nurbs_closed.Ring:
    rings = (nurbs_closed.Ring(random.Random(seed), True) for seed in range(1000))
    return next(r for r in rings if r.kind == kind and r.order == order)


def test_closed_quadratic_spline_starts_and_ends_halfway_along_its_first_side():
    # On uniform knots a quadratic spline passes the midpoint of each side of its
    # control polygon, along that side: C = (P0 + P1) / 2 and C' = P1 - P0 per knot.
    r = ring("closed-default", 3)
    first, second = r.points[:2]
    sides = len(r.points) - 1
    for t in (0.0, 1.0):
        point, slope = r.at(t)
        assert point == pytest.approx(xm.scale(xm.add(first, second), 0.5))
        assert slope == pytest.approx(xm.scale(xm.sub(second, first), sides))
    assert r.joined and r.smooth


def test_unclosed_spline_on_the_same_points_does_not_meet_itself():
    r = ring("not-asked", 3)
    assert r.points[0] == r.points[-1] and not r.joined
    assert xm.norm(xm.sub(r.at(0.0)[0], r.at(1.0)[0])) > 0.1
    assert ring("clamped", 3).at(0.0)[0] == pytest.approx(ring("clamped", 3).points[0])


def test_trimmed_patch_rejects_a_triangle_bridging_its_hole():
    patch = nrb.NurbsTrimmedSurface(random.Random(0))
    patch.trim = True
    patch.hole = (0.375, 0.25, 0.625, 0.75)
    bridge = [(0.25, 0.25), (0.75, 0.25), (0.5, 0.875)]
    assert all(patch.domain(*uv) for uv in bridge)
    assert not patch.contains_triangle(bridge)
    assert patch.contains_triangle([(0.25, 0.25), (0.375, 0.25), (0.375, 0.75)])


@pytest.mark.parametrize("name", ["NurbsCurve", "NurbsPatchSurface"])
def test_missing_parametric_mesh_is_a_difference(name):
    model = MODELS[name](random.Random(0))
    out, _ = geo.compare_mesh(model, model.predict(), None)
    rule = "homogeneous" if name == "NurbsCurve" and model.graph.weights else "spline"
    assert [(m.rule, m.what, m.actual) for m in out] == [(rule, "mesh", "no mesh")]


def wants(p: geo.MeshPrediction) -> dict:
    """The value each check demands, None for a value that must be absent."""
    return {c.name: c.want.values[0] if c.want is not None else None for c in p.checks}


def test_a_check_reads_a_dotted_path_and_a_missing_item_is_a_difference() -> None:
    item = {"material": {"line": {"linetype": 3}}, "textures": [{"url": ["a"]}]}
    want = fw.exact(3)
    assert geo.Check("material.line.linetype", "SFInt32", want, "r").read(item) == 3
    assert geo.Check("textures.0.url", "MFString", want, "r").read(item) == ["a"]
    assert geo.Check("textures.1.url", "MFString", want, "r").read(item) is None
    assert geo.Check("material.back.model", "SFString", None, "r").read(item) is None
    model = shape.LineProperties(random.Random(0))
    out, _ = geo.compare_mesh(model, model.predict(), None)
    assert [(m.what, m.actual) for m in out] == [("item", "missing")]


def test_an_unauthored_line_property_keeps_its_default() -> None:
    model = shape.LineProperties(random.Random(0))
    model.fields = {"linetype": 4}
    assert wants(model.predict()) == {
        "material.line.applied": True, "material.line.linetype": 4,
        "material.line.linewidthScaleFactor": 0.0}


def test_appearance_texture_stands_in_for_a_missing_main_texture_alone() -> None:
    model = shape.Appearance(random.Random(0))
    model.kind, model.front, model.back = "Material", {"shininess": 0.5}, None
    model.legacy, model.alpha = True, {}
    model.slots = {"emissive": "uv"}
    got = wants(model.predict())
    assert got["diffuseTexture"] == "legacy.png"
    assert (got["emissiveTexture"], got["emissiveTextureMapping"]) == ("emissive.png", "uv")
    assert got["specularTexture"] == ""
    assert (got["material.alphaMode"], got["material.alphaCutoff"]) == ("AUTO", 0.5)
    assert (got["material.shininess"], got["material.ambientIntensity"]) == (0.5, 0.2)
    assert got["material.back"] is None
    model.slots = {"diffuse": ""}
    assert wants(model.predict())["diffuseTexture"] == "diffuse.png"


def test_back_colours_count_only_when_separate() -> None:
    model = shape.TwoSidedMaterial(random.Random(0))
    model.front, model.back = {}, {"transparency": 0.25}
    model.separate = None
    assert wants(model.predict())["material.back"] is None
    model.separate = True
    got = wants(model.predict())
    assert (got["material.transparency"], got["material.back.transparency"]) == (0.0, 0.25)
    assert got["material.back.diffuse"] == (0.8, 0.8, 0.8)


def test_boundary_modes_override_repeat_flags_and_volumes_clamp_by_default() -> None:
    model = texture_sampling.TextureProperties(random.Random(0))
    model.present, model.texture, model.axes, model.place = True, "PixelTexture", "ST", "appearance"
    model.fields, model.repeats = {"boundaryModeS": "CLAMP"}, {"repeatT": False}
    got = wants(model.predict())
    assert (got["textures.0.sampler.boundaryModeS"], got["textures.0.repeatS"]) == ("CLAMP", False)
    assert (got["textures.0.sampler.boundaryModeT"], got["textures.0.repeatT"]) == ("REPEAT", True)
    assert got["textures.0.sampler.minificationFilter"] == "DEFAULT"
    assert "textures.0.sampler.boundaryModeR" not in got
    model.present, model.texture, model.axes = False, "PixelTexture3D", "STR"
    model.repeats = {"repeatS": True}
    got = wants(model.predict())
    assert [got[f"textures.0.repeat{a}"] for a in "STR"] == [True, False, False]


def test_coordinate_sets_are_compared_by_vertex_position() -> None:
    pick = texture_sampling.coordinates_by_place(0)
    item = {"positions": [1, 0, 0, 0, 0, 0, 1, 0, 0], "texcoordSets": [[5, 6, 7, 8, 5, 6]]}
    assert pick(item) == [7, 8, 5, 6]
    item["texcoordSets"] = [[5, 6, 7, 8, 9, 6]]          # one vertex, two coordinates
    assert pick(item) == [7, 8, 5, 6, 9, 6]
    assert texture_sampling.coordinates_by_place(1)(item) == []


def test_a_displayed_box_is_scaled_and_moved_with_its_transform() -> None:
    model = bounding_boxes.BoundingBoxDisplay(random.Random(0))
    model.display = True
    model.own, model.outer = ((1, 0, 0), (2, 1, 1)), ((0, 10, 0), (1, 1, 3))
    model.box = ((1, 0, 0), (2, 4, 2))
    # x: [0, 2] * 2 + 1; y: [-2, 2] + 10; z: [-1, 1] * 3.
    assert wants(model.predict()) == {"worldMin": (1, 8, -3), "worldMax": (5, 12, 3)}
    # A hidden child still counts: [-1, 1] joined with [4, 6] along x.
    model.box = None
    model.children = [((0, 0, 0), (2, 2, 2), True), ((5, 0, 0), (2, 2, 2), False)]
    assert wants(model.predict()) == {"worldMin": (-1, 9, -3), "worldMax": (13, 11, 3)}


def test_shader_selection_and_uniform_forms() -> None:
    model = shader_fields.ComposedShader(random.Random(0))
    model.languages, model.forms = ["CG", "GLSL", "GLSL"], [(0, 0)] * 3
    model.fields = [("MFVec2f", "", "array", ("SFVec2f", [(1.0, 2.0), (3.0, 4.0)]))]
    got = wants(model.predict())
    assert got["program"] == 1
    assert "// 1 100%" in got["program.stages.VERTEX"]
    assert got["program.fields.f0.elements"] == [1.0, 2.0, 3.0, 4.0]
    model.languages = ["HLSL", "CG", "CG"]
    assert wants(model.predict()) == {"program": None}
    text, ints = shader_fields.image(random.Random(1))
    width, height, components = ints[:3]
    assert len(ints) == 3 + width * height and len(text.split()) == len(ints)
    assert all(0 <= p < 256 ** components for p in ints[3:])


def test_nurbs_texture_coordinates_blend_the_corners() -> None:
    patch = nrb.NurbsPatchSurface(random.Random(0))
    patch.corners = ((0, 0), (2, 0), (0, 4), (2, 8))
    assert patch.mapped(0.5, 0) == (1, 0)
    assert patch.mapped(0.5, 0.5) == (1, 3)              # halfway between (1, 0) and (1, 6)


def at_the_equator(system=("GC", ("GC",))) -> placement.Place:
    """Latitude 0, longitude 0: east is +Y, up is +X and south is -Z."""
    origin = geospatial.GeoSystem("GC", ("GC",)), (6378137.0, 0.0, 0.0)
    return placement.Place(0.0, 0.0, geospatial.GeoSystem(*system), origin)


def test_geographic_places_at_the_equator() -> None:
    place = at_the_equator(("GD", ("GD",)))
    assert place.local((0.0, 0.0, 25.0)) == pytest.approx((25, 0, 0), abs=1e-6)
    # A thousandth of a degree of longitude on the equator: 111.3195 m.
    assert place.local((0.0, 0.001, 0.0)) == pytest.approx((0, 111.3195, 0), abs=2e-3)
    east, up, south = place.tangent((0.0, 0.0, 0.0))
    assert (*east, *up, *south) == pytest.approx((0, 1, 0, 1, 0, 0, 0, 0, -1), abs=1e-9)


def test_a_geo_elevation_grid_runs_east_then_north() -> None:
    model = placement.GeoElevationGrid(random.Random(0))
    model.place, model.corner = at_the_equator(("GD", ("GD",))), (0.0, 0.0, 0.0)
    model.x_dim, model.x_spacing, model.z_spacing = 2, 0.001, 0.001
    model.heights, model.y_scale = [0.0, 10.0, 20.0, 30.0], 2.0
    assert model.point(0, 0) == pytest.approx((0, 0, 0), abs=1e-6)
    assert model.point(1, 0) == pytest.approx((20, 111.32, 0), abs=1e-2)
    assert model.point(0, 1) == pytest.approx((40, 0, 110.575), abs=1e-2)
    assert model.placed_normal((1, 2, 3), 0) == pytest.approx((2, 1, -3), abs=1e-9)


def test_a_transform_scales_then_turns_then_moves_about_its_centre() -> None:
    moves = placement.Placement(random.Random(0))
    moves.scale, moves.scale_orientation = (2.0, 1.0, 1.0), None
    moves.rotation, moves.translation = (0, 0, 1, math.pi / 2), (0.0, 0.0, 5.0)
    assert moves.about((1, 0, 0)) == pytest.approx((0, 2, 5))
    moves.scale_orientation = (0, 0, 1, math.pi / 2)        # now it stretches along Y
    assert moves.about((1, 0, 0)) == pytest.approx((0, 1, 5))
    assert moves.about((0, 1, 0)) == pytest.approx((-2, 0, 5))


def test_a_cad_part_turns_about_its_centre_and_hides_its_faces() -> None:
    model = cad_structure.CADProductStructure(random.Random(0))
    part = cad_structure.Group(random.Random(0), "CADPart")
    part.visible, part.centre = True, (1.0, 0.0, 0.0)
    part.placement.scale = part.placement.scale_orientation = part.placement.translation = None
    part.placement.rotation = (0, 0, 1, math.pi)
    assert part.parent((0, 0, 0)) == pytest.approx((2, 0, 0), abs=1e-9)
    model.groups, model.face_visible = [part], True
    assert model.predict().checks
    part.visible = False
    assert not model.predict().checks and model.predict().extra_rule == "hidden"
