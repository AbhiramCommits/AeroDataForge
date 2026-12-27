#!/usr/bin/env python3
"""Field-level diff between two published AeroDataForge release databases.

Emits a JSON document and a Markdown report, and (with --record) stores the JSON
in the target release's ``release_diff`` table so the REST service can serve it.
"""

from __future__ import annotations

import argparse
import json
import sqlite3
from collections import Counter
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

TABLE_KEYS = {
    "airports": "faa_id",
    "navaids": "ident",
    "airways": "designator",
    "fixes": "ident",
    "metars": "station",
    "tafs": "station",
}


# Identifiers alone repeat in the real data: 208 navaids share one, and V1 exists in
# both the contiguous US and Hawaii. These columns make the key unique when present.
KEY_QUALIFIERS = {"navaids": ("type", "city"), "airways": ("region",)}


def record_key(table: str, record: dict[str, Any]) -> str:
    key = str(record[TABLE_KEYS[table]])
    if table == "navaids" and not record.get("city"):
        return key  # the fixture layout has no city, and its identifiers are unique
    qualifiers = [str(record[name]) for name in KEY_QUALIFIERS.get(table, ()) if record.get(name)]
    return "/".join([key, *qualifiers])


@dataclass
class TableDiff:
    added: list[str]
    removed: list[str]
    modified: list[dict[str, Any]]

    def to_dict(self) -> dict[str, Any]:
        field_counts: Counter[str] = Counter()
        for change in self.modified:
            for field_change in change["changes"]:
                field_counts[field_change["field"]] += 1
        return {
            "added": self.added,
            "removed": self.removed,
            "modified": self.modified,
            "counts": {
                "added": len(self.added),
                "removed": len(self.removed),
                "modified": len(self.modified),
            },
            "field_changes": dict(sorted(field_counts.items())),
        }


def read_meta(conn: sqlite3.Connection) -> dict[str, str]:
    return {key: value for key, value in conn.execute("SELECT key, value FROM release_meta")}


def read_keys(conn: sqlite3.Connection, table: str) -> set[str]:
    present = {row[1] for row in conn.execute(f"PRAGMA table_info({table})")}
    if not present:
        return set()  # releases made before the table existed
    columns = [name for name in (TABLE_KEYS[table], *KEY_QUALIFIERS.get(table, ()))
               if name in present]
    return {record_key(table, dict(zip(columns, row)))
            for row in conn.execute(f"SELECT {', '.join(columns)} FROM {table}")}


def read_rows(conn: sqlite3.Connection, table: str) -> dict[str, dict[str, Any]]:
    columns = [
        row[1]
        for row in conn.execute(f"PRAGMA table_info({table})")
        if row[1] != "id"
    ]
    if not columns:
        return {}
    if table == "airways":
        return _read_airways(conn, columns)
    records = [dict(zip(columns, row))
               for row in conn.execute(f"SELECT {', '.join(columns)} FROM {table}")]
    return {record_key(table, record): record for record in records}


def _read_airways(conn: sqlite3.Connection, columns: list[str]) -> dict[str, dict[str, Any]]:
    fixes: dict[int, list[str]] = {}
    for airway_id, seq, ident, lat, lon in conn.execute(
        "SELECT airway_id, seq, ident, lat, lon FROM airway_fixes ORDER BY airway_id, seq"
    ):
        fixes.setdefault(airway_id, []).append(f"{seq}:{ident}@{lat:.5f},{lon:.5f}")
    rows: dict[str, dict[str, Any]] = {}
    for airway_id, *row in conn.execute(f"SELECT id, {', '.join(columns)} FROM airways"):
        record = dict(zip(columns, row))
        record["fixes"] = "|".join(fixes.get(airway_id, []))
        rows[record_key("airways", record)] = record
    return rows


def values_equal(left: Any, right: Any) -> bool:
    if isinstance(left, (int, float)) and isinstance(right, (int, float)):
        return abs(float(left) - float(right)) <= 1e-9
    return left == right


def diff_table(old_rows: dict[str, dict[str, Any]],
               new_rows: dict[str, dict[str, Any]]) -> TableDiff:
    added = sorted(set(new_rows) - set(old_rows))
    removed = sorted(set(old_rows) - set(new_rows))
    modified: list[dict[str, Any]] = []
    for key in sorted(set(old_rows) & set(new_rows)):
        old = old_rows[key]
        new = new_rows[key]
        changes = []
        for field in new:
            if field not in old:
                continue
            if not values_equal(old[field], new[field]):
                changes.append({"field": field, "from": old[field], "to": new[field]})
        if changes:
            modified.append({"key": key, "changes": changes})
    return TableDiff(added, removed, modified)


