#include "fit/bond/cpi.hpp"
#include "fit/bond/tips.hpp"
#include "fit/core/error.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <string>

using namespace fit;

namespace {

// The CPI-U history the examples use: BLS CUUR0000SA0, 1995 to November 2026.
const CpiHistory& cpi() {
    static const CpiHistory history = load_cpi(std::string(FIT_EXAMPLES_DIR) + "/cpi_u.csv");
    return history;
}

// Ref CPIs and index ratios are decimals of five places, so they compare to within noise.
constexpr double kExact = 1e-9;

Tips make_tips(Date dated, Date maturity, double coupon_pct) {
    TipsSpec spec;
    spec.dated = dated;
    spec.maturity = maturity;
    spec.coupon = coupon_pct / 100.0;
    spec.base_reference_cpi = cpi().reference_cpi(dated);
    return Tips(spec);
}

} // namespace

TEST_CASE("cpi: the worked examples of 31 CFR 356, Appendix B") {
    // I.B.3: Ref CPI April 15 and 16, 1996, and the index ratio of April 16.
    CHECK(cpi().reference_cpi(Date(1996, 4, 1)) == doctest::Approx(154.4).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(1996, 4, 15)) == doctest::Approx(154.63333).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(1996, 4, 16)) == doctest::Approx(154.65).epsilon(kExact));
    CHECK(index_ratio(154.65, 154.63333) == doctest::Approx(1.00011).epsilon(kExact));
    // III.B: a reopening on October 15, 1998 of the note dated January 15, 1998.
    CHECK(cpi().reference_cpi(Date(1998, 1, 15)) == doctest::Approx(161.55484).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(1998, 10, 15)) == doctest::Approx(163.29032).epsilon(kExact));
    CHECK(index_ratio(163.29032, 161.55484) == doctest::Approx(1.01074).epsilon(kExact));
    // V: Ref CPI January 15, 1999 and 2000.
    CHECK(cpi().reference_cpi(Date(1999, 1, 15)) == doctest::Approx(164.0).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(2000, 1, 15)) == doctest::Approx(168.24516).epsilon(kExact));
}

TEST_CASE("cpi: index ratios Treasury published with auction results") {
    // Settlement dates of the new 10-year of January 2026 and the reopenings of August and
    // November 2025, as reported by eyebonds.info (issue 91282CPU9) and tipswatch.com (posts of
    // 2025-08-21 and 2025-11-20). The first two use the number announced for October 2025.
    CHECK(cpi().reference_cpi(Date(2026, 1, 15)) == doctest::Approx(324.93471).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(2026, 1, 30)) == doctest::Approx(324.21761).epsilon(kExact));
    CHECK(index_ratio(324.21761, 324.93471) == doctest::Approx(0.99779).epsilon(kExact));
    const auto ratio = [](Date dated, Date settle) {
        return index_ratio(cpi().reference_cpi(settle), cpi().reference_cpi(dated));
    };
    CHECK(ratio(Date(2025, 2, 15), Date(2025, 8, 29)) == doctest::Approx(1.02189).epsilon(kExact));
    CHECK(ratio(Date(2025, 7, 15), Date(2025, 11, 28)) == doctest::Approx(1.01127).epsilon(kExact));
}

TEST_CASE("cpi: reference CPIs match QuantLib at month starts, month ends and leap days") {
    // QuantLib 1.44.1 CPI.laggedFixing(USCPI, date, 3M, Linear), which does not round. fit's
    // value is truncated at the sixth decimal and rounded at the fifth: within 6e-6.
    struct Case {
        Date date;
        double expected;
    };
    const Case cases[] = {
        {Date(2000, 2, 29), 168.3},
        {Date(2004, 2, 28), 184.3137931034483},
        {Date(2008, 2, 29), 210.0408620689655},
        {Date(2008, 12, 31), 216.64429032258064},
        {Date(2009, 1, 1), 216.573},
        {Date(2015, 1, 31), 236.1923548387097},
        {Date(2021, 4, 30), 262.9662666666667},
        {Date(2023, 2, 28), 296.82964285714286},
        {Date(2024, 2, 28), 306.7670344827586},
        {Date(2024, 2, 29), 306.7565172413793},
        {Date(2024, 3, 1), 306.746},
        {Date(2024, 12, 31), 315.65229032258065},
        {Date(2025, 12, 31), 325.578064516129},
        {Date(2026, 1, 1), 325.604},
        {Date(2026, 1, 16), 324.88690322580646},
        {Date(2026, 2, 1), 324.122},
        {Date(2026, 12, 31), 337.4925806451613},
        {Date(2027, 1, 31), 336.08745161290324},
    };
    for (const Case& c : cases) {
        CAPTURE(c.date.to_string());
        CHECK(std::fabs(cpi().reference_cpi(c.date) - c.expected) < 6e-6);
    }
}

