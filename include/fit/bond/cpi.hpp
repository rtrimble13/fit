#pragma once

#include "fit/time/date.hpp"

#include <cstdint>
#include <map>
#include <string>

namespace fit {

/// Monthly CPI-U, US city average, all items, not seasonally adjusted (BLS series
/// CUUR0000SA0; `CPIAUCNS` in FRED and fafnir), and the daily reference CPI that Treasury
/// derives from it for inflation-protected securities (31 CFR 356, Appendix B, I.B).
///
/// The CPI is held as whole thousandths, the precision BLS publishes, so that Treasury's
/// truncations and roundings are exact (ADR 0022).
class CpiHistory {
public:
    /// Adds the CPI of the month containing `month`. Throws for a value that is not positive,
    /// has more than three decimals, or repeats a month.
    void add(Date month, double cpi);

    /// The index number of `date`'s month: the CPI, or, for a month whose CPI BLS corrected or
    /// did not report in time, the number Treasury uses instead, whatever the history holds.
    /// Throws when there is neither.
    double index_number(Date date) const;

    /// Ref CPI for `date`: on the first of a month, the CPI of the third month before; on
    /// other days, the linear interpolation between that and the next month's, truncated to
    /// six decimals and rounded to five. Throws, naming the month, when a CPI is missing.
    double reference_cpi(Date date) const;
    /// True when `reference_cpi(date)` is known.
    bool covers(Date date) const;

private:
    bool has(int month_index) const;
    std::int64_t thousandths(int month_index) const;

    std::map<int, std::int64_t> by_month_; ///< key: 12 * year + month - 1
};

/// The index ratio `reference_cpi / base_reference_cpi`, truncated to six decimals and rounded
/// to five. Both are reference CPIs: positive, with at most five decimals; throws otherwise.
double index_ratio(double reference_cpi, double base_reference_cpi);

/// Reads a CSV with a date column (`date` or `observation_date`, the first of each month) and
/// a column `CPIAUCNS` (or `cpi`). An empty value is a month BLS did not report. These are
/// the files `duk macro obs CPIAUCNS --wide --csv` and FRED write. Any other column is
/// rejected, so the seasonally adjusted series (`CPIAUCSL`) cannot be read by mistake.
CpiHistory load_cpi(const std::string& path);

} // namespace fit
