#!/usr/bin/env python3
"""Reproducible synthetic-data benchmark for the PRIME C++ allocation CLI.

This is a measurement tool, not a performance gate. It records the exact
workload dimensions, executable hash, platform, validation time, allocation
time, and output counts so runs can be compared on like-for-like hosts.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import platform
import subprocess
import sys
import tempfile
import time
from datetime import date, datetime, timedelta
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
OFFICER_FIELDS = (
    "id", "name", "role", "skills", "home_zone",
    "available_hours", "max_hours", "active",
)
DEMAND_FIELDS = (
    "shift_id", "shift_start", "shift_end", "zone", "role", "skill",
    "required_count", "priority", "shift_hours",
)
SKILLS = ("traffic", "patrol", "community", "response", "events")


def write_synthetic_inputs(
    officers_path: Path,
    demand_path: Path,
    officer_count: int,
    days: int,
    zone_count: int,
    required_per_demand: int,
) -> tuple[int, int]:
    """Write deterministic and valid CSV inputs; return demand rows and slots."""
    zones = tuple("Zone-{0:02d}".format(i + 1) for i in range(zone_count))

    with officers_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=OFFICER_FIELDS)
        writer.writeheader()
        for index in range(officer_count):
            zone = zones[index % zone_count]
            skill = SKILLS[(index // zone_count) % len(SKILLS)]
            writer.writerow({
                "id": "OFF-{0:07d}".format(index + 1),
                "name": "Synthetic Officer {0:07d}".format(index + 1),
                "role": "Constable",
                "skills": skill,
                "home_zone": zone,
                "available_hours": 40,
                "max_hours": 40,
                "active": "true",
            })

    base_day = date(2026, 1, 5)
    demand_rows = 0
    total_slots = 0
    with demand_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=DEMAND_FIELDS)
        writer.writeheader()
        for day_index in range(days):
            work_day = base_day + timedelta(days=day_index)
            shift_id = "SHIFT-{0}".format(work_day.strftime("%Y%m%d"))
            for zone_index, zone in enumerate(zones):
                skill = SKILLS[(day_index + zone_index) % len(SKILLS)]
                writer.writerow({
                    "shift_id": shift_id,
                    "shift_start": datetime.combine(work_day, datetime.min.time()).replace(hour=6).strftime("%Y-%m-%dT%H:%M"),
                    "shift_end": datetime.combine(work_day, datetime.min.time()).replace(hour=14).strftime("%Y-%m-%dT%H:%M"),
                    "zone": zone,
                    "role": "Constable",
                    "skill": skill,
                    "required_count": required_per_demand,
                    "priority": 1 + (day_index % 5),
                    "shift_hours": 8,
                })
                demand_rows += 1
                total_slots += required_per_demand
    return demand_rows, total_slots


def count_csv_rows(path: Path) -> int:
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        return sum(1 for _ in csv.DictReader(handle))


def count_unfilled_slots(path: Path) -> int:
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        return sum(int(row["remaining_count"]) for row in reader)


def run_checked(command: list[str], operation: str) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(
            command,
            check=True,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=1800,
            shell=False,
        )
    except subprocess.CalledProcessError as exc:
        detail = (exc.stderr or exc.stdout or "no diagnostic output").strip()
        raise RuntimeError("{0} failed: {1}".format(operation, detail[-3000:])) from exc
    except subprocess.TimeoutExpired as exc:
        raise RuntimeError("{0} exceeded the 30-minute benchmark safety timeout".format(operation)) from exc


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, default=None,
                        help="Path to the compiled PRIME executable.")
    parser.add_argument("--officers", type=int, default=5000,
                        help="Synthetic officer count (1-100000; default: 5000).")
    parser.add_argument("--days", type=int, default=30,
                        help="Number of daily shifts (1-1000; default: 30).")
    parser.add_argument("--zones", type=int, default=5,
                        help="Number of zones (1-20; default: 5).")
    parser.add_argument("--required-per-demand", type=int, default=3,
                        help="Required people per zone/day demand (1-1000; default: 3).")
    parser.add_argument("--json-output", type=Path, default=None,
                        help="Optional path for the JSON result.")
    args = parser.parse_args()
    if not 1 <= args.officers <= 100000:
        parser.error("--officers must be between 1 and 100000")
    if not 1 <= args.days <= 1000:
        parser.error("--days must be between 1 and 1000")
    if not 1 <= args.zones <= 20:
        parser.error("--zones must be between 1 and 20")
    if not 1 <= args.required_per_demand <= 1000:
        parser.error("--required-per-demand must be between 1 and 1000")
    if args.days * args.zones * args.required_per_demand > 100000:
        parser.error("total required slots must not exceed the engine's 100000-slot safety limit")
    if args.executable is None:
        candidates = (
            ROOT / "build" / "prime",
            ROOT / "build" / "prime.exe",
            ROOT / "build" / "Release" / "prime.exe",
        )
        args.executable = next((path for path in candidates if path.is_file()), None)
    if args.executable is None or not args.executable.is_file():
        parser.error("compiled PRIME executable not found; pass --executable")
    args.executable = args.executable.resolve()
    return args


def main() -> int:
    args = parse_args()
    executable_hash = hashlib.sha256(args.executable.read_bytes()).hexdigest()

    with tempfile.TemporaryDirectory(prefix="prime-benchmark-") as temporary:
        directory = Path(temporary)
        officers_path = directory / "officers.csv"
        demand_path = directory / "demand.csv"
        assignments_path = directory / "assignments.csv"
        unfilled_path = directory / "unfilled.csv"

        demand_rows, requested_slots = write_synthetic_inputs(
            officers_path, demand_path, args.officers, args.days,
            args.zones, args.required_per_demand,
        )

        validation_started = time.perf_counter()
        validation = run_checked([
            str(args.executable), "validate",
            "--officers", str(officers_path),
            "--demand", str(demand_path),
        ], "input validation")
        validation_seconds = time.perf_counter() - validation_started

        allocation_started = time.perf_counter()
        allocation = run_checked([
            str(args.executable), "allocate",
            "--officers", str(officers_path),
            "--demand", str(demand_path),
            "--output", str(assignments_path),
            "--unfilled-output", str(unfilled_path),
        ], "allocation")
        allocation_seconds = time.perf_counter() - allocation_started

        assigned_count = count_csv_rows(assignments_path)
        unfilled_slots = count_unfilled_slots(unfilled_path)

        result = {
            "benchmark": "prime-native-allocation",
            "measurement": "single-run; no pass/fail performance threshold",
            "runtime": {
                "platform": platform.platform(),
                "python": sys.version.split()[0],
                "executable_sha256": executable_hash,
                "executable_path": str(args.executable),
            },
            "workload": {
                "officers": args.officers,
                "demand_rows": demand_rows,
                "zones": args.zones,
                "days": args.days,
                "required_per_demand": args.required_per_demand,
                "requested_slots": requested_slots,
            },
            "results": {
                "validated": validation.stdout.strip(),
                "allocation_summary": allocation.stdout.strip(),
                "assigned_slots": assigned_count,
                "unfilled_slots": unfilled_slots,
                "allocation_fill_rate": round(
                    assigned_count / requested_slots, 6
                ) if requested_slots else 1.0,
            },
            "timings_seconds": {
                "validation": round(validation_seconds, 6),
                "allocation": round(allocation_seconds, 6),
                "total": round(validation_seconds + allocation_seconds, 6),
            },
        }

    rendered = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.json_output:
        args.json_output.parent.mkdir(parents=True, exist_ok=True)
        args.json_output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    if unfilled_slots:
        print(
            "WARNING: benchmark workload left {0} slots unfilled; inspect the generated workload or result.".format(unfilled_slots),
            file=sys.stderr,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
