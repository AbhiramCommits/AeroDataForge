# AeroDataForge — measured results

The results on the real FAA cycle and live weather are in the README and in
[`results/`](results/); `make fetch-real publish-real bench-real` regenerates them.

This file records the offline fixture runs from before the real data was added.
Two things have changed since:

- The linear scan kept memory for every point in each stored result, which slowed it
  down. The synthetic benchmark now gives lower linear times and smaller speedups; see
  [`results/bench_synthetic.json`](results/bench_synthetic.json).
- The suites have grown to 79 C++, 25 Python and 18 service tests.

Timings are from my M3 MacBook Air unless a row says otherwise.

## Environment

| Item | Value |
|---|---|
| Host | macOS (darwin 27.2.0), arm64 |
| CPU cores | 8 |
| C++ compiler | Apple clang 21.0.0 |
| CMake | 4.3.3 |
| Python (pipeline) | 3.15.2 |
| Java (local) | OpenJDK 21.0.9; service source/target is Java 17 |
| SQLite | 3.54.0 (vendored amalgamation, R-tree enabled) |
| GoogleTest | 1.15.2 (vendored) |

## Step 1 — scaffold, fixtures, build

Command: `make build` (CMake Release, `-Wall -Wextra -Werror` on AeroDataForge
sources; vendored SQLite/GoogleTest compiled without those flags).

```
$ ./build/aerodata --help
aerodata 0.1.0 - aeronautical data forge

Usage: aerodata <command> [options]

Commands:
  parse-nasr    Parse a NASR fixed-width source file (apt, nav, awy)
  parse-wx      Decode METAR/TAF text products
  publish       Build a versioned SQLite release database
  query         Spatial queries against airports and airspaces
  version       Print the AeroDataForge version
  help          Print this help

$ ctest --test-dir build --output-on-failure
100% tests passed, 0 tests failed out of 1
```

Fixture record counts authored (verified from the generated files):

| Fixture | Records / lines |
|---|---:|
| `data/fixtures/nasr_apt.txt` (APT) | 40 airports |
| `data/fixtures/nasr_nav.txt` (NAV) | 25 navaids |
| `data/fixtures/nasr_awy.txt` (AWY + FIX) | 15 airways, 74 physical lines |
| `data/fixtures/metar_cycle1.txt` | 54 METAR |
| `data/fixtures/taf_cycle1.txt` | 12 TAF |
| `data/fixtures/metar_cycle2.txt` | 58 METAR (2 deliberately malformed) |
| `data/fixtures/taf_cycle2.txt` | 13 TAF (1 deliberately malformed) |

Fixed-width line lengths verified: every APT line is 135 chars, every NAV line is
90 chars, AWY headers are 25 chars and FIX rows are 46 chars. Weather files are
free-format real METAR/TAF text. Sample airspace polygons: 4 GeoJSON features,
including one antimeridian-crossing polygon.

## Step 2 — typed parsing, validation, quarantine

Commands (all run against the committed fixtures):

```
$ ./build/aerodata parse-nasr data/fixtures/nasr_apt.txt --out out/parsed_apt.json
parse-nasr: source=data/fixtures/nasr_apt.txt type=apt lines=40 records=40 parsed=40 quarantined=0 fixes=0

$ ./build/aerodata parse-nasr data/fixtures/nasr_nav.txt --out out/parsed_nav.json
parse-nasr: source=data/fixtures/nasr_nav.txt type=nav lines=25 records=25 parsed=25 quarantined=0 fixes=0

$ ./build/aerodata parse-nasr data/fixtures/nasr_awy.txt --out out/parsed_awy.json
parse-nasr: source=data/fixtures/nasr_awy.txt type=awy lines=74 records=15 parsed=15 quarantined=0 fixes=59

$ ./build/aerodata parse-wx data/fixtures/metar_cycle1.txt data/fixtures/taf_cycle1.txt \
      --effective-date 2026-10-29 --out out/parsed_wx1.json
parse-wx: files=2 lines=66 records=66 metars=54 tafs=12 parsed=66 quarantined=0

$ ./build/aerodata parse-wx data/fixtures/metar_cycle2.txt data/fixtures/taf_cycle2.txt \
      --effective-date 2026-11-26 --out out/parsed_wx2.json
parse-wx: files=2 lines=71 records=71 metars=56 tafs=12 parsed=68 quarantined=3
```

Cycle-2 quarantine rate: 3 / 71 = **4.2254 %**.

`out/quarantine.jsonl` contained exactly three records, and no others:

| Record | Rule | Measured detail |
|---|---|---|
| `KJFK` METAR | `gust_speed_range` | `value 320 outside [0, 250]` |
| `KORD` METAR | `altimeter_range` | `value 34.56 outside [25, 32]` |
| `KSEA` TAF | `taf_validity_range` | `hour 25 is outside [0, 23]` |

