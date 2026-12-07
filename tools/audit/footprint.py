# SPDX-License-Identifier: MIT
"""Host-only, append-only build footprint snapshots. No build or flash."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
HISTORY = ROOT / "docs/hardening/footprint/history"
TARGETS = ("esp32-TULIP4_R11", "windows-x64")
REQUIRED_PROFILE = ("target", "build_type", "toolchain", "configuration", "diagnostics")
NAME = re.compile(r"[a-z][a-z0-9_]*")
STAGE = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]*")


def digest_file(path):
    h = hashlib.sha256()
    size = 0
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            size += len(chunk)
            h.update(chunk)
    return {"bytes": size, "sha256": h.hexdigest()}


def digest_json(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode()).hexdigest()


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def named_files(values):
    result = {}
    for value in values:
        name, sep, path = value.partition("=")
        if not sep or not NAME.fullmatch(name) or not path or name in result:
            raise ValueError("Expected distinct name=path: " + value)
        result[name] = digest_file(Path(path))
    return result


def make_metrics(target, artifacts, slot):
    required = "app" if target == TARGETS[0] else "exe"
    if required not in artifacts or artifacts[required]["bytes"] <= 0:
        raise ValueError("Missing or empty " + required + " artifact")
    reserved = {"ota_slot", "ota_free"}
    if reserved.intersection(artifacts):
        raise ValueError("Reserved artifact name")
    metrics = {name + "_bytes": value["bytes"] for name, value in artifacts.items()}
    if target == TARGETS[0]:
        if slot is None or slot <= 0:
            raise ValueError("Positive effective OTA slot capacity required")
        metrics["ota_slot_bytes"] = slot
        metrics["ota_free_bytes"] = slot - metrics["app_bytes"]
    elif slot is not None:
        raise ValueError("OTA capacity is only applicable to ESP32")
    return metrics


# These are the only expected local bootstrap paths identified in BUILD_BASELINE.md.
# A flag does not certify their contents: the operator must review the exact diffs.
BOOTSTRAP_PATHS = {"mpy-cross/Makefile", "mpy-cross/Makefile.bak",
                   "ports/esp32/mpconfigport.h"}


def reviewed_bootstrap_fingerprint():
    if git("status", "--porcelain=v1", "--untracked-files=no", "--ignore-submodules=dirty"):
        raise ValueError("Tracked root changes or gitlink revision changes prevent bootstrap comparison")
    root_status = git("status", "--porcelain=v1", "-z", "--untracked-files=no", "--ignore-submodules=none")
    entries = [item for item in root_status.split(b"\0") if item]
    if any(item != b" M micropython" for item in entries):
        raise ValueError("Unexpected root/submodule status; review separately")
    submodules = git("submodule", "status", "--recursive")
    if any(line.startswith((b"+", b"U")) for line in submodules.splitlines()):
        raise ValueError("Recursive gitlink mismatch or conflict")
    mp = ROOT / "micropython"
    raw = git("-C", str(mp), "status", "--porcelain=v1", "-z", "--untracked-files=all", "--ignore-submodules=none")
    changed = {}
    for item in (item for item in raw.split(b"\0") if item):
        status, name = item[:2], item[3:].decode("utf-8")
        if name not in BOOTSTRAP_PATHS or status not in (b" M", b"M ", b"MM", b"??"):
            raise ValueError("Unexpected MicroPython change; inspect submodule status")
        changed[name] = digest_file(mp / name)
    # Hash contents, not staging flags, so identical staged/unstaged expected
    # patches can be compared. Review original diffs/untracked files beforehand.
    if not changed:
        raise ValueError("No bootstrap changes found; omit --reviewed-bootstrap for a clean build")
    return digest_json(changed)


def capture(args):
    if not STAGE.fullmatch(args.stage):
        raise ValueError("Use a simple stage identifier")
    profile = json.loads(args.profile.read_text(encoding="utf-8-sig"))
    if not isinstance(profile, dict) or any(k not in profile or profile[k] is None or profile[k] == "" or profile[k] == {} for k in REQUIRED_PROFILE):
        raise ValueError("Profile must specify target, build_type, toolchain, configuration and diagnostics")
    if profile["target"] != args.target:
        raise ValueError("Profile target mismatch")
    revision = git("rev-parse", "HEAD").decode().strip()
    if args.built_revision != revision:
        raise ValueError("Recorded build revision must equal current HEAD")
    artifacts = named_files(args.artifact)
    metrics = make_metrics(args.target, artifacts, args.slot_bytes)
    log = digest_file(args.build_log)
    if not log["bytes"]:
        raise ValueError("Empty build log")
    status = git("status", "--porcelain=v1", "--untracked-files=no", "--ignore-submodules=none")
    submodules = git("submodule", "status", "--recursive")
    bootstrap = reviewed_bootstrap_fingerprint() if args.reviewed_bootstrap else None
    # Keep clean and reviewed bootstrap builds in distinct comparison series.
    identity = digest_json({"profile": profile, "ota_slot_bytes": args.slot_bytes,
                            "reviewed_bootstrap_fingerprint": bootstrap})
    now = datetime.now(timezone.utc)
    record = {
        "schema": 1, "stage": args.stage, "captured_at": now.isoformat(),
        "revision": revision, "target": args.target, "profile_id": identity,
        "profile": profile, "provenance": "operator-attested successful build; artifact hashes captured locally",
        "tracked_worktree_dirty": bool(status),
        "reviewed_bootstrap_fingerprint": bootstrap,
        "tracked_status_sha256": hashlib.sha256(status).hexdigest(),
        "recursive_gitlinks_sha256": hashlib.sha256(submodules).hexdigest(),
        "build_log": log, "artifacts": artifacts, "metrics": metrics,
        "reports": named_files(args.report_file),
    }
    # Exclusive creation: never overwrite existing measurements.
    args.history.mkdir(parents=True, exist_ok=True)
    name = now.strftime("%Y%m%dT%H%M%S%fZ") + "-" + args.target + "-" + args.stage + "-" + revision[:12] + ".json"
    path = args.history / name
    with path.open("x", encoding="utf-8") as f:
        json.dump(record, f, indent=2, sort_keys=True)
        f.write("\n")
    print(path)
    if metrics.get("ota_free_bytes", 0) < 0:
        print("WARNING: application exceeds OTA slot; measurement retained.", file=sys.stderr)
        return 2
    return 0


def load_records(history):
    records = []
    for path in sorted(history.glob("*.json")):
        record = json.loads(path.read_text(encoding="utf-8"))
        if record.get("schema") != 1:
            raise ValueError("Unsupported snapshot schema: " + path.name)
        records.append(record)
    return sorted(records, key=lambda r: (r["captured_at"], r["revision"], r["stage"]))


def trend(records, metric):
    previous = {}
    for r in records:
        if metric not in r["metrics"]:
            continue
        value = r["metrics"][metric]
        profile = r.get("profile_id")
        # Dirty snapshots need explicitly reviewed, matching bootstrap content.
        # Incomplete historical profiles remain visible without a delta.
        key = (r["target"], profile)
        comparable = bool(profile) and (r.get("tracked_worktree_dirty") is False or bool(r.get("reviewed_bootstrap_fingerprint")))
        delta = value - previous[key] if comparable and key in previous else None
        if comparable:
            previous[key] = value
        yield r, value, delta


def report(args):
    print("date | target | stage | revision | profile | " + args.metric + " | delta bytes")
    for r, value, delta in trend(load_records(args.history), args.metric):
        if args.target and r["target"] != args.target:
            continue
        print(" | ".join((r["captured_at"][:10], r["target"], r["stage"], r["revision"][:12],
                          (r.get("profile_id") or "historical")[:12], str(value),
                          "n/a" if delta is None else "%+d" % delta)))
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    c = commands.add_parser("capture")
    c.add_argument("--target", choices=TARGETS, required=True)
    c.add_argument("--stage", required=True)
    c.add_argument("--profile", type=Path, required=True)
    c.add_argument("--built-revision", required=True)
    c.add_argument("--build-log", type=Path, required=True)
    c.add_argument("--artifact", action="append", required=True)
    c.add_argument("--report-file", action="append", default=[])
    c.add_argument("--slot-bytes", type=int)
    c.add_argument("--reviewed-bootstrap", action="store_true",
                   help="Operator reviewed expected MicroPython bootstrap diffs; fingerprint exact changed files")
    c.add_argument("--history", type=Path, default=HISTORY)
    c.set_defaults(handler=capture)
    r = commands.add_parser("report")
    r.add_argument("--metric", default="app_bytes")
    r.add_argument("--target", choices=TARGETS)
    r.add_argument("--history", type=Path, default=HISTORY)
    r.set_defaults(handler=report)
    args = parser.parse_args()
    try:
        return args.handler(args)
    except (ValueError, KeyError, TypeError, OSError, subprocess.CalledProcessError) as e:
        print("ERROR: " + str(e), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
