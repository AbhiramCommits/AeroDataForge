import hashlib
import json
import sqlite3

import publish_cycle


KEYS = {
    "airports": "faa_id",
    "navaids": "ident",
    "airways": "designator",
    "metars": "station",
    "tafs": "station",
}


def make_db(path, meta=None, keys=None):
    connection = sqlite3.connect(path)
    connection.execute("CREATE TABLE release_meta (key TEXT PRIMARY KEY, value TEXT NOT NULL)")
    for table, key in KEYS.items():
        connection.execute(f"CREATE TABLE {table} ({key} TEXT)")
        for value in (keys or {}).get(table, []):
            connection.execute(f"INSERT INTO {table} ({key}) VALUES (?)", (value,))
    for key, value in (meta or {}).items():
        connection.execute("INSERT INTO release_meta VALUES (?, ?)", (key, str(value)))
    connection.commit()
    connection.close()


def test_schema_version_gate():
    assert publish_cycle.check_schema_version({"schema_version": "1"}, "1") == []
    failures = publish_cycle.check_schema_version({"schema_version": "2"}, "1")
    assert failures and "schema_version mismatch" in failures[0]
    assert publish_cycle.check_schema_version({}, "1")


def test_count_tolerance_boundaries():
    base = {"airports": 40, "navaids": 25, "airways": 15, "metars": 54, "tafs": 12}
    assert publish_cycle.check_count_regression(base, base) == []
    # 100 -> 110 is exactly 10%, allowed.
    assert publish_cycle.check_count_regression({"airports": 100}, {"airports": 110}) == []
    # 100 -> 111 is outside the tolerance.
    failures = publish_cycle.check_count_regression({"airports": 100}, {"airports": 111})
    assert len(failures) == 1
    assert "record-count regression in airports" in failures[0]
    # A large truncation fails.
    failures = publish_cycle.check_count_regression({"airports": 40}, {"airports": 10})
    assert failures and "40 -> 10" in failures[0]


def test_count_tolerance_rounds_up_small_tables():
    # 15 airways * 10% = 1.5 -> allowed delta of 2.
    assert publish_cycle.check_count_regression({"airways": 15}, {"airways": 17}) == []
    assert publish_cycle.check_count_regression({"airways": 15}, {"airways": 18})


def test_quarantine_rate_ceiling():
    assert publish_cycle.check_quarantine_rate({"quarantine_rate": "0.05"}, 0.05) == []
    failures = publish_cycle.check_quarantine_rate({"quarantine_rate": "0.0501"}, 0.05)
    assert failures and "quarantine rate" in failures[0]
    assert publish_cycle.check_quarantine_rate({}, 0.05) == []


def test_checksum_gate_detects_tampering(tmp_path):
    source = tmp_path / "nasr_apt.txt"
    source.write_text("APTMSP...\n")
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    meta = {"source_checksums": json.dumps({"nasr_apt.txt": digest})}
    assert publish_cycle.check_checksums(meta, {"nasr_apt.txt": source}) == []
    source.write_text("tampered\n")
    failures = publish_cycle.check_checksums(meta, {"nasr_apt.txt": source})
    assert failures and "checksum mismatch" in failures[0]


def test_removal_gate_requires_opt_in(tmp_path):
    prior = tmp_path / "prior.db"
    new = tmp_path / "new.db"
    make_db(prior, keys={"airports": ["MSP", "JFK"], "metars": ["KMSP"]})
    make_db(new, keys={"airports": ["MSP", "LAX"], "metars": ["KMSP"]})
    removals = publish_cycle.find_removals(prior, new)
    assert removals == {"airports": ["JFK"]}
    failures = publish_cycle.check_removals(removals, allow_removals=False)
    assert failures and "JFK" in failures[0]
    assert publish_cycle.check_removals(removals, allow_removals=True) == []
    assert publish_cycle.check_removals({}, allow_removals=False) == []


def test_meta_json_round_trip(tmp_path):
    db = tmp_path / "release.db"
    make_db(db, meta={"counts": json.dumps({"airports": 40}), "schema_version": "1"})
    meta = publish_cycle.read_meta(db)
    assert meta["schema_version"] == "1"
    assert publish_cycle.meta_json(meta, "counts") == {"airports": 40}
    assert publish_cycle.meta_json(meta, "missing") is None