TEST_CASE("cpi: rounding is exact decimal rounding") {
    // 100.00005 / 100 = 1.0000005: truncated to 1.000000, it does not round up to 1.00001.
    CHECK(index_ratio(100.00005, 100.0) == doctest::Approx(1.0).epsilon(kExact));
    // 1.000005 exactly rounds up; as a binary quotient it can fall just below and round down.
    CHECK(index_ratio(200.001, 200.0) == doctest::Approx(1.00001).epsilon(kExact));
    CHECK(index_ratio(300.0015, 300.0) == doctest::Approx(1.00001).epsilon(kExact));
}

TEST_CASE("cpi: October 2025 is the number Treasury announced, whatever the file holds") {
    // 31 CFR 356, Appendix B, I.B.4(iv): CPI_M = CPI_{M-1} (CPI_{M-1} / CPI_{M-13})^(1/12).
    const double formula = 324.8 * std::pow(324.8 / 315.301, 1.0 / 12.0);
    CHECK(std::fabs(cpi().index_number(Date(2025, 10, 1)) - formula) < 5e-4);
    CpiHistory late;
    late.add(Date(2025, 10, 1), 325.0);
    CHECK(late.index_number(Date(2025, 10, 1)) == doctest::Approx(325.604).epsilon(kExact));
}

TEST_CASE("cpi: Treasury's published reference CPIs and index ratios") {
    // FiscalData, "TIPS and CPI Data": reference CPI details, read on 2026-12-31. Month starts,
    // month ends and leap days, across the months whose CPI was later corrected or never
    // published. All 139,116 rows from 2008-05-01 to 2026-11-30 were compared then, and agree.
    const struct {
        Date dated, date;
        double reference_cpi, index_ratio;
    } rows[] = {
        {Date(1998, 4, 15), Date(2008, 5, 31), 213.46881, 1.31983},
        {Date(1998, 4, 15), Date(2012, 2, 29), 225.69124, 1.39540},
        {Date(1998, 4, 15), Date(2016, 2, 29), 236.55297, 1.46255},
        {Date(2009, 1, 15), Date(2016, 7, 31), 240.20455, 1.11879},
        {Date(2009, 1, 15), Date(2016, 11, 30), 241.40883, 1.12440},
        {Date(2009, 1, 15), Date(2020, 2, 29), 256.98207, 1.19694},
        {Date(1999, 4, 15), Date(2024, 2, 29), 306.75652, 1.86599},
        {Date(1999, 4, 15), Date(2024, 3, 1), 306.74600, 1.86593},
        {Date(2009, 1, 15), Date(2025, 12, 31), 325.57806, 1.51643},
        {Date(2009, 1, 15), Date(2026, 1, 1), 325.60400, 1.51656},
        {Date(2009, 1, 15), Date(2026, 2, 28), 324.05643, 1.50935},
        {Date(2009, 1, 15), Date(2026, 11, 30), 336.87467, 1.56905},
    };
    for (const auto& r : rows) {
        CAPTURE(r.date.to_string());
        const double reference = cpi().reference_cpi(r.date);
        CHECK(reference == doctest::Approx(r.reference_cpi).epsilon(kExact));
        CHECK(index_ratio(reference, cpi().reference_cpi(r.dated)) ==
              doctest::Approx(r.index_ratio).epsilon(kExact));
    }
}

TEST_CASE("cpi: a corrected CPI keeps its first value") {
    // The example file holds BLS's corrected 240.229 for May 2016; Treasury kept 240.236.
    CHECK(cpi().index_number(Date(2016, 5, 1)) == doctest::Approx(240.236).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(2016, 8, 1)) == doctest::Approx(240.236).epsilon(kExact));
    CHECK(cpi().reference_cpi(Date(2016, 12, 1)) == doctest::Approx(241.428).epsilon(kExact));
}

TEST_CASE("cpi: missing and malformed values are refused") {
    CHECK(cpi().covers(Date(2027, 1, 31)));
    CHECK(cpi().covers(Date(2027, 2, 1)));
    CHECK_FALSE(cpi().covers(Date(2027, 2, 2)));
    CHECK_THROWS_WITH_AS(static_cast<void>(cpi().reference_cpi(Date(2027, 2, 2))),
                         "reference CPI for 2027-02-02: no CPI for 2026-12", Error);
    CpiHistory history;
    history.add(Date(2024, 1, 1), 308.417);
    CHECK_THROWS_AS(history.add(Date(2024, 1, 1), 308.417), Error);
    CHECK_THROWS_AS(history.add(Date(2024, 2, 1), 310.3265), Error);
    CHECK_THROWS_AS(history.add(Date(2024, 2, 1), 0.0), Error);
    CHECK_THROWS_AS(static_cast<void>(index_ratio(324.217612, 324.93471)), Error);
    CHECK_THROWS_AS(static_cast<void>(index_ratio(324.21761, 0.0)), Error);
}