def build_diff(from_db: str, to_db: str, from_cycle: str | None = None,
               to_cycle: str | None = None) -> dict[str, Any]:
    old_conn = sqlite3.connect(f"file:{from_db}?mode=ro", uri=True)
    new_conn = sqlite3.connect(f"file:{to_db}?mode=ro", uri=True)
    try:
        old_meta = read_meta(old_conn)
        new_meta = read_meta(new_conn)
        tables: dict[str, Any] = {}
        for table in TABLE_KEYS:
            old_rows = read_rows(old_conn, table)
            new_rows = read_rows(new_conn, table)
            tables[table] = diff_table(old_rows, new_rows).to_dict()
        totals = {
            "added": sum(table["counts"]["added"] for table in tables.values()),
            "removed": sum(table["counts"]["removed"] for table in tables.values()),
            "modified": sum(table["counts"]["modified"] for table in tables.values()),
        }
        return {
            "from_cycle": from_cycle or old_meta.get("cycle_id", ""),
            "to_cycle": to_cycle or new_meta.get("cycle_id", ""),
            "from_effective_date": old_meta.get("effective_date", ""),
            "to_effective_date": new_meta.get("effective_date", ""),
            "generated_at": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "tables": tables,
            "totals": totals,
        }
    finally:
        old_conn.close()
        new_conn.close()


def render_markdown(document: dict[str, Any]) -> str:
    lines = [
        f"# Release diff: {document['from_cycle']} → {document['to_cycle']}",
        "",
        f"- From effective date: {document['from_effective_date']}",
        f"- To effective date: {document['to_effective_date']}",
        f"- Generated at: {document['generated_at']}",
        "",
        "## Summary",
        "",
        "| Table | Added | Removed | Modified |",
        "|---|---:|---:|---:|",
    ]
    for table, result in document["tables"].items():
        lines.append(
            f"| {table} | {result['counts']['added']} | {result['counts']['removed']} | "
            f"{result['counts']['modified']} |"
        )
    totals = document["totals"]
    lines.append(f"| **total** | **{totals['added']}** | **{totals['removed']}** | "
                 f"**{totals['modified']}** |")
    lines += ["", "## Field-level changes", "",
              "| Table | Field | Modified records |", "|---|---|---:|"]
    for table, result in document["tables"].items():
        for field, count in result["field_changes"].items():
            lines.append(f"| {table} | {field} | {count} |")
    if not any(result["field_changes"] for result in document["tables"].values()):
        lines.append("| — | — | 0 |")
    lines += ["", "## Added / removed keys", ""]
    for table, result in document["tables"].items():
        if result["added"] or result["removed"]:
            lines.append(f"- **{table}** added: {', '.join(result['added']) or '—'}; "
                         f"removed: {', '.join(result['removed']) or '—'}")
    lines += ["", "## Sample modifications", ""]
    shown = 0
    for table, result in document["tables"].items():
        for change in result["modified"]:
            if shown >= 10:
                break
            lines.append(f"### {table} / {change['key']}")
            for field_change in change["changes"]:
                lines.append(
                    f"- `{field_change['field']}`: `{field_change['from']}` → "
                    f"`{field_change['to']}`"
                )
            lines.append("")
            shown += 1
        if shown >= 10:
            break
    if shown == 0:
        lines.append("No modified records.")
    return "\n".join(lines) + "\n"


def record_diff(to_db: str, document: dict[str, Any]) -> None:
    payload = json.dumps(document, separators=(",", ":"), sort_keys=True)
    conn = sqlite3.connect(to_db)
    try:
        conn.execute(
            "INSERT INTO release_diff(from_cycle, to_cycle, generated_at, json) "
            "VALUES (?, ?, ?, ?)",
            (document["from_cycle"], document["to_cycle"], document["generated_at"], payload),
        )
        conn.commit()
    finally:
        conn.close()


def _main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-db", required=True)
    parser.add_argument("--to-db", required=True)
    parser.add_argument("--from-cycle")
    parser.add_argument("--to-cycle")
    parser.add_argument("--json-out")
    parser.add_argument("--md-out")
    parser.add_argument("--record", action="store_true",
                        help="insert the diff into the target release_diff table")
    args = parser.parse_args()

    document = build_diff(args.from_db, args.to_db, args.from_cycle, args.to_cycle)
    if args.json_out:
        Path(args.json_out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.json_out).write_text(json.dumps(document, indent=2, sort_keys=True) + "\n")
    if args.md_out:
        Path(args.md_out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.md_out).write_text(render_markdown(document))
    if args.record:
        record_diff(args.to_db, document)
    print(json.dumps(document["totals"], sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())
