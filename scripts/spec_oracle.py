#!/usr/bin/env python3
"""Spec models: check the runtime against executable readings of the clauses.

  spec_oracle.py run --runner BIN [--models A,B] [--seeds N] [--first S] [--batch K]
                     [--report FILE] [--repro DIR]
  spec_oracle.py selfcheck --runner BIN    falsify each rule; the run must report it
  spec_oracle.py rules                     the rules of every model; needs no build

Format and rules: docs/wiki/reference/spec-models.md.
"""

from __future__ import annotations

import argparse
import collections
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))

from tests import spec_models
from tests.spec_models import framework as fw


def selected(names: str | None) -> dict[str, type[fw.Model]]:
    models = spec_models.all_models()
    if not names:
        return models
    wanted = [n.strip() for n in names.split(",") if n.strip()]
    unknown = [n for n in wanted if n not in models]
    if unknown:
        raise SystemExit(f"error: no such model: {', '.join(unknown)}")
    return {n: models[n] for n in wanted}


def rule_of(cls: type[fw.Model], rule: str) -> fw.Rule:
    return fw.SILENT_RULE if rule == fw.SILENT else cls.rules[rule]


def cmd_rules(args) -> int:
    for name, cls in selected(args.models).items():
        print(f"{name}  ({cls.node})")
        for rid, rule in {**cls.rules, fw.SILENT: fw.SILENT_RULE}.items():
            mark = "" if rule.kind == "determined" else f"  ({rule.kind})"
            print(f"  {rid:18s} §{rule.clause:9s} {rule.text}{mark}")
    return 0


def cmd_run(args) -> int:
    models = selected(args.models)
    report: dict[str, dict] = {}
    totals: collections.Counter = collections.Counter()
    failed = 0
    repro_dir = Path(args.repro) if args.repro else None
    if repro_dir:
        repro_dir.mkdir(parents=True, exist_ok=True)
    with fw.scratch() as tmp:
        work = Path(tmp)
        for name, cls in models.items():
            hits: collections.Counter = collections.Counter()
            misses: collections.Counter = collections.Counter()
            failures: list[fw.CaseResult] = []
            for seed in range(args.first, args.first + args.seeds):
                try:
                    results, seed_hits = fw.run_seed(args.runner, cls, seed, args.batch, work)
                except fw.RunnerError as e:
                    print(f"FAIL {name} seed {seed}: {e}")
                    failed += 1
                    continue
                hits.update(seed_hits)
                for r in results:
                    failures.append(r)
                    for rule in {m.rule for m in r.mismatches}:
                        misses[rule] += 1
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
                        (repro_dir / f"{stem}.x3d").write_text(scene)
                        (repro_dir / f"{stem}.scenario").write_text(scenario)
                        print(f"       repro: {repro_dir / stem}.x3d")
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
    print(f"{len(models)} models, {totals['cases']} cases: {totals['checked']} predictions "
          f"checked ({totals['reading']} under a stated reading), {totals['quiet']} silent ticks "
          f"confirmed, {totals['open']} left open, {totals['differing']} cases differ")
    if args.report:
        Path(args.report).write_text(json.dumps(report, indent=1) + "\n")
    return 1 if failed else 0


def cmd_selfcheck(args) -> int:
    """Falsify each rule's predictions; the comparison must report every one."""
    failed = 0
    with fw.scratch() as tmp:
        work = Path(tmp)
        for name, cls in selected(args.models).items():
            checkable = [rid for rid, rule in cls.rules.items() if rule.kind != "open"]
            caught: set[str] = set()
            missed: set[str] = set()
            for seed in range(args.first, args.first + args.seeds):
                if caught >= set(checkable):
                    break
                got, lost = fw.selfcheck_seed(args.runner, cls, seed, args.batch, work)
                caught |= got
                missed |= lost
            blind = sorted(set(checkable) - caught)
            if blind:
                failed += len(blind)
                for rid in blind:
                    why = ("falsified, and the run still passed" if rid in missed
                           else "no generated case reached it")
                    print(f"FAIL {name}: rule '{rid}' cannot fail: {why}")
            else:
                print(f"ok   {name}: all {len(checkable)} checked rules fail when falsified")
    return 1 if failed else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    run = sub.add_parser("run")
    run.add_argument("--runner", required=True)
    run.add_argument("--models")
    run.add_argument("--seeds", type=int, default=20)
    run.add_argument("--first", type=int, default=0)
    run.add_argument("--batch", type=int, default=25)
    run.add_argument("--report")
    run.add_argument("--repro")
    run.set_defaults(fn=cmd_run)
    self_check = sub.add_parser("selfcheck")
    self_check.add_argument("--runner", required=True)
    self_check.add_argument("--models")
    self_check.add_argument("--seeds", type=int, default=20)
    self_check.add_argument("--first", type=int, default=0)
    self_check.add_argument("--batch", type=int, default=25)
    self_check.set_defaults(fn=cmd_selfcheck)
    rules = sub.add_parser("rules")
    rules.add_argument("--models")
    rules.set_defaults(fn=cmd_rules)
    args = ap.parse_args()
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
