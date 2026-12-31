# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this
project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html). While the major
version is 0, minor releases may contain breaking changes; these are called out explicitly.

Changes that alter a computed number for existing inputs are listed under **Numerical changes**
with the reason and the size of the effect.

Every change to what fit ships (`src/`, `include/`, the build files and `VERSION`) bumps the
version in `VERSION` and adds a dated section here. Merging it to `main` publishes the release.
Changes that ship nothing, such as documentation, tests and CI, may be noted under `[Unreleased]`
until the next release. See [docs/versioning-and-releases.md](docs/versioning-and-releases.md).

## [Unreleased]

## [0.10.0] - 2026-12-31

A builder of TIPS ladders, with a file for portable's `spend`. Existing outputs are unchanged.

### Added

- `fit tips ladder`: from a schedule of real cash flows by year and a list of TIPS on offer, the
  issues and face amounts to buy and hold to maturity, their cost, what each year pays, and the
  years in which no issue on offer matures, with what stays uncovered.
- `--needs FILE`, the schedule: `year,amount`, or the output of portable's
  `spend floor --format csv` as it is. `examples/data/ladder_needs.csv` is an example.
- `--write FILE`: the ladder as JSON, with every amount, rate, price and ratio as decimal text.
- Library: `build_ladder`, `load_ladder_needs`, `ladder_json`, and `json_string`.

## [0.9.0] - 2026-12-31

A real yield curve from TIPS prices. Existing outputs are unchanged.

### Added

- `fit tips curve`: a Nelson-Siegel or Svensson real curve fitted by least squares to the real
  prices of a list of TIPS. It reports real zero and par rates by tenor, and each issue's real
  yield beside the curve's. Issues within 18 months of maturity are shown but not fitted
  (`--min-maturity`).
- `--issues FILE`, the TIPS on offer with their terms and real clean prices, and an invented
  example of it, `examples/data/tips.csv`.
- Library: `fit_real_curve`, `load_tips_quotes`, and `search_parametric`, the search behind
  `fit_curve`, for any residuals.

## [0.8.0] - 2026-12-31

Treasury inflation-protected securities (TIPS): index ratios, real prices and yields, and cash
flows. Existing outputs are unchanged.

### Added

- `fit tips index`: Treasury's daily reference CPI, and a TIPS's index ratio, over a range of
  dates, exact to the five decimals Treasury publishes.
- `fit tips price`: real price from real yield and back, the index ratio, and the
  inflation-adjusted price, accrued interest and settlement amount. `--yield-convention treasury`
  uses the regulation's formula, which auction results use, and reproduces auction prices.
- `fit tips cashflows`: remaining payments, real, and in dollars once the CPI is known, with the
  par floor at maturity.
- `--cpi FILE`, the monthly CPI-U (`CPIAUCNS`), as `duk macro` and FRED write it. October 2025,
  which BLS did not publish, uses the index number Treasury announced. May to August 2016,
  which BLS later corrected, keep the first values, as Treasury does.
- `examples/data/cpi_u.csv`: the CPI-U from 1995 to November 2026.
- Library: `CpiHistory`, `index_ratio`, `Tips`, `value_tips`, `tips_cashflows`.
- [ADR 0022](docs/adr/0022-tips-real-curve-and-ladder.md) (proposed), which also sets out the real
  curve and the ladder builder to come, and section 5.4 of METHODOLOGY.md.

### Documentation

- ADRs 0014 to 0021 accepted by the owner (2026-12-21). Each was still marked proposed,
  though each was built and released as it decides: 0014 to 0018 in 0.2.0, 0019 in 0.4.0,
  0020 in 0.6.0 and 0021 in 0.7.0. Only their status lines and the ADR index change.

## [0.7.0] - 2026-11-29

TARGET, UK and Japan calendars, and joint calendars. Existing outputs are unchanged.

### Added

