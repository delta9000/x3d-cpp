"""How a texture is sampled: sampler state, movies as textures, coordinate sets.

One Shape uses a texture in one of the places an Appearance can hold it. The
models predict the sampler state and the source the host receives with that
texture (ISO/IEC 19775-1 18.4.9 and 18.4.2), and the coordinates each stage of
a MultiTexture finds on the geometry (18.4.4).
"""

from __future__ import annotations

import random

from .framework import Rule, encode, exact, one_of
from .geometry import Check, MeshModel, MeshPrediction, grid
from .shape import GEOMETRY, attributes, unit

BOUNDARY = ("CLAMP", "CLAMP_TO_EDGE", "CLAMP_TO_BOUNDARY", "MIRRORED_REPEAT", "REPEAT")
MAGNIFICATION = ("AVG_PIXEL", "DEFAULT", "FASTEST", "NEAREST_PIXEL", "NICEST")
MINIFICATION = ("AVG_PIXEL", "AVG_PIXEL_AVG_MIPMAP", "AVG_PIXEL_NEAREST_MIPMAP", "DEFAULT",
                "FASTEST", "NEAREST_PIXEL", "NEAREST_PIXEL_AVG_MIPMAP",
                "NEAREST_PIXEL_NEAREST_MIPMAP", "NICEST")
COMPRESSION = ("DEFAULT", "FASTEST", "HIGH", "LOW", "MEDIUM", "NICEST")

# A place for a texture: the appearance around it, and the path to it in the
# host's record. {0} is the texture element, {1} its containerField attribute.
PLACES = {
    "appearance": ("{0}", "texture", "textures.0"),
    "material": ("<PhysicalMaterial>{0}</PhysicalMaterial>", "baseTexture", "textures.0"),
    "stage": ('<MultiTexture><PixelTexture image="1 1 3 255"/>{0}</MultiTexture>', "texture",
              "textures.1"),
}
FLAGS = ("repeatS", "repeatT", "repeatR")
# Texture node -> its attributes, and the axes that have a repeat flag. The faces of
# a cube map have no edge to repeat past.
TEXTURES = {
    "PixelTexture": ('image="1 1 3 255"', "ST"),
    "ImageTexture": ("url='\"picture.png\"'", "ST"),
    "MovieTexture": ("url='\"clip.mpg\"'", "ST"),
    "RenderedTexture": ('dimensions="8 8 3" update="ALWAYS"', "ST"),
    "PixelTexture3D": ('image="3 1 1 2 255 65280"', "STR"),
    "ImageCubeMapTexture": ("url='\"sky.dds\"'", ""),
    "GeneratedCubeMapTexture": ('update="ALWAYS"', ""),
}


