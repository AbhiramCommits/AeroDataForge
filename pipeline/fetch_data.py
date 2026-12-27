#!/usr/bin/env python3
"""Download real source data: the FAA NASR subscription and live METAR/TAF.

Tests and CI never use this; they run offline against ``data/fixtures/``.

    python3 pipeline/fetch_data.py nasr --effective-date 2026-12-24
    python3 pipeline/fetch_data.py weather
    python3 pipeline/fetch_data.py weather-day

``nasr`` unpacks the fixed-width APT, NAV, FIX and AWY files plus the FAA's CSV
export of the same cycle. ``weather`` saves the newest METAR and TAF of every
station. ``weather-day`` saves the last 24 hours of METARs from the US stations
that issue TAFs.
"""

from __future__ import annotations

import argparse
import csv
import gzip
import io
import json
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ElementTree
import zipfile
from datetime import date
from pathlib import Path

import cycle as aircycle

AWC = "https://aviationweather.gov"
NASR_URL = "https://nfdc.faa.gov/webContent/28DaySub/28DaySubscription_Effective_{}.zip"
NASR_FILES = ("APT.txt", "NAV.txt", "FIX.txt", "AWY.txt")
CSV_FILES = ("APT_BASE.csv", "NAV_BASE.csv", "FIX_BASE.csv", "AWY_SEG_ALT.csv")
API_LIMIT = 400  # the API returns at most this many reports per request
BATCH = 8


def get(url: str, timeout: int = 300) -> bytes:
    request = urllib.request.Request(url, headers={"User-Agent": "AeroDataForge/0.1"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return response.read()


def get_patiently(url: str, attempts: int = 5) -> bytes:
    """The API answers slowly and sometimes times out, so wait longer after each failure."""
    for attempt in range(attempts):
        time.sleep(0.7)  # stay under the published 100 requests per minute
        try:
            return get(url, timeout=90)
        except OSError as error:  # HTTPError, URLError and timeouts
            if attempt == attempts - 1:
                raise
            print(f"retrying after {error}", flush=True)
            time.sleep(10 * 2 ** attempt)
    raise AssertionError("unreachable")


def one_line(text: str) -> str:
    return " ".join(text.split())


def write_lines(path: Path, lines: list[str]) -> None:
    path.write_text("".join(f"{line}\n" for line in lines), encoding="utf-8")
    print(f"{path}: {len(lines)} reports")


def fetch_nasr(effective: str, output: Path) -> None:
    url = NASR_URL.format(effective)
    print(url)
    archive = zipfile.ZipFile(io.BytesIO(get(url)))
    for name in NASR_FILES:
        (output / name).write_bytes(archive.read(name))
        print(f"{output / name}: {(output / name).stat().st_size} bytes")
    for name in archive.namelist():
        if name.startswith("CSV_Data/") and name.endswith(".zip"):
            export = zipfile.ZipFile(io.BytesIO(archive.read(name)))
            for table in CSV_FILES:
                (output / table).write_bytes(export.read(table))


def fetch_weather(output: Path) -> None:
    raw = gzip.decompress(get(f"{AWC}/data/cache/metars.cache.csv.gz")).decode("utf-8")
    (output / "metar_decoded.csv").write_text(raw, encoding="utf-8")
    write_lines(output / "metar.txt",
                [one_line(row["raw_text"]) for row in csv.DictReader(io.StringIO(raw))])
    root = ElementTree.fromstring(gzip.decompress(get(f"{AWC}/data/cache/tafs.cache.xml.gz")))
    write_lines(output / "taf.txt",
                [one_line(taf.findtext("raw_text") or "") for taf in root.iter("TAF")])


def us_taf_stations() -> list[str]:
    stations = json.loads(gzip.decompress(get(f"{AWC}/data/cache/stations.cache.json.gz")))
    us = {row["icaoId"] for row in stations if row.get("country") == "US" and row.get("icaoId")}
    root = ElementTree.fromstring(gzip.decompress(get(f"{AWC}/data/cache/tafs.cache.xml.gz")))
    return sorted(us & {taf.findtext("station_id") or "" for taf in root.iter("TAF")})


def day_of_metars(stations: list[str]) -> list[str]:
    """Reports of the last 24 hours, splitting any batch that reaches the API limit."""
    query = urllib.parse.urlencode({"ids": ",".join(stations), "format": "raw", "hours": 24})
    text = get_patiently(f"{AWC}/api/data/metar?{query}").decode("utf-8")
    lines = [one_line(line) for line in text.splitlines() if line.strip()]
    if len(lines) < API_LIMIT:
        return lines
    if len(stations) == 1:
        print(f"note: {stations[0]} is cut off at {API_LIMIT} reports")
        return lines
    middle = len(stations) // 2
    return day_of_metars(stations[:middle]) + day_of_metars(stations[middle:])


def fetch_weather_day(output: Path) -> None:
    stations = us_taf_stations()
    print(f"{len(stations)} US stations issue TAFs")
    lines: list[str] = []
    for start in range(0, len(stations), BATCH):
        lines += day_of_metars(stations[start:start + BATCH])
        print(f"{min(start + BATCH, len(stations))} stations, {len(lines)} reports", flush=True)
    write_lines(output / "metar_day.txt", list(dict.fromkeys(lines)))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("product", choices=["nasr", "weather", "weather-day"])
    parser.add_argument("--effective-date", type=date.fromisoformat,
                        help="NASR cycle date (default: the current cycle)")
    parser.add_argument("--output-dir", type=Path, default=Path("data/live"))
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    if args.product == "nasr":
        effective = args.effective_date or aircycle.current_cycle().effective_date
        fetch_nasr(effective.isoformat(), args.output_dir)
    elif args.product == "weather":
        fetch_weather(args.output_dir)
    else:
        fetch_weather_day(args.output_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
