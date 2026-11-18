from datetime import date, timedelta

import pytest

import cycle


def test_epoch_is_cycle_one_of_2026():
    item = cycle.cycle_for_id("2026-CYCLE-01")
    assert item.effective_date == date(2026, 1, 22)
    assert item.year == 2026
    assert item.number == 1
    assert item.index == 0


def test_known_2026_cycle_dates():
    assert cycle.cycle_for_id("2026-CYCLE-11").effective_date == date(2026, 10, 29)
    assert cycle.cycle_for_id("2026-CYCLE-12").effective_date == date(2026, 11, 26)
    assert cycle.cycle_for_id("2026-CYCLE-13").effective_date == date(2026, 12, 24)


def test_every_cycle_is_28_days_apart():
    items = cycle.cycles_for_year(2026)
    assert len(items) == 13
    assert [item.number for item in items] == list(range(1, 14))
    for earlier, later in zip(items, items[1:]):
        assert later.effective_date - earlier.effective_date == timedelta(days=28)


def test_date_maps_to_containing_cycle():
    assert cycle.current_cycle(date(2026, 10, 29)).cycle_id == "2026-CYCLE-11"
    assert cycle.current_cycle(date(2026, 11, 25)).cycle_id == "2026-CYCLE-11"
    assert cycle.current_cycle(date(2026, 11, 26)).cycle_id == "2026-CYCLE-12"
    assert cycle.cycle_id_for_date(date(2026, 11, 17)) == "2026-CYCLE-11"


def test_year_rollover_resets_numbering():
    item = cycle.cycle_for_id("2027-CYCLE-01")
    assert item.effective_date == date(2027, 1, 21)
    assert item.index == 13
    assert cycle.current_cycle(date(2026, 12, 25)).cycle_id == "2026-CYCLE-13"
    assert cycle.current_cycle(date(2027, 1, 21)).cycle_id == "2027-CYCLE-01"


def test_next_and_previous_cross_the_year_boundary():
    last = cycle.cycle_for_id("2026-CYCLE-13")
    first = cycle.next_cycle(last)
    assert first.cycle_id == "2027-CYCLE-01"
    assert first.effective_date == date(2027, 1, 21)
    assert cycle.previous_cycle(first).cycle_id == "2026-CYCLE-13"


def test_invalid_cycle_ids_are_rejected():
    for value in ["2026-11", "2026-CYCLE-0", "2026-CYCLE-99", "CYCLE-11", "2026-cycle-11"]:
        with pytest.raises(ValueError):
            cycle.cycle_for_id(value)


def test_cycle_13_is_the_last_2026_cycle():
    with pytest.raises(ValueError):
        cycle.cycle_for_id("2026-CYCLE-14")


def test_dates_before_epoch_are_rejected():
    with pytest.raises(ValueError):
        cycle.current_cycle(date(2026, 1, 21))
    with pytest.raises(ValueError):
        cycle.cycle_id_for_date(date(2025, 12, 31))


def test_exact_effective_date_is_enforced():
    assert cycle.cycle_for_effective_date(date(2026, 10, 29), exact=True).cycle_id == "2026-CYCLE-11"
    with pytest.raises(ValueError):
        cycle.cycle_for_effective_date(date(2026, 10, 30), exact=True)


def test_cycle_bounds_are_28_days():
    item = cycle.cycle_for_id("2026-CYCLE-11")
    assert item.effective_date == date(2026, 10, 29)
    assert item.expires == date(2026, 11, 25)


def test_cli_current_runs(capsys):
    import subprocess
    import sys
    from pathlib import Path

    script = Path(cycle.__file__).resolve()
    result = subprocess.run([sys.executable, str(script), "show", "2026-CYCLE-12"],
                            text=True, capture_output=True)
    assert result.returncode == 0
    assert "2026-CYCLE-12" in result.stdout
    assert "2026-11-26" in result.stdout
