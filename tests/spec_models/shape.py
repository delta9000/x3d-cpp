"""Shape component (ISO/IEC 19775-1 clause 12): what an Appearance hands a renderer.

Each model puts one Shape in the scene and predicts the material record the
host receives for it: the line, point, fill and acoustic properties, the alpha
mode, the front and back materials, and the textures of the material's slots.
"""

from __future__ import annotations

import random

from .framework import Rule, encode, exact
from .geometry import Check, MeshModel, MeshPrediction, grid

GEOMETRY = {
    "Box": '<Box size="1 2 3"/>',
    "Sphere": '<Sphere/>',
    "faces": '<IndexedFaceSet solid="false" coordIndex="0 1 2 -1">'
             '<Coordinate point="0 0 0 1 0 0 0 1 0"/></IndexedFaceSet>',
    "lines": '<IndexedLineSet coordIndex="0 1 -1"><Coordinate point="0 0 0 1 0 0"/></IndexedLineSet>',
    "points": '<PointSet><Coordinate point="0 0 0 1 0 0"/></PointSet>',
}
MATERIALS = ("", "<Material/>", '<Material diffuseColor="1 0 0"/>', "<PhysicalMaterial/>",
             "<UnlitMaterial/>")
PIXEL = '<PixelTexture image="1 1 3 0xFF8040"/>'


def unit(rng: random.Random) -> float:
    return grid(rng, 0, 16, 16)


def rgb(rng: random.Random) -> tuple:
    return tuple(unit(rng) for _ in range(3))


def attributes(types: dict[str, str], values: dict) -> str:
    out = ""
    for name, value in values.items():
        written = encode(types[name], value).replace("&", "&amp;").replace('"', "&quot;")
        out += f' {name}="{written}"'
    return out


class AppearanceChild(MeshModel):
    """One property node in an Appearance, some of its fields left to their defaults."""

    child = ""                              # the Appearance field
    record = ""                             # where the host's record holds it
    types: dict[str, str] = {}
    defaults: dict[str, object] = {}
    shapes: tuple[str, ...] = tuple(GEOMETRY)

    @staticmethod
    def draw(rng: random.Random) -> dict:
        raise NotImplementedError

    def configure(self, rng: random.Random) -> None:
        drawn = self.draw(rng)
        self.fields = {k: v for k, v in drawn.items() if rng.random() < 0.7}
        self.material = rng.choice(MATERIALS)
        self.shape = rng.choice(self.shapes)

    def geometry_xml(self) -> str:
        return GEOMETRY[self.shape]

    def appearance_xml(self) -> str:
        return (f"<Appearance>{self.material}<{self.node}{attributes(self.types, self.fields)}/>"
                "</Appearance>")

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        for name, ftype in self.types.items():
            authored = name in self.fields
            value = self.fields[name] if authored else self.defaults[name]
            p.checks.append(Check(f"material.{self.record}.{name}", ftype, exact(value),
                                  "value" if authored else "default"))
        return p


class LineProperties(AppearanceChild):
    node = "LineProperties"
    record = "line"
    types = {"applied": "SFBool", "linetype": "SFInt32", "linewidthScaleFactor": "SFFloat"}
    defaults = {"applied": True, "linetype": 1, "linewidthScaleFactor": 0.0}
    covers = tuple(types)
    rules = {
        "value": Rule("12.4.4", "The line type, width scale factor and applied flag of the "
                      "Appearance's LineProperties style its lines, whatever the material."),
        "default": Rule("12.4.4", "An unauthored field is applied TRUE, linetype 1 (solid) or "
                        "linewidthScaleFactor 0."),
    }

    @staticmethod
    def draw(rng):
        return {"applied": rng.random() < 0.5, "linetype": rng.randint(1, 5),
                "linewidthScaleFactor": grid(rng, 0, 32, 4)}


