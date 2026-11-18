# AeroDataForge

AeroDataForge is an aeronautical and weather data ingest, validation, spatial
indexing, publish, and serving pipeline modelled on the work an aviation cloud
data content team does. It ingests FAA-NASR-style fixed-width aeronautical
records and real-format METAR/TAF text, validates every record against
declarative rules, quarantines bad records with their raw text and defect list,
publishes an immutable SQLite release, diffs that release against its
predecessor, and gates the release in CI.

The release model is **AIRAC-style**: a 28-day cadence anchored on the real
2026-01-22 AIRAC date (`2026-CYCLE-01` … `2026-CYCLE-13`, then `2027-CYCLE-01`).
A cycle is only published if schema, record-count, quarantine-rate, and
primary-key-removal gates pass. The result is a versioned, queryable artifact —
not a directory of files that changes underneath consumers.

## Architecture

```mermaid
flowchart LR
    subgraph Sources
        APT["NASR APT / NAV / AWY\nfixed-width"]
        WX["METAR / TAF\ntext products"]
    end

    subgraph Core["C++17 aerodata_core"]
        PARSE["NASR parser\n+ wx decoder"]
        VAL["Declarative\nvalidator"]
        Q["Quarantine\nraw text + defects"]
        GEO["Geodesy\nhaversine / bearing"]
        IDX["Spatial index\nSQLite R-tree + geohash"]
        PUB["Publisher\nSHA-256 + schema"]
        PARSE --> VAL
        VAL -->|invalid| Q
        VAL -->|valid| IDX
        GEO --> IDX
        IDX --> PUB
    end

    subgraph Pipeline["Python release driver"]
        CYC["cycle.py\n28-day AIRAC arithmetic"]
        DRV["publish_cycle.py\ngates + orchestration"]
        DIFF["diff_report.py\nfield-level diff"]
        CYC --> DRV
    end

    APT --> PARSE
    WX --> PARSE
    DRV -->|aerodata publish| PUB
    PUB --> DB[("SQLite release\naerodata.db\n+ airports_rtree")]
    DB --> DIFF
    DIFF --> REPORT["release_report.md / .json"]
    DB --> API["Spring Boot 3 / Java 17\nJDBC + sqlite-jdbc"]
    API --> CLIENT["curl / HTTP clients"]
    CI["Jenkinsfile\nGitHub Actions"] --> DRV
    CI --> CYC
```

### Module boundaries and why

| Module | Responsibility | Boundary rationale |
|---|---|---|
| `cpp/` — `aerodata_core` | Binary/fixed-width parsing, METAR/TAF decoding, rule validation, geodesy, indexing, SQLite release materialization | Performance-sensitive and schema-strict work lives in one typed C++ library. It never knows about HTTP, cron, or the filesystem layout beyond explicit paths. |
| `pipeline/` — Python | AIRAC cycle arithmetic, checksums, invoking the C++ CLI, gates, diff/report generation | Easier to evolve policy (tolerances, quarantine ceilings) in Python without recompiling. The C++ CLI is a process boundary: the driver never re-implements parsing. |
| SQLite release artifact | Immutable published state, R-tree indexes, `release_meta`, stored diff | One file per cycle is a clean handoff between three languages. The R-tree is in the artifact, so consumers get the same index the publisher built. |
| `service/` — Spring Boot | Read-only, version-aware REST API over released databases | The API deliberately contains no parsing or validation logic. It maps rows, computes distances, resolves the latest/selected cycle, and returns RFC-7807 errors. |
| CI (Jenkins + GitHub Actions) | Build → test → publish → gate → report | Every stage calls the same commands documented for local use, so a green pipeline and a green laptop mean the same thing. |

Detailed design notes live in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Repository layout

```
cpp/            CMake C++17 core: include/aerodata, src, tests, vendored deps
service/        Spring Boot 3 service (Java 17, Maven wrapper committed)
pipeline/       cycle.py, publish_cycle.py, diff_report.py, latency_bench.py,
                fixture generator, pytest suite
data/fixtures/  committed NASR-style and METAR/TAF fixtures + airspaces
docs/           schema.md, RESULTS.md, ARCHITECTURE.md, THIRD_PARTY.md
docker/         multi-stage Ubuntu 24.04 build + runtime image
Jenkinsfile     declarative nightly cycle pipeline
.github/        GitHub Actions workflow mirroring the Jenkins stages
```

## Data model and schema

