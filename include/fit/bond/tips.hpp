#pragma once

#include "fit/bond/analytics.hpp"
#include "fit/bond/bond.hpp"
#include "fit/bond/cpi.hpp"
#include "fit/time/calendar.hpp"
#include "fit/time/date.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fit {

// Treasury Inflation-Protected Securities (ADR 0022). "Real" amounts are per 100 of original
// principal before indexation. "Adjusted" amounts are real amounts times the index ratio:
// dollars per 100 of original principal. Yields and coupons are decimals.

/// Terms of a TIPS: semi-annual, ACT/ACT (ICMA), redeemed at par times the index ratio, and at
/// no less than par.
struct TipsSpec {
    std::string id;
    Date maturity;
    double coupon = 0.0;           ///< annual real coupon rate, decimal
    Date dated;                    ///< original dated date, from which inflation accrues
    double base_reference_cpi = 0; ///< Ref CPI on the original dated date, five decimals
    Calendar calendar{Calendar::Rules::UsGovernmentBond};
    int settle_days = 1;
};

class Tips {
public:
    /// Throws unless the terms make a valid bond and the base reference CPI is positive with
    /// at most five decimals.
    explicit Tips(TipsSpec spec);

    const TipsSpec& spec() const { return spec_; }
    /// The same terms as a nominal bond: its amounts are the real amounts of this one.
    const Bond& real() const { return real_; }
    /// The index ratio on a date whose reference CPI is `reference_cpi`.
    double index_ratio(double reference_cpi) const;

private:
    TipsSpec spec_;
    Bond real_;
};

/// How a real yield discounts the part-period from settlement to the next coupon.
enum class RealYieldConvention {
    Street,  ///< compounded, (1 + y/2)^-w: fit's yield everywhere else, and the market's
    Treasury ///< simple, 1 / (1 + w y/2): 31 CFR 356, Appendix B, III; auction results
};

RealYieldConvention parse_real_yield_convention(std::string_view text);
std::string to_string(RealYieldConvention convention);

/// Real clean price per 100 at a real yield, and its inverse.
double real_price_from_yield(const Tips& tips, Date settle, double real_yield,
                             RealYieldConvention convention);
double real_yield_from_price(const Tips& tips, Date settle, double real_clean,
                             RealYieldConvention convention);

struct TipsValuation {
    Date settle;
    double reference_cpi = 0.0;
    double index_ratio = 0.0;
    double real_clean = 0.0;
    double real_accrued = 0.0;
    double real_yield = 0.0; ///< under the convention asked for
    /// Of the real dirty price to the street real yield, whatever the convention.
    YieldRisk real_risk;

    double real_dirty() const { return real_clean + real_accrued; }
    double adjusted_clean() const { return real_clean * index_ratio; }
    double adjusted_accrued() const { return real_accrued * index_ratio; }
    /// What a buyer pays per 100 of original principal.
    double settlement() const { return adjusted_clean() + adjusted_accrued(); }
};

/// Values a TIPS from its real clean price or its real yield (`mark`; a curve mark throws).
/// Throws when `settle` is before the dated date or not before maturity.
TipsValuation value_tips(const Tips& tips, Date settle, const Mark& mark, double reference_cpi,
                         RealYieldConvention convention = RealYieldConvention::Street);

/// A payment per 100 of original principal. The dollars paid are known once the reference CPI
/// of the coupon date is, and empty before.
struct TipsCashflow {
    Date payment;     ///< business-day adjusted
    Date coupon_date; ///< nominal date, whose reference CPI sets the amount paid
    double real_coupon = 0.0;
    double real_principal = 0.0;
    std::optional<double> index_ratio;
    std::optional<double> coupon;    ///< real coupon times the index ratio
    std::optional<double> principal; ///< redemption, at par when the index ratio is below 1
};

/// Every payment to a holder who settled on `settle`.
std::vector<TipsCashflow> tips_cashflows(const Tips& tips, Date settle, const CpiHistory& cpi);

/// A TIPS on offer: its terms and its real clean price per 100.
struct TipsQuote {
    Tips tips;
    double real_clean = 0.0;
};

/// Reads quotes from CSV with columns `id`, `maturity`, `coupon` (percent), `dated` and `price`
/// (real, clean), and optionally `ref_cpi`, the reference CPI on the dated date, which is
/// computed from `cpi` when empty. Ids must differ.
std::vector<TipsQuote> load_tips_quotes(const std::string& path, const CpiHistory& cpi,
                                        const Calendar& calendar);

} // namespace fit
