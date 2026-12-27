# Third-party components

AeroDataForge is MIT licensed. The following components are vendored in this
repository so that all builds and tests work without network access.

| Component | Version | License | Location |
|---|---|---|---|
| GoogleTest | 1.15.2 | BSD 3-Clause | `cpp/third_party/googletest/` (see its `LICENSE`) |
| SQLite amalgamation | 3.54.0 | Public domain | `cpp/third_party/sqlite/` |
| nlohmann/json (single header) | 3.11.3 | MIT | `cpp/third_party/nlohmann/json.hpp` |

The SQLite amalgamation is redistributed under the SQLite public-domain
dedication; its source header carries the full notice.

## Build- and test-time dependencies (not vendored)

| Component | Version | License |
|---|---|---|
| Spring Boot | 3.3.5 | Apache License 2.0 |
| springdoc-openapi | 2.6.0 | Apache License 2.0 |
| sqlite-jdbc (org.xerial) | 3.46.1.3 | Apache License 2.0 |
| Maven Wrapper | 3.9.9 | Apache License 2.0 |
| pytest | >= 8.0 | MIT |

These are resolved by Maven/pip in a build environment; they are not required
to run the C++ tests, and the service tests use the releases committed under
`service/src/test/resources/releases/`.

## Fixture data

`data/fixtures/nasr_subscription/` holds unmodified records from the FAA NASR
subscription effective 2026-12-24, a US government work, except that the owner and
manager contact columns are blank. Everything else is as follows.

The NASR-style fixed-width records, METAR/TAF products, and sample airspace
polygons in `data/fixtures/` are hand-curated for this project from
public-domain FAA/NOAA data formats. They are not operational aviation data and
must not be used for navigation.
