#pragma once

#include "fit/bond/tips.hpp"
#include "fit/curve/parametric.hpp"
#include "fit/time/date.hpp"

#include <memory>
#include <vector>

namespace fit {

/// One issue against a fitted real curve. Yields are street real yields, decimals.
struct RealCurveIssue {
    TipsQuote quote;
    bool fitted = false; ///< false for an issue too short to take part in the fit
    double market_yield = 0.0;
    double curve_yield = 0.0; ///< the real yield of the issue's price on the curve

    /// Positive when the curve yields more than the issue: the issue is dear against it.
    double error() const { return curve_yield - market_yield; }
};

struct RealCurveFit {
    /// Real zero rates as of the settlement date: discount factors for real cash flows.
    std::shared_ptr<const ParametricCurve> curve;
    std::vector<RealCurveIssue> issues; ///< by maturity, then in the order given
    double rmse = 0.0;                  ///< of `error()` over the fitted issues
    double max_error = 0.0;             ///< largest absolute `error()` over the fitted issues
    int iterations = 0;
};

/// Fits `model` to the real prices of TIPS settling on `settle` (ADR 0022). It minimises the sum
/// of squared differences between curve and market real dirty prices, each divided by the
/// price's sensitivity to its own real yield, so that a residual is a yield error to first
/// order. Issues maturing before `first_maturity` are priced on the curve but not fitted.
/// Throws when fewer issues are left than the model has parameters, or one has matured.
RealCurveFit fit_real_curve(Date settle, std::vector<TipsQuote> quotes, ParametricModel model,
                            Date first_maturity);

} // namespace fit
