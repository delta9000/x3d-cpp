"""MultiTexture stages, generated coordinates, projectors, and cube face selection.

Every scene uses the same front-facing quad. Camera rays meet its plane at
closed-form coordinates. The nearest-sampled 2D textures use exact byte colours
and the cube faces are solid, so the oracle needs no image loading or filtering
conventions beyond the cited clauses.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import Rule
from .lighting import text
from .pixels import SIZE, PixelModel
from .texturing import Properties, Texture

FOV = 0.75
DISTANCE = 4
NEAREST = Properties(minification="NEAREST_PIXEL", magnification="NEAREST_PIXEL",
                     given=frozenset(("minificationFilter", "magnificationFilter")))
CORNERS = ((-2, -2), (2, -2), (2, 2), (-2, 2))
BLACK = (0.0, 0.0, 0.0)
RAMP = ((255, 32, 0), (64, 255, 32), (32, 64, 255), (255, 192, 32))


def pixel_position(x, y):
    scale = DISTANCE * math.tan(FOV / 2)
    return ((2 * (x + 0.5) / SIZE - 1) * scale,
            (1 - 2 * (y + 0.5) / SIZE) * scale)


def rgb(pixel):
    return tuple(c / 255 for c in pixel)


def tile(field, pixels, width=2):
    return Texture(width, width, 3, pixels, properties=NEAREST).element(field)


def pick(pixels, width, u, v, *, repeat=True):
    """Nearest lookup. A tap close to a boundary is numerically open."""
    if repeat:
        u, v = u % 1, v % 1
    su, sv = u * width, v * width
    if abs(su - round(su)) < 1e-4 or abs(sv - round(sv)) < 1e-4:
        return None
    i = min(width - 1, max(0, math.floor(su)))
    j = min(width - 1, max(0, math.floor(sv)))
    return rgb(pixels[j * width + i])


def quad(appearance, attributes="", extra_geometry=""):
    points = text(c for x, y in CORNERS for c in (x, y, 0))
    return f"""<Shape><Appearance>{appearance}</Appearance>
      <IndexedFaceSet coordIndex="0 1 2 3 -1" {attributes}>
        <Coordinate point="{points}"/>{extra_geometry}
      </IndexedFaceSet>
    </Shape>"""


def scene(body, camera=(0, 0, DISTANCE), roll=0.0):
    return f"""<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo headlight="false"/>
  <Background skyColor="0 0 0"/>
  <Viewpoint position="{text(camera)}" orientation="0 0 1 {roll}" fieldOfView="{FOV}"/>
  {body}
