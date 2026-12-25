"""ProgramShader source and fallback from ISO/IEC 19775-1 §§31.2 and 31.4.

Two programs independently source one vertex and one fragment program. Both
formats in ShaderProgram.url must produce the same fragment output. A third
program with invalid fragment source uses the material fallback.
"""

from __future__ import annotations

import base64
import random

from .framework import Rule
from .lighting import text
from .pixels import PixelModel
from .texture_formats import quad

VERT = """#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 modelViewMatrix;
uniform mat4 projectionMatrix;
void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(aPos, 1.0); }
"""
FRAG = """#version 330 core
uniform vec3 uTint;
uniform sampler2D uSample;
out vec4 FragColor;
void main() { FragColor = vec4(uTint * texture(uSample, vec2(0.5)).rgb, 1.0); }
"""
INVALID = """#version 330 core
out vec4 FragColor;
void main() { FragColor = ; }
"""


def inline(source: str) -> str:
    return "data:text/plain;base64," + base64.b64encode(source.encode("ascii")).decode("ascii")


class ShaderProgramSources(PixelModel):
    covers = {
        "ProgramShader": ("language", "programs"),
        "ShaderProgram": ("field", "type", "url"),
        "Appearance": ("texture",),
        "PixelTexture": ("image",),
    }
    rules = {
        "language": Rule("31.2.4.3", "The renderer executes a shader in a listed language, GLSL."),
        "stages": Rule("31.4.6", "ProgramShader composes independently supplied stage programs."),
        "inline": Rule("31.4.8", "A ShaderProgram URL may provide inline shader source."),
        "external": Rule("31.4.8", "A ShaderProgram URL may identify an external source file."),
        "unshaded": Rule("31.2.3.2", "A supplied fragment shader provides its own lighting and colour."),
        "fallback": Rule("31.2.2.6", "An invalid shader falls back to default rendering."),
        "uniform-name": Rule("31.2.2.5", "The custom object field supplies the identically named uniform."),
        "texture-mapping": Rule("18.2.5", "The shader samples its input texture without applying "
                                "the Appearance texture by fixed-function mapping."),
    }

    def configure(self, rng: random.Random) -> None:
        self.tint = tuple(rng.sample((0.125, 0.375, 0.625, 0.875, 1.0), 3))
        self.material_rgb = tuple(rng.sample((0.0, 0.25, 0.5, 0.75), 3))

    def files(self) -> dict[str, bytes]:
        return {"stage.vert": VERT.encode("ascii"), "stage.frag": FRAG.encode("ascii")}

    def scene(self) -> str:
        def program(vertex: str, fragment: str) -> str:
            return (
                f'<Appearance><Material emissiveColor="{text(self.material_rgb)}" '
                'diffuseColor="0 0 0"/><PixelTexture image="1 1 3 0xFF7080"/>'
                '<ProgramShader language="GLSL">'
                f'<ShaderProgram containerField="programs" type="VERTEX" url=\'"{vertex}"\'/>'
                f'<ShaderProgram containerField="programs" type="FRAGMENT" url=\'"{fragment}"\'>'
                f'<field name="uTint" type="SFColor" accessType="inputOutput" value="{text(self.tint)}"/>'
                '<field name="uSample" type="SFNode" accessType="inputOutput">'
                '<PixelTexture image="1 1 3 0xFF00FF"/></field>'
                '</ShaderProgram></ProgramShader></Appearance>'
            )
        return (
            '<X3D profile="Full" version="4.0"><Scene>'
            '<OrthoViewpoint position="0 0 10" fieldOfView="-1 -1 1 1"/>'
            '<NavigationInfo headlight="false"/>'
            + quad(-0.95, -0.38, program("stage.vert", inline(FRAG)))
            + quad(-0.27, 0.27, program(inline(VERT), "stage.frag"))
            + quad(0.38, 0.95, program("stage.vert", inline(INVALID)))
            + '</Scene></X3D>'
        )

    def pixels(self) -> list[tuple[int, int]]:
        return [(10, 31), (32, 31), (53, 31)]

    def colour(self, x: int, y: int, broken: str | None = None):
        if x == 53:
            return (0.0, 0.0, 0.0) if broken == "fallback" else self.material_rgb
        if broken in ("language", "stages") or (broken == "inline" and x == 10) or (broken == "external" and x == 32):
            return self.material_rgb
        rgb = (self.tint[0], 0.0, self.tint[2])
        if broken == "unshaded":
            return tuple(s * m for s, m in zip(rgb, self.material_rgb))
        if broken == "uniform-name":
            return (0.0, 0.0, 0.0)
        if broken == "texture-mapping":
            return tuple(s * sample / 255 for s, sample in zip(rgb, (255, 112, 128)))
        return rgb


MODELS = [ShaderProgramSources]