C++ test suite at this step: **40 tests run, 40 passed, 0 failed** (5 ms).
Notable decoder checks: VRB wind, G-gusts, `1 1/2SM` fractional visibility,
`1/2SM`, CAVOK, `M05` dewpoint, `VV002`, missing altimeter, RMK truncation,
TAF FM/TEMPO/BECMG splitting, and all declared range rules at their exact
boundary and 0.001 outside it.
## Step 3 — geodesy, spatial indexes, benchmark

Geodesy is validated in GoogleTest against independently computed great-circle
values (Python haversine, same mean Earth radius 3440.065 NM) for these fixture
airport pairs:

| Pair | Haversine (NM) | Initial bearing (° true) |
|---|---:|---:|
| MSP → JFK | 891.597 | 99.764 |
| JFK → LAX | 2145.901 | 65.871 |
| SFO → SEA | 590.213 | 0.262 |
| DEN → MIA | 1483.931 | 117.273 |
| MSP → ORD | 289.971 | 125.106 |

The C++ values match to within 0.05 NM / 0.05° in the test assertions. The
geohash encoder reproduces the canonical `u4pruydqqvj` for
(57.64911, 10.40744) at precision 11. Polygon containment is tested with a
square and with an antimeridian-crossing box (179.5 → -179.5): points at
±179.9 are inside, ±178.0 are outside.

### Query output

```
$ ./build/aerodata query nearest --lat 44.86 --lon -93.22 --k 5
MSP  distance_nm=1.3965535400190545  bearing_deg=358.3029045429086
ORD  distance_nm=289.13652354736683  bearing_deg=124.88556199737201
MDW  distance_nm=301.70733107687096  bearing_deg=125.7963000484558
STL  distance_nm=388.60943154084873  bearing_deg=159.80526081012067
DTW  distance_nm=457.5489978378989   bearing_deg=106.8611402295088

$ ./build/aerodata query radius --lat 44.86 --lon -93.22 --radius 50
1 result: MSP at 1.3966 NM

$ ./build/aerodata query airspace --lat 44.9 --lon -93.2
MSP-C "Minneapolis Class C (sample)" class C, 0–4000 ft

$ ./build/aerodata query airspace --lat 0 --lon -179.9
DATELINE-TEST "Antimeridian test box (sample)" class T, 0–2000 ft
```

### Spatial index benchmark (measured)

Command:

```
./build/aerodata query bench --points 25000 --queries 10000 --k 5 --seed 20261117 \
  --json out/benchmark.json
```

Deterministic synthetic corpus over the continental US (lat 24–49.5, lon
-125–-66.5), 25,000 indexed points, 10,000 random nearest-5 queries. R-tree
build time 84.916 ms. All results are compared against the linear scan;
both accelerated paths returned identical ids and distances for all 10,000
queries (`mismatches=0`).

| Method | Total time (µs) | µs/query | Speedup vs linear |
|---|---:|---:|---:|
| Linear scan | 30,912,664.208 | 3091.2664 | 1.00× |
| SQLite R-tree | 140,485.250 | 14.0485 | **220.04×** |
| Geohash buckets | 80,402.542 | 8.0403 | **384.47×** |

C++ test suite: **54 tests run, 54 passed, 0 failed** (1.0 s).
## Step 4 — versioned publish cycle, diff, and regression gates

AIRAC arithmetic is anchored at the real 2026-01-22 AIRAC date with a 28-day
cadence. 2026 has 13 cycles: `2026-CYCLE-11` = 2026-10-29, `2026-CYCLE-12` =
2026-11-26, `2026-CYCLE-13` = 2026-12-24; the next is `2027-CYCLE-01` =
2027-01-21. Python tests: **22 passed** (cycle arithmetic, every gate, diff
correctness) in 0.11 s.

### Cycle 1 — 2026-CYCLE-11 (effective 2026-10-29)

```
publish: cycle=2026-CYCLE-11 airports=40 navaids=25 airways=15 metars=54 tafs=12
         quarantine=0 attempted=146 db=out/releases/2026-CYCLE-11/aerodata.db
Release 2026-CYCLE-11 passed all gates
  counts: {"airports": 40, "airways": 15, "metars": 54, "navaids": 25, "quarantine": 0, "tafs": 12}
  quarantine rate: 0.0000% (ceiling 5.00%)
```

### Cycle 2 — 2026-CYCLE-12 (effective 2026-11-26)

Run with `--allow-removals` because two weather stations rotate out of the
cycle (KELP METAR, KPHX TAF).

