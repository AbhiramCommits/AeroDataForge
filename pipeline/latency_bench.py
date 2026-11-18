#!/usr/bin/env python3
"""Measure end-to-end latency of the release API with a plain HTTP client.

Records the full client-observed round trip (TCP, HTTP, server, JSON), which is
the number a consumer experiences. No third-party packages are required.
"""

from __future__ import annotations

import argparse
import json
import random
import statistics
import time
import urllib.request
from pathlib import Path


def percentile(sorted_values: list[float], fraction: float) -> float:
    if not sorted_values:
        return 0.0
    index = min(len(sorted_values) - 1, max(0, round(fraction * (len(sorted_values) - 1))))
    return sorted_values[index]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base-url", default="http://localhost:8080")
    parser.add_argument("--requests", type=int, default=1200)
    parser.add_argument("--warmup", type=int, default=100)
    parser.add_argument("--k", type=int, default=5)
    parser.add_argument("--seed", type=int, default=20261117)
    parser.add_argument("--json-out", default="out/latency.json")
    args = parser.parse_args()

    generator = random.Random(args.seed)
    # Query points in the neighbourhood of busy US airports.
    anchors = [
        (44.86, -93.22), (40.64, -73.78), (33.94, -118.41), (41.98, -87.90),
        (33.64, -84.43), (32.90, -97.04), (39.86, -104.67), (37.62, -122.38),
        (47.45, -122.31), (42.36, -71.01), (25.80, -80.29), (33.43, -112.01),
    ]
    points = []
    for _ in range(args.requests + args.warmup):
        lat, lon = generator.choice(anchors)
        points.append((lat + generator.uniform(-0.2, 0.2), lon + generator.uniform(-0.2, 0.2)))

    latencies_ms: list[float] = []
    checksum = 0
    for index, (lat, lon) in enumerate(points):
        url = (f"{args.base_url}/api/v1/airports/nearest"
               f"?lat={lat:.6f}&lon={lon:.6f}&k={args.k}")
        start = time.perf_counter()
        with urllib.request.urlopen(url, timeout=10) as response:
            payload = json.loads(response.read())
            status = response.status
        elapsed_ms = (time.perf_counter() - start) * 1000.0
        if status != 200:
            raise RuntimeError(f"unexpected HTTP {status} for {url}")
        checksum += len(payload)
        if index >= args.warmup:
            latencies_ms.append(elapsed_ms)

    latencies_ms.sort()
    report = {
        "endpoint": "/api/v1/airports/nearest",
        "requests": len(latencies_ms),
        "warmup_requests": args.warmup,
        "k": args.k,
        "seed": args.seed,
        "mean_ms": statistics.fmean(latencies_ms),
        "min_ms": latencies_ms[0],
        "p50_ms": percentile(latencies_ms, 0.50),
        "p95_ms": percentile(latencies_ms, 0.95),
        "p99_ms": percentile(latencies_ms, 0.99),
        "max_ms": latencies_ms[-1],
        "throughput_rps": len(latencies_ms) / (sum(latencies_ms) / 1000.0),
        "checksum": checksum,
    }
    Path(args.json_out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.json_out).write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
