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

def unique_fields(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Duplicate review field")
    return result


def rows(path, git):
    result = {}
    for row in csv.DictReader(git("show", ":" + path).decode("utf-8").splitlines()):
        if not row["path"] or row["path"] in result:
            raise ValueError("Duplicate or empty inventory path: " + row["path"])
        result[row["path"]] = row
    return result


def supported(row, fields):
    return all((row.get(k) or "").strip().upper() not in ("", "UNKNOWN", "UNVERIFIED", "PENDING")
               for k in fields)


def inventory_errors(assets, deps, git):
    errors = []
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
        if status == "VERIFIED" and not supported(row, ("license", "source", "evidence")):
            errors.append("Missing asset review evidence: " + path)
    for path, row in deps.items():
        if not any(path == link or path.startswith(link + "/") for link in links):
            errors.append("Stale dependency entry: " + path)
        if row["status"] not in ("VERIFIED", "PENDING per-file and distribution review"):
            errors.append("Invalid dependency status: " + path)
        fields = ("license_indication", "upstream", "evidence")
        if row["status"] == "VERIFIED":
            fields += ("linkage",)
        if not supported(row, fields):
            errors.append("Missing dependency review evidence: " + path)
    print("Assets:", len(assets), "Dependencies:", len(deps), "Direct gitlinks:", len(links))
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--release", action="store_true")
    mode.add_argument("--scope", choices=("Windows", "R11", "source", "recursive"),
                      help="single candidate at the current checkout root, never global release")
    parser.add_argument("--artifacts", type=pathlib.Path)
    parser.add_argument("--reviews", type=pathlib.Path, help="explicit human decisions for the exact candidate")
    args = parser.parse_args()
    if not (args.scope or args.release) and (args.reviews or args.artifacts):
        parser.error("choose --scope or --release for candidate checks")
    root = pathlib.Path.cwd() if args.scope or args.release else ROOT

    def git(*cmd):
        return subprocess.check_output(["git", *cmd], cwd=root)

    if (args.scope or args.release) and git("rev-parse", "--show-prefix").strip():
        parser.error("run from the candidate checkout root")
    try:
        assets = rows("docs/audit/ASSET_INVENTORY.csv", git)
        deps = rows("docs/audit/DEPENDENCY_INVENTORY.csv", git)
        errors = inventory_errors(assets, deps, git)
    except (ValueError, KeyError, csv.Error, subprocess.CalledProcessError) as exc:
        print("ERROR: inventory:", exc)
        return 1
    if args.release or args.scope:
        import tarfile
        import zipfile
        from release_content import audit
        try:
            reviews = json.loads(args.reviews.read_bytes(), object_pairs_hook=unique_fields) if args.reviews else {}
            if not isinstance(reviews, dict):
                raise ValueError("Invalid review file")
            errors.extend(audit(args.artifacts, reviews, assets, deps, git, root, args.scope))
        except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile, tarfile.TarError, subprocess.CalledProcessError) as exc:
            errors.append(f"{args.scope or 'Release'} inputs: {exc}")
    for error in errors:
        print("ERROR:", error)
    print("FAIL" if errors else f"{args.scope} evidence consistent for this scope only. No distribution permission" if args.scope
          else "Release evidence consistent. No distribution permission" if args.release
          else "Inventory consistency OK; not legal clearance")
    return int(bool(errors))

if __name__ == "__main__":
    sys.exit(main())