class TextureProperties(MeshModel):
    """Sampler state of a texture with and without a TextureProperties node."""

    node = "TextureProperties"
    types = {
        "anisotropicDegree": "SFFloat", "boundaryModeS": "SFString", "boundaryModeT": "SFString",
        "boundaryModeR": "SFString", "generateMipMaps": "SFBool",
        "magnificationFilter": "SFString", "minificationFilter": "SFString",
        "texturePriority": "SFFloat", "textureCompression": "SFString",
        "borderColor": "SFColorRGBA", "borderWidth": "SFInt32",
    }
    defaults = {
        "anisotropicDegree": 1.0, "boundaryModeS": "REPEAT", "boundaryModeT": "REPEAT",
        "boundaryModeR": "REPEAT", "generateMipMaps": False, "magnificationFilter": "DEFAULT",
        "minificationFilter": "DEFAULT", "texturePriority": 0.0, "textureCompression": "DEFAULT",
        "borderColor": (0.0, 0.0, 0.0, 0.0), "borderWidth": 0,
    }
    covers = tuple(types)
    also_covers = {
        "RenderedTexture": ("textureProperties", "repeatS", "repeatT"),
        **{name: ("textureProperties",) for name in TEXTURES if name != "RenderedTexture"},
    }
    rules = {
        "value": Rule("18.4.9", "A texture is sampled with the values of its TextureProperties."),
        "default": Rule("18.4.9", "An unauthored TextureProperties field has the node's default."),
        "boundary": Rule("18.4.9", "The boundary modes decide what happens past the texture's "
                         "edges, and the texture's own repeat flags are ignored."),
        "repeat": Rule("18.2.3", "Without TextureProperties a TRUE repeat flag repeats the "
                       "texture and a FALSE one clamps it."),
    }

    def configure(self, rng: random.Random) -> None:
        drawn = {
            "anisotropicDegree": grid(rng, 4, 64, 4), "generateMipMaps": rng.random() < 0.6,
            "boundaryModeS": rng.choice(BOUNDARY), "boundaryModeT": rng.choice(BOUNDARY),
            "boundaryModeR": rng.choice(BOUNDARY),
            "magnificationFilter": rng.choice(MAGNIFICATION),
            "minificationFilter": rng.choice(MINIFICATION), "texturePriority": unit(rng),
            "textureCompression": rng.choice(COMPRESSION),
            "borderColor": tuple(unit(rng) for _ in range(4)), "borderWidth": rng.randint(0, 1),
        }
        self.fields = {k: v for k, v in drawn.items() if rng.random() < 0.6}
        self.present = rng.random() < 0.8
        self.texture = rng.choice(tuple(TEXTURES))
        self.axes = TEXTURES[self.texture][1]
        self.repeats = {"repeat" + axis: rng.random() < 0.5
                        for axis in self.axes if rng.random() < 0.7}
        self.place = rng.choice(tuple(PLACES)) if self.axes == "ST" else "appearance"

    def geometry_xml(self) -> str:
        return GEOMETRY["faces"]

    def appearance_xml(self) -> str:
        around, field, _ = PLACES[self.place]
        flags = attributes({f: "SFBool" for f in FLAGS}, self.repeats)
        inner = f"<TextureProperties{attributes(self.types, self.fields)}/>" if self.present else ""
        texture = (f'<{self.texture} containerField="{field}" {TEXTURES[self.texture][0]}{flags}>'
                   f"{inner}</{self.texture}>")
        return f"<Appearance>{around.format(texture)}</Appearance>"

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        at = PLACES[self.place][2]

        def check(name: str, ftype: str, want, rule: str) -> None:
            p.checks.append(Check(f"{at}.{name}", ftype, want, rule))

        if not self.present:
            for axis in self.axes:
                # 33.3.1: a 3D texture's flags default to FALSE.
                repeat = self.repeats.get("repeat" + axis, self.axes == "ST")
                check("sampler.boundaryMode" + axis, "SFString",
                      exact("REPEAT") if repeat else one_of("CLAMP", "CLAMP_TO_EDGE"), "repeat")
                check("repeat" + axis, "SFBool", exact(repeat), "repeat")
            return p
        for name, ftype in self.types.items():
            if name.startswith("boundaryMode") and name[-1] not in self.axes:
                continue
            value = self.fields.get(name, self.defaults[name])
            rule = ("boundary" if name.startswith("boundary")
                    else "value" if name in self.fields else "default")
            check("sampler." + name, ftype, exact(value), rule)
            if name in ("anisotropicDegree", "generateMipMaps"):
                check("simpleSampler." + name, ftype, exact(value), rule)
        for axis in self.axes:
            mode = self.fields.get("boundaryMode" + axis, "REPEAT")
            check("repeat" + axis, "SFBool", exact(mode in ("REPEAT", "MIRRORED_REPEAT")),
                  "boundary")
        return p


class MovieTexture(MeshModel):
    """A movie used as the texture of a surface."""

    node = "MovieTexture"
    covers = ("url", "repeatS", "repeatT")
    rules = {
        "movie": Rule("18.4.2", "A MovieTexture in a texture field textures the surface with its "
                      "movie, not with a still image."),
        "url": Rule("9.2.1", "The url field lists the movie's locations in decreasing order of "
                    "preference."),
        "repeat": Rule("18.2.3", "A TRUE repeat flag, the default, repeats the picture and a FALSE "
                       "one clamps it."),
    }

    def configure(self, rng: random.Random) -> None:
        self.place = rng.choice(tuple(PLACES))
        self.urls = [f"clip{i}.mpg" for i in rng.sample(range(9), rng.randint(1, 3))]
        self.repeats = {f: rng.random() < 0.5 for f in FLAGS[:2] if rng.random() < 0.7}

    def geometry_xml(self) -> str:
        return GEOMETRY["faces"]

    def appearance_xml(self) -> str:
        around, field, _ = PLACES[self.place]
        written = attributes({"url": "MFString", "repeatS": "SFBool", "repeatT": "SFBool"},
                             {"url": self.urls, **self.repeats})
        return ("<Appearance>"
                + around.format(f'<MovieTexture containerField="{field}"{written}/>')
                + "</Appearance>")

    def predict(self) -> MeshPrediction:
        at = PLACES[self.place][2]
        checks = [Check(f"{at}.source", "SFString", exact("MOVIE"), "movie"),
                  Check(f"{at}.url", "MFString", exact(self.urls), "url")]
        checks += [Check(f"{at}.{f}", "SFBool", exact(self.repeats.get(f, True)), "repeat")
                   for f in FLAGS[:2]]
        return MeshPrediction(checks=checks, checks_only=True)