```
publish: cycle=2026-CYCLE-12 airports=40 navaids=25 airways=15 metars=56 tafs=12
         quarantine=3 attempted=151 db=out/releases/2026-CYCLE-12/aerodata.db
{"added": 4, "modified": 64, "removed": 2}
Release 2026-CYCLE-12 passed all gates
  counts: {"airports": 40, "airways": 15, "metars": 56, "navaids": 25, "quarantine": 3, "tafs": 12}
  prior: 2026-CYCLE-11 {"airports": 40, "airways": 15, "metars": 54, "navaids": 25, "quarantine": 0, "tafs": 12}
  authorized removals: {"metars": ["KELP"], "tafs": ["KPHX"]}
  quarantine rate: 1.9868% (ceiling 5.00%)
```

Release quarantine rate is 3 / 151 = 1.9868 % across all ingested record
types (the weather-only rate is 3 / 71 = 4.2254 %).

### Real diff, cycle 11 → cycle 12

`out/releases/2026-CYCLE-12/release_report.{md,json}` (also stored in the
`release_diff` table, 32,164 bytes of JSON):

| Table | Added | Removed | Modified |
|---|---:|---:|---:|
| airports | 0 | 0 | 0 |
| navaids | 0 | 0 | 0 |
| airways | 0 | 0 | 0 |
| metars | 3 | 1 | 53 |
| tafs | 1 | 1 | 11 |
| **total** | **4** | **2** | **64** |

Field-level modifications observed: `metars.observation_time` 53,
`metars.raw_text` 53, `metars.altimeter_inhg` 4, `metars.temp_c` 4,
`metars.dewpoint_c` 4, `metars.wind_dir_deg` 4, `metars.wind_kt` 4,
`metars.clouds_json` 3, `metars.gust_kt` 1; `tafs.valid_from` 11,
`tafs.valid_to` 11, `tafs.periods_json` 11, `tafs.raw_text` 11.
Added: KFAT, KRNO, KPSP (METAR), KTPA (TAF). Removed: KELP (METAR),
KPHX (TAF). All 53 common METARs and 11 common TAFs were modified because the
weather issue time moved from day 29 to day 26; four METARs also changed
weather values.

### Deliberate gate failure (truncated airport input)

Command used a copy of `nasr_apt.txt` containing only its first 10 records,
with cycle 13 (2026-12-24) and cycle 12 as the prior release:

```
EXIT_CODE=2

GATE FAILURE: release 2026-CYCLE-13 was not accepted
GATE FAILURE: record-count regression in airports: 40 -> 10 (delta -30, -75.00%, allowed ±4 at ±10%)
GATE FAILURE: 30 previously-present primary key(s) would be removed (airports: ANC, AUS, BNA, BWI, CLE, CLT, CVG, DCA, DTW, EWR, HNL, IAD, IAH, LAS, LGA, MCO, MDW, MIA, OAK, PDX, PHL, PHX, PIT, RDU, SAN, SJC, SLC, SMF, STL, TPA); pass --allow-removals to authorize
```

The failed release directory and truncated input were then removed; the two
accepted release DBs remain.
## Step 5 — Spring Boot release API

Java 17 source/target (built locally on OpenJDK 21.0.9; the Docker runtime uses
a JDK 17 JRE). Maven wrapper 3.9.9 committed. The service reads the published
release databases through `org.xerial:sqlite-jdbc`.

MockMvc integration suite (`@SpringBootTest` + `@AutoConfigureMockMvc`) against
the committed fixture releases:

```
Tests run: 16, Failures: 0, Errors: 0, Skipped: 0, Time elapsed: 1.720 s
BUILD SUCCESS
```

Coverage includes: release list/detail, unknown release 404, airport lookup by
FAA and ICAO ident, unknown airport 404, nearest-k ordering and distances,
`cycle` parameter selection, invalid `k`/latitude validation failures, navaid
bbox queries, malformed/inverted bbox, decoded METAR with flight category,
TAF period splitting, stored diff retrieval, default diff range, unknown/invalid
cycle handling, and actuator health.

Every endpoint was also exercised against the running jar with `curl`
(`java -jar service/target/aerodata-service-0.1.0.jar`, releases directory
`out/releases`):

