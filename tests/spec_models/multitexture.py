"""MultiTexture blending (ISO/IEC 19775-1 18.4.3): every mode, source and function.

A quad with one to three stages, seen from the front. Each stage is a one-texel
PixelTexture, so a stage has one colour all over the quad. The light has
intensity 0 and ambientIntensity 1 and the material ambientIntensity 1, so the
quad shows the diffuse parameter, which is what the last stage gives. Half of
the scenes blend it over the background by its alpha.
"""

from __future__ import annotations

import copy
import math
import random

from .framework import Rule
from .lighting import colour, g, text
from .pixels import SIZE, PixelModel
from .texture_descriptors import quad, scene
from .texturing import Texture

OPEN = math.nan          # a component the clause gives no value
LEVELS = (32, 64, 96, 128, 160, 192, 224)
MODES = ("MODULATE", "REPLACE", "MODULATE2X", "MODULATE4X", "ADD", "ADDSIGNED", "ADDSIGNED2X",
         "SUBTRACT", "ADDSMOOTH", "BLENDDIFFUSEALPHA", "BLENDTEXTUREALPHA", "BLENDFACTORALPHA",
         "BLENDCURRENTALPHA", "MODULATEALPHA_ADDCOLOR", "MODULATEINVALPHA_ADDCOLOR",
         "MODULATEINVCOLOR_ADDALPHA", "OFF", "SELECTARG1", "SELECTARG2", "DOTPRODUCT3")
# Modes that name one operation for each component; the others define no alpha.
PER_COMPONENT = MODES[:13] + ("OFF", "SELECTARG1", "SELECTARG2")
SOURCES = ("", "DIFFUSE", "SPECULAR", "FACTOR")
FUNCTIONS = ("", "COMPLEMENT", "ALPHAREPLICATE")

STATEMENTS = {
    "MODULATE": "Arg1 x Arg2.",
    "REPLACE": "The texture colour replaces the current one: the example under the field gives "
               "Arg1.alpha for it, the table's formula column Arg2.",
    "MODULATE2X": "2 x Arg1 x Arg2.",
    "MODULATE4X": "4 x Arg1 x Arg2.",
    "ADD": "Arg1 + Arg2.",
    "ADDSIGNED": "Arg1 + Arg2 - 0.5.",
    "ADDSIGNED2X": "2 x (Arg1 + Arg2 - 0.5).",
    "SUBTRACT": "Arg1 - Arg2, the texture colour less the current one.",
    "ADDSMOOTH": "Arg1 + Arg2 - Arg1 x Arg2.",
    "BLENDDIFFUSEALPHA": "Arg1 and Arg2 mixed by the alpha of the diffuse colour.",
    "BLENDTEXTUREALPHA": "Arg1 and Arg2 mixed by the alpha of the stage's texture.",
    "BLENDFACTORALPHA": "Arg1 and Arg2 mixed by MultiTexture.alpha.",
    "BLENDCURRENTALPHA": "Arg1 and Arg2 mixed by the alpha of the previous stage.",
    "MODULATEALPHA_ADDCOLOR": "Arg1.RGB + Arg1.A x Arg2.RGB.",
    "MODULATEINVALPHA_ADDCOLOR": "(1 - Arg1.A) x Arg2.RGB + Arg1.RGB.",
    "MODULATEINVCOLOR_ADDALPHA": "(1 - Arg1.RGB) x Arg2.RGB + Arg1.A.",
    "OFF": "The stage is off: the current colour passes through it.",
    "SELECTARG1": "Arg1.",
    "SELECTARG2": "Arg2.",
    "DOTPRODUCT3": "The dot product of the two colours, each component scaled to -1..1.",
}
READINGS = ("REPLACE", "OFF")


def rule_of(mode: str) -> str:
    return "mode-" + mode.lower().replace("_", "-")


