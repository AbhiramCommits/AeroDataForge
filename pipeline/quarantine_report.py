#!/usr/bin/env python3
"""Summarise what a release rejected: counts by source and rule, with examples.

    python3 pipeline/quarantine_report.py out/releases/2026-CYCLE-13/aerodata.db --json report.json

Raw text is shown for weather only. NASR records contain contact details of
airport owners, so those are identified by their record id.
"""

from __future__ import annotations

import argparse
import json
import sqlite3
from pathlib import Path


def summarise(database: sqlite3.Connection, examples: int) -> dict[str, object]:
    rules: dict[tuple[str, str], dict] = {}
    rows = database.execute("SELECT source, record_id, raw_text, defects_json FROM quarantine")
    for source, record_id, raw_text, defects in rows:
        name = Path(source).name
        for defect in json.loads(defects):
            entry = rules.setdefault((name, defect["rule"]), {"count": 0, "examples": []})
            entry["count"] += 1
            if len(entry["examples"]) < examples:
                example = {"record": record_id, "detail": defect["detail"]}
                if raw_text.startswith(("METAR", "SPECI", "TAF")):
                    example["raw"] = raw_text[:200]
                entry["examples"].append(example)
    meta = dict(database.execute("SELECT key, value FROM release_meta"))
    return {
        "cycle_id": meta["cycle_id"],
        "records_attempted": int(meta["records_attempted"]),
        "published": json.loads(meta["counts"]),
        "rejected": int(meta["quarantine_count"]),
        "rules": [{"source": source, "rule": rule, **entry}
                  for (source, rule), entry in sorted(rules.items())],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("release", type=Path)
    parser.add_argument("--examples", type=int, default=5)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    report = summarise(sqlite3.connect(f"file:{args.release}?mode=ro", uri=True), args.examples)
    text = json.dumps(report, indent=2, ensure_ascii=False)
    print(text)
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(text + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
