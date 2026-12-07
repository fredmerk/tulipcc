# SPDX-License-Identifier: MIT
"""Review committed footprint snapshots; no build, writes or target access."""
import argparse
import csv
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
HISTORY = ROOT / "docs/hardening/footprint/history"


def review(records):
    previous = {}
    for r in sorted(records, key=lambda x: (x["captured_at"], x["revision"], x["stage"])):
        if r.get("schema") != 1:
            raise ValueError("Unsupported snapshot schema")
        target = r["target"]
        metrics = r["metrics"]
        profile = r.get("profile_id")
        comparable = bool(profile) and (r.get("tracked_worktree_dirty") is False or bool(r.get("reviewed_bootstrap_fingerprint")))
        primary = {"esp32-TULIP4_R11": "app_bytes", "windows-x64": "exe_bytes"}.get(target)
        if primary is None or primary not in metrics:
            raise ValueError("Missing primary metric or unknown target")
        if any(type(v) is not int or (v < 0 and k != "ota_free_bytes") for k, v in metrics.items()):
            raise ValueError("Invalid byte metric")
        if metrics[primary] <= 0:
            raise ValueError("Empty primary artifact")
        flags = []
        if target == "esp32-TULIP4_R11":
            slot, free = metrics["ota_slot_bytes"], metrics["ota_free_bytes"]
            if slot <= 0 or slot - metrics[primary] != free:
                raise ValueError("Inconsistent OTA accounting")
            if free < 0:
                flags.append("OTA_OVERFLOW")
            elif free * 10 < slot:
                flags.append("OTA_HEADROOM_LT_10_PERCENT")
        key = (target, profile)
        prior = previous.get(key) if comparable else None
        if prior is not None and target == "esp32-TULIP4_R11":
            growth = metrics[primary] - prior[primary]
            if growth * 100 >= prior[primary]:
                flags.append("APP_GROWTH_GE_1_PERCENT")
            if prior["ota_free_bytes"] - metrics["ota_free_bytes"] >= 32768:
                flags.append("OTA_MARGIN_LOSS_GE_32_KIB")
        for metric, value in sorted(metrics.items()):
            old = prior.get(metric) if prior is not None else None
            yield dict(date=r["captured_at"], target=target, stage=r["stage"],
                       revision=r["revision"], profile=profile or "historical",
                       metric=metric, bytes=value,
                       delta_bytes=None if old is None else value-old,
                       flags=";".join(flags) if metric == primary else "")
        if comparable:
            previous[key] = metrics


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--history", type=Path, default=HISTORY)
    p.add_argument("--target", choices=["esp32-TULIP4_R11", "windows-x64"])
    p.add_argument("--metric")
    p.add_argument("--format", choices=["csv", "json"], default="csv")
    args = p.parse_args()
    try:
        paths = sorted(args.history.glob("*.json"))
        if not paths:
            raise ValueError("No footprint snapshots found")
        rows = list(review([json.loads(path.read_text(encoding="utf-8")) for path in paths]))
        rows = [r for r in rows if not args.target or r["target"] == args.target]
        # Overflow must not be hidden by filtering to a different metric.
        overflow = any("OTA_OVERFLOW" in r["flags"] for r in rows)
        rows = [r for r in rows if not args.metric or r["metric"] == args.metric]
        if args.format == "json":
            print(json.dumps(rows, indent=2))
        else:
            writer = csv.DictWriter(sys.stdout, fieldnames=["date", "target", "stage", "revision", "profile", "metric", "bytes", "delta_bytes", "flags"], lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        return 2 if overflow else 0
    except (OSError, ValueError, KeyError, TypeError) as e:
        print("ERROR: " + str(e), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
