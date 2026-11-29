#!/usr/bin/env python3
"""Writes the reference holiday lists that tests/unit/test_time.cpp checks the calendars against.

Run from the repository root (pip install QuantLib holidays):

    python3 tools/calendar_reference.py

For each calendar it writes tests/data/calendars/<name>.txt: every weekday from 1990 to 2060
that is a holiday, one ISO date per line. Each list comes from two independent sources, which
must agree:

- target: QuantLib TARGET, and python-holidays XECB (the ECB's TARGET2 closing days) from 1999,
  when TARGET began; before 1999 only QuantLib extends the same rules back.
- uk: QuantLib UnitedKingdom(Settlement), and python-holidays UnitedKingdom(subdiv="ENG").
- japan: python-holidays Japan (the Act on National Holidays, with the announced equinox dates)
  plus the banks' 2 and 3 January and 31 December, and QuantLib Japan from 2004. Before 2004
  QuantLib differs on 27 days: equinox dates from its formula, and 6 May substitute days before
  the 2007 amendment allowed them; the official dates are used.
- us: QuantLib UnitedStates(GovernmentBond).

It exits non-zero when the sources disagree outside those stated ranges.
"""
import datetime as dt
import sys

import holidays
import QuantLib as ql

FIRST, LAST = dt.date(1990, 1, 1), dt.date(2060, 12, 31)
OUT = "tests/data/calendars/"


def weekdays():
    d = FIRST
    while d <= LAST:
        if d.weekday() < 5:
            yield d
        d += dt.timedelta(days=1)


def from_quantlib(calendar):
    return {d for d in weekdays() if calendar.isHoliday(ql.Date(d.day, d.month, d.year))}


def from_package(table, extra=lambda d: False):
    return {d for d in weekdays() if d in table or extra(d)}


years = range(FIRST.year, LAST.year + 1)
japan_banks = lambda d: (d.month, d.day) in ((1, 2), (1, 3), (12, 31))
lists = {
    "target": (from_quantlib(ql.TARGET()),
               from_package(holidays.financial_holidays("XECB", years=years)),
               dt.date(1999, 1, 1)),
    "uk": (from_quantlib(ql.UnitedKingdom(ql.UnitedKingdom.Settlement)),
           from_package(holidays.UnitedKingdom(subdiv="ENG", years=years)), FIRST),
    "japan": (from_package(holidays.Japan(years=years), japan_banks),
              from_quantlib(ql.Japan()), dt.date(2004, 1, 1)),
    "us": (from_quantlib(ql.UnitedStates(ql.UnitedStates.GovernmentBond)), None, None),
}
failures = 0
for name, (reference, check, since) in lists.items():
    if check is not None:
        differ = sorted(d for d in reference ^ check if d >= since)
        failures += len(differ)
        print(f"{name}: {len(reference)} holidays; second source differs on {len(differ)} days "
              f"from {since}")
        for d in differ:
            print("  ", d, "reference" if d in reference else "second source")
    else:
        print(f"{name}: {len(reference)} holidays")
    with open(OUT + name + ".txt", "w") as f:
        f.write(f"# {name} weekday holidays {FIRST} to {LAST}; see tools/calendar_reference.py\n")
        f.writelines(d.isoformat() + "\n" for d in sorted(reference))
sys.exit(1 if failures else 0)
