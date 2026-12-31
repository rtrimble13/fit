#include "fit/bond/real_curve.hpp"
#include "fit/core/error.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace fit;

namespace {

const Date kSettle(2026, 12, 31);
const Date kEighteenMonths(2028, 6, 30);
const Calendar kUs(Calendar::Rules::UsGovernmentBond);

const CpiHistory& cpi() {
    static const CpiHistory history = load_cpi(std::string(FIT_EXAMPLES_DIR) + "/cpi_u.csv");
    return history;
}

std::vector<TipsQuote> example_quotes() {
    return load_tips_quotes(std::string(FIT_EXAMPLES_DIR) + "/tips.csv", cpi(), kUs);
}

// The example issues repriced exactly on `curve`.
std::vector<TipsQuote> quotes_on(const YieldCurve& curve) {
    std::vector<TipsQuote> quotes = example_quotes();
    for (TipsQuote& q : quotes) {
        q.real_clean =
            dirty_price_from_curve(q.tips.real(), kSettle, curve) - q.tips.real().accrued(kSettle);
    }
    return quotes;
}

// Loads one CSV body as an issues file.
std::vector<TipsQuote> load_text(const std::string& text) {
    const std::string path = "test_real_curve_issues.csv";
    std::ofstream(path) << text;
    try {
        std::vector<TipsQuote> quotes = load_tips_quotes(path, cpi(), kUs);
        std::remove(path.c_str());
        return quotes;
    } catch (...) {
        std::remove(path.c_str());
        throw;
    }
}

} // namespace

TEST_CASE("real curve: exact prices give the parameters back") {
    ParametricParameters truth;
    truth.beta0 = 0.031;
    truth.beta1 = -0.012;
    truth.beta2 = -0.009;
    truth.tau1 = 2.4;
    const ParametricCurve nelson_siegel(kSettle, ParametricModel::NelsonSiegel, truth);
    const RealCurveFit ns = fit_real_curve(kSettle, quotes_on(nelson_siegel),
                                           ParametricModel::NelsonSiegel, kEighteenMonths);
    CHECK(ns.max_error < 1e-12);
    CHECK(ns.curve->parameters().beta0 == doctest::Approx(truth.beta0).epsilon(1e-9));
    CHECK(ns.curve->parameters().beta1 == doctest::Approx(truth.beta1).epsilon(1e-9));
    CHECK(ns.curve->parameters().beta2 == doctest::Approx(truth.beta2).epsilon(1e-9));
    CHECK(ns.curve->parameters().tau1 == doctest::Approx(truth.tau1).epsilon(1e-9));

    truth.beta3 = 0.014;
    truth.tau2 = 11.0;
    const ParametricCurve svensson(kSettle, ParametricModel::Svensson, truth);
    const RealCurveFit sv =
        fit_real_curve(kSettle, quotes_on(svensson), ParametricModel::Svensson, kEighteenMonths);
    CHECK(sv.max_error < 1e-12);
    CHECK(sv.curve->parameters().beta3 == doctest::Approx(truth.beta3).epsilon(1e-7));
    CHECK(sv.curve->parameters().tau2 == doctest::Approx(truth.tau2).epsilon(1e-7));
}

TEST_CASE("real curve: the example issues match an independent fit") {
    // Reference: SciPy 1.18 least_squares from a grid of starting taus, minimising the price
    // errors over the QuantLib 1.44 modified durations of the same issues' FixedRateBond cash
    // flows (tools/quantlib_crosscheck.py). Continuous real zero rates, ACT/365F.
    const struct {
        ParametricModel model;
        double zeros[5];
    } cases[] = {
        {ParametricModel::NelsonSiegel,
         {0.0232056837, 0.0275173624, 0.0315089718, 0.0341506871, 0.0345786639}},
        {ParametricModel::Svensson,
         {0.0232618645, 0.0274464798, 0.0315674364, 0.0341451045, 0.0345865652}},
    };
    const Date dates[] = {Date(2028, 12, 31), Date(2031, 12, 31), Date(2036, 12, 31),
                          Date(2046, 12, 31), Date(2056, 12, 31)};
    for (const auto& c : cases) {
        CAPTURE(to_string(c.model));
        const RealCurveFit fit =
            fit_real_curve(kSettle, example_quotes(), c.model, kEighteenMonths);
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(std::fabs(fit.curve->zero_rate(dates[i]) - c.zeros[i]) < 1e-9);
        }
        // Residuals are yield errors only to first order; the reported ones are exact.
        CHECK(fit.rmse * 1e4 == doctest::Approx(3.5).epsilon(0.05));
        CHECK(fit.max_error >= fit.rmse);
    }
}

TEST_CASE("real curve: short issues are shown but not fitted") {
    const std::vector<TipsQuote> quotes = example_quotes();
    const RealCurveFit fit =
        fit_real_curve(kSettle, quotes, ParametricModel::NelsonSiegel, kEighteenMonths);
    REQUIRE(fit.issues.size() == quotes.size());
    for (const RealCurveIssue& issue : fit.issues) {
        CAPTURE(issue.quote.tips.spec().id);
        CHECK(issue.fitted == (issue.quote.tips.spec().maturity >= kEighteenMonths));
    }
    // A wild price on a short issue moves nothing.
    std::vector<TipsQuote> moved = quotes;
    REQUIRE(moved.front().tips.spec().maturity < kEighteenMonths);
    moved.front().real_clean = 90.0;
    const RealCurveFit again =
        fit_real_curve(kSettle, moved, ParametricModel::NelsonSiegel, kEighteenMonths);
    CHECK(again.curve->zero_rate(Date(2036, 12, 31)) == fit.curve->zero_rate(Date(2036, 12, 31)));
    CHECK(again.rmse == fit.rmse);
}

TEST_CASE("real curve: too few issues or a matured one is refused") {
    std::vector<TipsQuote> three = example_quotes();
    three.erase(three.begin(), three.end() - 3);
    CHECK_THROWS_WITH_AS(
        fit_real_curve(kSettle, three, ParametricModel::NelsonSiegel, kEighteenMonths),
        "nelson-siegel real curve: needs at least 4 issues maturing on or after 2028-06-30, not 3",
        Error);
    CHECK_THROWS_AS(fit_real_curve(Date(2027, 1, 15), example_quotes(),
                                   ParametricModel::NelsonSiegel, kEighteenMonths),
                    Error);
}

TEST_CASE("tips quotes: the reference CPI is read or computed, and bad rows are refused") {
    const std::string header = "id,maturity,coupon,dated,ref_cpi,price\n";
    const std::vector<TipsQuote> quotes =
        load_text(header + "A,2036-01-15,1.875,2026-01-15,,99.5\n"
                           "B,2036-01-15,1.875,2026-01-15,324.93471,99.5\n");
    REQUIRE(quotes.size() == 2);
    CHECK(quotes[0].tips.spec().base_reference_cpi == doctest::Approx(324.93471).epsilon(1e-9));
    CHECK(quotes[0].tips.spec().base_reference_cpi == quotes[1].tips.spec().base_reference_cpi);
    CHECK(quotes[0].tips.spec().coupon == doctest::Approx(0.01875).epsilon(1e-12));

    CHECK_THROWS_AS(load_text(header), Error);
    CHECK_THROWS_AS(load_text(header + "A,2036-01-15,1.875,2026-01-15,,0\n"), Error);
    CHECK_THROWS_AS(load_text(header + "A,2036-01-15,1.875,2026-01-15,,99\n"
                                       "A,2036-07-15,1.875,2026-07-15,,99\n"),
                    Error);
}