The complete contract — every fixed-width column, SQLite table, R-tree, and
`release_meta` key — is in [`docs/schema.md`](docs/schema.md). Summary:

### Source formats (NASR-style subset)

| File | Record | Width | Key columns |
|---|---|---:|---|
| `nasr_apt.txt` | `APT` | 135 | site ID 4–7, ICAO 8–11, name 12–63, state 64–65, DMS lat 66–79, DMS lon 80–94, elevation 95–101, ownership 102–117, CTAF 118–124, runway count 125–127, effective 128–135 |
| `nasr_nav.txt` | `NAV` | 90 | ident 4–7, type 8–13, DMS lat 14–27, DMS lon 28–42, frequency kHz 43–50, magnetic variation 51–57, state 58–61, name 62–90 |
| `nasr_awy.txt` | `AWY` header | 25 | designator 4–8, type 9–14, fix count 15–17, effective 18–25 |
| `nasr_awy.txt` | `FIX` segment | 46 | parent designator 4–8, sequence 9–11, fix ident 12–17, DMS lat 18–31, DMS lon 32–46 |

Weather inputs are plain text, one METAR or TAF per line. Decoding covers VRB
winds, gusts, `KT`/`MPS`, fractional `1 1/2SM` and `M1/4SM` visibility, CAVOK,
FEW/SCT/BKN/OVC/VV layers, `M`-prefixed temperatures, `A####`/`Q####`
altimeters, AUTO/COR, RMK cutoff, and TAF `FM`/`TEMPO`/`BECMG` groups. Flight
category is derived from ceiling and visibility.

### Published release

```
out/releases/<cycle_id>/
├── aerodata.db          # airports, navaids, airways, airway_fixes, metars,
│                        # tafs, quarantine, release_meta, release_diff,
│                        # airports_rtree, navaids_rtree
├── release_report.md    # human-readable diff against the prior cycle
├── release_report.json  # machine-readable field-level diff
└── publish_status.json  # gate results, counts, authorized removals
```

`release_meta` is a key/value contract:

| Key | Meaning |
|---|---|
| `cycle_id` | e.g. `2026-CYCLE-12` |
| `effective_date` | ISO date the cycle becomes effective |
| `schema_version` | release schema version (`1`) |
| `generated_at` | UTC publication timestamp |
| `source_checksums` | JSON map of source basename → SHA-256 |
| `counts` | JSON table → published row count |
| `records_attempted` | total records seen across all sources |
| `quarantine_count` / `quarantine_rate` | rejected record count and fraction |
| `prior_cycle` | prior cycle compared by the diff (or empty) |

Diffing uses natural keys: airports `faa_id`, navaids `ident`, airways
`designator`, METARs `station`, TAFs `station`. A missing previously-present
key is a **removal** and fails the gate unless `--allow-removals` is explicit.

## How to run

Prerequisites: CMake ≥ 3.20, a C++17 compiler, Python ≥ 3.9, JDK 17 (the
service targets 17; it also builds on newer JDKs), and network access on the
first Maven run. C++ tests need no network: GoogleTest, SQLite, and
nlohmann/json are vendored.

### Local

```bash
make build          # CMake Release, -Wall -Wextra -Werror on project sources
make test           # 59 C++ tests + 22 pytest + 16 MockMvc tests
make publish CYCLE_ID=2026-CYCLE-11   # parse → validate → index → SQLite + gates
./build/aerodata --help
```

To reproduce the two documented cycles exactly:

```bash
# Cycle 1 (effective 2026-10-29)
python3 pipeline/publish_cycle.py \
  --aerodata build/aerodata \
  --apt data/fixtures/nasr_apt.txt --nav data/fixtures/nasr_nav.txt \
  --awy data/fixtures/nasr_awy.txt \
  --metar data/fixtures/metar_cycle1.txt --taf data/fixtures/taf_cycle1.txt \
  --cycle-id 2026-CYCLE-11 --effective-date 2026-10-29

# Cycle 2 (effective 2026-11-26); KELP/KPHX rotate out, so authorize removals
python3 pipeline/publish_cycle.py \
  --aerodata build/aerodata \
  --apt data/fixtures/nasr_apt.txt --nav data/fixtures/nasr_nav.txt \
  --awy data/fixtures/nasr_awy.txt \
  --metar data/fixtures/metar_cycle2.txt --taf data/fixtures/taf_cycle2.txt \
  --cycle-id 2026-CYCLE-12 --effective-date 2026-11-26 --allow-removals

make serve          # Spring Boot on :8080, reading out/releases
```

