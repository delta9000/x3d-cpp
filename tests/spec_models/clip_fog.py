"""Pixel predictions for inherited clip planes and scoped fog (X3D 4.0)."""

import math
from dataclasses import dataclass

from .framework import Rule
from .pixels import SIZE, PixelModel

RGB = tuple[float, float, float]
SKY = (0.0625, 0.125, 0.1875)
FACE = (0.875, 0.75, 0.625)
EYE_Z = 4


def values(fields):
    return " ".join(str(value) for value in fields)


def document(body):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<X3D profile="Full" version="4.0"><Scene>\n'
        f'<OrthoViewpoint position="0 0 {EYE_Z}" fieldOfView="-1 -1 1 1"/>\n'
        f'<Background skyColor="{values(SKY)}"/>\n{body}\n</Scene></X3D>\n'
    )


def face(width, height):
    return (
        f'<Shape><Appearance><UnlitMaterial emissiveColor="{values(FACE)}"/>'
        f'</Appearance><Rectangle2D size="{width} {height}"/></Shape>'
    )


def world(x, y):
    return (2 * (x + 0.5) / SIZE - 1, 1 - 2 * (y + 0.5) / SIZE)


class ClipPlanes(PixelModel):
    rules = {
        "half-space": Rule(
            "11.4.1", "The nonnegative plane-equation half-space is outside and survives.",
            "reading"),
        "clip-scope": Rule(
            "11.2.4.4", "Clip planes do not affect the shapes in sibling hierarchies."),
        "clip-parent": Rule(
            "11.2.4.4", "Transform the clip plane by its parents."),
        "clip-child": Rule(
            "11.2.4.4", "Do not transform the inherited clip plane by the shape's parents "
            "below the plane."),
        "clip-intersection": Rule(
            "11.2.4.3", "Intersect the retained half-spaces of the accumulated planes."),
        "clip-disabled": Rule("11.4.1", "A disabled ClipPlane leaves geometry visible."),
    }
    covers = {"ClipPlane": ("plane", "enabled")}

    def configure(self, rng):
        self.shift_x = rng.choice((-0.375, -0.25, 0.25, 0.375))
        self.child_x = -self.shift_x
        self.plane_d = rng.choice((-0.125, 0.125))
        self.y_cut = rng.choice((-0.625, -0.5, -0.375))
        self.enabled = rng.choice((True, True, False))
        self.samples = [(x, y) for x in range(3, SIZE, 4) for y in range(3, SIZE, 4)]

    def scene(self):
        return document(
            f'<Transform translation="{self.shift_x} 0 0">'
            f'<ClipPlane plane="1 0 0 {self.plane_d}"/>'
            f'<Transform translation="{self.child_x} -0.5 0">'
            f'<ClipPlane enabled="{str(self.enabled).lower()}" '
            f'plane="0 1 0 {-self.y_cut - 0.5}"/>'
            f'{face(2, 1)}</Transform></Transform>\n'
            f'<Transform translation="0 0.5 0">{face(2, 1)}</Transform>'
        )

    def pixels(self):
        return self.samples

    def colour(self, x, y, broken=None):
        wx, wy = world(x, y)
        if wy > 0 and broken != "clip-scope":
            return FACE
        x_cut = self.shift_x - self.plane_d
        if broken == "clip-parent":
            x_cut -= self.shift_x
        if broken == "clip-child":
            x_cut += self.child_x
        x_kept = wx > x_cut
        if broken == "half-space":
            x_kept = not x_kept
        if self.enabled or broken == "clip-disabled":
            y_kept = wy > self.y_cut
            kept = (x_kept or y_kept) if broken == "clip-intersection" else (x_kept and y_kept)
        else:
            kept = x_kept
        return FACE if kept else SKY


@dataclass(frozen=True)
class Fog:
    color: RGB
    visibility: float
    exponential: bool = False
    enabled: bool = True

    def element(self, tag):
        kind = "EXPONENTIAL" if self.exponential else "LINEAR"
        enabled = f' enabled="{str(self.enabled).lower()}"' if tag == "LocalFog" else ""
        return (f'<{tag} color="{values(self.color)}" visibilityRange="{self.visibility}" '
                f'fogType="{kind}"{enabled}/>')

    def apply(self, distance, broken=None):
        if self.visibility == 0:
            return FACE
        if distance >= self.visibility:
            return self.color
        if self.exponential and broken != "fog-exponential":
            weight = math.exp(-distance / (self.visibility - distance))
        elif broken == "fog-linear":
            weight = 1.0
        else:
            weight = 1 - distance / self.visibility
        return tuple(fog + weight * (face - fog) for fog, face in zip(self.color, FACE))


