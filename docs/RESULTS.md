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