class PointProperties(AppearanceChild):
    node = "PointProperties"
    record = "point"
    types = {"attenuation": "SFVec3f", "pointSizeScaleFactor": "SFFloat",
             "pointSizeMinValue": "SFFloat", "pointSizeMaxValue": "SFFloat"}
    defaults = {"attenuation": (1.0, 0.0, 0.0), "pointSizeScaleFactor": 1.0,
                "pointSizeMinValue": 1.0, "pointSizeMaxValue": 1.0}
    covers = tuple(types)
    shapes = ("points",)
    rules = {
        "value": Rule("12.4.7", "The attenuation, scale factor and size limits of the "
                      "Appearance's PointProperties size its points."),
        "default": Rule("12.4.7", "An unauthored field is attenuation 1 0 0, or 1 for the scale "
                        "factor and both limits."),
        "sprite": Rule("12.4.7", "Points are drawn as textured sprites when the same Appearance "
                       "holds a texture, and not without one."),
    }

    @staticmethod
    def draw(rng):
        low = grid(rng, 4, 16, 4)
        return {"attenuation": tuple(grid(rng, 0, 8, 4) for _ in range(3)),
                "pointSizeScaleFactor": grid(rng, 4, 32, 4),
                "pointSizeMinValue": min(low, 1.0) if rng.random() < 0.5 else 0.5,
                "pointSizeMaxValue": low}

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)
        self.texture_node = rng.choice(("", PIXEL))

    def appearance_xml(self) -> str:
        return super().appearance_xml().replace("</Appearance>", self.texture_node + "</Appearance>")

    def predict(self) -> MeshPrediction:
        p = super().predict()
        p.checks.append(Check("material.point.sprite", "SFBool", exact(bool(self.texture_node)),
                              "sprite"))
        return p


class FillProperties(AppearanceChild):
    node = "FillProperties"
    record = "fill"
    types = {"filled": "SFBool", "hatched": "SFBool", "hatchColor": "SFColor",
             "hatchStyle": "SFInt32"}
    defaults = {"filled": True, "hatched": True, "hatchColor": (1.0, 1.0, 1.0), "hatchStyle": 1}
    covers = tuple(types)
    rules = {
        "value": Rule("12.4.3", "The fill and hatch flags, hatch colour and hatch style of the "
                      "Appearance's FillProperties apply to its surfaces, whatever the material."),
        "default": Rule("12.4.3", "An unauthored field is filled TRUE, hatched TRUE, hatchColor "
                        "1 1 1 or hatchStyle 1."),
    }

    @staticmethod
    def draw(rng):
        return {"filled": rng.random() < 0.5, "hatched": rng.random() < 0.5,
                "hatchColor": rgb(rng), "hatchStyle": rng.randint(1, 6)}


class AcousticProperties(AppearanceChild):
    node = "AcousticProperties"
    record = "acoustic"
    types = {"enabled": "SFBool", "absorption": "SFFloat", "diffuse": "SFFloat",
             "refraction": "SFFloat", "specular": "SFFloat", "description": "SFString"}
    defaults = {"enabled": True, "absorption": 0.0, "diffuse": 0.0, "refraction": 0.0,
                "specular": 0.0, "description": ""}
    covers = tuple(types)
    rules = {
        "value": Rule("12.4.1", "The absorption, diffuse, refraction and specular coefficients "
                      "and the enabled flag of the Appearance's AcousticProperties belong to "
                      "its surface, whatever the material."),
        "default": Rule("12.4.1", "An unauthored field is enabled TRUE, a coefficient 0, or an "
                        "empty description."),
    }

    @staticmethod
    def draw(rng):
        return {"enabled": rng.random() < 0.5, "absorption": unit(rng), "diffuse": unit(rng),
                "refraction": unit(rng), "specular": unit(rng),
                "description": rng.choice(("brick wall", "felt & cork"))}


# Material node -> its number and colour fields with their defaults, under the
# name the host's record gives them.
SURFACES = {
    "Material": {
        "ambientIntensity": ("ambientIntensity", "SFFloat", 0.2),
        "diffuseColor": ("diffuse", "SFColor", (0.8, 0.8, 0.8)),
        "emissiveColor": ("emissive", "SFColor", (0.0, 0.0, 0.0)),
        "normalScale": ("normalScale", "SFFloat", 1.0),
        "occlusionStrength": ("occlusionStrength", "SFFloat", 1.0),
        "shininess": ("shininess", "SFFloat", 0.2),
        "specularColor": ("specular", "SFColor", (0.0, 0.0, 0.0)),
        "transparency": ("transparency", "SFFloat", 0.0),
    },
    "PhysicalMaterial": {
        "baseColor": ("baseColor", "SFColor", (1.0, 1.0, 1.0)),
        "emissiveColor": ("emissive", "SFColor", (0.0, 0.0, 0.0)),
        "metallic": ("metallic", "SFFloat", 1.0),
        "normalScale": ("normalScale", "SFFloat", 1.0),
        "occlusionStrength": ("occlusionStrength", "SFFloat", 1.0),
        "roughness": ("roughness", "SFFloat", 1.0),
        "transparency": ("transparency", "SFFloat", 0.0),
    },
    "UnlitMaterial": {
        "emissiveColor": ("emissive", "SFColor", (1.0, 1.0, 1.0)),
        "normalScale": ("normalScale", "SFFloat", 1.0),
        "transparency": ("transparency", "SFFloat", 0.0),
    },
}
MODEL = {"Material": "PHONG", "PhysicalMaterial": "PHYSICAL", "UnlitMaterial": "UNLIT"}
SLOTS = {
    "Material": ("ambient", "diffuse", "emissive", "normal", "occlusion", "shininess", "specular"),
    "PhysicalMaterial": ("base", "emissive", "metallicRoughness", "normal", "occlusion"),
    "UnlitMaterial": ("emissive", "normal"),
}
# 12.2.5: the texture that multiplies the main colour, which Appearance.texture replaces.
MAIN = {"Material": "diffuse", "PhysicalMaterial": "base", "UnlitMaterial": "emissive"}