The service tests run against committed fixture release databases:

```bash
cd service && ./mvnw test
```

### Docker

The image is a reproducible Ubuntu 24.04 environment. The builder stage
compiles the C++ core, runs ctest, publishes both cycles, and packages the
service; the runtime stage exposes only the JRE, SQLite CLI, and the API.

```bash
docker compose up --build       # API at http://localhost:8080
curl http://localhost:8080/actuator/health

# Optional: re-run the two cycles in Linux and write to ./out
docker compose --profile pipeline up cycle
```

### Sample API calls (real captured output)

The `2026-CYCLE-12` release was served from `out/releases`. Responses below are
verbatim (pretty-printed where noted).

```bash
$ curl -s http://localhost:8080/api/v1/releases | python3 -m json.tool
[
    {
        "cycleId": "2026-CYCLE-12",
        "effectiveDate": "2026-11-26",
        "schemaVersion": "1",
        "generatedAt": "2026-11-18T02:28:45Z",
        "quarantineRate": "0.0198675496689",
        "priorCycle": "2026-CYCLE-11",
        "counts": {"airports": 40, "airways": 15, "metars": 56,
                   "navaids": 25, "quarantine": 3, "tafs": 12},
        "latest": true
    },
    {
        "cycleId": "2026-CYCLE-11",
        "effectiveDate": "2026-10-29",
        "schemaVersion": "1",
        "generatedAt": "2026-11-18T02:28:44Z",
        "quarantineRate": "0",
        "priorCycle": "",
        "counts": {"airports": 40, "airways": 15, "metars": 54,
                   "navaids": 25, "quarantine": 0, "tafs": 12},
        "latest": false
    }
]
```

```bash
$ curl -s http://localhost:8080/api/v1/airports/KMSP | python3 -m json.tool
{
    "faaId": "MSP",
    "icaoId": "KMSP",
    "name": "MINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN",
    "lat": 44.883250000000004,
    "lon": -93.22097222222223,
    "elevationFt": 841,
    "ownership": "PUBLIC",
    "ctafMhz": 118.7,
    "runwayCount": 4
}
```

```bash
$ curl -s "http://localhost:8080/api/v1/airports/nearest?lat=44.86&lon=-93.22&k=2"
[{"airport":{"faaId":"MSP","icaoId":"KMSP","name":"MINNEAPOLIS-SAINT PAUL INTL/WOLD-CHAMBERLAIN","lat":44.883250000000004,"lon":-93.22097222222223,"elevationFt":841,"ownership":"PUBLIC","ctafMhz":118.7,"runwayCount":4},"distanceNm":1.3965535400193312,"bearingDeg":358.30290454290883},{"airport":{"faaId":"ORD","icaoId":"KORD","name":"CHICAGO O'HARE INTL","lat":41.97855555555556,"lon":-87.90477777777778,"elevationFt":672,"ownership":"PUBLIC","ctafMhz":120.75,"runwayCount":8},"distanceNm":289.1365235473668,"bearingDeg":124.88556199737195}]
```

```bash
$ curl -s http://localhost:8080/api/v1/wx/metar/KMSP | python3 -m json.tool
{
    "station": "KMSP",
    "observationTime": "2026-11-26T18:53:00Z",
    "windDirDeg": 320,
    "windVariable": false,
    "windKt": 15,
    "gustKt": 22,
    "visibilitySm": 10.0,
    "clouds": [{"cover": "FEW", "baseFt": 25000}],
    "skyClear": false,
    "tempC": 7.0,
    "dewpointC": 1.0,
    "altimeterInhg": 30.01,
    "flightCategory": "VFR",
    "cavok": false,
    "auto": false,
    "rawText": "KMSP 261853Z 32015G22KT 10SM FEW250 07/01 A3001 RMK AO2 SLP118"
}
```

