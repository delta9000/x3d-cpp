"""Keep the by-hand commands of docs/wiki/reference/gates.md equal to the mise tasks."""
import re
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_the_commands_without_mise_are_those_of_the_ci_tasks():
    tasks = tomllib.loads((ROOT / "mise.toml").read_text(encoding="utf-8"))["tasks"]
    page = (ROOT / "docs/wiki/reference/gates.md").read_text(encoding="utf-8")
    section = page.split("### Commands without mise\n")[1].split("\n## ")[0]
    listed = {name: re.findall(r"`([^`]+)`", cell)
              for name, cell in re.findall(r"^\| `([\w-]+)` \| (.+) \|$", section, re.M)}

    def commands(name):
        runs = [command for needed in tasks[name].get("depends", []) for command in commands(needed)]
        for line in tasks[name]["run"].strip().splitlines():
            line = re.sub(r'^\[ .* \] \|\| ', "", line).replace('"$CORPUS"', ".x3d-corpus")
            if not re.match(r"echo |CORPUS=", line):
                runs.append(line)
        return runs

    assert listed == {name: commands(name) for name in tasks["ci"]["depends"]}
