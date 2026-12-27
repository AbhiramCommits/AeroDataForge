# AeroDataForge data schema

This document is the contract for every source file and every published release.
All fixed-width offsets below are **1-based inclusive** and match the declarative
column tables in `cpp/include/aerodata/nasr_parser.hpp`. Every record is ASCII and every line is
terminated by `\n`. Columns not listed are not part of the format this pipeline
consumes.

The layouts are a NASR-style subset: the record types, identifiers, DMS coordinates,
ownership codes, navaid classes, and airway designators follow FAA NASR conventions,
while the field set is reduced to what the release API consumes.

Sections 1 to 3 describe the small **fixture** layout. The parser recognises the real
**FAA subscription** layout from the first record of a file and reads it with the
columns in `cpp/include/aerodata/nasr_subscription.hpp`, which follow the FAA's own
`Layout_Data` files:

| File | Records read | Width | What is taken |
|---|---|---:|---|
| `APT.txt` | `APT`, `RWY` | 1531 | identifiers, type, name, ownership, position, elevation, CTAF, status, runway count (helipads excluded) |
| `NAV.txt` | `NAV1` | 805 | identifier, type, name, city, position, magnetic variation, channel, frequency (kHz for beacons, MHz otherwise), status |
| `FIX.txt` | `FIX1` | 466 | identifier, state, ICAO region, position, use |
| `AWY.txt` | `AWY1`, `AWY2` | 315 | designator, region, ordered points with positions |

Airport and navaid positions appear twice in a record, as degrees-minutes-seconds and as
total seconds. The two must agree to 0.05 arc-seconds.

## 1. `nasr_apt.txt` — airport records

Record type `APT`, total width **135**.

| Columns | Width | Field | Type / notes |
|---|---:|---|---|
| 1–3 | 3 | `REC_TYPE` | literal `APT` |
| 4–7 | 4 | `SITE_ID` | FAA location identifier (e.g. `MSP`) |
| 8–11 | 4 | `ICAO_ID` | ICAO identifier (e.g. `KMSP`), may be blank for non-ICAO fields |
| 12–63 | 52 | `FACILITY_NAME` | upper-case, space padded |
| 64–65 | 2 | `STATE` | US state / territory code |
| 66–79 | 14 | `LAT_DMS` | `DD-MM-SS.SSSSN`, e.g. `44-52-59.7000N` |
| 80–94 | 15 | `LON_DMS` | `DDD-MM-SS.SSSSW`, e.g. `093-13-15.5000W` |
| 95–101 | 7 | `ELEV_FT` | integer feet MSL, right aligned |
| 102–117 | 16 | `OWNERSHIP` | e.g. `PUBLIC` |
| 118–124 | 7 | `CTAF_MHZ` | decimal MHz, right aligned; blank means not published |
| 125–127 | 3 | `RWY_COUNT` | integer runway count, right aligned |
| 128–135 | 8 | `EFFECTIVE` | `YYYYMMDD` source effective date |

## 2. `nasr_nav.txt` — navaid records

Record type `NAV`, total width **90**.

| Columns | Width | Field | Type / notes |
|---|---:|---|---|
| 1–3 | 3 | `REC_TYPE` | literal `NAV` |
| 4–7 | 4 | `IDENT` | navaid identifier |
| 8–13 | 6 | `NAV_TYPE` | one of `VOR`, `VORTAC`, `NDB`, `DME`, `TACAN` |
| 14–27 | 14 | `LAT_DMS` | as above |
| 28–42 | 15 | `LON_DMS` | as above |
| 43–50 | 8 | `FREQ_KHZ` | integer kHz (NDB) / tenths of MHz for VHF (115300 = 115.300 MHz) |
| 51–57 | 7 | `MAG_VAR` | `DDD.DE` or `DDD.DW`, e.g. `003.0E`; blank if unknown |
| 58–61 | 4 | `STATE` | state / territory code |
| 62–90 | 29 | `NAME` | navaid name |

## 3. `nasr_awy.txt` — airway header + fix records

The airway file is a small hierarchical fixed-width format. An `AWY` header is
followed immediately by exactly `FIX_COUNT` `FIX` records in sequence order.

### 3.1 `AWY` header — width 25

| Columns | Width | Field | Type / notes |
|---|---:|---|---|
| 1–3 | 3 | `REC_TYPE` | literal `AWY` |
| 4–8 | 5 | `DESIGNATOR` | e.g. `V123`, `J89`, `Q106`, `T215` |
| 9–14 | 6 | `AWY_TYPE` | `VICTOR`, `JET`, `RNAV` |
| 15–17 | 3 | `FIX_COUNT` | integer, right aligned |
| 18–25 | 8 | `EFFECTIVE` | `YYYYMMDD` |

### 3.2 `FIX` segment — width 46

| Columns | Width | Field | Type / notes |
|---|---:|---|---|
| 1–3 | 3 | `REC_TYPE` | literal `FIX` |
| 4–8 | 5 | `AWY_DESIGNATOR` | parent airway designator |
| 9–11 | 3 | `SEQ` | 1-based sequence, right aligned |
| 12–17 | 6 | `FIX_IDENT` | fix / navaid identifier |
| 18–31 | 14 | `LAT_DMS` | as above |
| 32–46 | 15 | `LON_DMS` | as above |

## 4. Weather text products

`metar_cycleN.txt` holds one METAR per line; `taf_cycleN.txt` holds one TAF per
line. Both are plain-text, real-format products:

