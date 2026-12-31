#pragma once

#include "fit/bond/tips.hpp"
#include "fit/time/date.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fit {

// A ladder of TIPS held to maturity, built to a schedule of real cash flows (ADR 0022).
// Real dollars are those of the settlement date. Money is in whole cents, so totals are exact.

/// A sum of money in cents.
using Cents = std::int64_t;

/// "1234.50": two decimals, exact.
std::string cents_text(Cents amount);

/// One plan year and the real cash the ladder should pay in it. The year runs to the day before
/// the next one begins; the last runs for a year.
struct LadderNeed {
    int year = 0;
    Date begins;
    Cents amount = 0;
};

/// Reads a schedule from CSV with columns `year` and `amount`, or `ladder target` as portable's
/// `spend floor --format csv` writes it; its other columns are accepted and not used. Years
/// begin on the dates in `begins`, or on the anniversaries of `start`, the first day of year 1;
/// exactly one of the two must be given. Years must follow one another.
std::vector<LadderNeed> load_ladder_needs(const std::string& path, std::optional<Date> start);

/// Which issue is bought when several mature in a year.
enum class LadderSelection {
    HighestYield, ///< the highest real yield, then the earliest
    Earliest      ///< the first to be repaid, then the highest real yield
};

LadderSelection parse_ladder_selection(std::string_view text);
std::string to_string(LadderSelection selection);

struct LadderOptions {
    std::int64_t lot = 1000; ///< face amounts are multiples of this many dollars, itself of 100
    LadderSelection selection = LadderSelection::HighestYield;
};

/// An issue bought for the year in which it is repaid.
struct LadderHolding {
    TipsQuote quote;
    TipsValuation value;
    int year = 0;
    std::int64_t face = 0; ///< original principal, dollars
    Cents cost = 0;        ///< settlement amount, accrued interest included
};

struct LadderRung {
    LadderNeed need;
    Cents coupons = 0;                  ///< real coupons paid in the year, by every holding
    Cents principal = 0;                ///< real principal repaid in the year
    std::optional<std::size_t> holding; ///< index of the issue bought for this year
    bool gap = false; ///< more was needed than later issues' coupons, and no issue is repaid

    Cents pays() const { return coupons + principal; }
    Cents uncovered() const { return need.amount > pays() ? need.amount - pays() : 0; }
};

struct Ladder {
    Date settle;
    double reference_cpi = 0.0;
    LadderOptions options;
    std::vector<LadderHolding> holdings; ///< by year
    std::vector<LadderRung> years;
    Cents cost = 0;
    /// Real coupons paid after settlement but before the first year begins; in no year's total.
    Cents before_start = 0;
};

/// Builds the ladder, latest year first: each year buys enough lots of one issue repaid in it to
/// reach its need, counting the coupons of issues bought for later years. A year in which no
/// issue is repaid keeps those coupons and is a gap. A payment belongs to the year it is made in.
/// Throws when a year has ended by settlement or an issue on offer has matured.
Ladder build_ladder(const std::vector<TipsQuote>& quotes, Date settle, double reference_cpi,
                    const std::vector<LadderNeed>& needs, const LadderOptions& options);

/// Where a ladder's inputs came from, for its file.
struct LadderSource {
    Date as_of;
    std::string issues;
    std::string cpi;
    std::string needs;
};

/// The ladder as JSON for portable's `spend`: every amount, rate, price and ratio is decimal
/// text. `kLadderFormat` changes when a field is removed or redefined.
inline constexpr int kLadderFormat = 1;
std::string ladder_json(const Ladder& ladder, const LadderSource& source);

} // namespace fit