class ScopedFog(PixelModel):
    rules = {
        "fog-scope": Rule("24.2.2.3", "Local fog affects only its own hierarchy."),
        "fog-over-global": Rule("24.2.2.4", "Active local fog replaces bound global fog."),
        "fog-nearest": Rule("24.2.2.5", "The deepest active local fog supplies the only fog."),
        "fog-background": Rule("24.2.2.3", "Local fog leaves the Background alone."),
        "fog-enabled": Rule("24.4.4", "A disabled LocalFog has no effect."),
        "fog-zero": Rule(
            "24.4.4", "Zero visibility makes an enabled LocalFog a clear volume.",
            "reading"),
        "fog-scale": Rule("24.4.4", "Fog distance is measured in the LocalFog coordinate space."),
        "fog-linear": Rule("17.2.2.3", "Linear fog interpolates in proportion to distance."),
        "fog-exponential": Rule("17.2.2.3", "Exponential fog uses the exponential interpolant."),
    }
    covers = {
        "Fog": ("color", "visibilityRange"),
        "LocalFog": ("color", "enabled", "fogType", "visibilityRange"),
    }

    def configure(self, rng):
        self.z = rng.choice((-0.5, 0.0, 0.5))
        self.scale = rng.choice((0.5, 1.0, 2.0))
        self.global_fog = Fog((0.125, 0.25, 0.75), rng.choice((0.0, 3.0, 8.0, 12.0)))
        self.outer = Fog((0.75, 0.125, 0.25), rng.choice((3.0, 9.0, 15.0)))
        self.inner = Fog((0.25, 0.75, 0.125), rng.choice((0.0, 3.0, 12.0)),
                         exponential=True, enabled=rng.choice((True, True, False)))
        self.samples = [(x, y) for x in (7, 15, 23, 39, 47, 55)
                        for y in (7, 15, 23, 31, 39, 47, 55)]

    def scene(self):
        scaled_z = self.z / self.scale
        return document(
            f'{self.global_fog.element("Fog")}\n'
            f'<Transform translation="-0.5 0 {self.z}">{face(1, 1.5)}</Transform>\n'
            f'<Transform scale="{self.scale} {self.scale} {self.scale}">'
            f'{self.outer.element("LocalFog")}'
            f'<Transform translation="{0.5 / self.scale} {0.375 / self.scale} {scaled_z}">'
            f'{face(1 / self.scale, 0.75 / self.scale)}</Transform>'
            f'<Group>{self.inner.element("LocalFog")}'
            f'<Transform translation="{0.5 / self.scale} {-0.375 / self.scale} {scaled_z}">'
            f'{face(1 / self.scale, 0.75 / self.scale)}</Transform>'
            '</Group></Transform>'
        )

    def pixels(self):
        return self.samples

    def colour(self, x, y, broken=None):
        wx, wy = world(x, y)
        distance = math.sqrt(wx * wx + wy * wy + (EYE_Z - self.z) ** 2)
        if abs(wy) > 0.75:
            if self.global_fog.visibility > 0:
                return None
            if broken == "fog-background":
                return self.outer.color
            return SKY
        if ((wx < 0 and broken != "fog-scope")
                or (broken == "fog-over-global" and self.global_fog.visibility > 0)):
            return self.global_fog.apply(distance, broken)
        fog = self.outer
        if (wy < 0 and (self.inner.enabled or broken == "fog-enabled")
                and (self.inner.visibility > 0 or broken != "fog-zero")
                and broken != "fog-nearest"):
            fog = self.inner
        return fog.apply(distance if broken == "fog-scale" else distance / self.scale, broken)


class AuthoredFogDepth(PixelModel):
    rules = {
        "fog-coordinate-weight": Rule(
            "24.4.3", "Explicit depth supplies the fraction of fog colour, after "
            "interpolation across the face, without the distance formula.", "reading"),
        "fog-coordinate-short": Rule(
            "24.4.3", "Missing depth entries repeat the last authored entry."),
        "fog-coordinate-excess": Rule(
            "24.4.3", "Extra depth entries do not affect the face."),
    }
    covers = {"FogCoordinate": ("depth",)}

    def configure(self, rng):
        self.fog = Fog((0.125, 0.25, 0.375), rng.choice((3.0, 8.0, 12.0)),
                       exponential=rng.choice((True, False)))
        self.first = rng.choice((0.125, 0.25, 0.375))
        self.last = rng.choice((0.625, 0.75, 0.875))
        self.short = rng.choice((True, False))
        self.samples = [(x, y) for x in (9, 19, 25, 39, 45, 55)
                        for y in (9, 19, 25, 39, 45, 55)]

    def scene(self):
        depths = (self.first, self.last) if self.short else (self.first, self.last, self.last, 0.0)
        return document(
            f'{self.fog.element("Fog")}'
            f'<Shape><Appearance><UnlitMaterial emissiveColor="{values(FACE)}"/>'
            '</Appearance><IndexedFaceSet coordIndex="0 1 2 -1">'
            '<Coordinate point="-4 -2 0 4 -2 0 0 2 0"/>'
            f'<FogCoordinate depth="{values(depths)}"/></IndexedFaceSet></Shape>'
        )

    def pixels(self):
        return self.samples

    def colour(self, x, y, broken=None):
        wx, wy = world(x, y)
        if broken == "fog-coordinate-weight":
            return self.fog.apply(math.sqrt(wx * wx + wy * wy + EYE_Z * EYE_Z))
        # Barycentric weights in the orthographic image of the triangle.
        top_weight = (wy + 2) / 4
        left_weight = (1 - top_weight - wx / 4) / 2
        right_weight = 1 - top_weight - left_weight
        top_depth = self.last
        if ((broken == "fog-coordinate-short" and self.short)
                or (broken == "fog-coordinate-excess" and not self.short)):
            top_depth = 0.0
        weight = left_weight * self.first + right_weight * self.last + top_weight * top_depth
        return tuple(face + weight * (fog - face) for fog, face in zip(self.fog.color, FACE))


MODELS = [ClipPlanes, ScopedFog, AuthoredFogDepth]