TEST_CASE("tips: the pricing examples of 31 CFR 356, Appendix B, III") {
    const auto treasury = RealYieldConvention::Treasury;
    // III.A: 3.875% note issued on January 15, 1999 at 3.898%.
    const Tips a = make_tips(Date(1999, 1, 15), Date(2009, 1, 15), 3.875);
    const TipsValuation va =
        value_tips(a, Date(1999, 1, 15), Mark::yield(0.03898), 164.0, treasury);
    CHECK(std::fabs(va.settlement() - 99.811030) < 1e-6);
    // III.B: 3.625% note dated January 15, 1998, reopened on October 15, 1998 at 3.65%. The
    // example rounds each step to six decimals, so its sums are good to 2e-6.
    const Tips b = make_tips(Date(1998, 1, 15), Date(2008, 1, 15), 3.625);
    const TipsValuation vb =
        value_tips(b, Date(1998, 10, 15), Mark::yield(0.0365), 163.29032, treasury);
    CHECK(std::fabs(vb.real_clean - 99.797017) < 1e-6);
    CHECK(vb.real_accrued == doctest::Approx(0.906250).epsilon(1e-12));
    CHECK(std::fabs(vb.adjusted_clean() - 100.868837) < 2e-6);
    CHECK(std::fabs(vb.adjusted_accrued() - 0.915983) < 1e-6);
    CHECK(std::fabs(vb.settlement() - 101.784820) < 2e-6);
}

TEST_CASE("tips: real prices of Treasury auctions at their high yields") {
    // Auction results: high yield (three decimals) and the price it gives (six decimals), as
    // reported by tipswatch.com (posts of 2025-03-20, 05-22 and 08-21) and eyebonds.info
    // (issue 91282CPU9). Settlement dates are the auctions' issue dates.
    struct Case {
        Date dated;
        Date maturity;
        double coupon_pct;
        Date settle;
        double yield_pct;
        double price;
    };
    const Case cases[] = {
        {Date(2025, 1, 15), Date(2035, 1, 15), 2.125, Date(2025, 3, 31), 1.935, 101.685184},
        {Date(2025, 1, 15), Date(2035, 1, 15), 2.125, Date(2025, 5, 30), 2.220, 99.178357},
        {Date(2025, 2, 15), Date(2055, 2, 15), 2.375, Date(2025, 8, 29), 2.650, 94.399471},
        {Date(2026, 1, 15), Date(2036, 1, 15), 1.875, Date(2026, 1, 30), 1.940, 99.413260},
    };
    for (const Case& c : cases) {
        CAPTURE(c.settle.to_string());
        const Tips tips = make_tips(c.dated, c.maturity, c.coupon_pct);
        const auto treasury = RealYieldConvention::Treasury;
        const double price = real_price_from_yield(tips, c.settle, c.yield_pct / 100.0, treasury);
        CHECK(std::fabs(price - c.price) < 1.5e-6);
        CHECK(real_yield_from_price(tips, c.settle, c.price, treasury) * 100.0 ==
              doctest::Approx(c.yield_pct).epsilon(1e-7));
    }
}

TEST_CASE("tips: street real yields match QuantLib") {
    // QuantLib 1.44.1 BondFunctions on the real cash flows, ActualActual(ISMA), semi-annual.
    const auto street = RealYieldConvention::Street;
    CHECK(real_yield_from_price(make_tips(Date(2026, 1, 15), Date(2036, 1, 15), 1.875),
                                Date(2026, 12, 31), 95.5,
                                street) == doctest::Approx(0.02432435867762369).epsilon(1e-9));
    CHECK(real_yield_from_price(make_tips(Date(2022, 4, 15), Date(2027, 4, 15), 0.125),
                                Date(2026, 12, 31), 99.4,
                                street) == doctest::Approx(0.02222918979542094).epsilon(1e-9));
    CHECK(real_price_from_yield(make_tips(Date(2025, 2, 15), Date(2055, 2, 15), 2.375),
                                Date(2025, 8, 29), 0.0265,
                                street) == doctest::Approx(94.40004362951854).epsilon(1e-9));
    // Bought on a leap day, and at a negative real yield.
    CHECK(real_price_from_yield(make_tips(Date(2010, 2, 15), Date(2040, 2, 15), 2.125),
                                Date(2024, 2, 29), 0.019,
                                street) == doctest::Approx(103.08500931138295).epsilon(1e-9));
    CHECK(real_price_from_yield(make_tips(Date(2022, 4, 15), Date(2027, 4, 15), 0.125),
                                Date(2022, 4, 29), -0.0034,
                                street) == doctest::Approx(102.3287848253475).epsilon(1e-9));
}

