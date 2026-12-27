# Architecture

AeroDataForge separates four concerns that change at different rates: aviation
parsing, release policy, release storage, and delivery. The boundaries are
process and file boundaries, which keeps each concern testable in isolation.

```mermaid
flowchart TB
    subgraph inputs["Inputs (offline fixtures in every test)"]
        NASR["FAA NASR subset\nAPT / NAV / AWY / FIX"]
        WX["METAR / TAF text"]
        GEOJSON["sample airspaces\nGeoJSON"]
    end

    subgraph cpp["cpp/ — aerodata_core (C++17, static library)"]
        TYPES["types.hpp\nstrong types + std::optional"]
        NASRP["nasr_parser.cpp\ncolumn tables, DMS, coercion"]
        WXD["wx_decoder.cpp\ntokenizer + decoder"]
        VAL["validation.cpp\ndeclarative rules → Defect"]
        QUAR["quarantine\nraw text + defects"]
        GEOM["geo.cpp\nhaversine, bearing, geohash,\nantimeridian ray casting"]
        IDX["spatial_index.cpp\nSQLite R-tree + geohash buckets"]
        OUT["json_io.cpp / publish.cpp\nJSONL, SHA-256, SQLite schema"]
        CLI["aerodata CLI\nparse-nasr | parse-wx | publish | query"]
        TYPES --> NASRP
        TYPES --> WXD
        NASRP --> VAL
        WXD --> VAL
        VAL -->|errors| QUAR
        VAL -->|clean| IDX
        GEOM --> IDX
        IDX --> OUT
        OUT --> CLI
    end

    subgraph py["pipeline/ — release policy (Python)"]
        CYCLE["cycle.py\n28-day AIRAC grid"]
        DRIVER["publish_cycle.py\nSHA-256, gates, status JSON"]
        DIFF["diff_report.py\nnatural-key field diff"]
        CYCLE --> DRIVER
        DRIVER --> DIFF
    end

    subgraph data["Published artifact"]
        DB[("out/releases/&lt;cycle&gt;/aerodata.db")]
        REPORT["release_report.md/.json"]
    end

    subgraph api["service/ — Spring Boot 3 (Java 17)"]
        CATALOG["ReleaseCatalog\nscan + read-only JDBC"]
        REPOS["repositories\nairports, navaids, wx, diff"]
        SVCS["services\ncycle resolution + DTOs"]
        HTTP["controllers\nRFC-7807 errors, validation"]
        CATALOG --> REPOS --> SVCS --> HTTP
    end

    NASR --> NASRP
    WX --> WXD
    GEOJSON --> CLI
    CLI --> DRIVER
    DRIVER --> DB
    DB --> DIFF --> REPORT
    DB --> DIFF
    DIFF --> DB
    DB --> CATALOG
    HTTP --> CONSUMER["HTTP clients"]
```

## 1. C++ core (`cpp/`)

**Owns:** byte-level/fixed-width parsing, domain types, validation rules,
geodesy, spatial indexes, and writing the release database.

**Does not own:** scheduling, HTTP, release comparison policy, or filesystem
discovery.

Key decisions:

- `types.hpp` uses enums and `std::optional` rather than sentinel numbers or
  untyped maps. A missing CTAF or altimeter is `nullopt`, not `0`/`"N/A"`.
- `nasr_parser.cpp` is driven by `ColumnSpec` tables (`kAptColumns`,
  `kNavColumns`, …). The same tables are used by tests to assert 135/90/25/46
  character boundaries. Every coercion error becomes a `Defect`; no record is
  dropped silently.
- `nasr_subscription.cpp` reads the real FAA layout, line by line because `APT.txt`
  alone is 230 MB. `parse_airport_file` and its siblings pick the right parser from the
  first record. `publish` refuses a file whose stated effective date is another cycle.
