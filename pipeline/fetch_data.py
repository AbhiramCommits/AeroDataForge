#!/usr/bin/env python3
"""Optional live fetcher for NOAA/Aviation Weather Center products.

This tool is deliberately NOT used by tests or CI: every test runs offline
against `data/fixtures/`. It exists so an operator can refresh live METAR/TAF
or download a NASR subscription archive, then re-run the publish cycle with
those files.

Examples:
    python3 pipeline/fetch_data.py metar --ids KMSP,KJFK,KORD --output data/live/metar.txt
    python3 pipeline/fetch_data.py taf --ids KMSP,KJFK --output data/live/taf.txt
    python3 pipeline/fetch_data.py nasr --url <subscription-zip-url> --output data/live/nasr.zip
    python3 pipeline/fetch_data.py metar --ids KMSP --dry-run
"""

from __future__ import annotations

import argparse
import urllib.parse
import urllib.request
from pathlib import Path

AWC_BASE = "https://aviationweather.gov/api/data"


def build_url(kind: str, ids: str, hours: int) -> str:
    if kind in {"metar", "taf"}:
        query = urllib.parse.urlencode({"ids": ids, "format": "raw", "hours": hours})
        return f"{AWC_BASE}/{kind}?{query}"
    raise ValueError(f"unsupported live product: {kind}")


def fetch(url: str, output: Path, timeout: int) -> int:
    output.parent.mkdir(parents=True, exist_ok=True)
    request = urllib.request.Request(url, headers={"User-Agent": "AeroDataForge/0.1"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        data = response.read()
        status = response.status
    output.write_bytes(data)
    lines = data.count(b"\n")
    print(f"HTTP {status}: wrote {len(data)} bytes ({lines} lines) to {output}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("product", choices=["metar", "taf", "nasr"])
    parser.add_argument("--ids", default="KMSP,KJFK,KORD,KLAX,KSEA",
                        help="comma-separated station identifiers (METAR/TAF)")
    parser.add_argument("--hours", type=int, default=2, help="AWC lookback window")
    parser.add_argument("--url", help="explicit URL (required for nasr, optional otherwise)")
    parser.add_argument("--output", help="destination file")
    parser.add_argument("--timeout", type=int, default=30)
    parser.add_argument("--dry-run", action="store_true", help="print the URL without fetching")
    args = parser.parse_args()

    if args.product == "nasr":
        if not args.url:
            parser.error("nasr requires --url pointing at an FAA 28-day subscription archive")
        url = args.url
        default_name = "nasr_subscription.zip"
    else:
        url = args.url or build_url(args.product, args.ids, args.hours)
        default_name = f"{args.product}_live.txt"

    output = Path(args.output or f"data/live/{default_name}")
    print(url)
    if args.dry_run:
        return 0
    if not args.url and args.product != "nasr":
        # A live request is explicit; fixtures remain the default for every test.
        print("note: hitting the live Aviation Weather Center API")
    return fetch(url, output, args.timeout)


if __name__ == "__main__":
    raise SystemExit(main())
