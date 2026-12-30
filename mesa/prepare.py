#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Fetch the pinned Mesa commit, apply the patches and check every hash.

Usage: python3 mesa/prepare.py --output ../turnip-src [--source <git url or path>]
"""
import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def main() -> int:
    lock = json.loads((HERE / "lock.json").read_text(encoding="utf-8"))
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--output", type=Path, required=True, help="new directory")
    ap.add_argument("--source", default=lock["mesa"]["url"])
    args = ap.parse_args()
    out = args.output.resolve()
    if out.exists():
        sys.exit(f"{out} already exists")

    for p in lock["patches"]:
        digest = hashlib.sha256((HERE / "patches" / p["file"]).read_bytes()).hexdigest()
        if digest != p["sha256"]:
            sys.exit(f"{p['file']}: hash mismatch (line endings changed?)")

    def git(*cmd: str) -> str:
        return subprocess.run(["git", "-C", str(out), "-c", "core.autocrlf=false", *cmd],
                              check=True, stdout=subprocess.PIPE, text=True).stdout.strip()

    out.mkdir(parents=True)
    git("init", "-q")
    git("fetch", "-q", "--depth", "1", args.source, lock["mesa"]["commit"])
    git("checkout", "-q", "--detach", "FETCH_HEAD")
    if git("rev-parse", "HEAD") != lock["mesa"]["commit"]:
        sys.exit("unexpected Mesa commit")
    for p in lock["patches"]:
        git("apply", "--index", str(HERE / "patches" / p["file"]))
    tree = git("write-tree")
    if tree != lock["result_tree"]:
        sys.exit(f"unexpected result tree {tree}")
    print(f"OK: {out} (tree {tree})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
