#!/usr/bin/env python3
"""AIRAC-style 28-day cycle arithmetic for AeroDataForge.

The cycle grid is anchored on the real 2026 AIRAC effective date 2026-01-22.
Cycles are numbered within their effective year: 2026-01-22 is
``2026-CYCLE-01``, 2026-10-29 is ``2026-CYCLE-11``, 2026-11-26 is
``2026-CYCLE-12``, and 2026-12-24 is ``2026-CYCLE-13``. The next cycle after
that is 2027-01-21 / ``2027-CYCLE-01``.
"""

from __future__ import annotations

import argparse
import math
import re
from dataclasses import dataclass
from datetime import date, timedelta

AIRAC_EPOCH = date(2026, 1, 22)
CYCLE_DAYS = 28
CYCLE_ID_RE = re.compile(r"^(\d{4})-CYCLE-(\d{2})$")


@dataclass(frozen=True, order=True)
class AirCycle:
    cycle_id: str
    year: int
    number: int
    effective_date: date
    index: int

    @property
    def expires(self) -> date:
        return self.effective_date + timedelta(days=CYCLE_DAYS - 1)

    def to_dict(self) -> dict[str, object]:
        return {
            "cycle_id": self.cycle_id,
            "year": self.year,
            "number": self.number,
            "effective_date": self.effective_date.isoformat(),
            "expires": self.expires.isoformat(),
            "index": self.index,
        }


def index_for_date(day: date) -> int:
    """Index of the cycle whose effective date is on/before ``day``."""
    return (day - AIRAC_EPOCH).days // CYCLE_DAYS


def effective_date_for_index(index: int) -> date:
    if index < 0:
        raise ValueError("cycle index must be non-negative")
    return AIRAC_EPOCH + timedelta(days=index * CYCLE_DAYS)


def first_index_of_year(year: int) -> int:
    """First grid index whose effective date falls in ``year``."""
    jan_first = date(year, 1, 1)
    offset_days = (jan_first - AIRAC_EPOCH).days
    index = max(0, math.ceil(offset_days / CYCLE_DAYS))
    # Account for the epoch itself being mid-January 2026.
    if year == AIRAC_EPOCH.year:
        return 0
    while effective_date_for_index(index).year < year:
        index += 1
    while index > 0 and effective_date_for_index(index - 1).year == year:
        index -= 1
    return index


def format_cycle_id(year: int, number: int) -> str:
    if number < 1:
        raise ValueError("cycle number must be >= 1")
    return f"{year}-CYCLE-{number:02d}"


def parse_cycle_id(cycle_id: str) -> tuple[int, int]:
    match = CYCLE_ID_RE.match(cycle_id)
    if not match:
        raise ValueError(f"invalid cycle id {cycle_id!r}; expected YYYY-CYCLE-NN")
    year, number = int(match.group(1)), int(match.group(2))
    if number < 1:
        raise ValueError("cycle number must be >= 1")
    return year, number


def cycle_for_id(cycle_id: str) -> AirCycle:
    year, number = parse_cycle_id(cycle_id)
    index = first_index_of_year(year) + number - 1
    effective = effective_date_for_index(index)
    if effective.year != year:
        raise ValueError(f"{cycle_id} does not exist in the {year} cycle grid")
    return AirCycle(cycle_id, year, number, effective, index)


def cycle_number_for_date(day: date) -> int:
    index = index_for_date(day)
    if index < 0:
        raise ValueError(f"{day.isoformat()} precedes the AIRAC epoch {AIRAC_EPOCH.isoformat()}")
    year = effective_date_for_index(index).year
    return index - first_index_of_year(year) + 1


def cycle_id_for_date(day: date) -> str:
    index = index_for_date(day)
    if index < 0:
        raise ValueError(f"{day.isoformat()} precedes the AIRAC epoch {AIRAC_EPOCH.isoformat()}")
    effective = effective_date_for_index(index)
    return cycle_id_for_effective_date(effective)


def cycle_id_for_effective_date(day: date) -> str:
    """Cycle id for a date that is exactly on the 28-day grid."""
    index = index_for_date(day)
    if index < 0 or effective_date_for_index(index) != day:
        raise ValueError(f"{day.isoformat()} is not an AIRAC effective date")
    year = day.year
    number = index - first_index_of_year(year) + 1
    return format_cycle_id(year, number)


def cycle_for_effective_date(day: date, *, exact: bool = False) -> AirCycle:
    index = index_for_date(day)
    if index < 0:
        raise ValueError(f"{day.isoformat()} precedes the AIRAC epoch {AIRAC_EPOCH.isoformat()}")
    effective = effective_date_for_index(index)
    if exact and effective != day:
        raise ValueError(f"{day.isoformat()} is not an AIRAC effective date (nearest is {effective})")
    cycle_id = cycle_id_for_effective_date(effective)
    year, number = parse_cycle_id(cycle_id)
    return AirCycle(cycle_id, year, number, effective, index)


def current_cycle(today: date | None = None) -> AirCycle:
    return cycle_for_effective_date(today or date.today())


def next_cycle(cycle: AirCycle) -> AirCycle:
    effective = effective_date_for_index(cycle.index + 1)
    return cycle_for_effective_date(effective)


def previous_cycle(cycle: AirCycle) -> AirCycle:
    if cycle.index == 0:
        raise ValueError("cycle 2026-CYCLE-01 has no predecessor in this grid")
    effective = effective_date_for_index(cycle.index - 1)
    return cycle_for_effective_date(effective)


def cycles_for_year(year: int) -> list[AirCycle]:
    first = first_index_of_year(year)
    result: list[AirCycle] = []
    index = first
    while True:
        effective = effective_date_for_index(index)
        if effective.year != year:
            break
        result.append(cycle_for_effective_date(effective))
        index += 1
    return result


def _main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    subparsers.add_parser("current", help="show the current effective cycle")
    id_parser = subparsers.add_parser("id", help="cycle id for a calendar date")
    id_parser.add_argument("date")
    show_parser = subparsers.add_parser("show", help="show a cycle by id")
    show_parser.add_argument("cycle_id")
    next_parser = subparsers.add_parser("next", help="show the following cycle")
    next_parser.add_argument("cycle_id")
    prev_parser = subparsers.add_parser("previous", help="show the preceding cycle")
    prev_parser.add_argument("cycle_id")
    list_parser = subparsers.add_parser("list", help="list cycles effective in a year")
    list_parser.add_argument("year", type=int)

    args = parser.parse_args()
    if args.command == "current":
        cycle = current_cycle()
    elif args.command == "id":
        cycle = cycle_for_effective_date(date.fromisoformat(args.date))
    elif args.command == "show":
        cycle = cycle_for_id(args.cycle_id)
    elif args.command == "next":
        cycle = next_cycle(cycle_for_id(args.cycle_id))
    elif args.command == "previous":
        cycle = previous_cycle(cycle_for_id(args.cycle_id))
    else:
        cycles = cycles_for_year(args.year)
        for item in cycles:
            print(f"{item.cycle_id}  effective={item.effective_date.isoformat()}")
        return 0

    print(f"{cycle.cycle_id}  effective={cycle.effective_date.isoformat()}  expires={cycle.expires.isoformat()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())
