# 0021. Market calendars and joint calendars

- **Status:** Accepted (the owner, 2026-12-21; built in 0.7.0)
- **Date:** 2026-11-29

## Context

fit has had three calendars: none, weekends and a rule-based US government bond calendar.
Curves in euro, sterling and yen need their own settlement calendars, and instruments that
settle in two centres need both centres open. The M2 roadmap asks for TARGET, UK, Japan and
joint calendars, validated against published schedules over a tested range of years.

Two things need deciding:

- **What each calendar means.** A country has several calendars: exchange, settlement and
  government.
- **Where the definition comes from.** QuantLib's calendars are a convenient reference, but
  not a published one. Its Japan calendar computes equinox dates and substitute holidays by
  approximations that differ from the official dates before 2004.

## Decision

- **Definitions.** Each calendar is the settlement calendar a desk uses for the currency:
  - `target`: the ECB's TARGET2 closing days.
  - `uk`: the England and Wales bank holidays, which govern sterling settlement.
  - `japan`: the national holidays under the Act on National Holidays (with substitute and
    citizens' holidays), plus the banks' 2 and 3 January and 31 December.
- **Rules, with one-off tables.** Each calendar is rule-based, with the years each rule applies
  from. Japan's Happy Monday moves of 2000 and 2003 and its 2007 substitute-holiday amendment
  are examples of such years. One-off and moved days are kept in tables:
  - UK jubilees, VE Day moves, the royal wedding, the state funeral and the coronation;
  - Japan's imperial events and Olympic moves.

  The rules extend to future years. Future one-off days must be added to the tables.
- **Source of truth.** The published schedules decide: the ECB's TARGET2 closing days, the UK
  government's bank holidays, and Japan's law with the equinox dates the National Astronomical
  Observatory announces.
  - **Reference lists.** Every weekday holiday from 1990 to 2060 is recorded in
    `tests/data/calendars/`. Two independent sources must agree on each list:
    - QuantLib and python-holidays for TARGET (from 1999) and the UK;
    - python-holidays, and QuantLib from 2004, for Japan.

    `tools/calendar_reference.py` writes the lists, and the unit tests check every day.
  - **QuantLib differences.** Where QuantLib differs from the published schedule (Japan before
    2004), the published dates are used and the difference is documented.
- **Joint calendars.** Names joined with `+` (`us+target`) make a joint calendar. A day is a
  business day only if it is one in every calendar named. Explicit `--holidays` dates apply to
  the joint calendar. The canonical name keeps the order given.
- **Names.** `target` (alias `eur`), `uk` (`gb`, `london`) and `japan` (`jp`, `tokyo`) are
  accepted wherever a calendar is: `--calendar` and the curve-set `calendar` column.

## Consequences

- Euro, sterling and yen curves and bonds can be scheduled on their own calendars, and
  cross-currency settlement on joint calendars.
- The calendars are only as current as their one-off tables. A new jubilee, a state funeral or
  a new Japanese holiday needs a code change and a new version. Until then, `--holidays` can
  add such a day.
- The Japan calendar disagrees with QuantLib's on 27 days before 2004. Users comparing with
  QuantLib for those years will see it; METHODOLOGY.md says why.
- Early closes and half days are business days, as before.
- The equinox approximation is valid to 2099; the reference lists stop at 2060.

## Alternatives considered

- **Copy QuantLib's rules.** This would agree with QuantLib on every day, but reproduce its
  Japan errors before 2004. Rejected: the published schedule is the authority.
- **Data files only (holiday tables for each year, no rules).** These are exact for the years
  listed, but say nothing about future years unless someone extends them. Rejected as the only
  mechanism, though the tests use such tables as references. User-supplied tables of rules with
  effective dates remain on the roadmap.
- **Exchange calendars** (London Stock Exchange, Tokyo Stock Exchange, Eurex). These are close
  to the settlement calendars but not the same, for example in Japan's year-end. Not needed
  for settlement; can be added under other names.
- **Joint calendars that join business days** (open if any centre is open). QuantLib offers this
  rule, but settlement needs every centre open, and no current use needs the other. Not added.