def combine(mode: str, one, two, current, alphas):
    """Arg1 and Arg2 (RGBA) under a mode, not clamped; OPEN where 18.4.3 gives no value."""
    def each(f):
        return tuple(f(a, b) for a, b in zip(one, two))

    if mode == "OFF":
        return current
    if mode in ("REPLACE", "SELECTARG1"):
        return one
    if mode == "SELECTARG2":
        return two
    if mode in ("MODULATE", "MODULATE2X", "MODULATE4X"):
        times = {"MODULATE": 1, "MODULATE2X": 2, "MODULATE4X": 4}[mode]
        return each(lambda a, b: times * a * b)
    if mode == "ADD":
        return each(lambda a, b: a + b)
    if mode == "ADDSIGNED":
        return each(lambda a, b: a + b - 0.5)
    if mode == "ADDSIGNED2X":
        return each(lambda a, b: 2 * (a + b - 0.5))
    if mode == "SUBTRACT":
        return each(lambda a, b: a - b)
    if mode == "ADDSMOOTH":
        return each(lambda a, b: a + b - a * b)
    if mode in alphas:
        k = alphas[mode]
        return each(lambda a, b: a * k + b * (1 - k))
    if mode == "DOTPRODUCT3":
        return (sum((2 * a - 1) * (2 * b - 1) for a, b in zip(one[:3], two[:3])),) * 4
    if mode == "MODULATEALPHA_ADDCOLOR":
        rgb = (a + one[3] * b for a, b in zip(one[:3], two[:3]))
    elif mode == "MODULATEINVALPHA_ADDCOLOR":
        rgb = ((1 - one[3]) * b + a for a, b in zip(one[:3], two[:3]))
    else:
        rgb = ((1 - a) * b + one[3] for a, b in zip(one[:3], two[:3]))
    return (*rgb, OPEN)


def saturate(rgba):
    return tuple(c if math.isnan(c) else min(1.0, max(0.0, c)) for c in rgba)


