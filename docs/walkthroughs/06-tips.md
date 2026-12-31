# Walk-through 6: TIPS

This walk-through prices a Treasury inflation-protected security (TIPS), checks it against a real
auction and lists its payments.

The CPI in [`examples/data/cpi_u.csv`](../../examples/data/cpi_u.csv) is the published series. The
example is the 10-year TIPS that Treasury auctioned on 22 January 2026: a 1.875% real coupon, dated
15 January 2026 and maturing 15 January 2036.

- [1. The index ratio](#1-the-index-ratio)
- [2. Price and settlement amount](#2-price-and-settlement-amount)
- [3. Real yield from price](#3-real-yield-from-price)
- [4. Cash flows](#4-cash-flows)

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

For formulas see [METHODOLOGY.md](../METHODOLOGY.md#54-inflation-protected-securities-tips).
