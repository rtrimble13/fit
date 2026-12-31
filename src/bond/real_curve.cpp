#include "fit/bond/real_curve.hpp"

#include "fit/core/error.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace fit {

namespace {

constexpr double kBp = 1e4; ///< residuals are fitted in basis points, as quoted rates are

} // namespace

RealCurveFit fit_real_curve(Date settle, std::vector<TipsQuote> quotes, ParametricModel model,
                            Date first_maturity) {
    std::stable_sort(quotes.begin(), quotes.end(), [](const TipsQuote& a, const TipsQuote& b) {
        return a.tips.spec().maturity < b.tips.spec().maturity;
    });

    struct Target {
        const Bond* bond;
        double dirty;
        double sensitivity; ///< fall in the dirty price per unit rise in the real yield
    };
    RealCurveFit fit;
    fit.issues.reserve(quotes.size());
    std::vector<Target> targets;
    for (TipsQuote& quote : quotes) {
        RealCurveIssue issue{std::move(quote)};
        issue.market_yield = real_yield_from_price(issue.quote.tips, settle, issue.quote.real_clean,
                                                   RealYieldConvention::Street);
        issue.fitted = issue.quote.tips.spec().maturity >= first_maturity;
        fit.issues.push_back(std::move(issue));
        const RealCurveIssue& kept = fit.issues.back();
        if (kept.fitted) {
            const Bond& bond = kept.quote.tips.real();
            const double dirty = kept.quote.real_clean + bond.accrued(settle);
            const YieldRisk risk = yield_risk(bond, settle, kept.market_yield);
            targets.push_back({&bond, dirty, risk.modified_duration * dirty});
        }
    }
    const auto needed = static_cast<std::size_t>(parameter_count(model));
    require(targets.size() >= needed, to_string(model) + " real curve: needs at least " +
                                          std::to_string(needed) + " issues maturing on or after " +
                                          first_maturity.to_string() + ", not " +
                                          std::to_string(targets.size()));

    // A price above the market's is a yield below it, hence market minus model.
    const CurveResiduals residuals = [&](const YieldCurve& curve) {
        std::vector<double> r;
        r.reserve(targets.size());
        for (const Target& t : targets) {
            r.push_back((t.dirty - dirty_price_from_curve(*t.bond, settle, curve)) / t.sensitivity *
                        kBp);
        }
        return r;
    };
    const auto shortest = std::find_if(fit.issues.begin(), fit.issues.end(),
                                       [](const RealCurveIssue& i) { return i.fitted; });
    const double level = fit.issues.back().market_yield;
    const ParametricSearch best =
        search_parametric(settle, model, residuals, level, shortest->market_yield - level);
    fit.curve = best.curve;
    fit.iterations = best.iterations;

    double squares = 0.0;
    for (RealCurveIssue& issue : fit.issues) {
        const Bond& bond = issue.quote.tips.real();
        issue.curve_yield =
            yield_from_dirty_price(bond, settle, dirty_price_from_curve(bond, settle, *fit.curve));
        if (issue.fitted) {
            squares += issue.error() * issue.error();
            fit.max_error = std::max(fit.max_error, std::fabs(issue.error()));
        }
    }
    fit.rmse = std::sqrt(squares / static_cast<double>(targets.size()));
    return fit;
}

} // namespace fit