class MultiTextureBlending(PixelModel):
    """The colour and alpha that MultiTexture stages leave of a diffuse colour."""

    covers = {"MultiTexture": ("alpha", "color", "function", "mode", "source", "texture")}
    rules = {rule_of(m): Rule("18.4.3", f"{m}: {STATEMENTS[m]}",
                              "reading" if m in READINGS else "determined") for m in MODES}
    rules |= {
        "separate-alpha": Rule(
            "18.4.3", "A mode value of two names separated by a comma gives the colour "
            "operation, then the alpha operation."),
        "default-mode": Rule("18.4.3", "A stage without a mode value uses MODULATE."),
        "first-argument": Rule(
            "18.4.3", "Arg2 comes from the source field and by default from the previous stage, "
            "so Arg1 is the colour of the stage's texture."),
        "source-diffuse": Rule("18.4.3", "Source DIFFUSE makes Arg2 the diffuse colour."),
        "source-specular": Rule("18.4.3", "Source SPECULAR makes Arg2 the specular colour."),
        "source-factor": Rule(
            "18.4.3", "Source FACTOR makes Arg2 the color and alpha fields of the MultiTexture; "
            "Table 18.4 words it as the factor from the texture.", "reading"),
        "source-default": Rule(
            "18.4.3", "A stage without a source value takes Arg2 from the previous stage."),
        "function-complement": Rule(
            "18.4.3", "COMPLEMENT turns the colour x that the mode gives into 1 - x."),
        "function-alphareplicate": Rule(
            "18.4.3", "ALPHAREPLICATE copies the alpha that the mode gives to the colour."),
        "function-default": Rule(
            "18.4.3", "A stage without a function value applies none."),
    }

    def configure(self, rng: random.Random) -> None:
        self.background = colour(rng, 0.0, 1.0)
        self.diffuse = colour(rng, 0.25, 0.875)
        self.specular = colour(rng, 0.125, 1.0)
        # No quarters: they blend 8-bit colours to exact half steps, which round either way.
        self.transparency = rng.choice((0.0, 0.2, 0.45, 0.7))
        self.factor = colour(rng, 0.125, 0.875) if rng.random() < 0.8 else None
        self.alpha = g(rng, 0.125, 0.875) if rng.random() < 0.8 else None
        self.blend = rng.random() < 0.5
        count = rng.choice((1, 2, 2, 3))
        self.images = [tuple(rng.choice(LEVELS) for _ in range(rng.choice((3, 4, 4))))
                       for _ in range(count)]
        # Lists may stop short of the last stage.
        self.modes, self.sources, self.functions = [], [], []
        for _ in range(rng.choice((count, count, count, count - 1))):
            mode = rng.choice(MODES)
            if rng.random() < 0.2:
                mode = f"{rng.choice(MODES)},{rng.choice(PER_COMPONENT)}"
            self.modes.append(mode)
        if rng.random() < 0.5:
            self.sources = [rng.choice(SOURCES) for _ in range(rng.randint(1, count))]
        if rng.random() < 0.4:
            self.functions = [rng.choice(FUNCTIONS) for _ in range(rng.randint(1, count))]

    def scene(self) -> str:
        def strings(name, values):
            return f" {name}='{' '.join(chr(34) + v + chr(34) for v in values)}'" if values else ""

        attrs = (strings("mode", self.modes) + strings("source", self.sources)
                 + strings("function", self.functions))
        if self.factor is not None:
            attrs += f' color="{text(self.factor)}"'
        if self.alpha is not None:
            attrs += f' alpha="{self.alpha}"'
        stages = "".join(Texture(1, 1, len(p), (p,)).element("texture") for p in self.images)
        appearance = (f'<Material diffuseColor="{text(self.diffuse)}" ambientIntensity="1" '
                      f'specularColor="{text(self.specular)}" transparency="{self.transparency}"/>'
                      f"<MultiTexture{attrs}>{stages}</MultiTexture>")
        shape = quad(appearance).replace(
            "<Appearance>", f'<Appearance alphaMode="{"BLEND" if self.blend else "OPAQUE"}">')
        light = '<DirectionalLight intensity="0" ambientIntensity="1"/>'
        return scene(light + shape).replace('skyColor="0 0 0"',
                                            f'skyColor="{text(self.background)}"')

    def pixels(self) -> list[tuple[int, int]]:
        return [(SIZE // 2, SIZE // 2)]

    def simpler(self) -> list[MultiTextureBlending]:
        out = []
        for attr, value in (("images", self.images[:-1]), ("functions", self.functions[:-1]),
                            ("sources", self.sources[:-1]), ("modes", self.modes[:-1]),
                            ("blend", False), ("transparency", 0.0)):
            if value != getattr(self, attr) and (attr != "images" or value):
                other = copy.copy(self)
                setattr(other, attr, value)
                n = len(other.images)
                other.modes, other.sources, other.functions = (
                    other.modes[:n], other.sources[:n], other.functions[:n])
                out.append(other)
        return out

    def stages(self, clamp: bool, broken: str | None):
        diffuse = (*self.diffuse, 1.0 - self.transparency)
        factor = (*(self.factor or (1.0, 1.0, 1.0)), 1.0 if self.alpha is None else self.alpha)
        current = diffuse
        for i, image in enumerate(self.images):
            texel = tuple(c / 255 for c in image) + ((1.0,) if len(image) == 3 else ())
            mode = self.modes[i] if i < len(self.modes) else "MODULATE"
            if i >= len(self.modes) and broken == "default-mode":
                mode = "REPLACE"
            rgb_mode, _, alpha_mode = mode.partition(",")
            if broken == "separate-alpha" or not alpha_mode:
                alpha_mode = rgb_mode
            swap = {rule_of(m): m for m in (rgb_mode, alpha_mode)}.get(broken)
            if swap is not None:
                other = "ADD" if swap in ("MODULATE", "DOTPRODUCT3") else "MODULATE"
                rgb_mode, alpha_mode = (other if m == swap else m for m in (rgb_mode, alpha_mode))
            source = self.sources[i] if i < len(self.sources) else ""
            if i >= len(self.sources) and broken == "source-default":
                source = "DIFFUSE"
            if source and broken == "source-" + source.lower():
                source = ""
            one = texel
            two = {"": current, "DIFFUSE": diffuse, "SPECULAR": (*self.specular, OPEN),
                   "FACTOR": factor}[source]
            if broken == "first-argument":
                one, two = two, one
            alphas = {"BLENDDIFFUSEALPHA": diffuse[3], "BLENDTEXTUREALPHA": texel[3],
                      "BLENDFACTORALPHA": factor[3], "BLENDCURRENTALPHA": current[3]}
            result = (*combine(rgb_mode, one, two, current, alphas)[:3],
                      combine(alpha_mode, one, two, current, alphas)[3])
            function = self.functions[i] if i < len(self.functions) else ""
            if i >= len(self.functions) and broken == "function-default":
                function = "COMPLEMENT"
            if function and broken == "function-" + function.lower():
                function = ""
            if clamp:
                result = saturate(result)
            if function == "COMPLEMENT":        # the clause does not say whether of alpha too
                result = (*(1 - c for c in result[:3]), OPEN)
            elif function == "ALPHAREPLICATE":
                result = (result[3],) * 4
            current = result
        return saturate(current)

    def colour(self, x: int, y: int, broken: str | None = None):
        # The clause does not say that a stage's result saturates before the next.
        found, unclamped = self.stages(True, broken), self.stages(False, broken)
        shown = 4 if self.blend else 3
        if not all(abs(a - b) < 1e-6 for a, b in zip(found[:shown], unclamped[:shown])):
            return None                         # NaN, or the two orders disagree
        if not self.blend:
            return found[:3]
        return tuple(found[3] * c + (1 - found[3]) * b for c, b in zip(found, self.background))


MODELS = [MultiTextureBlending]
