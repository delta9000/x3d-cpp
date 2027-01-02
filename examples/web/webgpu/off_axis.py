"""Off-axis and splat gates against x3d_cpu_raster, shared by the browser and native wgpu hosts."""
import argparse
from pathlib import Path
import random
import subprocess
import tempfile


def camera(eye, shift, infinite=False):
    # Parallel stereo axes. At near=1 the wall spans [shift-.5, shift+.5].
    view = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -eye, 0, -8, 1]
    a = 0 if infinite else 1 / 15
    projection = [2, 0, 0, 0, 0, 2, 0, 0, 2*shift, .125, a, -1, 0, 0, 1+a, 0]
    return ' '.join(map(str, view + projection))


SCENE = """<X3D profile="Full" version="4.0"><Scene>
<Viewpoint position="50 0 10" fieldOfView="0.2"/>
<NavigationInfo headlight="false"/>
<Background skyColor="0 0 0"/>
<DirectionalLight direction="1 0 -1" shadows="{}" shadowIntensity="1"/>
<Shape castShadow="false">
  <Appearance><Material diffuseColor="1 1 1"/></Appearance>
  <Box size="14 7 0.25"/>
</Shape>
<Transform translation="-1 0 2">
  <Shape><Appearance><Material diffuseColor="1 0 0"/></Appearance>
    <Box size="1.5 2 0.5"/></Shape>
</Transform>
<Transform translation="-8 9 -12">
  <Shape><Appearance><Material emissiveColor="0 1 0"/></Appearance>
    <Box size="3 1 1"/></Shape>
</Transform>
</Scene></X3D>"""


def run(cpu, gpu, root, samples, slack):
    def render(binary, name, matrices, shadows):
        scene = root / 'scene.x3d'
        scene.write_text(SCENE.format(str(shadows).lower()))
        path = root / 'camera.txt'
        path.write_text(matrices)
        out = root / f'{name}.ppm'
        subprocess.run([binary, scene, '--camera', path, '-o', out, '-w', '96',
                        '-H', '96', '--samples', str(samples)], check=True, timeout=300)
        rgb = out.read_bytes().split(b'\n', 3)[3]
        if len(rgb) != 96*96*3 or len(set(zip(*[iter(rgb)]*3))) < 3:
            raise ValueError(f'{name} missing foreground or background')
        return rgb

    images = {}
    for name, matrices in [
        ('wall', camera(.5, .21875)),
        ('left', camera(-.25, .03125)),
        ('right', camera(.25, -.03125)),
        ('finite', camera(-.5, -.1875)),
        ('infinite', camera(-.5, -.1875, True)),
        ('shadow', camera(.5, .21875)),
    ]:
        ref = images[name] = render(cpu, name, matrices, name == 'shadow')
        if gpu:
            actual = render(gpu, name + '-gpu', matrices, name == 'shadow')
            steps = [max(abs(a - b) for a, b in zip(ref[i:i+3], actual[i:i+3])) for i in range(0, len(ref), 3)]
            print(f'{samples}x {name}: {sum(step > 0 for step in steps)} differing pixels')
            if max(steps) > slack:
                raise ValueError(name)
    for a, b in [('left', 'right'), ('wall', 'shadow'), ('finite', 'infinite')]:
        count = sum(images[a][i:i+3] != images[b][i:i+3] for i in range(0, 96*96*3, 3))
        print(f'{samples}x CPU {a} vs {b}: {count} differing pixels')
        if not count:
            raise ValueError(f'{a} and {b} unexpectedly identical')