- `validation.cpp` exposes a catalogue of `RangeRule`/`PatternRule` objects.
  Tests iterate the catalogue and check each rule at its boundary and 0.001
  outside it, so adding a rule automatically extends the boundary suite.
- `wx_decoder.cpp` is a hand-written tokenizer, not a regex-only parser. It
  expands `DDHHMMZ` against the cycle effective date, reads hour 24 in a TAF
  period as the next midnight, and derives flight category from the lowest BKN/OVC/VV
  ceiling and visibility.
- `spatial_index.cpp` always builds a SQLite in-memory R-tree and geohash
  buckets. A linear scan remains available as the correctness oracle and
  benchmark baseline. The release DB gets real persistent R-trees.
- `publish.cpp` computes SHA-256 for each source, writes the schema and
  indexes in one transaction, fills both R-trees from the relational tables,
  records meta, and verifies `PRAGMA integrity_check` before returning.

## 2. Python release driver (`pipeline/`)

**Owns:** the AIRAC calendar, gates, checksums, subprocess orchestration, and
the release diff/report.

`cycle.py` anchors the 28-day grid at 2026-01-22 and numbers cycles within
their effective year. `publish_cycle.py` is intentionally the only place with
policy knobs:

| Gate | Default | Failure behavior |
|---|---|---|
| schema version | `1` | exit 2 |
| record-count delta per table | ±10% (ceil, min 1) | exit 2 |
| quarantine rate | 5% | exit 2 |
| removed natural keys | forbidden | exit 2 unless `--allow-removals` |
| source SHA-256 | must match DB meta | exit 2 |

The C++ CLI is invoked as a subprocess. This keeps the driver from needing to
know fixed-width columns, and keeps the parser binary the single source of
truth. Gate results are written to `publish_status.json` for CI and operators.

`diff_report.py` reads both SQLite databases read-only, keys each table by its
natural key, compares all non-`id` columns plus a synthesized airway-fix
signature, emits Markdown and JSON, and optionally inserts the JSON into the
target `release_diff` table so the API can serve it.

## 3. Release artifact (`out/releases/<cycle>/`)

**Owns:** immutable published state. Consumers never see a partially written
release: the publisher builds a fresh file, commits a transaction, runs an
integrity check, and only then does the driver gate and diff it.

- Relational tables are the source of truth.
- `airports_rtree` and `navaids_rtree` are the accelerators used by the API; `fixes_rtree`
  is used by the benchmark.
- `release_meta` carries cycle/effective date, schema version, checksums,
  counts, quarantine rate, and the prior cycle.
- `release_diff` carries the serialized diff for `GET /api/v1/diff`.
- `release_report.md` is for people; `release_report.json` is for machines.

## 4. Spring service (`service/`)

**Owns:** cycle resolution (`cycle` param, latest by effective date), read-only
row mapping, great-circle distance in Java for API responses, and HTTP
concerns.

Layering is constructor-injected:

```
controller → service → repository → SQLiteDataSource (per release)
```

`ReleaseCatalog` scans `releases-dir` once, reads each `release_meta`, and
caches a `JdbcTemplate` per cycle. Nothing in the service writes to a release.
`AirportRepository.nearest` expands a bounding box through `airports_rtree`
until the k-th exact haversine distance is inside the box, then sorts and
trims. Errors become RFC-7807 `ProblemDetail` bodies via `@RestControllerAdvice`;
Bean Validation constrains `k`, coordinates, identifiers, cycle IDs, and bbox
shape.

## 5. CI and reproducibility

The Jenkinsfile and GitHub Actions workflow use the same commands as the
Makefile. Both run a **negative gate check**: a truncated airport feed must
exit 2 with a record-count regression message, proving the gate still works.
The Docker builder stage is a third environment: Ubuntu 24.04, GCC, CMake,
JDK 17, and Maven, building and testing the same tree. Fixtures are committed
and all tests run offline; only dependency resolution (Maven/pip) needs the
network.
