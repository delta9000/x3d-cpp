"""Physical lighting (§17.2.2.6) and PhysicalMaterial (§12.4.6).

A front-facing quad has +X and +Y as its texture tangents. Each material
texture is a one-texel image, so sampling is independent of filtering. The
perspective camera supplies the view ray at each sampled pixel centre.

For direct light, read X3D's BRDF inputs with the height-correlated Smith visibility
and Schlick Fresnel of glTF 2.0 Appendix B. X3D's diffuse input carries the
dielectric's 0.96 normal-incidence attenuation. Multiply it by the remaining
view-dependent Schlick factor. Follow §17.2.2.6 to occlude reflected light and
add emission, using the glTF sRGB workflow at the reference renderer boundary.
"""

from __future__ import annotations

import copy
import math
import random

from . import x3dmath as xm
from .framework import Rule
from .lighting import colour, g, text
from .pixels import SIZE, PixelModel
from .texturing import Texture

WHITE = (1.0, 1.0, 1.0, 1.0)
FORWARD = (0.0, 0.0, 1.0)
FOV = 0.75
CAMERA_Z = 4.0


def texel(rng: random.Random) -> tuple[int, int, int, int]:
    r, g, b = (rng.choice((64, 128, 192, 255)) for _ in range(3))
    return (r, g, b, rng.choice((0, 64, 128, 192, 255)))


def rgba(pixel):
    return WHITE if pixel is None else tuple(byte / 255 for byte in pixel)


def decode_srgb(channel):
    return channel / 12.92 if channel <= 0.04045 else ((channel + 0.055) / 1.055) ** 2.4


def encode_srgb(channel):
    return 12.92 * channel if channel <= 0.0031308 else 1.055 * channel ** (1 / 2.4) - 0.055


def physical_light(base, metallic, roughness, normal, light, view, *, broken=None):
    """The direct reflected RGB for a white directional light of intensity 1."""
    nl = xm.dot(normal, light)
    nv = xm.dot(normal, view)
    if nl <= 0 or nv <= 0:
        return (0.0, 0.0, 0.0)

    half = xm.normalize(xm.add(light, view))
    nh = max(0.0, xm.dot(normal, half))
    vh = min(1.0, abs(xm.dot(view, half)))
    alpha = roughness if broken == "brdf" else roughness ** 2
    a2 = alpha ** 2
    distribution = a2 / (math.pi * (1 + nh ** 2 * (a2 - 1)) ** 2)
    visibility = 0.5 / (nl * math.sqrt(a2 + (1 - a2) * nv ** 2)
                        + nv * math.sqrt(a2 + (1 - a2) * nl ** 2))
    grazing = (1 - vh) ** 5

    def channel(c):
        diffuse_input = c * 0.96 * (1 - metallic)
        f0 = 0.04 * (1 - metallic) + c * metallic
        fresnel = f0 + (1 - f0) * grazing
        return nl * ((1 - grazing) * diffuse_input / math.pi
                     + fresnel * distribution * visibility)

    return tuple(channel(c) for c in base)