```
METAR  = station SP observation-time SP wind SP visibility SP [weather] SP clouds SP temp/dewpoint SP [altimeter] [RMK ...]
TAF    = station SP issue-time SP valid-period SP base-forecast { SP change-group }
```

Decoded fields and the rules applied to them are listed in `docs/RESULTS.md`
(measured counts) and enforced by `cpp/src/wx_decoder.cpp` +
`cpp/include/aerodata/validation.hpp`.

## 5. `airspaces.geojson`

A GeoJSON `FeatureCollection` of sample polygons used by `query airspace`. Each
feature carries `properties.id`, `properties.name`, `properties.class`,
`properties.floor_ft`, `properties.ceiling_ft`. The `DATELINE-TEST` polygon
crosses the antimeridian and exists to exercise the ray-casting implementation.

## 6. Published release database

Written to `out/releases/<cycle_id>/aerodata.db` by `aerodata publish`.

### 6.1 Relational tables

```sql
airports(id INTEGER PRIMARY KEY, faa_id TEXT NOT NULL, icao_id TEXT, name TEXT,
         lat REAL NOT NULL, lon REAL NOT NULL, elevation_ft INTEGER,
         ownership TEXT, ctaf_mhz REAL, runway_count INTEGER,
         facility_type TEXT, status TEXT)
navaids(id INTEGER PRIMARY KEY, ident TEXT NOT NULL, type TEXT NOT NULL,
        lat REAL NOT NULL, lon REAL NOT NULL, frequency_khz INTEGER,
        magnetic_variation_deg REAL, name TEXT, city TEXT, channel TEXT, status TEXT)
fixes(id INTEGER PRIMARY KEY, ident TEXT NOT NULL, state TEXT, icao_region TEXT,
      use TEXT, lat REAL NOT NULL, lon REAL NOT NULL)
airways(id INTEGER PRIMARY KEY, designator TEXT NOT NULL, fix_count INTEGER NOT NULL,
        region TEXT)
airway_fixes(id INTEGER PRIMARY KEY, airway_id INTEGER NOT NULL, seq INTEGER NOT NULL,
             ident TEXT NOT NULL, lat REAL NOT NULL, lon REAL NOT NULL)
metars(id INTEGER PRIMARY KEY, station TEXT NOT NULL, observation_time TEXT NOT NULL,
       wind_dir_deg INTEGER, wind_kt INTEGER, gust_kt INTEGER, visibility_sm REAL,
       clouds_json TEXT NOT NULL, temp_c REAL, dewpoint_c REAL, altimeter_inhg REAL,
       flight_category TEXT NOT NULL, raw_text TEXT NOT NULL)
tafs(id INTEGER PRIMARY KEY, station TEXT NOT NULL, valid_from TEXT NOT NULL,
     valid_to TEXT NOT NULL, periods_json TEXT NOT NULL, raw_text TEXT NOT NULL)
quarantine(id INTEGER PRIMARY KEY, source TEXT NOT NULL, record_id TEXT NOT NULL,
           raw_text TEXT NOT NULL, defects_json TEXT NOT NULL)
release_meta(key TEXT PRIMARY KEY, value TEXT NOT NULL)
release_diff(id INTEGER PRIMARY KEY, from_cycle TEXT NOT NULL, to_cycle TEXT NOT NULL,
             generated_at TEXT NOT NULL, json TEXT NOT NULL)
```

`observation_time`, `valid_from`, and `valid_to` are ISO-8601 UTC strings derived
from the DDHHMMZ groups using the release effective date's month/year. Storing text
keeps the release portable across SQLite versions and timezone settings.

### 6.2 R-tree indexes

```sql
CREATE VIRTUAL TABLE airports_rtree USING rtree(id, min_lat, max_lat, min_lon, max_lon);
CREATE VIRTUAL TABLE navaids_rtree  USING rtree(id, min_lat, max_lat, min_lon, max_lon);
CREATE VIRTUAL TABLE fixes_rtree    USING rtree(id, min_lat, max_lat, min_lon, max_lon);
```

Each spatial row is the degenerate bounding box of the point. Closed airports and
decommissioned navaids are left out. The Spring service
uses `airports_rtree` for `/api/v1/airports/nearest` and `navaids_rtree` for
`/api/v1/navaids?bbox=`.

### 6.3 `release_meta` contract

| Key | Value |
|---|---|
| `cycle_id` | AIRAC-style identifier, e.g. `2026-CYCLE-11` |
| `effective_date` | ISO date the cycle becomes effective |
| `schema_version` | integer release schema version (`1`) |
| `generated_at` | UTC ISO-8601 timestamp of publication |
| `source_checksums` | JSON object mapping source filename → SHA-256 |
| `counts` | JSON object mapping table → published row count |
| `quarantine_rate` | decimal fraction of ingested records quarantined |
| `prior_cycle` | previous cycle compared by the diff, or empty |

### 6.4 Natural keys used for diffing

| Table | Key |
|---|---|
| `airports` | `faa_id` |
| `navaids` | `ident`, plus `type` and `city` in a real cycle |
| `airways` | `designator`, plus `region` for Alaska and Hawaii |
| `fixes` | `ident` |
| `metars` | `station` |
| `tafs` | `station` |

A natural key absent from the new release is a **removal** and is rejected by the
publish gate unless `--allow-removals` is passed.
