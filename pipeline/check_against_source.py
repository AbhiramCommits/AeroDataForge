#!/usr/bin/env python3
"""Compare a published release with independent copies of the same data.

The FAA ships each NASR cycle twice, as fixed-width text (which AeroDataForge
parses) and as CSV (which it does not). aviationweather.gov publishes its own
decoding of every METAR. This script reports how often each field agrees.

    python3 pipeline/check_against_source.py out/releases/2026-CYCLE-13/aerodata.db data/live
"""

from __future__ import annotations

import argparse
import csv
import json
import sqlite3
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any, Callable, Iterable

DEGREES = 1e-6  # about 0.1 m
Fields = dict[str, tuple[Callable[[Any], Any], Callable[[dict], Any], float]]


def number(text: str | None) -> float | None:
    return float(text.rstrip("+")) if text not in (None, "") else None


def text(value: str | None) -> str | None:
    return (value or "").strip() or None


def same(left: Any, right: Any, tolerance: float) -> bool:
    if isinstance(left, (int, float)) and isinstance(right, (int, float)):
        return abs(left - right) <= tolerance
    return left == right


def compare(mine: dict[Any, Any], reference: dict[Any, dict], fields: Fields) -> dict[str, Any]:
    counts: dict[str, Counter] = defaultdict(Counter)
    examples: dict[str, list] = defaultdict(list)
    shared = sorted(set(mine) & set(reference), key=str)
    for key in shared:
        for name, (get_mine, get_reference, tolerance) in fields.items():
            left, right = get_mine(mine[key]), get_reference(reference[key])
            if left is None and right is None:
                counts[name]["both_blank"] += 1
            elif left is None or right is None:
                counts[name]["only_mine" if right is None else "only_reference"] += 1
                examples[name].append([str(key), left, right])
            elif same(left, right, tolerance):
                counts[name]["agree"] += 1
            else:
                counts[name]["differ"] += 1
                examples[name].append([str(key), left, right])
    return {
        "in_both": len(shared),
        "only_in_release": len(set(mine) - set(reference)),
        "only_in_reference": len(set(reference) - set(mine)),
        "fields": {name: dict(counts[name]) for name in fields},
        "examples": {name: rows[:3] for name, rows in examples.items()},
    }


def read_csv(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="latin-1", newline="") as handle:
        return list(csv.DictReader(handle))


def index(rows: Iterable[Any], key: Callable[[Any], Any]) -> dict[Any, Any]:
    """Index rows by key, leaving out keys that occur more than once."""
    seen: dict[Any, Any] = {}
    repeated = set()
    for row in rows:
        value = key(row)
        if value in seen:
            repeated.add(value)
        seen[value] = row
    return {value: row for value, row in seen.items() if value not in repeated}


def position(lat: str = "LAT_DECIMAL", lon: str = "LONG_DECIMAL") -> Fields:
    return {
        "lat": (lambda row: row["lat"], lambda row: number(row[lat]), DEGREES),
        "lon": (lambda row: row["lon"], lambda row: number(row[lon]), DEGREES),
    }


def frequency_khz(row: dict[str, str]) -> float | None:
    value = number(row["FREQ"])
    if value is None:
        return None
    return value if row["NAV_TYPE"] in ("NDB", "NDB/DME", "MARINE NDB") else value * 1000


def check_nasr(database: sqlite3.Connection, live: Path) -> dict[str, Any]:
    results: dict[str, Any] = {}
    results["airports"] = compare(
        index(database.execute("SELECT * FROM airports"), lambda row: row["faa_id"]),
        index(read_csv(live / "APT_BASE.csv"), lambda row: row["ARPT_ID"]),
        position() | {
            "elevation_ft": (lambda row: row["elevation_ft"], lambda row: number(row["ELEV"]), 0.5),
            "icao_id": (lambda row: text(row["icao_id"]), lambda row: text(row["ICAO_ID"]), 0),
            "name": (lambda row: row["name"], lambda row: text(row["ARPT_NAME"]), 0),
            "status": (lambda row: row["status"], lambda row: text(row["ARPT_STATUS"]), 0),
        })
    # The CSV leaves out decommissioned navaids.
    results["navaids"] = compare(
        index(database.execute("SELECT * FROM navaids WHERE status <> 'DECOMMISSIONED'"),
              lambda row: (row["ident"], row["type"], row["city"])),
        index(read_csv(live / "NAV_BASE.csv"),
              lambda row: (row["NAV_ID"], row["NAV_TYPE"], row["CITY"].strip())),
        position() | {
            "frequency_khz": (lambda row: row["frequency_khz"] or None, frequency_khz, 0.5),
            "status": (lambda row: row["status"], lambda row: text(row["NAV_STATUS"]), 0),
        })
    results["fixes"] = compare(
        index(database.execute("SELECT * FROM fixes"), lambda row: row["ident"]),
        index(read_csv(live / "FIX_BASE.csv"), lambda row: row["FIX_ID"]), position())
    region = {"C": "", "A": "A", "H": "H"}
    results["airway_points"] = compare(
        index(database.execute(
            "SELECT a.designator, a.region, f.ident FROM airway_fixes f "
            "JOIN airways a ON a.id = f.airway_id"), tuple),
        index((row for row in read_csv(live / "AWY_SEG_ALT.csv") if row["FROM_PT_TYPE"].strip()),
              lambda row: (row["AWY_ID"], region.get(row["AWY_LOCATION"], row["AWY_LOCATION"]),
                           row["FROM_POINT"])), {})
    return results


def check_metars(database: sqlite3.Connection, live: Path) -> dict[str, Any]:
    return compare(
        index(database.execute("SELECT * FROM metars"), lambda row: row["station"]),
        index(read_csv(live / "metar_decoded.csv"), lambda row: row["station_id"]),
        {
            "temp_c": (lambda row: row["temp_c"], lambda row: number(row["temp_c"]), 0.5),
            "dewpoint_c": (lambda row: row["dewpoint_c"], lambda row: number(row["dewpoint_c"]), 0.5),
            "wind_kt": (lambda row: row["wind_kt"], lambda row: number(row["wind_speed_kt"]), 1),
            "gust_kt": (lambda row: row["gust_kt"], lambda row: number(row["wind_gust_kt"]), 1),
            # The site rounds 9999 m to 6 miles, so allow a quarter mile.
            "visibility_sm": (lambda row: row["visibility_sm"],
                              lambda row: number(row["visibility_statute_mi"]), 0.25),
            "altimeter_inhg": (lambda row: row["altimeter_inhg"],
                               lambda row: number(row["altim_in_hg"]), 0.02),
            "flight_category": (
                lambda row: None if row["flight_category"] == "UNKNOWN" else row["flight_category"],
                lambda row: None if row["flight_category"] in ("", "null") else row["flight_category"],
                0),
        })


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("release", type=Path)
    parser.add_argument("live", type=Path)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    database = sqlite3.connect(f"file:{args.release}?mode=ro", uri=True)
    database.row_factory = sqlite3.Row
    results = check_nasr(database, args.live)
    results["metars"] = check_metars(database, args.live)
    for table, result in results.items():
        print(f"{table}: {result['in_both']} in both, {result['only_in_release']} only in the "
              f"release, {result['only_in_reference']} only in the reference")
        for name, counts in result["fields"].items():
            print(f"  {name}: {counts}")
        for name, rows in result["examples"].items():
            print(f"    {name} e.g. {rows}")
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
