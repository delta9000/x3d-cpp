#!/usr/bin/env python3
"""Spec models: check the runtime against executable readings of the clauses.

  spec_oracle.py run [--runner BIN] [--renderer BIN] [--models A,B] [--requires BACKEND]
                     [--seeds N] [--first S] [--batch K] [--jobs J] [--report FILE]
                     [--repro DIR]
  spec_oracle.py selfcheck [--runner BIN] [--renderer BIN] [--models A,B] [--requires BACKEND]
                                           falsify each rule; the run must report it
  spec_oracle.py rules                     the rules of every model; needs no build

Behaviour and geometry models need --runner (x3d_scene_run); pixel models
need --renderer (x3d_cpu_raster, or any program taking
`scene.x3d -o out.ppm -w W -H H`).
Each family runs when its program is given. --jobs controls parallel work
(default: the processor count, at most 8). A model that needs
a backend the runner lacks (physics, scriptEngine) is skipped and reported;
--requires selects the models needing a backend and fails instead of skipping.

Format and rules: docs/wiki/reference/spec-models/index.md.
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import json
import multiprocessing
import os
import sys
from contextlib import contextmanager
from functools import partial
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))

from tests import spec_models
from tests.spec_models import framework as fw
from tests.spec_models import geometry as geo
from tests.spec_models import pixels as px


def families(args) -> tuple[dict[str, type[fw.Model]], dict[str, type[px.PixelModel]],
                            dict[str, type[geo.MeshModel]]]:
    """The behaviour, pixel and geometry models this invocation runs."""
    behaviour, pixel = spec_models.all_models(), spec_models.all_pixel_models()
    geometry = spec_models.all_geometry_models()
    runner, renderer = getattr(args, "runner", None), getattr(args, "renderer", None)
    if args.cmd != "rules" and not runner and not renderer:
        raise SystemExit("error: give --runner, --renderer or both")
    if args.models:
        wanted = [n.strip() for n in args.models.split(",") if n.strip()]
        unknown = [n for n in wanted if n not in behaviour and n not in pixel
                   and n not in geometry]
        if unknown:
            raise SystemExit(f"error: no such model: {', '.join(unknown)}")
        behaviour = {n: behaviour[n] for n in wanted if n in behaviour}
        pixel = {n: pixel[n] for n in wanted if n in pixel}
        geometry = {n: geometry[n] for n in wanted if n in geometry}
        if args.cmd != "rules":
            if (behaviour or geometry) and not runner:
                raise SystemExit(f"error: {', '.join([*behaviour, *geometry])} needs --runner")
            if pixel and not renderer:
                raise SystemExit(f"error: {', '.join(pixel)} needs --renderer")
    elif args.cmd != "rules":
        behaviour = behaviour if runner else {}
        pixel = pixel if renderer else {}
        geometry = geometry if runner else {}
    needed = required(args)
    if needed:
        behaviour = {n: c for n, c in behaviour.items() if needed <= set(c.requires)}
        pixel = {n: c for n, c in pixel.items() if needed <= set(c.requires)}
        geometry = {}                                  # geometry models need no backend
        if not behaviour and not pixel:
            raise SystemExit(f"error: no selected model requires {', '.join(sorted(needed))}")
    return behaviour, pixel, geometry


def required(args) -> set[str]:
    """The backends named by --requires."""
    return {n.strip() for n in (getattr(args, "requires", None) or "").split(",") if n.strip()}


def skipped(args, name: str, reason: fw.Skipped) -> int:
    """Report a model the runner cannot run; a failure when --requires asked for it."""
    if required(args):
        print(f"FAIL {name}: {reason}")
        return 1
    print(f"skip {name}: {reason}")
    return 0


def rule_of(cls: type[fw.Model], rule: str) -> fw.Rule:
    return fw.SILENT_RULE if rule == fw.SILENT else cls.rules[rule]


def cmd_rules(args) -> int:
    behaviour, pixel, geometry = families(args)
    for name, cls in behaviour.items():
        print(f"{name}  ({cls.node})")
        for rid, rule in {**cls.rules, fw.SILENT: fw.SILENT_RULE}.items():
            mark = "" if rule.kind == "determined" else f"  ({rule.kind})"
            print(f"  {rid:18s} §{rule.clause:9s} {rule.text}{mark}")
    for name, cls in pixel.items():
        print(f"{name}  (pixels: {', '.join(cls.covers)})")
        for rid, rule in cls.rules.items():
            mark = "" if rule.kind == "determined" else f"  ({rule.kind})"
            print(f"  {rid:18s} §{rule.clause:9s} {rule.text}{mark}")
    for name, cls in geometry.items():
        print(f"{name}  (mesh of {cls.node})")
        for rid, rule in cls.rules.items():
            mark = "" if rule.kind == "determined" else f"  ({rule.kind})"
            print(f"  {rid:18s} §{rule.clause:9s} {rule.text}{mark}")
    return 0


@contextmanager
def worker_map(args, work_items: int):
    jobs = min(args.jobs, work_items)
    if jobs <= 1:
        yield map
        return
    # The CLI starts workers from a single-threaded parent. On Linux this
    # also lets the workers share the already imported model definitions.
    context = multiprocessing.get_context("fork" if sys.platform == "linux" else "spawn")
    with concurrent.futures.ProcessPoolExecutor(
        jobs, mp_context=context, initializer=px.set_tolerance, initargs=(px.TOLERANCE,),
    ) as pool:
        yield pool.map


def run_seed(check, program, cls, batch, work, seed):
    try:
        return seed, check(program, cls, seed, batch, work), None
    except (fw.RunnerError, fw.Skipped) as error:
        return seed, None, error


def seed_results(args, check, program, cls, work, dispatch, *, probe_backend=False):
    """Return seed results in input order, probing required backends before dispatch."""
    one = partial(run_seed, check, program, cls, args.batch, work)
    seeds = range(args.first, args.first + args.seeds)
    if probe_backend and seeds:
        yield one(seeds[0])
        seeds = seeds[1:]
    yield from dispatch(one, seeds)


def run_behaviour(args, models: dict[str, type[fw.Model]], report: dict[str, dict],
                  repro_dir: Path | None) -> int:
    """Run the behaviour models against the runner; the number of failures."""
    totals: collections.Counter = collections.Counter()
    failed = 0
    with fw.scratch() as tmp, worker_map(args, args.seeds) as dispatch:
        work = Path(tmp)
        for name, cls in models.items():
            hits: collections.Counter = collections.Counter()
            misses: collections.Counter = collections.Counter()
            failures: list[fw.CaseResult] = []
            skip: fw.Skipped | None = None
            for seed, result, error in seed_results(args, fw.run_seed, args.runner, cls, work,
                                                    dispatch, probe_backend=bool(cls.requires)):
                if isinstance(error, fw.Skipped):
                    skip = error
                    break
                if error:
                    print(f"FAIL {name} seed {seed}: {error}")
                    failed += 1
                    continue
                results, seed_hits = result
                hits.update(seed_hits)
                for r in results:
                    failures.append(r)
                    for rule in {m.rule for m in r.mismatches}:
                        misses[rule] += 1
            if skip:
                failed += skipped(args, name, skip)
                totals.update(skipped=1)
                report[name] = {"node": cls.node, "covers": list(cls.covers),
                                "skipped": str(skip)}
                continue
            # A predicted event or value is one observation; an output field
            # that correctly stays silent for a tick is counted apart.
            checked = sum(v for k, v in hits.items()
                          if ":" not in k and k not in (fw.READING, fw.SILENT))
            reading = hits[fw.READING]
            quiet = hits[fw.SILENT]
            opened = sum(v for k, v in hits.items() if k.startswith("open:"))
            totals.update(checked=checked, reading=reading, quiet=quiet, open=opened,
                          cases=args.seeds * args.batch, differing=len(failures))
            status = "ok  " if not failures else "FAIL"
            print(f"{status} {name}: {checked} predictions checked ({reading} under a stated "
                  f"reading), {quiet} silent ticks confirmed, {opened} left open by the clause, "
                  f"{len(failures)} of {args.seeds * args.batch} cases differ")
            shown: set[str] = set()
            for r in failures:
                for rule in sorted({m.rule for m in r.mismatches}):
                    if rule in shown:
                        continue
                    shown.add(rule)
                    _, model_list = fw.build_cases(cls, r.seed, args.batch)
                    model = model_list[r.index]
                    try:
                        sends, found, scene, scenario = fw.shrink(args.runner, model, rule, work)
                    except fw.RunnerError as e:
                        print(f"     {rule}: seed {r.seed} case {r.index}: {e}")
                        continue
                    spec = rule_of(cls, rule)
                    kind = "" if spec.kind == "determined" else f" ({spec.kind})"
                    print(f"     [{rule}] §{spec.clause}{kind}: {spec.text}")
                    print(f"       first at seed {r.seed} case {r.index}; "
                          f"{misses[rule]} cases; {len(sends)} sends after shrinking")
                    for m in [m for m in found if m.rule == rule][:3] or r.mismatches[:3]:
                        print(f"       {m.line()}")
                    if repro_dir:
                        stem = f"{name}-{rule}-{r.seed}-{r.index}"
                        where, files = repro_dir, fw.case_files("N", model)
                        if files:
                            # The scene loads these by name: a folder of its own.
                            where = repro_dir / stem
                            where.mkdir(exist_ok=True)
                        (where / f"{stem}.x3d").write_text(scene)
                        (where / f"{stem}.scenario").write_text(scenario)
                        for fname, content in files.items():
                            fw.write_fixture(where / fname, content)
                        print(f"       repro: {where / stem}.x3d")
            failed += len(failures)
            report[name] = {
                "node": cls.node,
                "covers": list(cls.covers),
                "cases": args.seeds * args.batch,
                "checked": checked,
                "checked_under_a_reading": reading,
                "silent_ticks": quiet,
                "open": opened,
                "differing_cases": len(failures),
                "rules": {
                    rid: {"clause": rule.clause, "kind": rule.kind, "text": rule.text,
                          "checked": hits.get(rid, 0) + hits.get("also:" + rid, 0),
                          "open": hits.get("open:" + rid, 0),
                          "differing_cases": misses.get(rid, 0)}
                    for rid, rule in {**cls.rules, fw.SILENT: fw.SILENT_RULE}.items()},
            }
            unused = [rid for rid, rule in cls.rules.items()
                      if rule.kind != "open" and not hits.get(rid) and not hits.get("also:" + rid)]
            if unused:
                print(f"     never reached: {', '.join(unused)}")
    ran = len(models) - totals["skipped"]
    left_out = f" ({totals['skipped']} models skipped)" if totals["skipped"] else ""
    print(f"{ran} models, {totals['cases']} cases: {totals['checked']} predictions "
          f"checked ({totals['reading']} under a stated reading), {totals['quiet']} silent ticks "
          f"confirmed, {totals['open']} left open, {totals['differing']} cases differ{left_out}")
    return failed


def run_pixels(args, models: dict[str, type[px.PixelModel]], report: dict[str, dict],
               repro_dir: Path | None) -> int:
    """Run the pixel models against the renderer; the number of failures."""
    failed = 0
    cases = args.seeds * args.batch
    with fw.scratch() as tmp, worker_map(args, args.seeds) as dispatch:
        work = Path(tmp)
        for name, cls in models.items():
            hits: collections.Counter = collections.Counter()
            misses: collections.Counter = collections.Counter()
            explains: collections.Counter = collections.Counter()
            differing: list[px.PixelCase] = []
            for seed, result, error in seed_results(args, px.run_seed, args.renderer, cls, work,
                                                    dispatch):
                if error:
                    print(f"FAIL {name} seed {seed}: {error}")
                    failed += 1
                    continue
                found, total = result
                hits.update(total.hits)
                differing.extend(found)
                for case in found:
                    for rule in {r for m in case.checked.mismatches for r in m.rules}:
                        misses[rule] += 1
                    for rule in {r for m in case.checked.mismatches for r in m.explained_by}:
                        explains[rule] += 1
            status = "ok  " if not differing else "FAIL"
            print(f"{status} {name}: {hits[px.PIXELS]} pixels checked ({hits[px.READING]} under "
                  f"a stated reading), {hits[px.OPEN]} left open by the clause, "
                  f"{len(differing)} of {cases} cases differ"
                  + (f" beyond {px.TOLERANCE:g} steps" if px.TOLERANCE != px.EXACT else ""))
            if explains:
                order = {rid: i for i, rid in enumerate(cls.rules)}
                ranked = sorted(explains.items(), key=lambda kv: (-kv[1], order[kv[0]]))
                print("     differing images show the colour predicted with a rule broken: "
                      + ", ".join(f"{rule} ({n} cases)" for rule, n in ranked))
            shown: set[tuple[str, ...]] = set()
            for case in differing:
                if len(shown) >= 5:
                    break
                model = px.build_cases(cls, case.seed, args.batch)[case.index]
                try:
                    smallest, found, scene = px.shrink(args.renderer, model, work)
                except fw.RunnerError as e:
                    print(f"     seed {case.seed} case {case.index}: {e}")
                    continue
                mismatches = found.mismatches or case.checked.mismatches
                key = tuple(sorted({r for m in mismatches for r in m.rules}))
                if key in shown:
                    continue
                shown.add(key)
                print(f"     seed {case.seed} case {case.index}: {len(mismatches)} pixels differ "
                      "after shrinking; they check:")
                for rule in key:
                    spec = cls.rules[rule]
                    kind = "" if spec.kind == "determined" else f" ({spec.kind})"
                    print(f"       [{rule}] §{spec.clause}{kind}: {spec.text}")
                for m in mismatches[:3]:
                    print(f"       {m.line()}")
                explained = sorted({r for m in mismatches for r in m.explained_by})
                if explained:
                    print("       the image shows what the model predicts with this rule "
                          f"broken: {', '.join(explained)}")
                if repro_dir:
                    stem = f"{name}-{case.seed}-{case.index}"
                    where, files = repro_dir, px.case_files(smallest)
                    if files:
                        where = repro_dir / stem
                        where.mkdir(exist_ok=True)
                    path = where / f"{stem}.x3d"
                    path.write_text(scene)
                    for fname, data in files.items():
                        (where / fname).write_bytes(data)
                    print(f"       repro: {path}  ({px.SIZE} x {px.SIZE} pixels)")
            failed += len(differing)
            report[name] = {
                "kind": "pixels",
                "covers": {node: list(fields) for node, fields in cls.covers.items()},
                "cases": cases,
                "pixels_checked": hits[px.PIXELS],
                "checked_under_a_reading": hits[px.READING],
                "open": hits[px.OPEN],
                "differing_cases": len(differing),
                "rules": {
                    rid: {"clause": rule.clause, "kind": rule.kind, "text": rule.text,
                          "pixels": hits.get(rid, 0), "differing_cases": misses.get(rid, 0),
                          "explains_cases": explains.get(rid, 0)}
                    for rid, rule in cls.rules.items()},
            }
            unused = [rid for rid in cls.rules if not hits.get(rid)]
            if unused:
                print(f"     never reached: {', '.join(unused)}")
    return failed


def run_geometry(args, models: dict[str, type[geo.MeshModel]], report: dict[str, dict],
                 repro_dir: Path | None) -> int:
    """Run the geometry models against the runner's mesh dump; the number of failures."""
    failed = 0
    cases = args.seeds * args.batch
    totals: collections.Counter = collections.Counter()
    with fw.scratch() as tmp, worker_map(args, args.seeds) as dispatch:
        work = Path(tmp)
        for name, cls in models.items():
            hits: collections.Counter = collections.Counter()
            misses: collections.Counter = collections.Counter()
            differing: list[geo.GeoCase] = []
            for seed, result, error in seed_results(args, geo.run_seed, args.runner, cls, work,
                                                    dispatch):
                if error:
                    print(f"FAIL {name} seed {seed}: {error}")
                    failed += 1
                    continue
                found, seed_hits = result
                hits.update(seed_hits)
                differing.extend(found)
                for case in found:
                    for rule in {m.rule for m in case.mismatches}:
                        misses[rule] += 1
            checked = sum(v for k, v in hits.items() if ":" not in k and k != fw.READING)
            reading = hits[fw.READING]
            opened = sum(v for k, v in hits.items() if k.startswith("open:"))
            totals.update(checked=checked, reading=reading, open=opened, cases=cases,
                          differing=len(differing))
            status = "ok  " if not differing else "FAIL"
            print(f"{status} {name}: {checked} mesh values checked ({reading} under a stated "
                  f"reading), {opened} left open by the clause, {len(differing)} of {cases} "
                  "cases differ")
            report_geometry(args, name, cls, differing, misses, repro_dir)
            failed += len(differing)
            report[name] = {
                "kind": "geometry",
                "node": cls.node,
                "covers": list(cls.covers),
                "cases": cases,
                "checked": checked,
                "checked_under_a_reading": reading,
                "open": opened,
                "differing_cases": len(differing),
                "rules": {
                    rid: {"clause": rule.clause, "kind": rule.kind, "text": rule.text,
                          "checked": hits.get(rid, 0) + hits.get("also:" + rid, 0),
                          "open": hits.get("open:" + rid, 0),
                          "differing_cases": misses.get(rid, 0)}
                    for rid, rule in cls.rules.items()},
            }
            unused = [rid for rid, rule in cls.rules.items()
                      if rule.kind != "open" and not hits.get(rid) and not hits.get("also:" + rid)]
            if unused:
                print(f"     never reached: {', '.join(unused)}")
    print(f"{len(models)} geometry models, {totals['cases']} cases: {totals['checked']} mesh "
          f"values checked ({totals['reading']} under a stated reading), {totals['open']} left "
          f"open, {totals['differing']} cases differ")
    return failed


