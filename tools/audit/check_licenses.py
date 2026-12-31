# SPDX-License-Identifier: MIT
"""Inventory consistency check, not legal clearance."""
import argparse
import csv
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BASE = "f4a56ba455c795659d1e9ce2330cedde699f2f9c"
ASSETS = re.compile(r"\.(wav|mp3|sf2|ogg|flac|aif|aiff|ttf|otf|woff2?|png|jpg|jpeg|gif|svg|bmp|mid|midi|mp4|webp|ico|obj|bin)$", re.I)

def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)

def rows(path):
    result = {}
    for row in csv.DictReader(git("show", ":" + path).decode("utf-8").splitlines()):
        if not row["path"] or row["path"] in result:
            raise ValueError("Duplicate or empty inventory path: " + row["path"])
        result[row["path"]] = row
    return result

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--artifacts", type=pathlib.Path)
    parser.add_argument("--reviews", type=pathlib.Path, help="independently reviewed decisions for these exact archives")
    args = parser.parse_args()
    errors = []
    assets = rows("docs/audit/ASSET_INVENTORY.csv")
    deps = rows("docs/audit/DEPENDENCY_INVENTORY.csv")
    legacy = {}
    for entry in git("ls-tree", "-r", "-z", BASE).decode("utf-8").split("\0"):
        if entry:
            meta, path = entry.split("\t", 1)
            legacy[path] = meta.split()[2]
    seen = set()
    links = set()
    for entry in git("ls-files", "--stage", "-z").decode("utf-8").split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t", 1)
        mode, sha, stage = meta.split()
        if stage != "0":
            errors.append("Unmerged index: " + path)
            continue
        if mode == "160000":
            links.add(path)
            row = deps.get(path, {})
            if row.get("revision") != sha:
                errors.append("Missing or mismatched dependency: " + path)
            if legacy.get(path) != sha and row.get("status") != "VERIFIED":
                errors.append("New or changed dependency requires review: " + path)
        elif ASSETS.search(path):
            seen.add(path)
            row = assets.get(path, {})
            if row.get("git_blob") != sha:
                errors.append("Missing or mismatched asset: " + path)
            if legacy.get(path) != sha and row.get("status") != "VERIFIED":
                errors.append("New or changed asset requires review: " + path)
    for path in sorted(set(assets) - seen):
        errors.append("Stale asset entry: " + path)
    for path, row in assets.items():
        status = row["status"]
        if status not in ("PENDING", "VERIFIED"):
            errors.append("Invalid asset status: " + path)
        if status == "VERIFIED" and not all(row[k].strip() for k in ("license","source","evidence")):
            errors.append("Missing asset review evidence: " + path)
    for path, row in deps.items():
        if not any(path == link or path.startswith(link + "/") for link in links):
            errors.append("Stale dependency entry: " + path)
        if row["status"] == "VERIFIED" and not all(row[k].strip() and row[k] != "UNKNOWN" for k in ("license_indication","upstream","evidence","linkage")):
            errors.append("Missing dependency review evidence: " + path)
    if args.release:
        from release_content import audit
        try:
            reviews = json.loads(args.reviews.read_bytes()) if args.reviews else {}
            if not isinstance(reviews, dict):
                raise ValueError("Invalid review file")
            errors.extend(audit(args.artifacts, reviews, assets, deps, git))
        except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
            errors.append(f"Release inputs: {exc}")
    print("Assets:", len(assets), "Dependencies:", len(deps), "Direct gitlinks:", len(links))
    for error in errors:
        print("ERROR:", error)
    print("FAIL" if errors else "Release evidence consistent" if args.release
          else "Inventory consistency OK; not legal clearance")
    return int(bool(errors))

if __name__ == "__main__":
    sys.exit(main())
