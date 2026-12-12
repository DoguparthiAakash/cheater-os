#!/usr/bin/env python3
"""Fetch pinned upstream sources declared in sources.lock.

Only components marked used=true are fetched by default. --all fetches every
component with a real commit hash. Existing checkouts are verified, not
silently updated; use --force to re-clone a component.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def git(args: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], cwd=cwd, text=True,
                          capture_output=True)


def head(path: Path) -> str:
    r = git(["rev-parse", "HEAD"], cwd=path)
    return r.stdout.strip() if r.returncode == 0 else ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--all", action="store_true", help="fetch every pinned component")
    ap.add_argument("--component", action="append", default=[], help="fetch one component by name")
    ap.add_argument("--force", action="store_true", help="re-clone existing paths")
    args = ap.parse_args()

    lock = json.loads((ROOT / "sources.lock").read_text())
    components = lock["components"]
    selected = []
    for name, c in components.items():
        if args.component:
            if name in args.component:
                selected.append((name, c))
        elif args.all or c.get("used"):
            selected.append((name, c))

    if not selected:
        print("Nothing selected.")
        return 0

    failures = 0
    for name, c in selected:
        dest = ROOT / c["path"]
        commit = c.get("commit", "")
        if commit.startswith("TO_BE"):
            print(f"[skip] {name}: commit is not pinned yet ({commit})")
            continue
        if dest.exists() and (dest / ".git").exists() and not args.force:
            actual = head(dest)
            if actual == commit:
                print(f"[ok]   {name} @ {actual[:12]} ({c['path']})")
            else:
                print(f"[warn] {name}: existing checkout {actual[:12]} != lock {commit[:12]}")
                print(f"       not modifying it; use --force to replace.")
                failures += 1
            continue
        if dest.exists() and args.force:
            subprocess.run(["rm", "-rf", str(dest)], check=True)
        dest.parent.mkdir(parents=True, exist_ok=True)
        print(f"[fetch] {name}: {c['repository']} @ {c.get('tag', commit[:12])}")
        cmd = ["clone", "--depth", "1"]
        if c.get("tag") and not c["tag"].startswith("xnu-8796"):
            cmd += ["--branch", c["tag"]]
        cmd += [c["repository"], str(dest)]
        r = git(cmd)
        if r.returncode != 0:
            print(r.stderr.strip())
            failures += 1
            continue
        actual = head(dest)
        if actual != commit:
            # Tag may point at an annotated tag's commit; allow checkout fallback.
            r = git(["fetch", "--depth", "1", "origin", commit], cwd=dest)
            if r.returncode == 0:
                git(["checkout", "--detach", commit], cwd=dest)
                actual = head(dest)
        if actual == commit:
            print(f"[ok]   {name} @ {actual[:12]}")
        else:
            print(f"[warn] {name}: fetched {actual[:12]}, lock says {commit[:12]}")
            failures += 1

    print(f"\n{len(selected)} component(s) selected, {failures} problem(s).")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
