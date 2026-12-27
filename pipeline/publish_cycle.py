#!/usr/bin/env python3
"""Drive a complete AeroDataForge release cycle and enforce regression gates.

    python3 pipeline/publish_cycle.py \
      --aerodata build/aerodata \
      --apt data/fixtures/nasr_apt.txt --nav data/fixtures/nasr_nav.txt \
      --awy data/fixtures/nasr_awy.txt --metar data/fixtures/metar_cycle1.txt \
      --taf data/fixtures/taf_cycle1.txt \
      --cycle-id 2026-CYCLE-11 --effective-date 2026-10-29

Exit codes: 0 success, 1 publication failed, 2 gate failed, 3 invocation error.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import sqlite3
import subprocess
import sys
from datetime import date
from pathlib import Path
from typing import Any

import cycle as aircycle
import diff_report

TABLE_KEYS = diff_report.TABLE_KEYS
COUNT_TABLES = ("airports", "navaids", "airways", "fixes", "metars", "tafs")


def read_meta(db_path: str | Path) -> dict[str, str]:
    connection = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    try:
        return {key: value for key, value in connection.execute("SELECT key, value FROM release_meta")}
    finally:
        connection.close()


def meta_json(meta: dict[str, str], key: str) -> Any:
    return json.loads(meta[key]) if key in meta else None


def read_keys(db_path: str | Path, table: str) -> set[str]:
    connection = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    try:
        return diff_report.read_keys(connection, table)
    finally:
        connection.close()


def check_schema_version(meta: dict[str, str], expected: str = "1") -> list[str]:
    actual = meta.get("schema_version")
    if actual != expected:
        return [f"schema_version mismatch: expected {expected}, found {actual!r}"]
    return []


def check_checksums(meta: dict[str, str], sources: dict[str, Path]) -> list[str]:
    recorded = meta_json(meta, "source_checksums") or {}
    failures = []
    for name, path in sources.items():
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        if recorded.get(name) != digest:
            failures.append(
                f"source checksum mismatch for {name}: release={recorded.get(name)!r}, "
                f"file={digest}"
            )
    return failures


def check_count_regression(prior_counts: dict[str, int], new_counts: dict[str, int],
                           tolerance: float = 0.10) -> list[str]:
    failures = []
    for table in COUNT_TABLES:
        prior = int(prior_counts.get(table, 0))
        current = int(new_counts.get(table, 0))
        allowed = max(1, math.ceil(prior * tolerance))
        delta = current - prior
        if abs(delta) > allowed:
            percent = (delta / prior * 100.0) if prior else float("inf")
            failures.append(
                f"record-count regression in {table}: {prior} -> {current} "
                f"(delta {delta:+d}, {percent:+.2f}%, allowed ±{allowed} at ±{tolerance:.0%})"
            )
    return failures


def check_quarantine_rate(meta: dict[str, str], ceiling: float = 0.05) -> list[str]:
    rate = float(meta.get("quarantine_rate", "0"))
    if rate > ceiling:
        return [
            f"quarantine rate {rate:.4%} exceeds ceiling {ceiling:.2%} "
            f"({meta.get('quarantine_count', '?')} of {meta.get('records_attempted', '?')} records)"
        ]
    return []


def find_removals(prior_db: str | Path, new_db: str | Path) -> dict[str, list[str]]:
    removals = {}
    for table in TABLE_KEYS:
        prior_keys = read_keys(prior_db, table)
        new_keys = read_keys(new_db, table)
        missing = sorted(prior_keys - new_keys)
        if missing:
            removals[table] = missing
    return removals


def check_removals(removals: dict[str, list[str]], allow_removals: bool) -> list[str]:
    if allow_removals or not removals:
        return []
    total = sum(len(keys) for keys in removals.values())
    details = "; ".join(f"{table}: {', '.join(keys)}" for table, keys in removals.items())
    return [
        f"{total} previously-present primary key(s) would be removed ({details}); "
        "pass --allow-removals to authorize"
    ]


def discover_prior(out_root: Path, current: aircycle.AirCycle,
                   explicit: str | None) -> Path | None:
    if explicit:
        candidate = Path(explicit)
        if candidate.suffix != ".db":
            candidate = out_root / explicit / "aerodata.db"
        if not candidate.exists():
            raise FileNotFoundError(f"prior release database not found: {candidate}")
        return candidate
    candidates: list[tuple[date, Path]] = []
    for db_path in out_root.glob("*/aerodata.db"):
        try:
            meta = read_meta(db_path)
            effective = date.fromisoformat(meta["effective_date"])
        except (sqlite3.Error, KeyError, ValueError):
            continue
        if effective < current.effective_date:
            candidates.append((effective, db_path))
    if not candidates:
        return None
    return max(candidates, key=lambda item: item[0])[1]


def run(command: list[str], *, description: str) -> subprocess.CompletedProcess[str]:
    print(f"+ {' '.join(command)}", flush=True)
    result = subprocess.run(command, text=True, capture_output=True)
    if result.stdout:
        print(result.stdout, end="" if result.stdout.endswith("\n") else "\n", flush=True)
    if result.stderr:
        print(result.stderr, end="" if result.stderr.endswith("\n") else "\n", flush=True)
    if result.returncode != 0:
        raise RuntimeError(f"{description} failed with exit code {result.returncode}")
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--aerodata", default="build/aerodata")
    parser.add_argument("--apt", default="data/fixtures/nasr_apt.txt")
    parser.add_argument("--nav", default="data/fixtures/nasr_nav.txt")
    parser.add_argument("--awy", default="data/fixtures/nasr_awy.txt")
    parser.add_argument("--fix", help="FAA subscription FIX file")
    parser.add_argument("--metar", default="data/fixtures/metar_cycle1.txt")
    parser.add_argument("--taf", default="data/fixtures/taf_cycle1.txt")
    parser.add_argument("--cycle-id")
    parser.add_argument("--effective-date")
    parser.add_argument("--out-root", default="out/releases")
    parser.add_argument("--prior", help="prior cycle id or path to a release DB")
    parser.add_argument("--no-prior", action="store_true", help="skip all prior-release gates and diffing")
    parser.add_argument("--tolerance", type=float, default=0.10)
    parser.add_argument("--quarantine-ceiling", type=float, default=0.05)
    parser.add_argument("--schema-version", default="1")
    parser.add_argument("--allow-removals", action="store_true")
    args = parser.parse_args(argv)

    try:
        if args.cycle_id:
            air_cycle = aircycle.cycle_for_id(args.cycle_id)
            if args.effective_date and args.effective_date != air_cycle.effective_date.isoformat():
                raise ValueError(
                    f"cycle {args.cycle_id} is effective {air_cycle.effective_date}, "
                    f"not {args.effective_date}"
                )
        elif args.effective_date:
            air_cycle = aircycle.cycle_for_effective_date(
                date.fromisoformat(args.effective_date), exact=True)
        else:
            air_cycle = aircycle.current_cycle()
    except ValueError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 3

    sources = {
        "nasr_apt.txt": Path(args.apt),
        "nasr_nav.txt": Path(args.nav),
        "nasr_awy.txt": Path(args.awy),
        "metar": Path(args.metar),
        "taf": Path(args.taf),
    }
    if args.fix:
        sources["nasr_fix"] = Path(args.fix)
    # Checksum keys in release_meta use the source basename.
    checksum_sources = {path.name: path for path in sources.values()}
    for path in sources.values():
        if not path.exists():
            print(f"ERROR: source file not found: {path}", file=sys.stderr)
            return 3
    if not Path(args.aerodata).exists():
        print(f"ERROR: aerodata binary not found: {args.aerodata}", file=sys.stderr)
        return 3

    out_root = Path(args.out_root)
    release_dir = out_root / air_cycle.cycle_id
    db_path = release_dir / "aerodata.db"
    release_dir.mkdir(parents=True, exist_ok=True)

    try:
        prior_db = None if args.no_prior else discover_prior(out_root, air_cycle, args.prior)
    except FileNotFoundError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 3

    publish_command = [
        args.aerodata, "publish",
        "--cycle-id", air_cycle.cycle_id,
        "--effective-date", air_cycle.effective_date.isoformat(),
        "--apt", str(sources["nasr_apt.txt"]),
        "--nav", str(sources["nasr_nav.txt"]),
        "--awy", str(sources["nasr_awy.txt"]),
        "--metar", str(sources["metar"]),
        "--taf", str(sources["taf"]),
        "--out", str(db_path),
    ]
    if args.fix:
        publish_command += ["--fix", args.fix]
    if prior_db is not None:
        publish_command += ["--prior-cycle", read_meta(prior_db).get("cycle_id", "")]

    print(f"Publishing {air_cycle.cycle_id} (effective {air_cycle.effective_date})")
    try:
        run(publish_command, description="aerodata publish")
    except RuntimeError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1

    meta = read_meta(db_path)
    counts = meta_json(meta, "counts") or {}
    failures: list[str] = []
    failures += check_schema_version(meta, args.schema_version)
    failures += check_checksums(meta, checksum_sources)

    prior_meta: dict[str, str] = {}
    prior_counts: dict[str, int] = {}
    removals: dict[str, list[str]] = {}
    if prior_db is not None:
        prior_meta = read_meta(prior_db)
        prior_counts = meta_json(prior_meta, "counts") or {}
        failures += check_count_regression(prior_counts, counts, args.tolerance)
        removals = find_removals(prior_db, db_path)
        failures += check_removals(removals, args.allow_removals)

    failures += check_quarantine_rate(meta, args.quarantine_ceiling)

    status = {
        "cycle_id": air_cycle.cycle_id,
        "effective_date": air_cycle.effective_date.isoformat(),
        "prior_cycle": prior_meta.get("cycle_id", ""),
        "counts": counts,
        "prior_counts": prior_counts,
        "quarantine_rate": float(meta.get("quarantine_rate", "0")),
        "quarantine_ceiling": args.quarantine_ceiling,
        "tolerance": args.tolerance,
        "allow_removals": args.allow_removals,
        "removals": removals,
        "failures": failures,
        "status": "failed" if failures else "passed",
        "database": str(db_path),
    }

    if failures:
        (release_dir / "publish_status.json").write_text(json.dumps(status, indent=2) + "\n")
        print(f"\nGATE FAILURE: release {air_cycle.cycle_id} was not accepted", file=sys.stderr)
        for failure in failures:
            print(f"GATE FAILURE: {failure}", file=sys.stderr)
        return 2

    diff_paths: dict[str, str] = {}
    if prior_db is not None:
        diff_json = release_dir / "release_report.json"
        diff_md = release_dir / "release_report.md"
        diff_command = [
            sys.executable, str(Path(__file__).with_name("diff_report.py")),
            "--from-db", str(prior_db),
            "--to-db", str(db_path),
            "--from-cycle", prior_meta.get("cycle_id", ""),
            "--to-cycle", air_cycle.cycle_id,
            "--json-out", str(diff_json),
            "--md-out", str(diff_md),
            "--record",
        ]
        try:
            run(diff_command, description="diff report")
        except RuntimeError as error:
            print(f"ERROR: {error}", file=sys.stderr)
            return 1
        diff_paths = {"json": str(diff_json), "markdown": str(diff_md)}
    status["diff"] = diff_paths
    (release_dir / "publish_status.json").write_text(json.dumps(status, indent=2) + "\n")

    print(f"Release {air_cycle.cycle_id} passed all gates")
    print(f"  counts: {json.dumps(counts, sort_keys=True)}")
    if prior_meta:
        print(f"  prior: {prior_meta.get('cycle_id')} {json.dumps(prior_counts, sort_keys=True)}")
        if removals:
            print(f"  authorized removals: {json.dumps(removals, sort_keys=True)}")
    print(f"  quarantine rate: {status['quarantine_rate']:.4%} "
          f"(ceiling {args.quarantine_ceiling:.2%})")
    print(f"  database: {db_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