def slot_name(texture: str) -> str:
    return "BASECOLOR" if texture == "base" else texture.upper()


def texture_of(slots: tuple[str, ...], key: str):
    """The first URL or the mapping of the one texture in any of `slots`, "" without one."""
    def pick(item: dict):
        found = [t for t in item["textures"] if t["slot"] in slots]
        if len(found) != 1:
            return "" if not found else "several"
        value = found[0][key]
        return value[0] if isinstance(value, list) else value
    return pick


class Appearance(MeshModel):
    """Front and back material of one shape, the textures in their slots, and the alpha mode."""

    node = "Appearance"
    covers = ("alphaCutoff", "alphaMode", "backMaterial", "material", "texture")
    rules = {
        "alpha": Rule("12.4.2", "The Appearance's alphaMode, AUTO by default, and alphaCutoff, "
                      "0.5 by default, decide how the shape treats its alpha."),
        "front": Rule("12.2.2", "The material node gives the lighting model and its parameters; "
                      "an unauthored one has the node's default."),
        "back": Rule("12.4.2", "A backMaterial of the front material's class gives the back faces' "
                     "parameters, and only its number and colour fields may differ."),
        "no-back": Rule("12.4.2", "Without a backMaterial no second set of parameters exists."),
        "slot": Rule("12.2.4", "Each texture field of the material supplies the parameter it is "
                     "named for, and no other."),
        "mapping": Rule("12.2.4", "A texture's mapping field names the texture coordinates and "
                        "transform it uses."),
        "main-texture": Rule("12.2.5", "Appearance.texture takes the place of the material's main "
                             "colour texture when that is NULL, and is ignored otherwise."),
    }

    def configure(self, rng: random.Random) -> None:
        self.kind = rng.choice(tuple(SURFACES))
        self.front = self.surface(rng)
        self.back = self.surface(rng) if rng.random() < 0.5 else None
        self.slots = {s: rng.choice(("", "", "uv")) for s in SLOTS[self.kind] if rng.random() < 0.4}
        self.legacy = rng.random() < 0.5
        self.alpha = {}
        if rng.random() < 0.8:
            self.alpha["alphaMode"] = rng.choice(("AUTO", "OPAQUE", "MASK", "BLEND"))
        if rng.random() < 0.6:
            self.alpha["alphaCutoff"] = unit(rng)
        self.shape = "faces" if self.back is not None or self.slots else rng.choice(("Box", "faces"))

    def surface(self, rng: random.Random) -> dict:
        return {name: rgb(rng) if ftype == "SFColor" else unit(rng)
                for name, (_, ftype, _) in SURFACES[self.kind].items() if rng.random() < 0.6}

    def geometry_xml(self) -> str:
        return GEOMETRY[self.shape]

    def side(self, values: dict, field: str, define: bool) -> str:
        types = {name: ftype for name, (_, ftype, _) in SURFACES[self.kind].items()}
        maps = "".join(f' {s}TextureMapping="{m}"' for s, m in self.slots.items() if m)
        # A back material shares the front's texture nodes.
        tag = id_of(self)
        textures = "".join(
            (f'<ImageTexture DEF="{tag}_{s}" containerField="{s}Texture" url="&quot;{s}.png&quot;"/>'
             if define else f'<ImageTexture USE="{tag}_{s}" containerField="{s}Texture"/>')
            for s in self.slots)
        return (f'<{self.kind} containerField="{field}"{attributes(types, values)}{maps}>'
                f"{textures}</{self.kind}>")

    def xml(self, name: str) -> str:
        self.name = name
        return super().xml(name)

    def appearance_xml(self) -> str:
        back = self.side(self.back, "backMaterial", False) if self.back is not None else ""
        legacy = '<ImageTexture url="&quot;legacy.png&quot;"/>' if self.legacy else ""
        types = {"alphaMode": "SFString", "alphaCutoff": "SFFloat"}
        return (f"<Appearance{attributes(types, self.alpha)}>"
                f"{self.side(self.front, 'material', True)}{back}{legacy}</Appearance>")

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        add = p.checks.append
        add(Check("material.alphaMode", "SFString", exact(self.alpha.get("alphaMode", "AUTO")),
                  "alpha"))
        add(Check("material.alphaCutoff", "SFFloat", exact(self.alpha.get("alphaCutoff", 0.5)),
                  "alpha"))
        for prefix, values, rule in (("material", self.front, "front"),
                                     ("material.back", self.back, "back")):
            if values is None:
                add(Check(prefix, "SFString", None, "no-back"))
                continue
            add(Check(prefix + ".model", "SFString", exact(MODEL[self.kind]), rule))
            for name, (key, ftype, default) in SURFACES[self.kind].items():
                add(Check(f"{prefix}.{key}", ftype, exact(values.get(name, default)), rule))
        main = MAIN[self.kind]
        for s in SLOTS[self.kind]:
            # The record names one main colour slot in two ways.
            names = (slot_name(s), "BASECOLOR") if s == main else (slot_name(s),)
            if s in self.slots:
                add(Check(f"{s}Texture", "SFString", exact(f"{s}.png"), "slot",
                          texture_of(names, "url")))
                add(Check(f"{s}TextureMapping", "SFString", exact(self.slots[s]), "mapping",
                          texture_of(names, "mapping")))
            else:
                legacy = s == main and self.legacy
                add(Check(f"{s}Texture", "SFString", exact("legacy.png" if legacy else ""),
                          "main-texture" if s == main else "slot", texture_of(names, "url")))
        return p


