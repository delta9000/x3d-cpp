"""Author shaders handed to a host (ISO/IEC 19775-1 clause 31 and Annex I).

An Appearance lists ComposedShader nodes in order of preference. The model
predicts which one runs, the source of each of its parts, and the value its
fields give the GLSL uniforms of the same names.
"""

from __future__ import annotations

import base64
import random
import urllib.parse

from .framework import Rule, encode, exact
from .geometry import Check, MeshModel, MeshPrediction, grid
from .shape import GEOMETRY

VERTEX = "#version 330 core\nin vec3 a; // {0} 100%\nvoid main() {{ gl_Position = vec4(a, 1.0); }}\n"
FRAGMENT = "#version 330 core\nout vec4 c; // {0} a&b\nvoid main() {{ if (1 < 2) c = vec4(1.0); }}\n"
# Table I.3: field type -> the type its elements have in GLSL, as the number of
# single-precision components, or "bool" or "int".
WIDTHS = {
    "SFFloat": 1, "SFDouble": 1, "SFTime": 1, "SFVec2f": 2, "SFVec3f": 3, "SFVec4f": 4,
    "SFVec3d": 3, "SFVec4d": 4, "SFRotation": 4, "SFColor": 3, "SFColorRGBA": 4,
    "SFMatrix3f": 9, "SFMatrix4f": 16, "SFBool": "bool", "SFInt32": "int",
}
PIXELS = {1: "0x{0:02X}", 2: "0x{0:02X}{1:02X}", 3: "0x{0:02X}{1:02X}{2:02X}",
          4: "0x{0:02X}{1:02X}{2:02X}{3:02X}"}
TEXTURES = {
    '<PixelTexture image="1 1 3 255"/>': "INLINE",
    '<PixelTexture3D image="3 1 1 1 255"/>': "TEX3D",
    "<ComposedCubeMapTexture/>": "CUBE",
}


def element(rng: random.Random, sf: str):
    """One value of a type: the XML text and the numbers a uniform holds."""
    width = WIDTHS[sf]
    if width == "bool":
        value = rng.random() < 0.5
        return encode("SFBool", value), value
    if width == "int":
        value = rng.randint(-99, 99)
        return str(value), value
    if sf == "SFRotation":
        value = (*rng.choice(((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.6, 0.0, 0.8))), grid(rng, 0, 12, 4))
    elif sf.startswith("SFColor"):
        value = tuple(grid(rng, 0, 16, 16) for _ in range(width))
    else:
        value = tuple(grid(rng, -64, 64, 8) for _ in range(width))
    return " ".join(str(c) for c in value), value[0] if width == 1 else value


def image(rng: random.Random):
    """An SFImage as XML text and as Table I.3's int array."""
    width, height, components = rng.randint(1, 3), rng.randint(1, 2), rng.randint(1, 4)
    ints, words = [width, height, components], [str(width), str(height), str(components)]
    for _ in range(width * height):
        # The first component stays below 128, so the packed pixel is a positive int.
        channels = [rng.randrange(128), *(rng.randrange(256) for _ in range(components - 1))]
        words.append(PIXELS[components].format(*channels))
        ints.append(int(words[-1], 16))
    return " ".join(words), ints