# Six vertices in two rows of three, as an ElevationGrid of spacing 1 orders them.
POINTS = [(x, y, z) for z, row in ((0.0, (0.0, 0.5, 0.25)), (1.0, (1.0, 0.0, 0.75)))
          for x, y in zip((0.0, 1.0, 2.0), row)]
# Geometry node -> its attributes, and its vertices as indices into POINTS.
# The nodes with coordinates share them; the others list them in order.
NODES = {
    "ElevationGrid": ('xDimension="3" zDimension="2" height="0 0.5 0.25 1 0 0.75"', None),
    "IndexedFaceSet": ('solid="false" coordIndex="0 3 4 1 -1 1 4 5 2 -1"', None),
    "IndexedTriangleSet": ('solid="false" index="0 3 1 1 3 4 1 4 2 2 4 5"', None),
    "IndexedTriangleStripSet": ('solid="false" index="0 3 1 4 2 5 -1"', None),
    "IndexedTriangleFanSet": ('solid="false" index="1 0 3 4 5 2 -1"', None),
    "IndexedQuadSet": ('solid="false" index="0 3 4 1 1 4 5 2"', None),
    "TriangleSet": ('solid="false"', (0, 3, 1, 1, 3, 4, 1, 4, 2, 2, 4, 5)),
    "TriangleStripSet": ('solid="false" stripCount="6"', (0, 3, 1, 4, 2, 5)),
    "TriangleFanSet": ('solid="false" fanCount="6"', (1, 0, 3, 4, 5, 2)),
    "QuadSet": ('solid="false"', (0, 3, 4, 1, 1, 4, 5, 2)),
}


class MultiTextureCoordinate(MeshModel):
    """Two or three coordinate lists on one geometry, one per stage of a MultiTexture."""

    node = "MultiTextureCoordinate"
    covers = ("texCoord",)
    rules = {
        "stages": Rule("18.4.4", "Each TextureCoordinate of the list holds the coordinates of the "
                       "MultiTexture stage at its place, point by point with the vertices."),
    }

    def configure(self, rng: random.Random) -> None:
        self.geometry = rng.choice(tuple(NODES))
        self.sets = [[(grid(rng, -16, 16, 8), grid(rng, -16, 16, 8)) for _ in POINTS]
                     for _ in range(rng.randint(2, 3))]

    def geometry_xml(self) -> str:
        written, order = NODES[self.geometry]
        order = order or range(len(POINTS))
        lists = "".join(f'<TextureCoordinate point="{encode("MFVec2f", [s[i] for i in order])}"/>'
                        for s in self.sets)
        coordinate = ("" if self.geometry == "ElevationGrid" else
                      f'<Coordinate point="{encode("MFVec3f", [POINTS[i] for i in order])}"/>')
        return (f"<{self.geometry} {written}>{coordinate}"
                f"<MultiTextureCoordinate>{lists}</MultiTextureCoordinate></{self.geometry}>")

    def appearance_xml(self) -> str:
        stages = '<PixelTexture image="1 1 3 255"/>' * len(self.sets)
        return f"<Appearance><MultiTexture>{stages}</MultiTexture></Appearance>"

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        for k, values in enumerate(self.sets):
            by_place = sorted(zip(POINTS, values))
            p.checks.append(Check(f"texcoordSets.{k}", "MFFloat",
                                  exact([c for _, uv in by_place for c in uv]), "stages",
                                  coordinates_by_place(k)))
        return p


def coordinates_by_place(k: int):
    """Set k's coordinates in the order of the vertices' positions; every copy
    of a vertex must carry the same one, else both are listed."""
    def pick(item: dict):
        if k >= len(item["texcoordSets"]):
            return []
        at, uv = item["positions"], item["texcoordSets"][k]
        pairs = {(tuple(at[3 * i:3 * i + 3]), tuple(uv[2 * i:2 * i + 2]))
                 for i in range(len(at) // 3)}
        return [c for _, pair in sorted(pairs) for c in pair]
    return pick


MODELS = [TextureProperties, MovieTexture, MultiTextureCoordinate]
