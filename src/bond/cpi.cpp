#include "fit/bond/cpi.hpp"

#include "fit/core/error.hpp"
#include "fit/io/csv.hpp"

#include <cmath>

namespace fit {

namespace {

constexpr int kMonths = 12;
constexpr int kLagMonths = 3; // Ref CPI on the 1st of a month is the CPI three months before

constexpr double kCpiUnits = 1e3;               // BLS publishes three decimals
constexpr double kRefCpiUnits = 1e5;            // Ref CPI and index ratios have five
constexpr std::int64_t kMillionths = 1'000'000; // ... after truncation to six
constexpr std::int64_t kThousandthsToMillionths = 1'000;

// How far a decimal read as a double may be from a whole number of units: far above the
// noise of a double at these sizes (about 1e-8 units), far below one more decimal (0.1).
constexpr double kUnitTolerance = 1e-3;

int month_index(Date date) {
    return date.year() * kMonths + date.month() - 1;
}

std::string month_name(int index) {
    return Date(index / kMonths, index % kMonths + 1, 1).to_string().substr(0, 7);
}

/// `value` as a whole number of units; throws when it carries more decimals than that.
std::int64_t to_units(double value, double units, const std::string& what) {
    const double scaled = value * units;
    require(std::isfinite(value) && value > 0.0, what + " must be positive");
    const double whole = std::round(scaled);
    require(std::fabs(scaled - whole) < kUnitTolerance,
            what + " has too many decimals: " + std::to_string(value));
    return static_cast<std::int64_t>(whole);
}

/// Treasury's rounding: numerator / denominator truncated to six decimals, rounded to five.
/// Integer arithmetic, so that a sixth decimal of 5 is never lost to binary noise. `scale`
/// brings the quotient to millionths.
double truncate_and_round(std::int64_t numerator, std::int64_t denominator, std::int64_t scale) {
    const std::int64_t millionths = numerator * scale / denominator;
    return static_cast<double>((millionths + 5) / 10) / kRefCpiUnits;
}

/// The index numbers Treasury uses where the CPI that BLS now publishes differs, in thousandths
/// (31 CFR 356, Appendix B, I.B.4).
///
/// - A CPI revised after it was reported keeps its first value, (i). On 18 October 2016 BLS
///   corrected May to August 2016. These are the values before that, read from the reference
///   CPIs of 1 August to 1 November 2016 in Treasury's TIPS/CPI data (FiscalData).
/// - A CPI not reported by the end of the following month is replaced for good by the number
///   Treasury announces, (iv). The lapse in appropriations stopped the survey for October 2025.
///   Treasury's release of 18 December 2025 gives 325.604, which is the regulation's formula:
///   324.800 * (324.800 / 315.301)^(1/12).
const std::map<int, std::int64_t>& index_numbers_in_force() {
    static const std::map<int, std::int64_t> in_force{
        {2016 * kMonths + 4, 240'236}, {2016 * kMonths + 5, 241'038}, {2016 * kMonths + 6, 240'647},
        {2016 * kMonths + 7, 240'853}, {2025 * kMonths + 9, 325'604},
    };
    return in_force;
}

} // namespace

void CpiHistory::add(Date month, double cpi) {
    const int index = month_index(month);
    const std::string what = "CPI for " + month_name(index);
    require(by_month_.emplace(index, to_units(cpi, kCpiUnits, what)).second,
            what + " is given twice");
}

bool CpiHistory::has(int month_index) const {
    return by_month_.contains(month_index) || index_numbers_in_force().contains(month_index);
}

std::int64_t CpiHistory::thousandths(int month_index) const {
    const auto& in_force = index_numbers_in_force();
    if (const auto it = in_force.find(month_index); it != in_force.end()) {
        return it->second;
    }
    const auto it = by_month_.find(month_index);
    if (it == by_month_.end()) {
        throw Error("no CPI for " + month_name(month_index));
    }
    return it->second;
}

double CpiHistory::index_number(Date date) const {
    return static_cast<double>(thousandths(month_index(date))) / kCpiUnits;
}

bool CpiHistory::covers(Date date) const {
    const int month = month_index(date) - kLagMonths;
    return has(month) && (date.day() == 1 || has(month + 1));
}

double CpiHistory::reference_cpi(Date date) const {
    const int month = month_index(date) - kLagMonths;
    try {
        const std::int64_t first = thousandths(month);
        if (date.day() == 1) {
            return static_cast<double>(first) / kCpiUnits;
        }
        const std::int64_t next = thousandths(month + 1);
        const std::int64_t days = Date::days_in_month(date.year(), date.month());
        return truncate_and_round(first * days + (date.day() - 1) * (next - first), days,
                                  kThousandthsToMillionths);
    } catch (const Error& e) {
        throw Error("reference CPI for " + date.to_string() + ": " + e.what());
    }
}

double index_ratio(double reference_cpi, double base_reference_cpi) {
    const std::int64_t base = to_units(base_reference_cpi, kRefCpiUnits, "base reference CPI");
    const std::int64_t reference = to_units(reference_cpi, kRefCpiUnits, "reference CPI");
    return truncate_and_round(reference, base, kMillionths);
}

CpiHistory load_cpi(const std::string& path) {
    const CsvTable csv = CsvTable::read(path);
    csv.require_columns_in({"date", "observation_date", "cpiaucns", "cpi"});
    const auto one_of = [&](const char* a, const char* b) {
        require(csv.has_column(a) != csv.has_column(b),
                path + ": exactly one of the columns '" + a + "' and '" + b + "' is required");
        return std::string(csv.has_column(a) ? a : b);
    };
    const std::string date_column = one_of("date", "observation_date");
    const std::string value_column = one_of("cpiaucns", "cpi");
    CpiHistory history;
    for (std::size_t i = 0; i < csv.size(); ++i) {
        try {
            const Date month = Date::parse(csv.at(i, date_column));
            require(month.day() == 1,
                    "a month is given by its first day, not " + month.to_string());
            if (const auto value = csv.get(i, value_column)) {
                history.add(month, parse_double(*value, "CPI"));
            }
        } catch (const Error& e) {
            throw Error(csv.where(i) + ": " + e.what());
        }
    }
    return history;
}

} // namespace fit
