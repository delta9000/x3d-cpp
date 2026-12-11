"""Hard shadows at two points with known paths to the light (§17.2.2.8).

The receiver lies in z=0. Its origin and the light form a 3-4-5 triangle,
with a small box halfway along the hypotenuse. The second point is the
light's foot on the plane. Neither camera ray hits the box. At the foot,
the light ray is vertical for a positional light and parallel to the
hypotenuse for a directional light, clearing the box in either case.
"""

import random

from .framework import Rule
from .pixels import PixelModel

ORIGIN = (31, 31)


class ShadowedFace(PixelModel):
    covers = {
        "DirectionalLight": ("shadows", "shadowIntensity"),
        "PointLight": ("shadows", "shadowIntensity"),
        "SpotLight": ("shadows", "shadowIntensity"),
        "Shape": ("castShadow",),
    }
    rules = {
        "clear": Rule("17.2.2.8", "An unobstructed path gives the whole light contribution."),
        "full": Rule("17.2.2.8", "At shadowIntensity 1 an obstructed light contributes zero."),
        "half": Rule("17.3.1", "At shadowIntensity 0.5 an obstructed light contributes half."),
        "zero": Rule("17.3.1", "At shadowIntensity 0 an obstruction has no effect."),
        "disabled": Rule("17.3.1", "A light with shadows FALSE ignores the blocker."),
        "no-cast": Rule("12.3.5", "A Shape with castShadow FALSE cannot obstruct the light."),
        "independent": Rule("17.2.2.5", "Emission and the second light survive full shadow."),
        "scope": Rule("17.2.1.2", "Only placements in the light's scope cast into its map.",
                      "reading"),
        "blend": Rule("17.2.2.8", "Blended shapes leave the shadow map untouched.", "reading"),
        "mask": Rule("12.4.2", "A discarded MASK fragment leaves no shadow depth.", "reading"),
        "outside": Rule("17.2.2.8", "A receiver before the shadow near plane is unshadowed.",
                        "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.kind = rng.choice(("DirectionalLight", "PointLight", "SpotLight"))
        cases = ("full", "half", "zero", "disabled", "no-cast", "independent",
                 "scope", "blend", "mask")
        if self.kind != "DirectionalLight":
            cases += ("outside",)
        self.case = rng.choice(cases)
        offset, self.z = rng.choice(((3, 4), (4, 3)))
        self.x, self.y = rng.choice(((offset, 0), (-offset, 0), (0, offset), (0, -offset)))
        self.receiver_casts = rng.choice(("true", "false"))

    def scene(self) -> str:
        x, y, z = self.x, self.y, self.z
        direction = f'direction="{-x} {-y} {-z}"'
        # ADR-0113 uses radius / 4096. With radius 32768 the near distance
        # is 8, beyond both samples, while the light still illuminates them.
        radius = 32768 if self.case == "outside" else 16
        geometry = direction
        if self.kind != "DirectionalLight":
            geometry = f'location="{x} {y} {z}" radius="{radius}"'
            if self.kind == "SpotLight":
                geometry += f' {direction} beamWidth="1" cutOffAngle="1"'
        shadows = "false" if self.case == "disabled" else "true"
        strength = {"zero": 0, "half": 0.5}.get(self.case, 1)
        casts = "false" if self.case == "no-cast" else "true"
        appearance = {
            "blend": '<Appearance alphaMode="BLEND"><Material transparency="0.5"/></Appearance>',
            "mask": '<Appearance alphaMode="MASK" alphaCutoff="0.5">'
                    '<Material transparency="0.75"/></Appearance>',
        }.get(self.case, "")
        box = (f'<Transform translation="{x/2} {y/2} {z/2}"><Shape castShadow="{casts}">'
               f'{appearance}<Box size="0.5 0.5 0.5"/></Shape></Transform>')
        extra = self.case == "independent"
        fill = '<DirectionalLight color="0 0 0.25"/>' if extra else ""
        emission = "0 0.125 0" if extra else "0 0 0"
        return (
            '<X3D profile="Full" version="4.0"><Scene>'
            '<OrthoViewpoint position="0 0 10" fieldOfView="-7.875 -8.125 8.125 7.875"/>'
            f'<NavigationInfo headlight="false"/>{fill}<Group>'
            f'<{self.kind} {geometry} global="false" color="1 0.5 0.25" '
            f'shadows="{shadows}" shadowIntensity="{strength}"/>'
            f'<Shape castShadow="{self.receiver_casts}"><Appearance>'
            f'<Material diffuseColor="1 1 1" emissiveColor="{emission}"/></Appearance>'
            '<Rectangle2D size="12 12"/></Shape>'
            f'{("</Group>" + box) if self.case == "scope" else (box + "</Group>")}'
            '</Scene></X3D>'
        )

    def pixels(self):
        # Four pixels per unit, y down. The field of view puts pixel (31,31)
        # exactly at the origin, away from every silhouette and shadow edge.
        return [ORIGIN, (31 + 4 * self.x, 31 - 4 * self.y)]

    def colour(self, x, y, broken=None):
        centre = (x, y) == ORIGIN
        cosine = self.z / 5 if centre or self.kind == "DirectionalLight" else 1
        visibility = {"full": 0, "half": 0.5, "independent": 0}.get(self.case, 1) if centre else 1
        extra = self.case == "independent"
        if broken == ("clear" if not centre else self.case):
            if broken == "independent":
                extra = False
            else:
                visibility = 1 if visibility == 0 else 0
        red = cosine * visibility
        return red, red / 2 + (0.125 if extra else 0), red / 4 + (0.25 if extra else 0)


MODELS = [ShadowedFace]