def report_geometry(args, name: str, cls: type[geo.MeshModel], differing: list[geo.GeoCase],
                    misses: collections.Counter, repro_dir: Path | None) -> None:
    """Each differing rule of a geometry model once, with a one-Shape repro scene."""
    first: dict[str, geo.GeoCase] = {}
    for case in differing:
        for rule in sorted({m.rule for m in case.mismatches}):
            first.setdefault(rule, case)
    for rule, case in first.items():
        spec = cls.rules[rule]
        kind = "" if spec.kind == "determined" else f" ({spec.kind})"
        print(f"     [{rule}] §{spec.clause}{kind}: {spec.text}")
        print(f"       first at seed {case.seed} case {case.index}; {misses[rule]} cases")
        for m in [m for m in case.mismatches if m.rule == rule][:3]:
            print(f"       {m.line()}")
        if repro_dir:
            stem = f"{name}-{rule}-{case.seed}-{case.index}"
            (repro_dir / f"{stem}.x3d").write_text(geo.repro(cls, case.seed, args.batch,
                                                             case.index))
            (repro_dir / f"{stem}.scenario").write_text(geo.SCENARIO)
            print(f"       repro: {repro_dir / stem}.x3d")


def cmd_run(args) -> int:
    behaviour, pixel, geometry = families(args)
    report: dict[str, dict] = {}
    repro_dir = Path(args.repro) if args.repro else None
    if repro_dir:
        repro_dir.mkdir(parents=True, exist_ok=True)
    failed = 0
    if behaviour:
        failed += run_behaviour(args, behaviour, report, repro_dir)
    if pixel:
        failed += run_pixels(args, pixel, report, repro_dir)
    if geometry:
        failed += run_geometry(args, geometry, report, repro_dir)
    if args.report:
        Path(args.report).write_text(json.dumps(report, indent=1) + "\n")
    return 1 if failed else 0