def dense_splats(cpu, gpu, root, samples, slack):
    # 2100 of the splats cover all 36 tiles of 16 px, more pairs than the renderers
    # reserve, so the tiles must grow. The rest are small and spread out.
    rng = random.Random(1)
    parts = [[], [], [], [], []]
    for i in range(3000):
        size = 9 if i < 2100 else .05
        values = ([rng.uniform(-2, 2) for _ in range(3)], [size * rng.uniform(.5, 1) for _ in range(3)],
                  [rng.gauss(0, 1) for _ in range(4)], [.1 if i < 2100 else rng.uniform(.3, 1)],
                  [rng.uniform(-1.5, 1.5) for _ in range(3)])
        for part, value in zip(parts, values):
            part += value
    fields = ['positions', 'scales', 'orientations', 'opacities', 'sphericalHarmonicsDegree0Coef0']
    splats = ' '.join(f"{name}='{' '.join(f'{v:.6g}' for v in part)}'" for name, part in zip(fields, parts))
    scene = root / 'splats.x3d'
    scene.write_text(f"""<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 6'/>
<Background skyColor='0 0 .2'/><Shape><Appearance><Material/></Appearance><Box size='1 1 1'/></Shape>
<GaussianSplats {splats}/></Scene></X3D>""")
    compare_splats(cpu, gpu, scene, samples, 'dense splats', rounded=96 * 96 * slack)


def lod_splats(cpu, gpu, root, samples, slack):
    # Two placements of a turned, stretched cloud with degree-1 colour. The budget
    # ends the first cut and the threshold the second (ADR-0121). The sums of
    # translucent splats can round to the next byte on a GPU, with or without LOD.
    rng = random.Random(2)
    names = ['positions', 'scales', 'orientations', 'opacities', 'sphericalHarmonicsDegree0Coef0',
             *(f'sphericalHarmonicsDegree1Coef{i}' for i in range(3))]
    parts = {name: [] for name in names}
    for _ in range(2000):
        parts['positions'] += [rng.gauss(0, .7) for _ in range(3)]
        parts['scales'] += [rng.uniform(.005, .06) for _ in range(3)]
        parts['orientations'] += [rng.gauss(0, 1) for _ in range(4)]
        parts['opacities'].append(rng.uniform(.2, 1))
        for name in names[4:]:
            parts[name] += [rng.uniform(-1, 1.5) for _ in range(3)]
    fields = ' '.join(f"{name}='{' '.join(f'{v:.6g}' for v in part)}'" for name, part in parts.items())
    scene = root / 'lod.x3d'
    scene.write_text(f"""<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 6'/>
<Background skyColor='0 0 .2'/><Shape><Appearance><Material/></Appearance><Box size='.5 .5 .5'/></Shape>
<Transform translation='-.8 0 1' rotation='0 1 0 .5' scale='1 .6 1'><GaussianSplats DEF='S' {fields}/></Transform>
<Transform translation='2 1 -6' scale='2 2 2'><GaussianSplats USE='S'/></Transform></Scene></X3D>""")
    full = compare_splats(cpu, None, scene, samples, 'splats without LOD')
    for lod in [('0.5', '700'), ('6', '100000')]:
        cut = compare_splats(cpu, gpu, scene, samples, f'splat LOD {" ".join(lod)}', ['--splat-lod', *lod], rounded=max(4, 96 * 96 * slack))
        if cut == full:
            raise ValueError('splat LOD drew every splat')


def compare_splats(cpu, gpu, scene, samples, name, options=(), rounded=0):
    images = []
    for binary in filter(None, (cpu, gpu)):
        out = scene.with_suffix(f'.{len(images)}.ppm')
        subprocess.run([binary, scene, '-o', out, '-w', '96', '-H', '96', '--samples', str(samples), *options],
                       check=True, timeout=300)
        images.append(out.read_bytes().split(b'\n', 3)[3])
    steps = [max(abs(a - b) for a, b in zip(images[0][i:i+3], images[-1][i:i+3])) for i in range(0, len(images[0]), 3)]
    count = sum(step > 0 for step in steps)
    print(f'{samples}x {name}: {count} differing pixels')
    if count > rounded or max(steps) > 1 or len(set(zip(*[iter(images[0])]*3))) < 100:
        raise ValueError(name)
    return images[0]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cpu')
    parser.add_argument('gpu', nargs='?')
    parser.add_argument('--driver-resolve', action='store_true',
                        help='the GPU driver resolves multisampling, and may round a step away from the CPU')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        for samples in (1, 4):
            slack = int(args.driver_resolve and samples > 1)
            for check in (run, dense_splats, lod_splats):
                check(args.cpu, args.gpu, Path(tmp), samples, slack)
