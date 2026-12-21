#!/usr/bin/env python3
"""Decide whether a scheduled CI run can skip a commit CI already tested.

Prints `skip=true` or `skip=false` for the workflow's `changes` job. Scheduled
runs of the same commit that skipped every job do not count as tests. When the
run that tested the commit failed, exits 1 so that the skipping run fails too:
the other jobs still skip, and `main` stays red until a rerun or a new commit
passes.
"""

import json
import os
import subprocess
import sys

# A job every full run has, and one only the nightly run has.
ANY_JOB = "C++ build + ctest"
NIGHTLY_JOB = "C++ baseline matrix"
FINISHED = ("success", "failure")


def tested_by(runs, jobs_of, nightly):
    """The newest finished run (newest first) that ran the jobs, or None."""
    job = NIGHTLY_JOB if nightly else ANY_JOB
    for run in runs:
        if run["conclusion"] in FINISHED and any(
            j["name"].startswith(job) and j["conclusion"] in FINISHED
            for j in jobs_of(run["id"])
        ):
            return run
    return None


def gh(path):
    return json.loads(subprocess.run(["gh", "api", path], check=True, capture_output=True, text=True).stdout)


def main():
    repo, sha = os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_SHA"]
    if os.environ["GITHUB_EVENT_NAME"] != "schedule":
        print("skip=false")
        return 0
    runs = gh(f"repos/{repo}/actions/workflows/ci.yml/runs?event=schedule&branch=main"
              f"&status=completed&head_sha={sha}&per_page=100")["workflow_runs"]
    run = tested_by(runs, lambda i: gh(f"repos/{repo}/actions/runs/{i}/jobs?per_page=100")["jobs"],
                    os.environ["NIGHTLY"] == "true")
    print(f"skip={'true' if run else 'false'}")
    if run and run["conclusion"] == "failure":
        print(f"::error::{sha} failed its last full scheduled run and has not changed: {run['html_url']}",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