class PhysicallyLitFace(PixelModel):
    """Physical material inputs, mapped normals, emission and alpha."""

    covers = {
        "Appearance": ("alphaMode", "alphaCutoff", "texture"),
        "PhysicalMaterial": (
            "baseColor", "baseTexture", "metallic", "roughness", "metallicRoughnessTexture",
            "normalTexture", "normalScale", "occlusionTexture", "occlusionStrength",
            "emissiveColor", "emissiveTexture", "transparency",
        ),
    }
    rules = {
        "brdf": Rule("17.2.2.6", "The selected glTF BRDF uses squared perceptual roughness.",
                     "reading"),
        "base-colour": Rule("12.4.6", "The material base colour modulates the base texture."),
        "base-texture": Rule("17.2.2.6", "A material base texture takes precedence over Appearance.texture."),
        "base-fallback": Rule("17.2.2.6", "Appearance.texture supplies the absent material base texture."),
        "metallic": Rule("12.4.6", "The metallic field scales the blue texture sample."),
        "metallic-blue": Rule("12.4.6", "The metallic roughness texture supplies metallic in blue."),
        "roughness": Rule("12.4.6", "The roughness field scales the green texture sample."),
        "roughness-green": Rule("12.4.6", "The metallic roughness texture supplies roughness in green."),
        "normal": Rule("12.3.4", "The normal texture perturbs the normal along the texture tangents."),
        "normal-scale": Rule("12.3.4", "Normal scale multiplies the tangent X and Y before normalization."),
        "normal-alpha": Rule("12.3.4", "Normal texture alpha has no effect on lighting."),
        "occlusion-red": Rule("12.4.6", "Occlusion samples the red texture channel."),
        "occlusion-strength": Rule("17.2.2.3", "Occlusion strength interpolates between full and zero occlusion."),
        "occlusion-scope": Rule("17.2.2.6", "The occlusion function applies to the sum of light contributions.",
                                "reading"),
        "emissive": Rule("12.3.4", "The emissive texture modulates emissive RGB before adding it to lighting."),
        "emissive-alpha": Rule("12.3.4", "Emissive texture alpha has no effect on PhysicalMaterial."),
        "base-alpha": Rule("12.4.6", "Base texture alpha multiplies the material opacity."),
        "transparency": Rule("12.4.6", "Material opacity is one minus its transparency."),
        "opaque": Rule("12.4.2", "OPAQUE ignores the final alpha."),
        "mask-cutoff": Rule("12.4.2", "MASK discards pixels strictly below the chosen cutoff."),
        "mask-opacity": Rule("12.4.2", "Surviving MASK pixels are fully opaque."),
        "blend": Rule("12.4.2", "BLEND mixes the fragment colour in proportion to the final alpha."),
    }

    def configure(self, rng: random.Random) -> None:
        self.background = colour(rng, 0.0, 0.25)
        self.base = colour(rng, 0.25, 0.875)
        self.emissive = colour(rng, 0.25, 0.5)
        self.metallic = g(rng, 0.125, 0.875)
        self.roughness = g(rng, 0.75, 1.0)
        self.occlusion_strength = g(rng, 0.25, 0.75)
        self.normal_scale = rng.choice((0.25, 0.5, 1.0, 1.5))
        self.transparency = rng.choice((0.0, 0.125, 0.25, 0.5, 0.75))
        self.mode = rng.choice(("OPAQUE", "MASK", "BLEND", "MASK", "BLEND", "AUTO"))
        self.cutoff = rng.choice((0.25, 0.5, 0.75))
        self.light = rng.choice((FORWARD, (0.5, 0.125, 1.0), (-0.25, 0.5, 1.0)))
        if rng.random() < 0.25:
            self.light = None
        self.base_texture = texel(rng) if rng.random() < 0.65 else None
        self.appearance_texture = texel(rng) if rng.random() < 0.5 else None
        self.emissive_texture = texel(rng) if rng.random() < 0.75 else None
        if not self.light:
            self.material_texture = self.normal_texture = self.occlusion_texture = None
        else:
            self.material_texture = None
            if rng.random() < 0.75:
                red, _, blue, alpha = texel(rng)
                self.material_texture = (red, rng.choice((192, 255)), blue, alpha)
            self.occlusion_texture = texel(rng) if rng.random() < 0.6 else None
            self.normal_texture = rng.choice((None, (223, 165, 235, 64), (76, 219, 221, 128)))

    def scene(self) -> str:
        def texture(field, pixel):
            return "" if pixel is None else Texture(1, 1, 4, (pixel,)).element(field)

        material_textures = "".join(texture(name, pixel) for name, pixel in (
            ("baseTexture", self.base_texture), ("metallicRoughnessTexture", self.material_texture),
            ("normalTexture", self.normal_texture), ("occlusionTexture", self.occlusion_texture),
            ("emissiveTexture", self.emissive_texture),
        ))
        light = (f'<DirectionalLight direction="{text(xm.scale(self.light, -1))}"/>'
                 if self.light is not None else "")
        return f"""<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo headlight="false"/>
  <Viewpoint position="0 0 {CAMERA_Z}" fieldOfView="{FOV}"/>
  <Background skyColor="{text(self.background)}"/>
  {light}
  <Shape>
    <Appearance alphaMode="{self.mode}" alphaCutoff="{self.cutoff}">
      {texture("texture", self.appearance_texture)}
      <PhysicalMaterial baseColor="{text(self.base)}" metallic="{self.metallic}"
          roughness="{self.roughness}" normalScale="{self.normal_scale}"
          occlusionStrength="{self.occlusion_strength}" emissiveColor="{text(self.emissive)}"
          transparency="{self.transparency}">{material_textures}</PhysicalMaterial>
    </Appearance>
    <IndexedFaceSet coordIndex="0 1 2 3 -1">
      <Coordinate point="-2 -2 0  2 -2 0  2 2 0  -2 2 0"/>
      <TextureCoordinate point="0 0  1 0  1 1  0 1"/>
    </IndexedFaceSet>
  </Shape>
</Scene></X3D>
"""

    def pixels(self) -> list[tuple[int, int]]:
        return [(x, y) for y in (8, 24, 32, 40, 56) for x in (8, 24, 32, 40, 56)]

    def simpler(self) -> list[PhysicallyLitFace]:
        variants = []
        for attr in ("normal_texture", "occlusion_texture", "material_texture", "emissive_texture",
                     "base_texture", "appearance_texture", "light"):
            if getattr(self, attr) is not None:
                candidate = copy.copy(self)
                setattr(candidate, attr, None)
                variants.append(candidate)
        return variants

    def colour(self, x, y, broken=None):
        texture = self.base_texture or self.appearance_texture
        if broken == "base-texture" and self.appearance_texture is not None:
            texture = self.appearance_texture
        if broken == "base-fallback" and self.base_texture is None:
            texture = None
        base_sample = rgba(texture)
        base_factor = (1.0, 1.0, 1.0) if broken == "base-colour" else self.base
        base = tuple(a * decode_srgb(b) for a, b in zip(base_factor, base_sample))
        alpha = ((1.0 if broken == "base-alpha" else base_sample[3])
                 * (1.0 if broken == "transparency" else 1.0 - self.transparency))
        if self.mode == "AUTO" and alpha < 1.0:
            return None
        if self.mode == "OPAQUE" and broken != "opaque":
            alpha = 1.0
        elif self.mode == "MASK":
            cutoff = 0.5 if broken == "mask-cutoff" else self.cutoff
            if alpha < cutoff:
                return self.background
            if broken != "mask-opacity":
                alpha = 1.0
        elif self.mode == "BLEND" and broken == "blend":
            alpha = 1.0

        luminance = self.shade(x, y, base, broken)
        emissive_sample = rgba(self.emissive_texture)
        if broken == "emissive":
            emissive_sample = WHITE
        emission = tuple(a * decode_srgb(b) for a, b in zip(self.emissive, emissive_sample))
        if broken == "emissive-alpha":
            emission = xm.scale(emission, emissive_sample[3])
        return tuple(alpha * encode_srgb(e + lit) + (1 - alpha) * bg
                     for e, lit, bg in zip(emission, luminance, self.background))

    def shade(self, x, y, base, broken):
        if self.light is None:
            return (0.0, 0.0, 0.0)
        mr = rgba(self.material_texture)
        metal_sample = mr[1] if broken == "metallic-blue" else mr[2]
        rough_sample = mr[0] if broken == "roughness-green" else mr[1]
        metallic = (1.0 if broken == "metallic" else self.metallic) * metal_sample
        roughness = (1.0 if broken == "roughness" else self.roughness) * rough_sample
        normal = FORWARD
        if self.normal_texture is not None and broken != "normal":
            r, g, b, a = rgba(self.normal_texture)
            scale = 1.0 if broken == "normal-scale" else self.normal_scale
            if broken == "normal-alpha":
                scale *= a
            normal = xm.normalize(((2 * r - 1) * scale, (2 * g - 1) * scale, 2 * b - 1))

        tan_fov = math.tan(FOV / 2)
        view = xm.normalize(((1 - 2 * (x + 0.5) / SIZE) * tan_fov,
                             (2 * (y + 0.5) / SIZE - 1) * tan_fov, 1))
        direct = physical_light(base, metallic, roughness, normal, xm.normalize(self.light), view,
                                broken=broken)
        occlusion = rgba(self.occlusion_texture)[1 if broken == "occlusion-red" else 0]
        strength = 1.0 if broken == "occlusion-strength" else self.occlusion_strength
        if broken == "occlusion-scope":
            return direct
        return xm.scale(direct, 1 - strength * (1 - occlusion))


MODELS = [PhysicallyLitFace]
