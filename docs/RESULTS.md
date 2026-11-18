# AeroDataForge — measured results

Every number in this file was produced by a command run in this working tree. Each
section is appended after the corresponding build step; nothing here is estimated or
back-filled. Timings are from the machine described below unless a CI row says
otherwise.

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
