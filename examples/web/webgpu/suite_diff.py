#!/usr/bin/env python3
"""Render the scene suite with x3d_cpu_raster and the WebGPU renderer at 96x96 and gate the differences
against a committed per-scene baseline.

Usage:
  suite_diff.py SCENES OUTDIR X3D_CPU_RASTER [--samples 1|4] [--shard I/N] [--jobs J]
                [--baseline FILE] [--update]

Per scene it records `bad` (pixels more than 2 steps apart in any channel), `bad0` (pixels that differ
at all) and `maxd` (largest channel difference). A scene absent from the baseline must be byte-identical.
A listed scene fails when any of the three numbers rises, and also when one falls (the baseline is stale:
rerun with --update and commit it). `blank` lists the scenes whose CPU image is one flat
colour (most are behaviour scenes with nothing to draw); a scene that starts or stops drawing fails until the
baseline is updated. A scene whose CPU or WebGPU render fails, fails unless listed under
`fail`. A failing scene is rendered again; a different result is reported as NONDETERMINISTIC.
The baseline also pins the adapter and the browser version, so a browser bump needs --update.
Writes OUTDIR/results.json; exits 1 on any gate failure."""
import argparse, concurrent.futures as cf, hashlib, json, pathlib, subprocess, sys, tempfile, urllib.request, os

HERE = pathlib.Path(__file__).resolve().parent
GPU = str(HERE / 'x3d_webgpu_render')
SIZE = 96
KEYS = ('bad', 'bad0', 'maxd')


def ppm(path):
    parts = path.read_bytes().split(b'\n', 3)
    if parts[0] != b'P6':
        raise ValueError(f'{path.name}: not P6')
    return parts[3]


def shard_of(rel, n):
    return int(hashlib.sha256(rel.encode()).hexdigest(), 16) % n


def render_cpu(cpu, scene, out, extra):
    args = [cpu, str(scene), '-w', str(SIZE), '-H', str(SIZE), *extra]
    if b'<ParticleSystem' in scene.read_bytes():
        # The CPU CLI attaches the particle simulator only in animation mode.
        # Compare its first tick to the browser's tick at time zero.
        with tempfile.TemporaryDirectory(dir=out.parent) as frames:
            p = subprocess.run([*args, '--animate', '--fps', '1', '--duration', '1', '--frames-dir', frames],
                               capture_output=True, timeout=120)
            if not p.returncode:
                (pathlib.Path(frames) / 'frame_0000.ppm').replace(out)
    else:
        p = subprocess.run([*args, '-o', str(out)], capture_output=True, timeout=120)
    return p


def compare(a, b):
    diffs = [max(abs(a[i] - b[i]), abs(a[i + 1] - b[i + 1]), abs(a[i + 2] - b[i + 2])) for i in range(0, len(a), 3)]
    return {'bad': sum(d > 2 for d in diffs), 'bad0': sum(d > 0 for d in diffs), 'maxd': max(diffs)}


def one(root, outdir, cpu, extra, scene):
    rel = str(scene.relative_to(root))
    stem = rel.replace('/', '__')
    c, g = outdir / f'{stem}.cpu.ppm', outdir / f'{stem}.gpu.ppm'
    r = {'scene': rel}
    try:
        p = render_cpu(cpu, scene, c, extra)
        if p.returncode or not c.exists():
            r.update(status='cpu-fail', err=p.stderr.decode(errors='replace')[-300:])
            return r
        p = subprocess.run([GPU, str(scene), '-o', str(g), '-w', str(SIZE), '-H', str(SIZE), *extra],
                           capture_output=True, timeout=300)
        if p.returncode:
            r.update(status='gpu-fail', err=p.stderr.decode(errors='replace')[-300:])
            return r
        a, b = ppm(c), ppm(g)
        r.update(status='ok', colours=len({a[i:i + 3] for i in range(0, len(a), 3)}),
                 cpu_sha=hashlib.sha256(a).hexdigest()[:16], gpu_sha=hashlib.sha256(b).hexdigest()[:16], **compare(a, b))
    except subprocess.TimeoutExpired as e:
        r.update(status='timeout', err=str(e)[:300])
    except Exception as e:  # noqa: BLE001 - reported per scene
        r.update(status='error', err=str(e)[:300])
    return r


def adapter_info():
    port = int(os.environ.get('X3D_WEBGPU_PORT', '8790'))
    with urllib.request.urlopen(f'http://127.0.0.1:{port}/info', timeout=30) as resp:
        return json.load(resp)