- Calendars `target` (TARGET2 closing days), `uk` (England and Wales bank holidays) and `japan`
  (national holidays with substitute and citizens' holidays, plus the banks' 2-3 January and
  31 December), wherever a calendar is named: `--calendar` and the curve-set `calendar` column.
  See [METHODOLOGY.md](docs/METHODOLOGY.md#1-dates-and-calendars) and
  [ADR 0021](docs/adr/0021-market-and-joint-calendars.md).
- Joint calendars: names joined with `+`, such as `us+target`, give a business day only where
  every calendar named has one.
- Validated every day from 1990 to 2060 against reference lists that two independent sources
  agree on: QuantLib 1.44 and python-holidays 0.109. The lists are in `tests/data/calendars/`,
  written by `tools/calendar_reference.py`. Before 2004, QuantLib's Japan calendar differs on 27
  days from the official dates, which are used.
- Library: `Calendar::joined`, `japan_vernal_equinox`, `japan_autumnal_equinox`.

### Changed

- The unknown-calendar message lists the new names, and `--calendar`'s help describes joint
  calendars.

## [0.6.0] - 2026-11-27

Nelson-Siegel and Svensson curve fitting, and faster curve builds. Existing outputs are
unchanged.

### Added

- `--fit nelson-siegel|svensson` on every command that builds a curve: the quotes are fitted by
  least squares, equally weighted in their own units, instead of bootstrapped.
  - Any quote type can be fitted, on one curve or as a projection curve on a discount curve.
  - Every command uses the fitted curve like a bootstrapped one.
  - `fit curve build` reports the parameters, the RMSE, the largest residual and the
    iterations. Each quote's residual appears in `error_bp`.
  - `--fit` cannot be combined with `--interp` or `--extrapolation`.

  See [METHODOLOGY.md](docs/METHODOLOGY.md#4-bootstrapping) and
  [ADR 0020](docs/adr/0020-parametric-curve-fitting.md).
- A `fit` column in curve-set files (`nelson-siegel`, `svensson`, or `none` to bootstrap). In a
  multi-curve build, a fitted curve's row in the `curves` table gives its model as the
  interpolation. A new `fits` table gives its parameters.
- Validated against QuantLib 1.44 `NelsonSiegelFitting` and `SvenssonFitting` curves, against an
  independent SciPy least-squares fit with instruments priced by QuantLib, and on reconstructed
  data sets whose known parameters are recovered exactly.
- Library: `fit::ParametricCurve`, `fit::fit_curve`, `fit::levenberg_marquardt`, and
  `fit::QuotePricer`, which prices a quote on many curves with its schedules resolved once.

### Changed

- Curve builds, and commands that build curves, run about three times faster. Quote schedules
  are resolved once per bootstrap, and curve discount factors no longer build an error message
  on every call. Every output is unchanged.
- `fit curve build`'s description now says it builds a curve by bootstrap or by fit.

## [0.5.0] - 2026-11-26

Payment lags on swap legs. Existing outputs are unchanged.

### Added

- Payment lags for `swap`, `irs` and `basis` quotes: every leg pays a number of business days
  after each period's adjusted end, as USD SOFR swaps do two days later. Accrual is unchanged,
  coupons are discounted to the payment date, and the pillar moves to the last payment date. Set
  it with `--payment-lag DAYS` on every command that builds a curve, a `payment_lag` column in
  curve-set files, or a `payment_lag` column in quotes files, which overrides the others for
  its row. The default is 0. Other quote types ignore the lag, and the quotes-file column is
  rejected on them. See [METHODOLOGY.md](docs/METHODOLOGY.md#4-bootstrapping).
- Validated against QuantLib 1.44 `OISRateHelper` and the basis-swap helpers with `paymentLag`
  to 4.7e-13, and lagged `irs` quotes repriced by QuantLib's `FixedRateLeg` and `IborLeg`.
- `payment_lag` arguments to `fit::swap_rate` and `fit::basis_spread`, and
  `QuoteConventions::payment_lag` and `Quote::payment_lag`.

## [0.4.0] - 2026-11-25

Basis swaps for curve construction: a curve can be built from another curve's index. Existing
outputs are unchanged.

### Added

- `basis` quote type for floating vs floating swaps, quoted by a spread in bp in a new
  `spread_bp` column. The reference leg pays the reference curve's index plus the spread
  (`frequency`, default quarterly). The other leg pays the index of the curve being built
  (`float_frequency`, default quarterly). Both are discounted on the discount curve, with par
  coupons on `irs` schedules. A positive spread means the built index fixes above the
  reference. See [METHODOLOGY.md](docs/METHODOLOGY.md#4-bootstrapping) and
  [ADR 0019](docs/adr/0019-basis-swaps-and-reference-curves.md).
- The reference curve defaults to the discount curve, so `--discount-curve` with
  `--projection-curve` prices basis swaps of the discount curve's index (e.g. SOFR) against the
  projection curve's. Curve sets take a new optional `reference` column naming another curve,
  and build each curve after its discount and reference curves.
- Validated against QuantLib 1.44 `OvernightIborBasisSwapRateHelper` and
  `IborIborBasisSwapRateHelper` to 1.9e-12 under flat-forward and linear-zero interpolation.
- Examples `examples/data/usd_term_sofr_3m_basis.csv` (3M Term SOFR from SOFR basis swaps) and
  `examples/data/usd_term_sofr_6m.csv` (6M Term SOFR from 3M vs 6M basis swaps). The example
  set `examples/data/usd_curves.csv` gains the 6M curve, referencing the 3M curve.
- `fit::basis_spread`, and `BootstrapOptions::reference`.

### Changed

- Error messages: a curve-set cycle now reads "depend on each other in a cycle (through their
  discount or reference curves)", and `float_frequency` on the wrong quote type says it applies
  to "irs and basis quotes only". The unknown-quote-type message lists `basis`.

## [0.3.0] - 2026-11-25

Short-end instruments for curve construction: FRAs and quarterly IMM futures. Existing outputs
are unchanged.

### Added

- `fra` quote type. `3x6` is the simple rate from 3 to 6 months after spot, using QuantLib
  `FraRateHelper` dates: the start is spot plus A months, the end is that plus B - A months,
  each modified following, ACT/360. FRAs work on single curves and on projection curves.
- `future` quote type for quarterly IMM interest-rate futures such as 3M SOFR, named by code
  (`Z6`, `Z26`). Each is quoted by its price in a new `price` column, with an optional
  `convexity_bp` adjustment: futures rate = forward + adjustment. The period runs from the
  contract month's third Wednesday to the one three months later. Contracts already in their
  period are rejected. See [METHODOLOGY.md](docs/METHODOLOGY.md#4-bootstrapping).
- Validated against QuantLib 1.44 `SofrFutureRateHelper` and `FraRateHelper` to 1.7e-12 under
  flat-forward and linear-zero interpolation.
- Examples `examples/data/usd_sofr_futures.csv` (SOFR with a futures strip) and
  `examples/data/usd_term_sofr_3m_fra.csv` (a 3M projection curve with FRAs).
- `fit::third_wednesday`, the IMM date of a month.

## [0.2.0] - 2026-11-25

Curve depth: monotone convex interpolation, selectable extrapolation and multi-curve
construction, and a fix to swap accrual dates that changes SOFR-type curves slightly. Also the
first version released by the automated release workflow.

### Added

- `monotone-convex` interpolation (`--interp monotone-convex`). It implements the monotone
  convex method of Hagan and West on `-ln DF`. Instantaneous forwards are continuous at the
  pillars and positive where the discrete forwards are. Where the discrete forwards are
  monotone, the forwards do not overshoot them. Before the first pillar the scheme follows its
  own construction. Beyond the last pillar it holds the last instantaneous forward. Validated
  against QuantLib 1.44 `ConvexMonotone(0, 1, false)`, both the interpolator and the bootstrap,
  and against hand calculations. See
  [ADR 0014](docs/adr/0014-monotone-convex-interpolation.md). The default interpolation is
  still `flat-forward`, and no existing output changes.
- `--extrapolation flat-forward|flat-zero` on every command that builds a curve, choosing how
  the curve continues beyond its last pillar. `flat-forward` holds the instantaneous forward at
  the last pillar, as QuantLib's interpolated curves do. `flat-zero` holds the last zero rate.
  The default keeps each scheme's existing behaviour: `flat-zero` for `linear-zero` and
  `cubic-zero`, `flat-forward` otherwise. Validated against QuantLib 1.44 out to 50 years. See
  [ADR 0015](docs/adr/0015-selectable-extrapolation.md).
- `fit curve build` reports the extrapolation in its summary (`extrapolation` row/field). This
  is an additive output change, and no existing value changes.
- Multi-curve construction. `--discount-curve FILE --projection-curve FILE` bootstraps a
  projection curve, such as 3M Term SOFR, on an OIS discount curve. Its swaps' floating legs
  are projected on the projection curve and every cash flow is discounted on the discount
  curve. `fit curve query` and `fit curve forwards` report the projection curve. `fit curve
  build` reports both curves (`curves`, `market` and `nodes` tables). Bonds discount on the
  discount curve. Validated against QuantLib 1.44's dual-curve `SwapRateHelper` bootstrap to
  2e-12. See [ADR 0016](docs/adr/0016-multi-curve-construction.md).
- Curve sets. `--curve-set FILE` builds any number of named curves from a CSV of
  `name,quotes[,discount,interp,extrapolation,calendar,spot_lag]`, each after the curve that
  discounts it. `--curve-name NAME` selects the curve a command uses, with `discount` or
  `projection` for the pair. Bonds discount on the selected curve's discount curve. Example
  `examples/data/usd_curves.csv`. See [ADR 0017](docs/adr/0017-curve-sets.md).
- `irs` quote type: a fixed vs term-rate swap, by default annual ACT/360 fixed against
  quarterly floating periods. The new `float_frequency` column sets the floating periods.
- Example projection curve `examples/data/usd_term_sofr_3m.csv`.

- Automated releases. Merging a new `VERSION` to `main` tags `v<version>` and publishes a GitHub
  release. The release carries a Linux x86-64 binary archive, its SHA-256 checksum and this
  changelog's section as notes. See
  [docs/versioning-and-releases.md](docs/versioning-and-releases.md) and
  [ADR 0018](docs/adr/0018-continuous-versioning-and-automated-releases.md).

### Changed

- The version now lives in a `VERSION` file, read by CMake and reported by `fit --version`.
  It used to be held in both `CMakeLists.txt` and `include/fit/version.hpp`. Pre-release
  versions such as `0.3.0-rc.1` are supported.

### Fixed

- `swap` quotes accrue each fixed period between business-day adjusted dates, as ISDA swaps
  do. Previously the periods ran between unadjusted dates, while payments were adjusted.
  Bootstrapped SOFR discount factors now agree with QuantLib's `OISRateHelper` to 5e-13.
  Before the fix they differed by up to 1.5e-4.

### Numerical changes

- Curves built from `swap` quotes change wherever a fixed-leg accrual date falls on a
  non-business day. On `examples/data/usd_sofr.csv` (T+2, US calendar) the 2Y pillar zero rate
  moves +0.50bp and the 7Y +0.28bp, and every other pillar by less than 0.04bp. A 10Y 4.25% bond
  priced off that curve moves -0.0015 per 100. Curves without `swap` quotes, such as the example
  Treasury curve, are unchanged. `par` quotes keep the bond convention of unadjusted accrual.

## [0.1.0] - 2026-11-17

Initial MVP release.

### Added

#### Core library (`fit_core`)

- Date arithmetic, tenors, business-day conventions and coupon schedule generation.
- Calendars: weekends-only, rule-based US government bond calendar, and custom holiday files.
- Day-count conventions: ACT/360, ACT/365F, 30/360 US, 30E/360, ACT/ACT ISDA, ACT/ACT ICMA.
- Yield curves stored as continuously compounded zero rates on an ACT/365F time axis, with
  `flat-forward` (default), `linear-zero`, `cubic-zero` and `monotone-cubic` interpolation.
- Iterative single-curve bootstrap from `deposit`, `swap`, `par` and `zero` quotes using Brent
  root-finding, with per-instrument repricing residuals.
- Shifted (parallel and key-rate) and forward-implied curves by composition.
- Fixed-rate bullet and zero-coupon bonds: cash flows, accrued interest, clean and dirty price,
  street-convention yield to maturity, Macaulay and modified duration, convexity and yield DV01.
- Curve-based bond analytics: model price, z-spread, effective duration and convexity, curve
  DV01 and key-rate DV01s by 1bp central-difference bump-and-reprice.
- Horizon analysis under `unchanged` and `forward` curve scenarios with parallel shifts, twists
  and constant z-spread; P&L decomposition into coupon income/accrual, roll-down, curve shift and
  reinvestment; total and annualised return.
- Portfolio valuation from positions, marking to market price where supplied and to model
  otherwise; aggregated market value, DV01, duration, key-rate ladder, cash-flow ladder and
  scenario P&L.
- Pre-trade comparison of portfolio risk before and after proposed trades, with settlement
  amounts and an optional DV01 limit check.
- `fit::Error` exception type carrying contextual error messages.

#### Command-line interface (`fit`)

- `fit curve build | query | forwards`.
- `fit bond price | yield | cashflows | risk | forecast`.
- `fit portfolio value | risk | scenario | cashflows`.
- `fit pretrade`.
- Global options `--format table|csv|json` and `--precision`.
- Desk units at the boundary: percent for rates, basis points for spreads and shifts, prices per
  100 face, ISO 8601 dates, tenors such as `3M` and `10Y`.
- Results on standard output, diagnostics on standard error; exit codes `0` (success), `1`
  (data or runtime error) and `2` (usage error).

#### Project

- CMake build with `dev` (Debug, ASan and UBSan) and `release` presets; GCC 13+ and Clang 17+.
- doctest unit tests with independently sourced golden values, and CLI integration tests.
- Continuous integration on GCC and Clang with a formatting check.
- README, methodology document, walk-throughs with example data, architecture decision records,
  development roadmap, contributor guidelines and pull-request standards.
