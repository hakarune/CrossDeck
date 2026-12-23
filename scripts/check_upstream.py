#!/usr/bin/env python3
"""Checks docs/crossdeck/upstream.md against git.

The document names the CrossPoint commit CrossDeck is based on, and every file
of CrossPoint's that CrossDeck changes or removes, and every place it adds.
This compares that with what git says and lists what is missing or out of
date. Exit code 1 when they differ. Run it after a merge from CrossPoint and
before a release:

    python scripts/check_upstream.py            # check
    python scripts/check_upstream.py --list     # also print the differences by kind
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "docs" / "crossdeck" / "upstream.md"
SECTIONS = {"## Changed": "M", "## Removed": "D", "## Added": "A"}
WORDS = {"M": "changed", "D": "removed", "A": "added"}


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True, encoding="utf-8").stdout


def main():
    text = DOC.read_text(encoding="utf-8")
    base = re.search(r"^Base commit: `([0-9a-f]{7,40})`", text, re.M)
    if not base:
        sys.exit("upstream.md names no base commit")
    base = base.group(1)

    listed = {"M": [], "D": [], "A": []}
    kind = None
    for line in text.splitlines():
        if line.startswith("## "):
            kind = next((k for title, k in SECTIONS.items() if line.startswith(title)), None)
        elif kind and line.startswith("| `"):
            listed[kind] += re.findall(r"`([^`]+)`", line.split("|")[1])

    # The working tree too, so that it can be run before a commit.
    actual = {"M": [], "D": [], "A": []}
    for line in git("diff", "--no-renames", "--name-status", base).splitlines():
        status, path = line.split("\t", 1)
        actual[{"T": "M"}.get(status[0], status[0])].append(path)
    actual["A"] += git("ls-files", "--others", "--exclude-standard").splitlines()

    problems = 0
    for kind, paths in actual.items():
        covered = set()
        for path in paths:
            hits = [name for name in listed[kind] if path == name or (name.endswith("/") and path.startswith(name))]
            covered.update(hits)
            if not hits:
                problems += 1
                print(f"not in upstream.md: {WORDS[kind]} {path}")
        for name in listed[kind]:
            if name not in covered:
                problems += 1
                print(f"out of date in upstream.md: {name} is no longer {WORDS[kind]}")
        if "--list" in sys.argv:
            print(f"{WORDS[kind]}:", *sorted(paths), sep="\n  ")

    ahead = subprocess.run(["git", "rev-list", "--count", f"{base}..crosspoint/develop"], cwd=ROOT, capture_output=True, text=True)
    if ahead.returncode == 0:
        print(f"CrossPoint's develop, as last fetched, has {ahead.stdout.strip()} commits after the base")
    print(f"base {base}: {len(actual['M'])} changed, {len(actual['D'])} removed, {len(actual['A'])} added, {problems} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