def selfcheck_model(args, work, cls):
    # Keep the early exit per model: later seeds are unnecessary once all its
    # rules have been caught, regardless of when other models finish.
    pixel = issubclass(cls, px.PixelModel)
    geometry = issubclass(cls, geo.MeshModel)
    checkable = [rid for rid, rule in cls.rules.items() if pixel or rule.kind != "open"]
    target = set(checkable)
    caught: set[str] = set()
    missed: set[str] = set()
    quiet: set[str] = set()
    loud: set[str] = set()
    for seed in range(args.first, args.first + args.seeds):
        if caught >= target:
            break
        if pixel:
            _, total = px.run_seed(args.renderer, cls, seed, args.batch, work)
            got, lost, unsent = total.caught, total.missed, set()
        elif geometry:
            got, lost = geo.selfcheck_seed(args.runner, cls, seed, args.batch, work)
            unsent = set()
        else:
            try:
                got, lost, unsent = fw.selfcheck_seed(args.runner, cls, seed, args.batch, work)
            except fw.Skipped as error:
                return error
        caught |= got
        missed |= lost
        quiet |= unsent
        loud |= lost - unsent
    return checkable, caught, missed, quiet - loud


def cmd_selfcheck(args) -> int:
    """Falsify each rule's predictions; the comparison must report every one."""
    behaviour, pixel, geometry = families(args)
    models = [*behaviour.items(), *pixel.items(), *geometry.items()]
    failed = 0
    with fw.scratch() as tmp, worker_map(args, len(models)) as dispatch:
        results = dispatch(partial(selfcheck_model, args, Path(tmp)), [cls for _, cls in models])
        for (name, _), result in zip(models, results):
            if isinstance(result, fw.Skipped):
                failed += skipped(args, name, result)
            else:
                failed += report_selfcheck(name, *result)
    return 1 if failed else 0


