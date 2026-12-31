# 0022. TIPS: the index ratio, a real curve and a ladder

- **Status:** Proposed
- **Date:** 2026-12-31

## Context

Roadmap item M3 asks for inflation-linked bonds, and Operation Longevity Planning (LP-6,
[#12](https://github.com/rtrimble13/fit/issues/12)) takes it up first. It needs three things:

- TIPS valued as Treasury and the market value them;
- a real curve from TIPS prices;
- a ladder of TIPS, held to maturity, that pays a schedule of real amounts by year, written as a
  file that portable's `spend` reads.

fit computes in doubles ([ADR 0006](0006-double-precision-numerics.md)) and keeps no book.
portable will keep TIPS in `Decimal`, with fit's cash flows as the independent check on it
(requirement LP-R9). So fit's index ratios must match Treasury's to the last published digit.

Facts that shape the design:

- Treasury's rules are 31 CFR 356, Appendix B. The reference CPI (Ref CPI) and the index ratio
  are truncated to six decimals and rounded to five.
- BLS published no CPI for October 2025. Treasury announced 325.604 in its place, and the
  regulation keeps such a number in force whatever is published later.
- Treasury keeps a CPI's first value when BLS revises it. BLS corrected May to August 2016, and the
  series published today holds the corrections.
- Auction results quote real yields that discount the part-period to the next coupon with simple
  interest. fit, QuantLib and the market's street convention compound it.
- No TIPS matures in some years. On 31 December 2026 those are 2037 to 2039.
- Each issue pays a coupon twice a year for its whole life, so an issue bought for one year also
  pays in every year before it.

The decision is delivered in three changes: valuation, the curve, then the ladder.

## Decision

### Valuation (`fit tips index | price | cashflows`)

- **CPI and rounding.** The CPI is read from a file of CPI-U, not seasonally adjusted, and held
  as whole thousandths. The Ref CPI and the index ratio are computed in integers, so that
  Treasury's truncation and rounding are exact. This is the one place fit rounds inside the
  library, because the rounding is part of the definition.
- **The seasonally adjusted series cannot be read by mistake.** The value column must be named
  `CPIAUCNS` (or `cpi`), and any other name is an error.
- **Announced index numbers are a table in the code**, as one-off closures are for calendars
  ([ADR 0021](0021-market-and-joint-calendars.md)). They override the file. Any other missing
  month is an error that names it. fit never estimates a CPI.
- **A TIPS is a real bond and a base Ref CPI.** Real price, accrued interest, yield and duration
  come from the existing bond code. Dollar amounts are the real ones times the index ratio.
- **Real yields are street convention by default**, like every yield in fit.
  `--yield-convention treasury` gives the regulation's, which auction results use.
- **Cash flows** are listed as real amounts, and in dollars once the CPI for their date is known.
  Redemption is at no less than par. fit does not project inflation.

### The real curve (`fit tips curve`)

- **Model.** Nelson-Siegel or Svensson zero rates ([ADR 0020](0020-parametric-curve-fitting.md)),
  in real terms, fitted by least squares. Bootstrapping is not offered: there are some fifty
  issues with several in one year, and an exact fit would turn price noise into forward rates.
- **Objective.** The sum over issues of (model real price - real price)^2, each divided by the
  price's sensitivity to its own real yield. The residuals are then yield errors, to first order,
  and one long bond does not outweigh ten short ones.
- **Short issues are left out** under 18 months by default (`--min-maturity`). The seasonal
  pattern in the unadjusted CPI and the three-month lag distort their real yields.
- **The par floor is given no value**, in the curve or the ladder.

### The ladder (`fit tips ladder`)

- **Objective.** For each year of the schedule, latest first, buy enough of one issue maturing in
  that year for the year's payments to reach the amount needed, counting the coupons of the
  issues already bought for later years. Among the issues maturing in a year, the one with the
  highest real yield is bought, or with `--select earliest` the one that pays first.
- **Years are plan years.** Year 1 begins on a stated date, and each later one on its anniversary.
  A payment belongs to the year in which it is made. This is how `spend` counts.
- **Each year stands alone.** A surplus is not carried forward, as `spend` does not carry it.
- **A year in which no issue matures is a gap.** It gets the coupons of later issues, and what
  they do not cover is reported. It is never filled by overbuying a neighbouring year, since that
  would mean selling before maturity.
- **Real amounts are in the dollars of the settlement date**: 100 of original principal pays 100
  times that date's index ratio, plus its coupons.
- **Lots.** Face amounts are whole multiples of `--lot`, rounded up. The default is 1,000. Treasury
  sells in multiples of 100.
- **Money is in whole cents.** An issue's cost and each of its payments are rounded to the cent,
  as they would be paid, and totals are sums of those. The report and the file then agree.

- **The schedule** (`--needs`) is CSV: `year` and `amount`, with the first day of each year in
  `begins` or year 1's in `--start`. `spend floor --format csv` is read unedited. A missing year
  is refused.
- **Coupons paid before the first year** are in no year, and are reported apart.

### The ladder file

`--write FILE` writes JSON, beside the report on standard output.

- Every amount, rate, price and index ratio is decimal text, never a JSON number, as in beans'
  schedule. portable refuses floats.
- It names itself (`"report": "tips_ladder"`), its format version, `"basis": "real"`, the as-of
  and settlement dates and the fit version.
- It holds the inputs used, not only their paths: each issue's terms, real price, base Ref CPI and
  index ratio, and the settlement date's Ref CPI. The cost can be recomputed from the file alone.
- A field may be added within a format version. Removing or redefining one changes the version.

### Validation

Under [ADR 0012](0012-testing-and-numerical-validation.md): the regulation's worked examples;
prices and index ratios of Treasury auctions; Treasury's published daily index ratios; QuantLib for the Ref CPI on every day from 1997, for
real prices and yields, and for the curve; and hand-worked ladders.

## Consequences

- fit reproduces auction prices to the sixth decimal, and portable gets an independent check.
- A new unreported CPI month needs a release of fit with Treasury's number. Until then, dates that
  depend on it are refused.
- The ladder's rule is easy to check by hand, but it is not a proof of least cost. Two issues in
  one year differ in timing as well as yield, and lots add a little to every year.
- Payments fall on issue dates, mostly mid-January, April, July and October. A year's money is
  therefore not all in hand when the year begins.
- Real dollars follow the Ref CPI, which lags prices by about two and a half months.
- Portfolio, horizon and pre-trade commands still take nominal bonds only.

## Alternatives considered

- **Least cost by linear programming.** Within a year it buys the last issue to mature, because a
  later payment costs less, so the saving is mostly waiting longer for the money. It also needs a
  solver that fit does not have, for a result that is hard to check by hand.
- **Cover a gap year from its neighbours**, selling the excess later. Common in practice, but it
  carries price risk that a ladder held to maturity avoids. The owner can still do it by moving
  the gap's amount to another year in the schedule.
- **Interpolate a missing CPI**, or apply the regulation's formula to any missing month. A month
  missing from the file is far more often an incomplete file, and the result would look right.
- **CSV for the ladder file.** It holds one table, and the file needs issues, years and terms.
- **Make the JSON report the file.** Its numbers are JSON numbers, a contract of
  [ADR 0010](0010-csv-inputs-and-table-csv-json-outputs.md) that other readers depend on.
