"""Normal-map fixtures for the OpenGL and native WebGPU renderers."""

from pathlib import Path
from tempfile import TemporaryDirectory


def check_normal_maps(render):
    """Check an area, since interpolating collinear UVs can light isolated pixels."""
    with TemporaryDirectory() as tmp:
        scene, output = Path(tmp, "normal.x3d"), Path(tmp, "normal.ppm")
        for material in ("Material", "PhysicalMaterial"):
            for uv, lit in (
                ("-.5 -.75 0 0 .5 .75 0 0", False),
                ("-.375 -.8125 .125 -.0625 .625 .6875 .125 -.0625", False),
                ("-.005 -.005 .005 -.005 .005 .005 -.005 .005", True),
                ("1 1 1.01 1 1.01 1.01 1 1.01", True),
                (".005 -.005 -.005 -.005 -.005 .005 .005 .005", False),
                ("0 0 .01 0 .01 .01 0 .01", True),
                ("0 0 1 0 1 1e22 0 1e22", True),
                ("0 0 1e-20 0 1e-20 1e-20 0 1e-20", True),
                ("0 0 -.01 0 -.01 .01 0 .01", False),
                (".25 .5 .5 .75 .75 1 .5 .75", False),
            ):
                # A constant texel tilts towards +U. Only a +X tangent
                # catches this grazing light. The geometric normal faces +Z.
                scene.write_text(f"""<X3D profile="Full" version="4.0"><Scene>
<NavigationInfo headlight="false"/><Viewpoint position="0 0 5"/>
<DirectionalLight direction="-1 0 0"/>
<Shape><Appearance><{material}>
<PixelTexture containerField="normalTexture" image="1 1 3 0xDA80DA"/>
</{material}></Appearance>
<IndexedFaceSet coordIndex="0 1 2 3 -1">
<Coordinate point="-2 -2 0 2 -2 0 2 2 0 -2 2 0"/>
<TextureCoordinate point="{uv}"/>
</IndexedFaceSet></Shape></Scene></X3D>""")
                rgb = render(scene, output, 64, 1)
                region = [rgb[3 * (y * 64 + x)] for y in range(24, 40) for x in range(24, 40)]
                if (min(region) < 32 if lit else max(region) > 1):
                    raise AssertionError((material, uv, min(region), max(region)))