def verdict(r, base):
    """Return a failure message for one result, or None."""
    rel = r['scene']
    if r['status'] != 'ok':
        want = base['fail'].get(rel)
        if want and want['status'] == r['status']:
            return None
        return f"{rel}: {r['status']}: {r.get('err', '').strip()}"
    if (r['colours'] == 1) != (rel in base['blank']):
        if rel in base['blank']:
            return f'{rel}: draws now but the baseline lists it as blank; run --update'
        return f'{rel}: the CPU image is one flat colour, the baseline says it draws'
    if rel in base['fail']:
        return f'{rel}: renders now but the baseline lists it under "fail"; run --update'
    want = base['scenes'].get(rel, {'bad': 0, 'bad0': 0, 'maxd': 0})
    worse = [k for k in KEYS if r[k] > want[k]]
    if worse:
        got = ', '.join(f'{k} {want[k]} -> {r[k]}' for k in KEYS)
        return f'{rel}: differs from cpu_raster beyond the baseline ({got})'
    if any(r[k] < want[k] for k in KEYS):
        got = ', '.join(f'{k} {want[k]} -> {r[k]}' for k in KEYS)
        return f'{rel}: closer to cpu_raster than the baseline ({got}); run --update and commit it'
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('scenes', type=pathlib.Path)
    ap.add_argument('outdir', type=pathlib.Path)
    ap.add_argument('cpu')
    ap.add_argument('--samples', type=int, choices=(1, 4), default=1)
    ap.add_argument('--shard', default='0/1', help='I/N: render scenes whose path hash is I mod N')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--baseline', type=pathlib.Path)
    ap.add_argument('--update', action='store_true', help='rewrite the baseline from this run (needs --shard 0/1)')
    args = ap.parse_args()
    shard, shards = (int(x) for x in args.shard.split('/'))
    if args.update and (shards != 1 or not args.baseline):
        ap.error('--update needs --baseline and the whole suite (--shard 0/1)')
    args.outdir.mkdir(parents=True, exist_ok=True)
    extra = ['--samples', str(args.samples)] if args.samples != 1 else []
    root = args.scenes.resolve()
    every = sorted(root.rglob('*.x3d'))
    scenes = [s for s in every if shard_of(str(s.relative_to(root)), shards) == shard]
    work = lambda s: one(root, args.outdir, args.cpu, extra, s)  # noqa: E731
    with cf.ThreadPoolExecutor(args.jobs) as ex:
        results = list(ex.map(work, scenes))
    info = adapter_info()
    print(f"adapter: {info['adapter']}; browser {info['browser']}; {len(results)} of {len(every)} scenes (shard {args.shard})")
    json.dump({'adapter': info, 'results': results}, open(args.outdir / 'results.json', 'w'), indent=1)
    identical = sum(r['status'] == 'ok' and r['bad0'] == 0 for r in results)
    within = sum(r['status'] == 'ok' and r['bad'] == 0 for r in results)
    print(f'{identical} byte-identical, {within} within 2 steps, {len(results)} rendered at {args.samples} sample(s)')
    if not args.baseline:
        return 0

    key = f'samples{args.samples}'
    if args.update:
        doc = json.loads(args.baseline.read_text()) if args.baseline.exists() else {}
        old = doc.get(key, {})
        reasons = {**{k: v.get('reason') for k, v in old.get('scenes', {}).items()},
                   **{k: v.get('reason') for k, v in old.get('fail', {}).items()}}
        section = {'scenes': {}, 'blank': [], 'fail': {}}
        for r in results:
            rel, why = r['scene'], reasons.get(r['scene'])
            note = {'reason': why} if why else {}
            if r['status'] != 'ok':
                section['fail'][rel] = {'status': r['status'], **note}
                continue
            if r['colours'] == 1:
                section['blank'].append(rel)
            if r['bad0']:
                section['scenes'][rel] = {**{k: r[k] for k in KEYS}, **note}
        doc['adapter'], doc['browser'] = info['adapter'], info['browser']
        doc[key] = section
        args.baseline.write_text(json.dumps(doc, indent=1, sort_keys=True) + '\n')
        print(f'wrote {args.baseline}: {len(section["scenes"])} differing, {len(section["blank"])} blank, '
              f'{len(section["fail"])} failing')
        return 0

    doc = json.loads(args.baseline.read_text())
    base = {'scenes': {}, 'blank': [], 'fail': {}, **doc.get(key, {})}
    failures = []
    if (info['adapter'], info['browser']) != (doc.get('adapter'), doc.get('browser')):
        failures.append(f"adapter/browser is {info['adapter']} / {info['browser']}, the baseline was taken on "
                        f"{doc.get('adapter')} / {doc.get('browser')}; run --update")
    if 'swiftshader' not in info['adapter'].lower():
        failures.append(f"the adapter is not SwiftShader: {info['adapter']}")
    names = {str(s.relative_to(root)) for s in every}
    for section in ('scenes', 'blank', 'fail'):
        for rel in base[section]:
            if rel not in names and shard_of(rel, shards) == shard:
                failures.append(f'{rel}: listed under "{section}" in the baseline but not in the suite')
    for r in results:
        msg = verdict(r, base)
        if msg is None:
            continue
        again = one(root, args.outdir, args.cpu, extra, root / r['scene'])
        if {k: again.get(k) for k in ('status', 'cpu_sha', 'gpu_sha')} != {k: r.get(k) for k in ('status', 'cpu_sha', 'gpu_sha')}:
            msg = f"{r['scene']}: NONDETERMINISTIC: a second render gave a different image ({msg})"
        failures.append(msg)
    for f in failures:
        print(f'FAIL {f}')
    print(f'suite gate: {len(failures)} failure(s)')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