</Scene></X3D>
"""


def texture_coords(u, v):
    return f'<TextureCoordinate point="{text((u, v) * 4)}"/>'


class MultiTextureStages(PixelModel):
    """Two ordered stages on a flat face, each with its own texture transform."""

    covers = {"MultiTexture": ("mode", "texture"), "MultiTextureTransform": ("textureTransform",)}
    rules = {
        "stage-order": Rule("18.4.3", "Each texture stage consumes the output of its predecessor."),
        "add": Rule("18.4.3", "ADD sums the incoming and sampled colours component by component."),
        "default-modulate": Rule("18.4.3", "An omitted stage mode multiplies the incoming colour by the texel."),
        "stage-transform": Rule("18.4.5", "The texture transform list is paired with the texture stage list in order."),
    }

    def configure(self, rng: random.Random) -> None:
        self.uv = tuple(rng.choice((0.125, 0.375, 0.625, 0.875)) for _ in range(2))
        self.moves = (rng.choice(((0.5, 0), (0, 0.5))), (0.5, 0.5))
        self.base = tuple(rng.choice((0.125, 0.25, 0.375)) for _ in range(3))
        self.images = tuple(tuple(tuple(rng.choice((32, 64, 96, 128)) for _ in range(3))
                                  for _ in range(4)) for _ in range(2))

    def scene(self) -> str:
        multi = '<MultiTexture mode=\'"ADD"\'>' + ''.join(tile("texture", image) for image in self.images)
        multi += '</MultiTexture>'
        transforms = ''.join(f'<TextureTransform translation="{text(move)}"/>' for move in self.moves)
        appearance = (f'<UnlitMaterial emissiveColor="{text(self.base)}"/>{multi}'
                      f'<MultiTextureTransform>{transforms}</MultiTextureTransform>')
        return scene(quad(appearance, extra_geometry=texture_coords(*self.uv)))

    def pixels(self):
        return [(24, 24), (40, 40)]

    def colour(self, x, y, broken=None):
        order = (1, 0) if broken == "stage-order" else (0, 1)
        moves = self.moves[::-1] if broken == "stage-transform" else self.moves
        first, second = (pick(self.images[i], 2, *xm.add(self.uv, moves[i])) for i in order)
        stage = (tuple(a * b for a, b in zip(first, self.base))
                 if broken == "add" else xm.add(first, self.base))
        return second if broken == "default-modulate" else tuple(a * b for a, b in zip(stage, second))


def rotate_quarter(u, v, roll):
    """Coordinates after a Z rotation by roll times 90 degrees."""
    return ((u, v), (-v, u), (-u, -v), (v, -u))[roll % 4]


class GeneratedTextureCoordinates(PixelModel):
    """TextureCoordinateGenerator coordinates on a translated face and rolled camera."""

    covers = {"TextureCoordinateGenerator": ("mode",)}
    rules = {
        "sphere": Rule("18.4.8", "SPHERE maps the camera-space normal with a half-scale and half-offset."),
        "sphere-local": Rule("18.4.8", "SPHERE-LOCAL maps the local normal."),
        "camera-normal": Rule("18.4.8", "CAMERASPACENORMAL uses the camera-space normal as a coordinate."),
        "camera-position": Rule("18.4.8", "CAMERASPACEPOSITION uses the point in camera space."),
        "coord-eye": Rule("18.4.8", "COORD-EYE uses the point in camera space."),
        "coord": Rule("18.4.8", "COORD uses the point in the geometry's local coordinates."),
    }
    modes = dict(zip(rules, ("SPHERE", "SPHERE-LOCAL", "CAMERASPACENORMAL",
                             "CAMERASPACEPOSITION", "COORD-EYE", "COORD")))

    def configure(self, rng: random.Random) -> None:
        self.mode = rng.choice(tuple(self.rules))
        self.roll = rng.choice((1, 2, 3))
        self.offset = (rng.choice((0.25, -0.25)), rng.choice((0.125, -0.125)))
        self.normal = rng.choice(((0.6, 0.0, 0.8), (0.0, 0.8, 0.6),
                                  (0.48, 0.64, 0.6), (0.48, -0.64, 0.6)))
        self.shift = (0.125, 0.125)

    def scene(self) -> str:
        white = '<UnlitMaterial emissiveColor="1 1 1"/>'
        transform = f'<TextureTransform translation="{text(self.shift)}"/>'
        geometry = (f'<Normal vector="{text(self.normal * 4)}"/>'
                    f'<TextureCoordinateGenerator mode="{self.modes[self.mode]}"/>')
        mesh = quad(white + tile("texture", RAMP) + transform, extra_geometry=geometry)
        patch = f'<Transform translation="{text((*self.offset, 0))}">{mesh}</Transform>'
        return scene(patch, roll=self.roll * math.pi / 2)

    def pixels(self):
        return [(x, y) for y in (19, 27, 33, 41) for x in (19, 27, 33, 41)]

    def colour(self, x, y, broken=None):
        # The per-vertex affine position modes interpolate to the ray/plane point.
        eye = pixel_position(x, y)
        world = rotate_quarter(*eye, self.roll)
        local = xm.sub(world, self.offset)
        local_normal = self.normal[:2]
        eye_normal = rotate_quarter(*local_normal, -self.roll)
        if self.mode == "sphere":
            n = local_normal if broken == self.mode else eye_normal
            u, v = (0.5 + 0.5 * c for c in n)
        elif self.mode == "sphere-local":
            n = eye_normal if broken == self.mode else local_normal
            u, v = (0.5 + 0.5 * c for c in n)
        elif self.mode == "camera-normal":
            u, v = local_normal if broken == self.mode else eye_normal
        elif self.mode in ("camera-position", "coord-eye"):
            u, v = local if broken == self.mode else eye
        else:
            u, v = eye if broken == self.mode else local
        return pick(RAMP, 2, u + self.shift[0], v + self.shift[1])


class ProjectedTexture(PixelModel):
    """A projector illuminates a quad according to its frustum or box."""

    covers = {node: ("direction", "fieldOfView", "nearDistance", "farDistance",
                     "global", "location", "on", "texture", "upVector")
              for node in ("TextureProjector", "TextureProjectorParallel")}
    rules = {
        "perspective": Rule("42.4.1", "The perspective projection widens as distance times tangent of half the angle."),
        "parallel": Rule("42.4.2", "The parallel projector's field of view sets its fixed rectangular boundaries.", "reading"),
        "near": Rule("42.3.1", "There is no projection closer than nearDistance."),
        "far": Rule("42.3.1", "There is no projection past farDistance."),
        "scope": Rule("42.3.1", "A local projector illuminates descendants of its parent group."),
        "on": Rule("42.3.1", "A projector with on FALSE lights no geometry."),
        "roll": Rule("42.4.1", "The projector's up vector gives the vertical axis of the texture."),
    }

    def configure(self, rng: random.Random) -> None:
        self.perspective = rng.choice((True, False))
        self.location = (rng.choice((-0.25, 0.25)), rng.choice((-0.125, 0.125)), rng.choice((2.0, 3.0, 4.0)))
        self.angle = rng.choice((0.45, 0.6, 0.85))
        self.bounds = (-0.875, -0.625, 0.625, 0.875)
        self.roll = rng.choice((0, 1, 2, 3)) if self.perspective else 0
        self.near = rng.choice((-1.0, -1.0, 1.5, 3.5))
        self.far = rng.choice((-1.0, -1.0, 2.5, 4.5))
        if self.near > 0 and self.far > 0 and self.far < self.near:
            self.far = -1.0
        self.on = rng.random() < 0.9
        self.global_ = rng.random() < 0.65
        self.separate_group = rng.random() < 0.5

    def scene(self) -> str:
        node = "TextureProjector" if self.perspective else "TextureProjectorParallel"
        fov = str(self.angle) if self.perspective else text(self.bounds)
        ox, oy = rotate_quarter(0, 1, self.roll)
        projector = f"""<{node} location="{text(self.location)}" direction="0 0 -1"
          upVector="{ox} {oy} 0" fieldOfView="{fov}" nearDistance="{self.near}" farDistance="{self.far}"
          ambientIntensity="1" intensity="0" global="{str(self.global_).lower()}" on="{str(self.on).lower()}">
          {tile("texture", RAMP)}
        </{node}>"""
        target = quad('<Material diffuseColor="1 1 1" ambientIntensity="1" specularColor="0 0 0"/>')
        body = f"<Group>{projector}</Group>{target}" if self.separate_group else f"<Group>{projector}{target}</Group>"
        return scene(body)

    def pixels(self):
        return [(x, y) for y in (9, 19, 27, 33, 41, 53) for x in (9, 19, 27, 33, 41, 53)]

    def colour(self, x, y, broken=None):
        if not self.on and broken != "on":
            return BLACK
        if not self.global_ and self.separate_group and broken != "scope":
            return BLACK
        px, py, distance = self.location
        if ((self.near >= 0 and distance < self.near and broken != "near")
                or (self.far >= 0 and distance > self.far and broken != "far")):
            return BLACK
        wx, wy = pixel_position(x, y)
        roll = 0 if broken == "roll" else self.roll
        rx, ry = rotate_quarter(wx - px, wy - py, -roll)
        if self.perspective:
            angle = self.angle if broken != "perspective" else FOV
            half = math.tan(angle / 2) * distance
            s, t = (rx + half) / (2 * half), (ry + half) / (2 * half)
        else:
            xmin, ymin, xmax, ymax = (-1, -1, 1, 1) if broken == "parallel" else self.bounds
            s, t = (rx - xmin) / (xmax - xmin), (ry - ymin) / (ymax - ymin)
        if not (0 < s < 1 and 0 < t < 1):
            return BLACK
        return pick(RAMP, 2, s, t, repeat=False)


# The panorama reading uses the faces of the Background cube (24.2.1).
# The horizontal labels on the perspective drawing in Figure 34.1 differ.
CUBE_FACES = (("rightTexture", "leftTexture"), ("topTexture", "bottomTexture"),
              ("backTexture", "frontTexture"))
CUBE_COLORS = ((255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (0, 255, 255), (255, 0, 255))


class CubeMapOrientation(PixelModel):
    """A supplied 3D coordinate points to one of six solid cube faces."""

    covers = {"ComposedCubeMapTexture": tuple(face for pair in CUBE_FACES for face in pair),
              "TextureCoordinate3D": ("point",)}
    rules = {
        "direction": Rule("34.2.4", "The texture coordinate gives a ray from the cube centre."),
        "vertical-faces": Rule("34.2.5", "The positive and negative Y axes point toward top and bottom."),
        "horizontal-faces": Rule("34.2.5", "The horizontal cube faces follow the Background cube convention.",
                                 "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.axis = rng.randrange(3)
        self.side = rng.randrange(2)
        self.coordinate = tuple((0.75 if self.side == 0 else -0.75) if axis == self.axis
                                else rng.choice((-0.125, 0.25)) for axis in range(3))
        self.colors = rng.sample(CUBE_COLORS, len(CUBE_COLORS))

    def scene(self) -> str:
        faces = ''.join(tile(name, (self.colors[i],), width=1)
                        for i, name in enumerate(self.covers["ComposedCubeMapTexture"]))
        texture = f"<ComposedCubeMapTexture>{faces}</ComposedCubeMapTexture>"
        geometry = f'<TextureCoordinate3D point="{text(self.coordinate * 4)}"/>'
        return scene(quad('<UnlitMaterial emissiveColor="1 1 1"/>' + texture, extra_geometry=geometry))

    def pixels(self):
        return [(24, 24), (40, 40)]

    def colour(self, x, y, broken=None):
        coordinate = self.coordinate
        if broken == "direction":
            coordinate = xm.add(coordinate, (-0.5, -0.5, -0.5))
        axis = max(range(3), key=lambda i: abs(coordinate[i]))
        side = int(coordinate[axis] < 0)
        if broken == "vertical-faces" and axis == 1:
            side = 1 - side
        if broken == "horizontal-faces" and axis != 1:
            # Literal Figure 34.1 reading: +X front, -X back, +Z left, -Z right.
            axis, side = 2 - axis, 1 - side
        return rgb(self.colors[2 * axis + side])


MODELS = [MultiTextureStages, GeneratedTextureCoordinates, ProjectedTexture, CubeMapOrientation]