```bash
$ curl -s http://localhost:8080/api/v1/wx/taf/KJFK | python3 -m json.tool
{
    "station": "KJFK",
    "validFrom": "2026-11-26T18:00:00Z",
    "validTo": "2026-11-28T00:00:00Z",
    "periods": [
        {"type": "BASE", "from": "2026-11-26T18:00:00Z", "to": "2026-11-26T23:00:00Z",
         "windDirDeg": 280, "windVariable": false, "windKt": 18, "gustKt": 26,
         "visibilitySm": 6.0, "clouds": [{"cover": "FEW", "baseFt": 5000},
         {"cover": "SCT", "baseFt": 25000}], "skyClear": false},
        {"type": "FM", "from": "2026-11-26T23:00:00Z", "to": "2026-11-27T06:00:00Z",
         "windDirDeg": 290, "windVariable": false, "windKt": 12, "visibilitySm": 6.0,
         "clouds": [], "skyClear": true},
        {"type": "FM", "from": "2026-11-27T06:00:00Z", "to": "2026-11-28T00:00:00Z",
         "windDirDeg": 310, "windVariable": false, "windKt": 8, "visibilitySm": 6.0,
         "clouds": [{"cover": "SCT", "baseFt": 25000}], "skyClear": false}
    ],
    "rawText": "KJFK 261720Z 2618/2724 28018G26KT P6SM FEW050 SCT250 FM262300 29012KT P6SM SKC FM270600 31008KT P6SM SCT250"
}
```

```bash
$ curl -s "http://localhost:8080/api/v1/navaids?bbox=-94,44,-92,46"
[{"ident":"FCM","type":"DME","lat":44.831944444444446,"lon":-93.45527777777778,"frequencyKhz":110600,"magneticVariationDeg":4.0},{"ident":"GEP","type":"VORTAC","lat":45.144999999999996,"lon":-93.3736111111111,"frequencyKhz":117300,"magneticVariationDeg":4.0},{"ident":"MSP","type":"VORTAC","lat":44.901666666666664,"lon":-93.23222222222222,"frequencyKhz":115300,"magneticVariationDeg":3.0}]
```

```bash
$ curl -s "http://localhost:8080/api/v1/diff?from=2026-CYCLE-11&to=2026-CYCLE-12" \
    | python3 -c 'import json,sys; d=json.load(sys.stdin); print(json.dumps({"totals":d["totals"],"tables":{k:v["counts"] for k,v in d["tables"].items()}},indent=2))'
{
  "totals": {"added": 4, "modified": 64, "removed": 2},
  "tables": {
    "airports": {"added": 0, "modified": 0, "removed": 0},
    "airways": {"added": 0, "modified": 0, "removed": 0},
    "metars": {"added": 3, "modified": 53, "removed": 1},
    "navaids": {"added": 0, "modified": 0, "removed": 0},
    "tafs": {"added": 1, "modified": 11, "removed": 1}
  }
}
```

Errors are RFC-7807-style `application/problem+json` responses with `type`,
`title`, `status`, `detail`, `instance`, and `errors` for validation failures.
OpenAPI is at `/v3/api-docs`, Swagger UI at `/swagger-ui.html`, health at
`/actuator/health`.

## Results

Every figure below is copied from [`docs/RESULTS.md`](docs/RESULTS.md), where
the command output and timestamps are recorded. No placeholders.

### Fixtures authored

| Fixture | Records / lines |
|---|---:|
| `nasr_apt.txt` (APT) | 40 airports |
| `nasr_nav.txt` (NAV) | 25 navaids |
| `nasr_awy.txt` (AWY + FIX) | 15 airways / 74 physical lines / 59 fixes |
| `metar_cycle1.txt` | 54 METAR |
| `taf_cycle1.txt` | 12 TAF |
| `metar_cycle2.txt` | 58 METAR (2 deliberately malformed) |
| `taf_cycle2.txt` | 13 TAF (1 deliberately malformed) |

### Parse and quarantine

| Run | Records | Parsed | Quarantined | Rate |
|---|---:|---:|---:|---:|
| Cycle 1 weather | 66 | 66 | 0 | 0.0000% |
| Cycle 2 weather | 71 | 68 | 3 | 4.2254% |
| Cycle 2 release (all sources) | 151 | 148 | 3 | 1.9868% |

The three quarantined cycle-2 records and their measured defects:

| Record | Rule | Detail |
|---|---|---|
| `KJFK` METAR | `gust_speed_range` | `value 320 outside [0, 250]` |
| `KORD` METAR | `altimeter_range` | `value 34.56 outside [25, 32]` |
| `KSEA` TAF | `taf_validity_range` | `hour 25 is outside [0, 23]` |

### Spatial index benchmark

25,000 synthetic continental-US points, 10,000 random nearest-5 queries,
seed 20261117, 0 result mismatches against the linear reference:

| Method | µs/query | Speedup vs linear |
|---|---:|---:|
| Linear scan | 3091.2664 | 1.00× |
| SQLite R-tree | 14.0485 | **220.04×** |
| Geohash buckets | 8.0403 | **384.47×** |

