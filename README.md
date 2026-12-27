# AeroDataForge

AeroDataForge turns the FAA's 28-day aeronautical data cycle and live METAR/TAF
reports into one checked, indexed SQLite release, and serves it over a REST API.
A C++17 core parses and validates, Python runs the release gates, and Spring Boot serves.

I ran everything below on my M3 MacBook Air (8 cores, 16 GB).

## Results on the real cycle

Source: the FAA NASR subscription effective 2026-12-24, plus the newest METAR and TAF
of every station on aviationweather.gov on 2026-12-27.

| Source | Records | Published | Rejected |
|---|---:|---:|---:|
| Airports, heliports, seaplane bases (APT) | 19,454 | 19,453 | 1 |
| Navaids (NAV) | 2,642 | 2,642 | 0 |
| Fixes (FIX) | 70,170 | 70,170 | 0 |
| Airways (AWY), 16,935 points | 1,229 | 1,229 | 0 |
| METAR | 5,231 | 5,230 | 1 |
| TAF | 2,892 | 2,871 | 21 |
| **Total** | **101,618** | **101,595** | **23** |

Parsing and validating all of it takes about 0.4 s, and writing, indexing and checking
the 17 MB release about 2.7 s ([`publish.log`](docs/results/publish.log)).

The first version of my parser was written against fixtures I made up, and it rejected
every record in the real files. The real layout has much wider records (1,531 columns for
an airport), five more navaid types, beacons in kHz next to everything else in MHz, runways
in separate records, and airways that share a name across regions.

### What gets rejected

Five of the 23 ([all rules and more examples](docs/results/rejections.json)):

| Record | Rule | Why |
|---|---|---|
| `07AL` heliport | `ctaf_range` | its frequency is 34.5 MHz, outside every air band |
| `CWND` METAR | `required_group` | no observation time |
| `KBIF` TAF | `taf_change_order` | `BECMG 2716/2617` ends the day before it starts |
| `OIMM` TAF | `taf_change_range` | `8701/2804` names day 87 |
| `HTGW` TAF | `within_taf_validity` | a change ends six hours after the forecast does |

I also validated 24 hours of METARs from the 737 US stations that issue TAFs: 21,744
reports, 2 rejected, both from Truckee with an altimeter setting of 33.08 inHg.

### Checked against independent copies

The FAA ships the same cycle as CSV, which my parser never reads, and
aviationweather.gov publishes its own decoding of each METAR
([`agreement.json`](docs/results/agreement.json)).

| Data | Compared | Result |
|---|---:|---|
| Airports: position, elevation, ICAO code, name, status | 19,453 | all agree |
| Fixes: position | 70,170 | all agree |
| Active navaids: position, frequency, status | 1,600 | all but one position agree (the FAA's two files differ for the Charlotte DME) |
| METARs: gusts | 5,305 | all agree |
| METARs: wind speed, temperature, visibility, altimeter, flight category | 5,305 | 99.7% or more agree on each |

The METAR rows come from a second snapshot taken after I had fixed the decoder
([`agreement_later_metars.json`](docs/results/agreement_later_metars.json)); 5,216 of its
reports were new to it. A field blank in both copies counts as agreeing.

Real weather showed decoder bugs that the fixtures had not: trend forecasts overwrote the
observed weather, `PROB40` groups leaked into the base forecast, gusts in metres per second
were not converted, and a report without a visibility was called VFR.

### Nearest-5 search on real positions

10,000 queries, each within half a degree of a real point, against every open airport,
active navaid and fix in the release, compared with synthetic points in the lower 48. Both indexes match the linear scan on every query.

| Method | Real, 90,933 points | Speedup | Synthetic, 25,000 points | Speedup |
|---|---:|---:|---:|---:|
| Linear scan | 9,000 µs | 1× | 2,840 µs | 1× |
| SQLite R-tree | **14.6 µs** | **617×** | 13.5 µs | 210× |
| Geohash buckets | 28.7 µs | 314× | **7.2 µs** | **392×** |

The synthetic points made geohash look faster. Real points are clustered, so some buckets
are crowded, and the R-tree wins. They also exposed wrong answers in Alaska, across the
date line and at the North Pole (the FAA lists a fix at 90°N), which are now fixed and tested.

`/api/v1/airports/nearest` over the real release: p50 0.86 ms, p95 1.15 ms, 1,200 requests
([`latency_real.json`](docs/results/latency_real.json)).

## How it works

```mermaid
flowchart LR
    subgraph Sources
        APT["NASR APT / NAV / FIX / AWY\nfixed-width"]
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
    PUB --> DB[("SQLite release\naerodata.db\n+ R-tree indexes")]
    DB --> DIFF
    DIFF --> REPORT["release_report.md / .json"]
    DB --> API["Spring Boot 3 / Java 17\nJDBC + sqlite-jdbc"]
    API --> CLIENT["curl / HTTP clients"]
    CI["Jenkinsfile\nGitHub Actions"] --> DRV
    CI --> CYC
```

A release is published only if the schema, checksum, record-count, rejection-rate and
removed-key gates pass. Rejected records are kept in a `quarantine` table with their raw
text and the rules they broke. Closed airports and decommissioned navaids stay in the
tables but are left out of the spatial indexes. More in
[`ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`schema.md`](docs/schema.md).

## How to run

You need CMake 3.20+, a C++17 compiler, Python 3.9+ and JDK 17+.

```bash
make build
make venv && make test      # 79 C++, 25 Python and 18 service tests, all offline

make fetch-real             # FAA cycle (261 MB) and live weather into data/live
make publish-real           # publish, list rejections, check against the independent copies
make bench-real
cd service && AERODATA_RELEASES_DIR=../out/real ./mvnw spring-boot:run

curl "http://localhost:8080/api/v1/airports/nearest?lat=51.9&lon=-179.8&k=3"
curl "http://localhost:8080/api/v1/wx/metar/KMSP"
```

`make publish CYCLE_ID=2026-CYCLE-11` does the same with the offline fixtures, and
`docker compose up --build` builds the fixture releases and serves them on port 8080.
The API is described at `/swagger-ui.html`.

## Offline test set

CI has no network access to the FAA, so it uses `data/fixtures`: two small cycles I
wrote (40 airports, 25 navaids, 15 airways, about 60 weather reports each, three of them
broken on purpose) and 14 real FAA airport and runway lines, 6 navaids, 3 fixes and 3
airways with the owners' contact columns blanked. CI publishes both cycles, diffs them,
and checks that a truncated airport file is refused. The numbers are in
[`RESULTS.md`](docs/RESULTS.md).

## Validated and not validated

Validated: the fixed-width parser on one full cycle, the METAR decoder on two live
snapshots, and both spatial indexes against the exact scan.

Not validated:

- TAF decoding against a second decoder. I only checked that the rejections are real defects.
- A diff between two real cycles. The diff has run only on the fixture cycles.
- The Jenkins pipeline on a live controller. GitHub Actions runs the same stages.

## Limitations

- Only airports, runway counts, navaids, fixes and airways are read. Procedures, airspace,
  frequencies and NOTAMs in the subscription are ignored.
- Points where an airway crosses a border have no coordinates in the FAA file, so 169 of
  them are left out of the airway sequences.
- One bad group rejects a whole TAF.
- Releases are not signed, and the API has no authentication or rate limiting.

## What I learned

- TODO
- TODO
- TODO
