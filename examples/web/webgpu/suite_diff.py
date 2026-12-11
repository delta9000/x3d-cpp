"""Render every .x3d under SCENES with x3d_cpu_raster and the WebGPU renderer at 96x96 and count pixels
more than 2 steps apart. Usage: suite_diff.py SCENES OUTDIR X3D_CPU_RASTER [SAMPLES]"""
import sys, subprocess, pathlib, json, concurrent.futures as cf
import tempfile
ROOT = pathlib.Path(sys.argv[1]); OUT = pathlib.Path(sys.argv[2]); OUT.mkdir(parents=True, exist_ok=True)
CPU = sys.argv[3]; GPU = str(pathlib.Path(__file__).resolve().parent / 'x3d_webgpu_render')
S = 96
N = ['--samples', sys.argv[4]] if len(sys.argv) > 4 else []
def ppm(p):
    d = p.read_bytes(); parts = d.split(b'\n', 3)
    if parts[0] != b'P6': raise ValueError('not P6')
    return parts[3]
def one(scene):
    stem = str(scene.relative_to(ROOT)).replace('/', '__')
    c, g = OUT / f'{stem}.cpu.ppm', OUT / f'{stem}.gpu.ppm'
    r = {'scene': str(scene.relative_to(ROOT))}
    try:
        args = [CPU, str(scene), '-w', str(S), '-H', str(S), *N]
        if b'<ParticleSystem' in scene.read_bytes():
            # The CPU CLI attaches the particle simulator only in animation mode.
            # Compare its first tick to the browser's tick at time zero.
            with tempfile.TemporaryDirectory(dir=OUT) as frames:
                p = subprocess.run([*args, '--animate', '--fps', '1', '--duration', '1',
                                    '--frames-dir', frames], capture_output=True, timeout=120)
                if not p.returncode:
                    (pathlib.Path(frames) / 'frame_0000.ppm').replace(c)
        else:
            p = subprocess.run([*args, '-o', str(c)], capture_output=True, timeout=120)
        if p.returncode: r['status'] = 'cpu-fail'; return r
        p = subprocess.run([GPU, str(scene), '-o', str(g), '-w', str(S), '-H', str(S), *N], capture_output=True, timeout=120)
        if p.returncode: r['status'] = 'gpu-fail'; r['err'] = p.stderr.decode(errors='replace')[:200]; return r
        a, b = ppm(c), ppm(g)
        diffs = [max(abs(a[i]-b[i]), abs(a[i+1]-b[i+1]), abs(a[i+2]-b[i+2])) for i in range(0, len(a), 3)]
        bad = sum(1 for d in diffs if d > 2)
        r.update(status='ok', bad=bad, frac=bad / len(diffs), maxd=max(diffs))
    except Exception as e:
        r['status'] = 'error'; r['err'] = str(e)[:200]
    return r
scenes = sorted(ROOT.rglob('*.x3d'))
with cf.ThreadPoolExecutor(4) as ex: res = list(ex.map(one, scenes))
json.dump(res, open(OUT / 'results.json', 'w'), indent=1)