Geodesy checks include MSP→JFK 891.597 NM / 99.764°, JFK→LAX 2145.901 NM,
SFO→SEA 590.213 NM, DEN→MIA 1483.931 NM, MSP→ORD 289.971 NM, and an
antimeridian polygon test at ±179.9°.

### Release diff, cycle 11 → cycle 12

| Table | Added | Removed | Modified |
|---|---:|---:|---:|
| airports | 0 | 0 | 0 |
| navaids | 0 | 0 | 0 |
| airways | 0 | 0 | 0 |
| metars | 3 | 1 | 53 |
| tafs | 1 | 1 | 11 |
| **total** | **4** | **2** | **64** |

Added KFAT, KRNO, KPSP (METAR) and KTPA (TAF); removed KELP (METAR) and KPHX
(TAF). All 53 common METARs and 11 common TAFs changed issue/observation time;
four METARs also changed weather values (altimeter, wind, temperature, clouds).
Full field-level changes are in `release_report.json` and served at
`/api/v1/diff`.

### Regression gate failure (captured)

A cycle 13 run with only the first 10 airport records (airports 40 → 10):

```
EXIT_CODE=2

GATE FAILURE: release 2026-CYCLE-13 was not accepted
GATE FAILURE: record-count regression in airports: 40 -> 10 (delta -30, -75.00%, allowed ±4 at ±10%)
GATE FAILURE: 30 previously-present primary key(s) would be removed (airports: ANC, AUS, BNA, BWI, CLE, CLT, CVG, DCA, DTW, EWR, HNL, IAD, IAH, LAS, LGA, MCO, MDW, MIA, OAK, PDX, PHL, PHX, PIT, RDU, SAN, SJC, SLC, SMF, STL, TPA); pass --allow-removals to authorize
```

### API latency

`/api/v1/airports/nearest`, 1,200 measured HTTP round trips (100 warm-up), k=5,
client-observed:

| Metric | Value |
|---|---:|
| p50 | **1.6720 ms** |
| p95 | **2.5772 ms** |
| p99 | 3.5802 ms |
| mean | 1.8114 ms |
| min / max | 1.1837 ms / 8.1511 ms |
| sequential throughput | 552.05 req/s |

### Tests, coverage, and CI

| Suite | Tests | Passed |
|---|---:|---:|
| C++ GoogleTest | 59 | 59 |
| Python pytest | 22 | 22 |
| Java MockMvc | 16 | 16 |
| **Total** | **97** | **97** |

C++ line coverage **79.0%** (1866/2361), function coverage **76.5%**
(173/226), branch coverage **41.0%** (1785/4352), measured with gcovr on an
instrumented build. `make test` completed in **13.40 s** on a clean tree and **7.32 s** on the
final warm run; a clean local run of the identical CI stages (C++ build, ctest, pytest, both publish cycles,
negative gate check, service tests, report) took **38.41 s** with the Maven
dependency cache warm. The GitHub workflow passes `actionlint`; no
GitHub-hosted run was triggered because this build was instructed not to push
or add a remote. The same tests were exercised inside the Ubuntu builder image
(GCC 13, JDK 17): 59/59 C++ and 16/16 service tests passed.

## Limitations and production follow-ups

- The committed fixtures are a hand-curated NASR-style subset, not the full FAA
  NASR subscription (APT/RWY/NAV/FIX/AWY plus many other record types). A
  production ingest would stream the full 28-day subscription and support
  delta files.
- SQLite with R-tree is excellent for a single release and for embedding, but a
  production multi-tenant query service would likely use PostGIS for richer
  geometry, concurrent writers, and larger airspace/NOTAM workloads.
- NOTAM, D-NOTAM, TFR, PIREP, and SIGMET ingest are out of scope. The schema
  leaves room for them but they are not modelled here.
- Releases are immutable files but not cryptographically signed. A production
  chain would sign `release_meta.source_checksums`/the DB digest, publish
  provenance, and verify signatures at serve time.
- The live fetcher (`pipeline/fetch_data.py`) exists for NOAA/AWC products but
  every test and CI stage runs offline against fixtures.
- The REST API is unauthenticated and has no rate limiting; it is a reference
  service, not an internet-facing one.
- Jenkins was not run against a live controller in this environment; its
  stages mirror the GitHub Actions workflow and the commands verified locally.
- Geohash is the in-memory fallback and is benchmarked, but the R-tree is the
  primary path in the service. Geohash ring expansion is exact for point
  datasets and verified against linear scans across 10 seeds × 50 queries.
