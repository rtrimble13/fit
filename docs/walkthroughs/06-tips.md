# Walk-through 6: TIPS

This walk-through prices a Treasury inflation-protected security (TIPS), checks it against a real
auction, lists its payments, fits a real curve and builds a ladder.

The CPI in [`examples/data/cpi_u.csv`](../../examples/data/cpi_u.csv) is the published series. The
example is the 10-year TIPS that Treasury auctioned on 22 January 2026: a 1.875% real coupon, dated
15 January 2026 and maturing 15 January 2036.

- [1. The index ratio](#1-the-index-ratio)
- [2. Price and settlement amount](#2-price-and-settlement-amount)
- [3. Real yield from price](#3-real-yield-from-price)
- [4. Cash flows](#4-cash-flows)
- [5. A real curve](#5-a-real-curve)
- [6. A ladder](#6-a-ladder)

## 1. The index ratio

A TIPS's principal grows with the CPI. The **index ratio** is that growth since the dated date. It
comes from a daily reference CPI, interpolated from the CPI two and three months earlier.

```console
$ fit tips index --cpi examples/data/cpi_u.csv --dated 2026-01-15 --start 2026-01-28 --end 2026-02-02
index
=====
date          ref_cpi  index_ratio
----------  ---------  -----------
2026-01-28  324.31323      0.99809
2026-01-29  324.26542      0.99794
2026-01-30  324.21761      0.99779
2026-01-31  324.16981      0.99765
2026-02-01  324.12200      0.99750
2026-02-02  324.11957      0.99749
```

The ratio is below 1 here because the CPI fell in late 2025. Treasury publishes this table each
month, so any row can be checked. `--ref-cpi` takes the published base in place of `--dated`.

BLS published no CPI for October 2025, so the example file leaves it empty. fit uses 325.604, the
number Treasury announced for that month. It also keeps the first values of May to August 2016, which
BLS later corrected, because Treasury does.

## 2. Price and settlement amount

The auction's high yield was 1.940%. Treasury's results use the regulation's yield formula, so ask
for it with `--yield-convention treasury`:

```console
$ fit tips price --maturity 2036-01-15 --coupon 1.875 --dated 2026-01-15 \
      --cpi examples/data/cpi_u.csv --settle 2026-01-30 \
      --yield 1.940 --yield-convention treasury --face 100000
tips
====
settle                  2026-01-30
ref_cpi                  324.21761
base_ref_cpi             324.93471
index_ratio                0.99779
real_clean_price         99.413260
real_accrued              0.077693
real_yield_pct             1.94000
yield_convention          treasury
real_modified_duration      9.0328
real_convexity             90.8011
adjusted_clean_price     99.193557
adjusted_accrued          0.077522
settlement_price         99.271078
adjusted_dv01             0.089669
face                    100,000.00
adjusted_principal       99,779.00
settlement_amount        99,271.08
```

Treasury reported a price of 99.413260, an index ratio of 0.99779 and an adjusted price of
99.193557, the same figures.

| Field | Meaning |
|-------|---------|
| `real_clean_price`, `real_accrued` | per 100 of original principal, before indexation; TIPS are quoted this way |
| `adjusted_clean_price`, `adjusted_accrued` | the same times the index ratio: dollars |
| `settlement_price` | what a buyer pays per 100 of original principal |
| `adjusted_principal` | the face amount times the index ratio |

## 3. Real yield from price

Give `--price`, the quoted real clean price, for the yield. The default convention is `street`, as
for every other bond in fit. With `--asof`, settlement is the next business day.

```console
$ fit tips price --maturity 2036-01-15 --coupon 1.875 --dated 2026-01-15 \
      --cpi examples/data/cpi_u.csv --asof 2026-12-30 --price 95.50
tips
====
settle                  2026-12-31
ref_cpi                  337.49258
base_ref_cpi             324.93471
index_ratio                1.03865
real_clean_price         95.500000
real_accrued              0.861073
real_yield_pct             2.43244
yield_convention            street
real_modified_duration      8.1644
real_convexity             74.8640
adjusted_clean_price     99.191075
adjusted_accrued          0.894354
settlement_price        100.085429
adjusted_dv01             0.081714
```

This price is invented. The conventions differ only in how they discount the part-period to the next
coupon, so the choice matters most for short issues.

## 4. Cash flows

```console
$ fit tips cashflows --maturity 2036-01-15 --coupon 1.875 --dated 2026-01-15 \
      --cpi examples/data/cpi_u.csv --settle 2026-01-30 --face 100000 | head -7
cashflows
=========
payment     coupon_date  real_coupon  real_principal  index_ratio  coupon  principal  amount
----------  -----------  -----------  --------------  -----------  ------  ---------  ------
2026-07-15  2026-07-15        937.50            0.00      1.02781  963.57       0.00  963.57
2027-01-15  2027-01-15        937.50            0.00      1.03666  971.87       0.00  971.87
2027-07-15  2027-07-15        937.50            0.00          n/a     n/a        n/a     n/a
```

The real columns are in the dollars of the dated date. The others are the dollars Treasury pays,
known once the CPI for the coupon date is out. At maturity the principal is the larger of the
adjusted principal and par.

## 5. A real curve

[`examples/data/tips.csv`](../../examples/data/tips.csv) lists TIPS on offer with their real prices.
The issues are invented, but their maturities follow the market's: two to four a year for ten years,
none from 2037 to 2039, then one each February.

```console
$ fit tips curve --issues examples/data/tips.csv --cpi examples/data/cpi_u.csv --asof 2026-12-30
real_curve
==========
settle            2026-12-31
fit                 svensson
issues                    51
issues_fitted             44
beta0_pct           3.485389
beta1_pct          -2.836760
beta2_pct           2.239929
beta3_pct           2.930626
tau1_years          5.024837
tau2_years          0.805208
rmse_bp               3.4901
max_abs_error_bp      7.8912
fit_iterations            30

real_rates
==========
tenor  date        zero_cc_pct  zero_sa_pct  par_sa_pct  discount
-----  ----------  -----------  -----------  ----------  --------
2Y     2028-12-31       2.3262       2.3398      2.3444  0.954481
3Y     2029-12-31       2.5004       2.5161      2.5096  0.927668
5Y     2031-12-31       2.7446       2.7636      2.7484  0.871702
7Y     2033-12-31       2.9442       2.9660      2.9439  0.813626
10Y    2036-12-31       3.1567       3.1818      3.1387  0.729108
20Y    2046-12-31       3.4145       3.4438      3.3749  0.504913
30Y    2056-12-31       3.4587       3.4887      3.4219  0.354037

issues
======
id              maturity    coupon_pct  real_price  real_yield_pct  curve_yield_pct  error_bp  fitted
--------------  ----------  ----------  ----------  --------------  ---------------  --------  ------
TIPS-2027-01    2027-01-15       1.000    99.93750          2.5380           0.7491   -178.89  no
...
TIPS-2028-04-B  2028-04-15       2.250   100.12500          2.1500           2.1179     -3.21  no
TIPS-2028-07    2028-07-15       0.250    96.96875          2.2629           2.2156     -4.74  yes
TIPS-2028-10    2028-10-15       1.500    98.68750          2.2523           2.2909      3.86  yes
TIPS-2029-01    2029-01-15       1.625    98.62500          2.3186           2.3521      3.36  yes
...
```

The curve is a smooth Svensson function, or Nelson-Siegel with `--fit nelson-siegel`, that comes as
close as it can to every issue's real yield. `error_bp` is the curve's yield less the issue's. A
positive one marks an issue dear against its neighbours.

Issues maturing within 18 months are shown with `fitted` as `no`. Their yields swing with the season
and with inflation already known but not yet indexed, and would bend the curve. Change the limit with
`--min-maturity`.

`--tenors` picks the tenors in `real_rates`. `par_sa_pct` is the coupon at which a new issue would
be worth par, which is what Treasury's real par yields measure.

## 6. A ladder

A ladder is a set of TIPS that mature year by year and are held to maturity, so that the cash
arrives when it is needed, whatever prices do. State the real cash flow wanted in each year.
[`examples/data/ladder_needs.csv`](../../examples/data/ladder_needs.csv) asks for 40,000 a year for
30 years:

```console
$ fit tips ladder --issues examples/data/tips.csv --cpi examples/data/cpi_u.csv \
      --needs examples/data/ladder_needs.csv --start 2026-12-31 --asof 2026-12-30
ladder
======
settle                2026-12-31
ref_cpi                337.49258
selection          highest-yield
issues                        27
cost                  711,934.90
need                1,200,000.00
pays                1,122,905.25
uncovered              93,262.62
paid_before_start           0.00

cash_flows
==========
year  begins           need    coupons  principal       pays  uncovered  issue
----  ----------  ---------  ---------  ---------  ---------  ---------  ------------
1     2026-12-31  40,000.00  13,788.47  26,545.66  40,334.13       0.00  TIPS-2027-01
2     2027-12-31  40,000.00  13,570.23  27,364.40  40,934.63       0.00  TIPS-2028-01
...
10    2035-12-31  40,000.00   9,784.06  30,316.50  40,100.56       0.00  TIPS-2036-07
11    2036-12-31  40,000.00   8,912.46       0.00   8,912.46  31,087.54
12    2037-12-31  40,000.00   8,912.46       0.00   8,912.46  31,087.54
13    2038-12-31  40,000.00   8,912.46       0.00   8,912.46  31,087.54
14    2039-12-31  40,000.00   8,420.60  32,790.66  41,211.26       0.00  TIPS-2040-02
...
30    2055-12-31  40,000.00     667.77  39,571.68  40,239.45       0.00  TIPS-2056-02

issues
======
id            maturity    coupon_pct  real_price  real_yield_pct  index_ratio    face       cost  year
------------  ----------  ----------  ----------  --------------  -----------  ------  ---------  ----
TIPS-2027-01  2027-01-15       1.000    99.93750          2.5380      1.39714  19,000  26,650.98  1
TIPS-2028-01  2028-01-15       0.625    97.96875          2.6160      1.36822  20,000  26,887.10  2
...
```

fit works from the last year to the first. Year 30 needs 40,000: 38,000 of `TIPS-2056-02` repays
39,571.68 in the dollars of the settlement date and pays 667.77 of coupons in the year, and one lot
less would fall short. Its coupons then count in every earlier year, so year 29 needs a little less,
and so on.

Nothing on offer matures in years 11 to 13. They get the coupons of later issues, and a warning
gives what stays uncovered:

```
fit: warning: no TIPS on offer is repaid in year 11, which begins 2036-12-31: 31087.54 of 40000.00 is uncovered
```

fit does not buy more of a neighbouring year to fill a gap, since that means selling before
maturity at a price nobody knows today. To do it anyway, move the amounts to another year in the
needs file.

| Option | Meaning |
|--------|---------|
| `--select earliest` | buy the first issue to be repaid in a year, not the one that yields most |
| `--lot 100` | smaller lots, for less surplus; the default is 1,000 |
| `--write FILE` | also save the ladder as JSON |

### With portable

portable's `spend floor` works out the real cash flow a ladder should pay. fit reads its CSV as it
is, so no `--start` is needed:

```bash
spend --port book.port --as-of 2026-12-30 --format csv floor --plan plan.toml > needs.csv
fit tips ladder --issues tips.csv --cpi cpi.csv --needs needs.csv --asof 2026-12-30 --write ladder.json
```

In the plan's `[ladder]`, `cash_flows` are the file's `pays` by year, `cost` its `cost` and
`cost_as_of` its `as_of`. Every amount in the file is text, such as `"711934.90"`, so nothing is
lost to binary floating point.

For formulas see [METHODOLOGY.md](../METHODOLOGY.md#54-inflation-protected-securities-tips).
