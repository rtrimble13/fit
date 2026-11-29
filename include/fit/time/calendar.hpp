#pragma once

#include "fit/time/date.hpp"

#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fit {

enum class BusinessDayConvention { Unadjusted, Following, ModifiedFollowing, Preceding };

BusinessDayConvention parse_business_day_convention(std::string_view text);
std::string to_string(BusinessDayConvention convention);

/// A business-day calendar: one or more holiday rule sets plus optional explicit holidays. A
/// calendar with several rule sets (a joint calendar) has a business day only where every one
/// of them does, as settlement in two centres needs both to be open (ADR 0021).
class Calendar {
public:
    enum class Rules {
        None,             ///< every day is a business day
        WeekendsOnly,     ///< Saturday and Sunday are non-business days
        UsGovernmentBond, ///< weekends + rule-based US government bond market holidays
        Target,           ///< weekends + TARGET2 closing days (euro settlement)
        UnitedKingdom,    ///< weekends + England and Wales bank holidays (UK settlement)
        Japan             ///< weekends + Japanese national holidays and bank holidays
    };

    Calendar() = default;
    explicit Calendar(Rules rules) : rules_{rules} {}

    /// Accepts `none`, `weekends`, `us` (alias `us-govt`), `target` (alias `eur`), `uk` (aliases
    /// `gb`, `london`) and `japan` (aliases `jp`, `tokyo`), or several joined with `+`, such as
    /// `us+target`, for a joint calendar.
    static Calendar from_name(std::string_view name);
    /// The canonical name, rule sets joined with `+` in the order given.
    std::string name() const;
    /// This calendar's rule sets and holidays together with `other`'s: a joint calendar.
    Calendar joined(const Calendar& other) const;

    /// Adds an explicit holiday on top of the rule set.
    void add_holiday(Date date) { extra_holidays_.insert(date); }
    /// Loads explicit holidays from a text file with one ISO date per line (`#` comments).
    void load_holidays(const std::string& path);

    bool is_business_day(Date date) const;
    bool is_holiday(Date date) const { return !is_business_day(date); }

    Date adjust(Date date, BusinessDayConvention convention) const;
    /// Moves `date` forward (or backward for negative values) by whole business days.
    Date advance(Date date, int business_days) const;

private:
    std::vector<Rules> rules_{Rules::WeekendsOnly};
    std::set<Date> extra_holidays_;
};

/// The vernal and autumnal equinox days in Japan (day of March and of September), by the
/// approximation the National Astronomical Observatory's announced dates follow from 1980 to
/// 2099.
int japan_vernal_equinox(int year);
int japan_autumnal_equinox(int year);

/// Western (Gregorian) Easter Sunday for `year`.
Date easter_sunday(int year);

} // namespace fit
