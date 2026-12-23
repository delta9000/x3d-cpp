"""Headless GL regression for the X3D 4.1 EnvironmentLight.

A radius-2 Sphere faces a camera on +Z with the headlight off, so the
EnvironmentLight is the only light. The same scenes and expectations are pinned
for the CPU reference host by examples/cpu_raster/tests/environment_light_test.cpp:
  * Phong, uniform diffuseCoefficients (irradiance / pi = 0.25 0.5 1): the
    sphere shows that colour, sRGB-encoded (the Phong display space).
  * A diffuse cube lit only on its top face: the top is bright, the bottom dark.
  * global FALSE lights only the shapes in the light's group.
  * A specular cube of six colours on a mirror-like Phong sphere: the centre
    reflects +Z (back face, green); rotation 90 degrees about +Y turns the
    lookup to the left face (blue).
  * Physical: a white rough sphere under a uniform environment is lit.
  * A GeneratedCubeMapTexture specularTexture is drawn from the light's
    origin: a red quad behind the camera shows in the sphere's centre.
  * A GeneratedCubeMapTexture diffuseTexture is read back and projected to
    irradiance: the side facing the red quad is red.
"""
import math
import pathlib
import sys
import tempfile
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels

renderer = pathlib.Path(sys.argv[1])
DISTANCE = 10.0
TAN = math.tan(math.pi / 8)  # default fieldOfView


def uniform(r, g, b):
    f = math.pi / 0.282095
    return ' '.join(f'{r * f:g} {g * f:g} {b * f:g}' if k == 0 else '0 0 0' for k in range(9))


CUBE = ''.join(f"<PixelTexture containerField='{face}Texture' image='1 1 3 {color}'/>"
               for face, color in [('front', '0xFF0000'), ('back', '0x00FF00'),
                                   ('left', '0x0000FF'), ('right', '0xFFFF00'),
                                   ('top', '0xFF00FF'), ('bottom', '0x00FFFF')])
WHITE = "<Material diffuseColor='1 1 1'/>"
MIRROR = "<Material diffuseColor='0 0 0' specularColor='1 1 1'/>"
PHYSICAL = "<PhysicalMaterial baseColor='1 1 1' metallic='0' roughness='1'/>"
RED_BEHIND = ("<Transform translation='0 0 15'><Shape><Appearance>"
              "<Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance>"
              "<IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1'>"
              "<Coordinate point='-20 -20 0, 20 -20 0, 20 20 0, -20 20 0'/>"
              "</IndexedFaceSet></Shape></Transform>")


def sphere(material, translation='0 0 0'):
    return (f"<Transform translation='{translation}'><Shape><Appearance>{material}"
            "</Appearance><Sphere radius='2'/></Shape></Transform>")


def render(tmp, name, body):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text("<X3D profile='Full' version='4.1'><Scene>"
                     "<Background skyColor='0 0 0'/><Viewpoint position='0 0 10'/>"
                     f"<NavigationInfo headlight='false'/>{body}</Scene></X3D>")
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def at(x, y):
        """The colour at scene point (x, y) on the z = 0 plane."""
        scale = height / 2 / DISTANCE / TAN
        column = width // 2 + round(x * scale)
        row = height // 2 - round(y * scale)
        offset = (row * width + column) * 3
        return tuple(c / 255 for c in data[offset:offset + 3])
    return at


def near(a, b, eps=0.05):
    return all(abs(x - y) < eps for x, y in zip(a, b))


failures = []


def check(cond, label, value=None):
    if not cond:
        failures.append(f'{label}: {value}')


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    at = render(tmp, 'uniform', f"<EnvironmentLight diffuseCoefficients='{uniform(0.25, 0.5, 1)}'/>"
                + sphere(WHITE))
    check(near(at(0, 0), (0.537, 0.735, 1.0)), 'uniform centre', at(0, 0))
    check(near(at(1, 1), at(0, 0)), 'uniform elsewhere', at(1, 1))
    check(near(at(3.5, 3.5), (0, 0, 0)), 'background', at(3.5, 3.5))

    faces = ''.join(f"<PixelTexture containerField='{face}Texture' image='2 2 1 {value}'/>"
                    for face, value in [('front', '0 0 0 0'), ('back', '0 0 0 0'),
                                        ('left', '0 0 0 0'), ('right', '0 0 0 0'),
                                        ('top', '0xFF 0xFF 0xFF 0xFF'), ('bottom', '0 0 0 0')])
    at = render(tmp, 'top', "<EnvironmentLight><ComposedCubeMapTexture "
                f"containerField='diffuseTexture'>{faces}</ComposedCubeMapTexture>"
                "</EnvironmentLight>" + sphere(WHITE))
    check(at(0, 1.5)[0] > 0.5, 'top-lit top', at(0, 1.5))
    check(at(0, -1.5)[0] < 0.2, 'top-lit bottom', at(0, -1.5))

    at = render(tmp, 'scoped', f"<Group><EnvironmentLight global='false' "
                f"diffuseCoefficients='{uniform(1, 1, 1)}'/>{sphere(WHITE, '-2.5 0 0')}</Group>"
                + sphere(WHITE, '2.5 0 0'))
    check(at(-2.5, 0)[0] > 0.9, 'scoped inside', at(-2.5, 0))
    check(at(2.5, 0)[0] < 0.05, 'scoped outside', at(2.5, 0))

    at = render(tmp, 'specular', "<EnvironmentLight><ComposedCubeMapTexture "
                f"containerField='specularTexture'>{CUBE}</ComposedCubeMapTexture>"
                "</EnvironmentLight>" + sphere(MIRROR))
    check(near(at(0, 0), (0, 1, 0), 0.1), 'specular centre', at(0, 0))
    at = render(tmp, 'turned', "<EnvironmentLight rotation='0 1 0 1.5707963'>"
                f"<ComposedCubeMapTexture containerField='specularTexture'>{CUBE}"
                "</ComposedCubeMapTexture></EnvironmentLight>" + sphere(MIRROR))
    check(near(at(0, 0), (0, 0, 1), 0.1), 'rotated specular centre', at(0, 0))

    at = render(tmp, 'pbr', f"<EnvironmentLight diffuseCoefficients='{uniform(1, 1, 1)}'/>"
                + sphere(PHYSICAL))
    check(at(0, 0)[0] > 0.9, 'physical lit', at(0, 0))
    at = render(tmp, 'pbr_dark', sphere(PHYSICAL))
    check(at(0, 0)[0] < 0.3, 'physical unlit', at(0, 0))

    at = render(tmp, 'generated_specular', "<EnvironmentLight><GeneratedCubeMapTexture "
                "containerField='specularTexture' update='ALWAYS' size='16'/>"
                "</EnvironmentLight>" + sphere(MIRROR) + RED_BEHIND)
    check(near(at(0, 0), (1, 0, 0), 0.1), 'generated specular centre', at(0, 0))

    at = render(tmp, 'generated_diffuse', "<EnvironmentLight><GeneratedCubeMapTexture "
                "containerField='diffuseTexture' update='ALWAYS' size='16'/>"
                "</EnvironmentLight>" + sphere(WHITE) + RED_BEHIND)
    centre = at(0, 0)
    check(centre[0] > 0.4 and centre[1] < 0.1 and centre[2] < 0.1, 'generated diffuse centre',
          centre)

if failures:
    print('\n'.join(failures))
    sys.exit(1)
print('environment_light_gl_test: OK')