TEST_CASE("tips: the yield conventions differ by the part-period only, and share one risk") {
    const Tips tips = make_tips(Date(2026, 1, 15), Date(2036, 1, 15), 1.875);
    const Date settle(2026, 1, 30);
    const double reference = cpi().reference_cpi(settle);
    const TipsValuation t = value_tips(tips, settle, Mark::clean_price(99.413260), reference,
                                       RealYieldConvention::Treasury);
    const TipsValuation s = value_tips(tips, settle, Mark::clean_price(99.413260), reference);
    CHECK(s.real_yield > t.real_yield);
    CHECK(s.real_yield - t.real_yield < 1e-6); // under 0.01bp here
    CHECK(s.real_risk.modified_duration ==
          doctest::Approx(t.real_risk.modified_duration).epsilon(1e-12));
}

TEST_CASE("tips: cash flows are indexed on the coupon date and redeemed at no less than par") {
    // 31 CFR 356, Appendix B, I.B.5: the 3.875% note dated January 15, 1999 pays $1,963.48 per
    // $100,000 on July 15, 1999, on a Ref CPI of 166.2 (the CPI of April and May 1999).
    const Tips note = make_tips(Date(1999, 1, 15), Date(2009, 1, 15), 3.875);
    const auto flows = tips_cashflows(note, Date(1999, 1, 15), cpi());
    REQUIRE(flows.size() == 20);
    CHECK(std::round(1000.0 * *flows[0].coupon * 100.0) / 100.0 ==
          doctest::Approx(1963.48).epsilon(1e-12));
    CHECK(*flows[0].principal == 0.0);
    // Maturity: Ref CPI January 15, 2009 over 164, times par.
    const double ratio = index_ratio(cpi().reference_cpi(Date(2009, 1, 15)), 164.0);
    CHECK(*flows.back().principal == doctest::Approx(100.0 * ratio).epsilon(1e-15));
    CHECK(ratio > 1.0);

    // Deflation over the life: an invented issue dated near the CPI's 2008 peak and redeemed
    // after its fall. Principal is par, and the last coupon is still on the lower principal
    // (31 CFR 356.30(b)).
    const Tips deflated = make_tips(Date(2008, 10, 15), Date(2009, 4, 15), 2.0);
    const auto last = tips_cashflows(deflated, Date(2008, 10, 15), cpi());
    REQUIRE(last.size() == 1);
    CHECK(*last[0].index_ratio < 1.0);
    CHECK(*last[0].principal == 100.0);
    CHECK(*last[0].coupon == doctest::Approx(*last[0].index_ratio).epsilon(1e-15));
}

TEST_CASE("tips: payments are in dollars only once the CPI is known") {
    const Tips tips = make_tips(Date(2026, 1, 15), Date(2036, 1, 15), 1.875);
    const auto flows = tips_cashflows(tips, Date(2026, 12, 31), cpi());
    REQUIRE(flows.size() == 19);
    CHECK(flows[0].coupon_date == Date(2027, 1, 15));
    CHECK(flows[0].coupon.has_value()); // October and November 2026 are published
    CHECK_FALSE(flows[1].coupon.has_value());
    CHECK_FALSE(flows[1].principal.has_value());
    CHECK(flows.back().real_principal == 100.0);
}

TEST_CASE("tips: bad terms and marks are refused") {
    const Tips tips = make_tips(Date(2026, 1, 15), Date(2036, 1, 15), 1.875);
    CHECK_THROWS_AS(value_tips(tips, Date(2026, 1, 14), Mark::clean_price(99), 324.0), Error);
    CHECK_THROWS_AS(value_tips(tips, Date(2036, 1, 15), Mark::clean_price(99), 324.0), Error);
    CHECK_THROWS_AS(value_tips(tips, Date(2026, 1, 30), Mark::curve(), 324.0), Error);
    CHECK_THROWS_AS(value_tips(tips, Date(2026, 1, 30), Mark::clean_price(-1), 324.0), Error);
    TipsSpec spec = tips.spec();
    spec.base_reference_cpi = 0.0;
    CHECK_THROWS_AS(Tips{spec}, Error);
}