def id_of(model: Appearance) -> str:
    return "T_" + model.name


TWO_SIDED = {
    "ambientIntensity": ("ambientIntensity", "SFFloat", 0.2),
    "diffuseColor": ("diffuse", "SFColor", (0.8, 0.8, 0.8)),
    "emissiveColor": ("emissive", "SFColor", (0.0, 0.0, 0.0)),
    "shininess": ("shininess", "SFFloat", 0.2),
    "specularColor": ("specular", "SFColor", (0.0, 0.0, 0.0)),
    "transparency": ("transparency", "SFFloat", 0.0),
}


class TwoSidedMaterial(MeshModel):
    """Front parameters, and back parameters that count only when asked for."""

    node = "TwoSidedMaterial"
    covers = ("separateBackColor", *TWO_SIDED, *("back" + n[0].upper() + n[1:] for n in TWO_SIDED))
    rules = {
        "front": Rule("12.4.9", "The unprefixed fields light the front faces by the Phong "
                      "model; an unauthored one has the node's default."),
        "back": Rule("12.4.9", "With separateBackColor TRUE the back-prefixed fields light the "
                     "back faces."),
        "same": Rule("12.4.9", "With separateBackColor FALSE, the default, the back-prefixed "
                     "fields are not used."),
    }

    def configure(self, rng: random.Random) -> None:
        def side() -> dict:
            return {n: rgb(rng) if t == "SFColor" else unit(rng)
                    for n, (_, t, _) in TWO_SIDED.items() if rng.random() < 0.6}

        self.front, self.back = side(), side()
        self.separate = rng.choice((None, False, True, True))

    def geometry_xml(self) -> str:
        return GEOMETRY["faces"]

    def appearance_xml(self) -> str:
        types = {n: t for n, (_, t, _) in TWO_SIDED.items()}
        types |= {"back" + n[0].upper() + n[1:]: t for n, t in types.items()}
        types["separateBackColor"] = "SFBool"
        values = self.front | {"back" + n[0].upper() + n[1:]: v for n, v in self.back.items()}
        if self.separate is not None:
            values["separateBackColor"] = self.separate
        return f"<Appearance><TwoSidedMaterial{attributes(types, values)}/></Appearance>"

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        sides = [("material", self.front, "front")]
        if self.separate:
            sides.append(("material.back", self.back, "back"))
        else:
            p.checks.append(Check("material.back", "SFString", None, "same"))
        for prefix, values, rule in sides:
            p.checks.append(Check(prefix + ".model", "SFString", exact("PHONG"), rule))
            for name, (key, ftype, default) in TWO_SIDED.items():
                p.checks.append(Check(f"{prefix}.{key}", ftype, exact(values.get(name, default)),
                                      rule))
        return p


MODELS = [LineProperties, PointProperties, FillProperties, AcousticProperties, Appearance,
          TwoSidedMaterial]