def report_selfcheck(name: str, checkable: list[str], caught: set[str], missed: set[str],
                     unsent: set[str] = frozenset()) -> int:
    blind = sorted(set(checkable) - caught)
    for rid in blind:
        why = ("it only allows events (MAY) and no generated case sent one" if rid in unsent
               else "falsified, and the run still passed" if rid in missed
               else "no generated case reached it")
        print(f"FAIL {name}: rule '{rid}' cannot fail: {why}")
    if not blind:
        print(f"ok   {name}: all {len(checkable)} checked rules fail when falsified")
    return len(blind)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    run = sub.add_parser("run")
    run.add_argument("--runner")
    run.add_argument("--renderer")
    run.add_argument("--models")
    run.add_argument("--requires")
    run.add_argument("--seeds", type=int, default=20)
    run.add_argument("--first", type=int, default=0)
    run.add_argument("--batch", type=int, default=25)
    run.add_argument("--report")
    run.add_argument("--repro")
    run.add_argument("--tolerance", type=float)
    run.set_defaults(fn=cmd_run)
    self_check = sub.add_parser("selfcheck")
    self_check.add_argument("--runner")
    self_check.add_argument("--renderer")
    self_check.add_argument("--models")
    self_check.add_argument("--requires")
    self_check.add_argument("--seeds", type=int, default=20)
    self_check.add_argument("--first", type=int, default=0)
    self_check.add_argument("--batch", type=int, default=25)
    self_check.add_argument("--tolerance", type=float)
    self_check.set_defaults(fn=cmd_selfcheck)
    for command in (run, self_check):
        command.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    rules = sub.add_parser("rules")
    rules.add_argument("--models")
    rules.set_defaults(fn=cmd_rules)
    args = ap.parse_args()
    if getattr(args, "tolerance", None) is not None:
        try:
            px.set_tolerance(args.tolerance)
        except ValueError as e:
            ap.error(str(e))
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