```
GET /actuator/health                                  200 {"status":"UP"}
GET /api/v1/releases                                  200 (2 cycles, latest 2026-CYCLE-12)
GET /api/v1/releases/2026-CYCLE-12                    200 counts {airports:40, metars:56, quarantine:3}
GET /api/v1/airports/KMSP                             200 MSP / 841 ft / CTAF 118.7
GET /api/v1/airports/nearest?lat=44.86&lon=-93.22&k=3 200 MSP 1.3966 NM, ORD 289.1365 NM, MDW 301.7073 NM
GET /api/v1/navaids?bbox=-94,44,-92,46                200 FCM, GEP, MSP
GET /api/v1/wx/metar/KMSP                             200 32015G22KT, VFR, 2026-11-26T18:53Z
GET /api/v1/wx/taf/KJFK                               200 3 periods (BASE, FM, FM)
GET /api/v1/diff?from=2026-CYCLE-11&to=2026-CYCLE-12  200 totals modified=64
GET /v3/api-docs                                      200
```

Latency driver: `python3 pipeline/latency_bench.py --requests 1200 --warmup 100`
against the running service, 1,200 measured full HTTP round trips, k=5,
deterministic query points around 12 busy US airports:

| Metric | Measured |
|---|---:|
| p50 | **1.6720 ms** |
| p95 | **2.5772 ms** |
| p99 | 3.5802 ms |
| mean | 1.8114 ms |
| min | 1.1837 ms |
| max | 8.1511 ms |
| throughput (sequential client) | 552.05 req/s |
## Step 6 — full test suite, coverage, Jenkins, and GitHub Actions

### Test suites (final)

| Suite | Tests | Passed | Failed | Time |
|---|---:|---:|---:|---:|
| C++ GoogleTest | **59** | 59 | 0 | 2.90 s (ctest, Release) |
| Python pytest | **22** | 22 | 0 | 0.36 s |
| Java MockMvc | **16** | 16 | 0 | 2.24 s (Linux/JDK 17 container) |
| **Total** | **97** | **97** | **0** | — |

`make test` (C++ + pytest + Maven) completed successfully in **13.40 s** wall
clock on the development host. The same 59 C++ tests and 16 service tests were
also run inside the Ubuntu 24.04 builder image (GCC 13, JDK 17): both exited 0
with zero failures.

Coverage was produced with `make coverage`
(`cmake -DAERODATA_COVERAGE=ON`, Apple clang 21, gcovr 8.6):

```
lines:     79.0%  (1866 / 2361)
functions: 76.5%  (173 / 226)
branches:  41.0%  (1785 / 4352)
```

Coverage includes the parser, decoder, validator, geodesy, spatial index,
publisher, SQLite wrapper, and JSON/SHA-256 code; vendored third-party code is
excluded.

### CI pipelines

- `Jenkinsfile`: declarative pipeline with stages Checkout → Build (C++) →
  Unit Test (ctest) → Python Tests → Publish Cycle → Regression Gates →
  Service Build & Test → Release Report; JUnit publishing, artifact archiving,
  `triggers { cron('H 2 * * *') }`, and a `post { failure { ... } }` block.
- `.github/workflows/ci.yml`: the same stages on `ubuntu-latest`, JDK 17,
  artifact uploads, a nightly schedule, and the negative gate check that
  requires the truncated-input cycle to exit 2.

The GitHub workflow validates cleanly with `actionlint`
(`ACTIONLINT_EXIT=0`). I ran the same
stages locally on a clean tree (build/, out/releases/, service/target/ removed,
Maven dependency cache warm):

| Stage | Wall clock |
|---|---:|
| Build (C++) | 29.81 s |
| Unit Test (ctest) | 2.90 s |
| Python Tests | 0.36 s |
| Publish Cycle (11 + 12) | 0.37 s |
| Regression Gates (incl. negative check) | 0.07 s |
| Service Build & Test | 4.88 s |
| Release Report | 0.00 s |
| **Total** | **38.41 s** |

The negative gate check re-ran the truncated-airport cycle and asserted exit
code 2 plus the expected `record-count regression in airports` message. The
Ubuntu builder image itself built in a container from scratch, ran 59/59 C++
tests, published both cycles, and packaged the service.

## Final checks

- `clang-format --dry-run --Werror` over every C++ source/header: exit 0.
- Clean rebuild with `-Wall -Wextra -Werror` after formatting: success.
- Final `make test`: **59/59 C++**, **22/22 pytest**, **16/16 MockMvc**, exit 0,
  **7.32 s** wall clock on the warm tree (final run; the earlier clean tree run
  was 13.40 s).
- GitHub Actions workflow: `actionlint .github/workflows/ci.yml` exit 0.
- Docker runtime image built from Ubuntu 24.04; container health
  `{"status":"UP"}` and `/api/v1/releases/2026-CYCLE-12` returned the release
  meta. Spring reported startup in 1.955 s.
- `docker compose up -d --build` exit 0, `aerodataforge-api-1` reached healthy
  state, served the release API on port 8080, and `docker compose down`
  completed cleanly.
- Runtime image size: 515 MB (JRE + baked releases + service jar).
