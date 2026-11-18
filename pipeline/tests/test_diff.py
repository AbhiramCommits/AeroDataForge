import json
import sqlite3

import diff_report


def make_release(path, cycle_id, effective, airports, metars, release_diff=False):
    connection = sqlite3.connect(path)
    connection.executescript(
        """
        CREATE TABLE airports (
            id INTEGER PRIMARY KEY, faa_id TEXT, icao_id TEXT, name TEXT,
            lat REAL, lon REAL, elevation_ft INTEGER, ownership TEXT,
            ctaf_mhz REAL, runway_count INTEGER
        );
        CREATE TABLE navaids (
            id INTEGER PRIMARY KEY, ident TEXT, type TEXT, lat REAL, lon REAL,
            frequency_khz INTEGER, magnetic_variation_deg REAL
        );
        CREATE TABLE airways (id INTEGER PRIMARY KEY, designator TEXT, fix_count INTEGER);
        CREATE TABLE airway_fixes (
            id INTEGER PRIMARY KEY, airway_id INTEGER, seq INTEGER, ident TEXT,
            lat REAL, lon REAL
        );
        CREATE TABLE metars (
            id INTEGER PRIMARY KEY, station TEXT, observation_time TEXT,
            wind_dir_deg INTEGER, wind_kt INTEGER, gust_kt INTEGER,
            visibility_sm REAL, clouds_json TEXT, temp_c REAL, dewpoint_c REAL,
            altimeter_inhg REAL, flight_category TEXT, raw_text TEXT
        );
        CREATE TABLE tafs (
            id INTEGER PRIMARY KEY, station TEXT, valid_from TEXT, valid_to TEXT,
            periods_json TEXT, raw_text TEXT
        );
        CREATE TABLE release_meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);
        """
    )
    if release_diff:
        connection.execute(
            "CREATE TABLE release_diff (id INTEGER PRIMARY KEY, from_cycle TEXT, "
            "to_cycle TEXT, generated_at TEXT, json TEXT)"
        )
    connection.execute("INSERT INTO release_meta VALUES ('cycle_id', ?)", (cycle_id,))
    connection.execute("INSERT INTO release_meta VALUES ('effective_date', ?)", (effective,))
    for index, airport in enumerate(airports, start=1):
        connection.execute(
            "INSERT INTO airports VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (index, airport["faa_id"], airport.get("icao_id"), airport["name"],
             airport["lat"], airport["lon"], airport.get("elevation_ft", 0),
             airport.get("ownership", "PUBLIC"), airport.get("ctaf_mhz"),
             airport.get("runway_count", 1)),
        )
    for index, metar in enumerate(metars, start=1):
        connection.execute(
            "INSERT INTO metars VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (index, metar["station"], metar["observation_time"],
             metar.get("wind_dir_deg"), metar.get("wind_kt"), metar.get("gust_kt"),
             metar.get("visibility_sm"), metar.get("clouds_json", "[]"),
             metar.get("temp_c"), metar.get("dewpoint_c"),
             metar.get("altimeter_inhg"), metar.get("flight_category", "VFR"),
             metar.get("raw_text", "")),
        )
    connection.commit()
    connection.close()


def airport(faa, name, lat=44.0, lon=-93.0):
    return {"faa_id": faa, "icao_id": f"K{faa}", "name": name, "lat": lat, "lon": lon}


def metar(station, altimeter, time="2026-10-29T18:53:00Z"):
    return {"station": station, "observation_time": time, "altimeter_inhg": altimeter}


def test_diff_reports_added_removed_and_modified(tmp_path):
    prior = tmp_path / "prior.db"
    new = tmp_path / "new.db"
    make_release(prior, "2026-CYCLE-11", "2026-10-29",
                 [airport("MSP", "MINNEAPOLIS"), airport("JFK", "KENNEDY")],
                 [metar("KMSP", 30.05)])
    make_release(new, "2026-CYCLE-12", "2026-11-26",
                 [airport("MSP", "MINNEAPOLIS-SAINT PAUL"), airport("LAX", "LOS ANGELES")],
                 [metar("KMSP", 29.92, "2026-11-26T18:53:00Z")])

    document = diff_report.build_diff(str(prior), str(new))
    assert document["from_cycle"] == "2026-CYCLE-11"
    assert document["to_cycle"] == "2026-CYCLE-12"
    assert document["tables"]["airports"]["counts"] == {"added": 1, "removed": 1, "modified": 1}
    assert document["tables"]["airports"]["added"] == ["LAX"]
    assert document["tables"]["airports"]["removed"] == ["JFK"]
    changes = document["tables"]["airports"]["modified"][0]["changes"]
    assert {change["field"] for change in changes} == {"name"}
    assert document["tables"]["metars"]["counts"]["modified"] == 1
    metar_fields = {change["field"] for change in document["tables"]["metars"]["modified"][0]["changes"]}
    assert metar_fields == {"observation_time", "altimeter_inhg"}
    assert document["totals"] == {"added": 1, "removed": 1, "modified": 2}


def test_diff_ignores_floating_point_noise(tmp_path):
    prior = tmp_path / "prior.db"
    new = tmp_path / "new.db"
    make_release(prior, "A", "2026-10-29", [airport("MSP", "X", 44.1234567891)], [])
    make_release(new, "B", "2026-11-26", [airport("MSP", "X", 44.1234567892)], [])
    document = diff_report.build_diff(str(prior), str(new))
    assert document["tables"]["airports"]["counts"]["modified"] == 0


def test_markdown_and_record(tmp_path):
    prior = tmp_path / "prior.db"
    new = tmp_path / "new.db"
    make_release(prior, "2026-CYCLE-11", "2026-10-29",
                 [airport("MSP", "MINNEAPOLIS")], [metar("KMSP", 30.05)])
    make_release(new, "2026-CYCLE-12", "2026-11-26",
                 [airport("MSP", "MINNEAPOLIS")], [metar("KMSP", 29.92)],
                 release_diff=True)
    document = diff_report.build_diff(str(prior), str(new))
    markdown = diff_report.render_markdown(document)
    assert "Release diff: 2026-CYCLE-11 → 2026-CYCLE-12" in markdown
    assert "altimeter_inhg" in markdown
    diff_report.record_diff(str(new), document)
    connection = sqlite3.connect(new)
    rows = list(connection.execute("SELECT from_cycle, to_cycle, json FROM release_diff"))
    connection.close()
    assert len(rows) == 1
    assert rows[0][0] == "2026-CYCLE-11"
    assert json.loads(rows[0][2])["totals"]["modified"] == 1