class ComposedShader(MeshModel):
    node = "ComposedShader"
    covers = ("field", "language", "parts")
    also_covers = {"ShaderPart": ("sourceCode", "type", "url")}
    rules = {
        "selected": Rule("31.2.2.3", "The first listed shader whose language the browser supports "
                         "runs, and a shader in another language is passed over."),
        "none": Rule("31.2.2.6", "With no usable shader the shape keeps its default rendering."),
        "source": Rule("31.4.7", "Each part's source, inline or from its url, is the program for "
                       "the stage its type names."),
        "uniform": Rule("31.2.2.5", "A field's current value goes to the uniform of its name in "
                        "the form Table I.3 gives its type; doubles and times become single "
                        "precision and a rotation four floats."),
        "array": Rule("31.2.2.5", "A field of many values goes to a uniform array holding them in "
                      "order (Table I.3)."),
        "image": Rule("31.2.2.5", "An SFImage goes to an int array (Table I.3) holding its width, "
                      "height, component count and one packed integer per pixel, as the field "
                      "is written (5.3.6).", "reading"),
        "sampler": Rule("31.2.2.5", "A texture node in a field goes to a sampler for its kind of "
                        "texture (Table I.2)."),
    }

    def configure(self, rng: random.Random) -> None:
        self.languages = [rng.choice(("GLSL", "GLSL", "CG", "HLSL"))
                          for _ in range(rng.randint(1, 3))]
        self.forms = [(rng.randrange(3), rng.randrange(3)) for _ in self.languages]
        self.fields = [self.field(rng) for _ in range(rng.randint(1, 4))]

    def field(self, rng: random.Random) -> tuple:
        """(type, XML after the name, kind, expected)."""
        kind = rng.choice(("uniform", "uniform", "array", "array", "image", "sampler"))
        if kind == "sampler":
            many = rng.random() < 0.5
            nodes = [rng.choice(tuple(TEXTURES)) for _ in range(rng.randint(1, 3) if many else 1)]
            return ("MFNode" if many else "SFNode", f">{''.join(nodes)}</field>", kind,
                    [TEXTURES[n] for n in nodes])
        if kind == "image":
            text, value = image(rng)
            return "SFImage", f' value="{text}"/>', kind, value
        sf = rng.choice(tuple(WIDTHS))
        if kind == "uniform":
            text, value = element(rng, sf)
            return sf, f' value="{text}"/>', kind, (sf, value)
        drawn = [element(rng, sf) for _ in range(rng.randint(1, 3))]
        joined = ", ".join(t for t, _ in drawn)
        return "MF" + sf[2:], f' value="{joined}"/>', kind, (sf, [v for _, v in drawn])

    @staticmethod
    def part(kind: str, source: str, form: int) -> str:
        if form == 0:
            return f'<ShaderPart type="{kind}"><![CDATA[{source}]]></ShaderPart>'
        data = ("data:text/plain;base64," + base64.b64encode(source.encode()).decode() if form == 1
                else "data:text/plain," + urllib.parse.quote(source))
        return f"<ShaderPart type=\"{kind}\" url='\"{data}\"'/>"

    def geometry_xml(self) -> str:
        return GEOMETRY["faces"]

    def appearance_xml(self) -> str:
        fields = "".join(f'<field name="f{i}" type="{t}" accessType="inputOutput"{rest}'
                         for i, (t, rest, _, _) in enumerate(self.fields))
        shaders = "".join(
            f'<ComposedShader language="{language}">{fields}'
            f"{self.part('VERTEX', VERTEX.format(i), a)}{self.part('FRAGMENT', FRAGMENT.format(i), b)}"
            "</ComposedShader>"
            for i, (language, (a, b)) in enumerate(zip(self.languages, self.forms)))
        return f"<Appearance><Material/>{shaders}</Appearance>"

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        add = p.checks.append
        if "GLSL" not in self.languages:
            add(Check("program", "SFString", None, "none"))
            return p
        chosen = self.languages.index("GLSL")
        # The part sources carry the shader's place in the list.
        add(Check("program", "SFInt32", exact(chosen), "selected",
                  lambda item: int(item["program"]["stages"]["VERTEX"].split("// ")[1].split()[0])))
        add(Check("program.stages.VERTEX", "SFString", exact(VERTEX.format(chosen)), "source"))
        add(Check("program.stages.FRAGMENT", "SFString", exact(FRAGMENT.format(chosen)), "source"))
        for i, (_, _, kind, value) in enumerate(self.fields):
            at = f"program.fields.f{i}"
            if kind == "sampler":
                add(Check(at + ".textures", "MFString", exact(value), kind))
            elif kind == "image":
                add(Check(at + ".elements", "MFInt32", exact(value), kind))
            else:
                sf, values = value
                slot = ".value" if kind == "uniform" else ".elements"
                width = WIDTHS[sf]
                many = kind == "array"
                if width in ("bool", "int"):
                    ftype = "Bool" if width == "bool" else "Int32"
                    add(Check(at + slot, ("MF" if many else "SF") + ftype, exact(values), kind))
                elif width == 1:
                    add(Check(at + slot, "MFFloat" if many else "SFFloat", exact(values), kind))
                elif many:
                    # One row of numbers per element, compared in order.
                    flat = [c for v in values for c in v]
                    add(Check(at + slot, "MFFloat", exact(flat), kind, joined(f"f{i}")))
                else:
                    add(Check(at + slot, "MFFloat", exact(list(values)), kind))
        return p


def joined(name: str):
    return lambda item: [c for v in item["program"]["fields"][name]["elements"] for c in v]


MODELS = [ComposedShader]
