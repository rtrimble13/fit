#include "fit/time/calendar.hpp"

#include "fit/core/error.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>

namespace fit {

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool is_weekend(Date date) {
    const Weekday w = date.weekday();
    return w == Weekday::Saturday || w == Weekday::Sunday;
}

/// True for a fixed-date holiday observed on the nearest weekday (Sat -> Fri, Sun -> Mon).
bool is_observed(Date date, int month, int day) {
    const int m = date.month();
    const int d = date.day();
    const Weekday w = date.weekday();
    if (m == month && d == day) {
        return true;
    }
    if (w == Weekday::Monday && (date - 1).month() == month && (date - 1).day() == day) {
        return true;
    }
    return w == Weekday::Friday && (date + 1).month() == month && (date + 1).day() == day;
}

bool is_nth_weekday(Date date, int month, Weekday weekday, int n) {
    return date.month() == month && date.weekday() == weekday && (date.day() - 1) / 7 + 1 == n;
}

bool is_last_weekday(Date date, int month, Weekday weekday) {
    return date.month() == month && date.weekday() == weekday &&
           date.day() + 7 > Date::days_in_month(date.year(), month);
}

bool is_us_government_bond_holiday(Date date) {
    const int y = date.year();
    const int m = date.month();
    const int d = date.day();
    const Weekday w = date.weekday();

    // New Year's Day (moved to Monday when it falls on a Sunday).
    if (m == 1 && (d == 1 || (d == 2 && w == Weekday::Monday))) {
        return true;
    }
    if (y >= 1983 && is_nth_weekday(date, 1, Weekday::Monday, 3)) { // Martin Luther King Jr.
        return true;
    }
    if (is_nth_weekday(date, 2, Weekday::Monday, 3)) { // Washington's Birthday
        return true;
    }
    // Good Friday. Since 1996, when it coincides with the US employment report (first
    // Friday of the month) the market has only an early close, so it is a business day.
    if (date == easter_sunday(y) - 2 && (y < 1996 || d > 7)) {
        return true;
    }
    if (is_last_weekday(date, 5, Weekday::Monday)) { // Memorial Day
        return true;
    }
    if (y >= 2022 && is_observed(date, 6, 19)) { // Juneteenth
        return true;
    }
    if (is_observed(date, 7, 4)) { // Independence Day
        return true;
    }
    if (is_nth_weekday(date, 9, Weekday::Monday, 1)) { // Labor Day
        return true;
    }
    if (is_nth_weekday(date, 10, Weekday::Monday, 2)) { // Columbus Day
        return true;
    }
    // Veterans Day: observed on Monday when it falls on a Sunday, but the bond market
    // stays open on the Friday before a Saturday holiday.
    if (m == 11 && (d == 11 || (d == 12 && w == Weekday::Monday))) {
        return true;
    }
    if (is_nth_weekday(date, 11, Weekday::Thursday, 4)) { // Thanksgiving
        return true;
    }
    if (is_observed(date, 12, 25)) { // Christmas
        return true;
    }
    // One-off market closures.
    return date == Date(2004, 6, 11) ||  // President Reagan's funeral
           date == Date(2012, 10, 30) || // Hurricane Sandy
           date == Date(2018, 12, 5);    // President G.H.W. Bush's funeral
}

// TARGET2 closing days, as published by the ECB: New Year's Day and Christmas Day, and from
// 2000 Good Friday, Easter Monday, Labour Day (1 May) and 26 December. 31 December was also a
// closing day in 1998, 1999 and 2001.
bool is_target_holiday(Date date) {
    const int y = date.year();
    const int m = date.month();
    const int d = date.day();
    const Date easter = easter_sunday(y);
    return (m == 1 && d == 1) || (m == 12 && d == 25) ||
           (y >= 2000 && (date == easter - 2 || date == easter + 1 || (m == 5 && d == 1) ||
                          (m == 12 && d == 26))) ||
           (m == 12 && d == 31 && (y == 1998 || y == 1999 || y == 2001));
}

// One-off bank holidays in England and Wales, and the regular ones they replaced.
struct Moved {
    Date regular; ///< the regular holiday that did not happen
    Date instead;
};
const Moved kUkMoved[] = {
    {Date(1995, 5, 1), Date(1995, 5, 8)},  // Early May moved to VE Day's 50th anniversary
    {Date(2002, 5, 27), Date(2002, 6, 4)}, // Spring moved for the Golden Jubilee...
    {Date(2012, 5, 28), Date(2012, 6, 4)}, // ...the Diamond Jubilee...
    {Date(2020, 5, 4), Date(2020, 5, 8)},  // Early May moved to VE Day's 75th anniversary
    {Date(2022, 5, 30), Date(2022, 6, 2)}, // ...and the Platinum Jubilee
};
const Date kUkExtra[] = {
    Date(1999, 12, 31), // Millennium
    Date(2002, 6, 3),   // Golden Jubilee
    Date(2011, 4, 29),  // Royal wedding
    Date(2012, 6, 5),   // Diamond Jubilee
    Date(2022, 6, 3),   // Platinum Jubilee
    Date(2022, 9, 19),  // State funeral of Queen Elizabeth II
    Date(2023, 5, 8),   // Coronation of King Charles III
};

// England and Wales bank holidays: New Year's Day, Good Friday, Easter Monday, the first and
// last Mondays of May, the last Monday of August, Christmas Day and Boxing Day, with New Year's
// Day, Christmas and Boxing Day moved to the next weekdays from a weekend; plus the one-off
// changes above.
bool is_uk_holiday(Date date) {
    for (const Moved& moved : kUkMoved) {
        if (date == moved.instead) {
            return true;
        }
        if (date == moved.regular) {
            return false;
        }
    }
    if (std::find(std::begin(kUkExtra), std::end(kUkExtra), date) != std::end(kUkExtra)) {
        return true;
    }
    const int m = date.month();
    const int d = date.day();
    const Weekday w = date.weekday();
    const Date easter = easter_sunday(date.year());
    return (m == 1 && (d == 1 || ((d == 2 || d == 3) && w == Weekday::Monday))) ||
           date == easter - 2 || date == easter + 1 ||
           is_nth_weekday(date, 5, Weekday::Monday, 1) ||
           is_last_weekday(date, 5, Weekday::Monday) || is_last_weekday(date, 8, Weekday::Monday) ||
           // Christmas and Boxing Day: from Saturday and Sunday to Monday and Tuesday.
           (m == 12 && (d == 25 || d == 26 ||
                        ((d == 27 || d == 28) && (w == Weekday::Monday || w == Weekday::Tuesday))));
}

bool is_nth_monday(Date date, int month, int n) {
    return is_nth_weekday(date, month, Weekday::Monday, n);
}

// Japanese national holidays under the Act on National Holidays, before substitute and
// citizens' holidays: fixed dates, the Happy Monday moves from 2000 and 2003, the equinoxes, the
// imperial changes of 1989 and 2019, and the Olympic moves of 2020 and 2021.
bool is_japan_national_holiday(Date date) {
    const int y = date.year();
    const int m = date.month();
    const int d = date.day();
    switch (m) {
    case 1:
        return d == 1 || (y < 2000 ? d == 15 : is_nth_monday(date, 1, 2)); // Coming of Age Day
    case 2:
        return d == 11 || (y >= 2020 && d == 23); // Foundation Day, Emperor's Birthday
    case 3:
        return d == japan_vernal_equinox(y);
    case 4:
        return d == 29 || (y == 2019 && d == 30); // Greenery / Showa Day; 2019 abdication
    case 5:
        return d == 3 || d == 5 || (y >= 2007 && d == 4) || (y == 2019 && (d == 1 || d == 2));
    case 6:
        return y == 1993 && d == 9; // the Crown Prince's wedding
    case 7:                         // Marine Day, and Sports Day moved for the Olympics
        if (y == 2020) {
            return d == 23 || d == 24;
        }
        if (y == 2021) {
            return d == 22 || d == 23;
        }
        return (y >= 1996 && y < 2003 && d == 20) || (y >= 2003 && is_nth_monday(date, 7, 3));
    case 8: // Mountain Day
        if (y == 2020) {
            return d == 10;
        }
        if (y == 2021) {
            return d == 8;
        }
        return y >= 2016 && d == 11;
    case 9: // Respect for the Aged Day, Autumnal Equinox Day
        return (y < 2003 ? d == 15 : is_nth_monday(date, 9, 3)) || d == japan_autumnal_equinox(y);
    case 10: // Health and Sports Day; the 2019 enthronement
        return (y < 2000 && d == 10) ||
               (y >= 2000 && y != 2020 && y != 2021 && is_nth_monday(date, 10, 2)) ||
               (y == 2019 && d == 22);
    case 11: // Culture Day, Labour Thanksgiving Day; the 1990 enthronement
        return d == 3 || d == 23 || (y == 1990 && d == 12);
    case 12: // Emperor Akihito's birthday
        return y >= 1989 && y < 2019 && d == 23;
    default:
        return false;
    }
}

// Japan's bank holidays: national holidays; a substitute holiday for one on a Sunday (the next
// day until 2006, then the next day that is not itself a holiday); a citizens' holiday on a
// weekday between two national holidays; and the banks' 2 and 3 January and 31 December.
bool is_japan_holiday(Date date) {
    const int m = date.month();
    const int d = date.day();
    if ((m == 1 && (d == 2 || d == 3)) || (m == 12 && d == 31) || is_japan_national_holiday(date)) {
        return true;
    }
    // Substitute holiday: walk back over national holidays to a Sunday that is one.
    for (Date p = date - 1; is_japan_national_holiday(p); p = p - 1) {
        if (p.weekday() == Weekday::Sunday) {
            return true;
        }
        if (date.year() < 2007) {
            break; // before 2007 only the day straight after a Sunday holiday
        }
    }
    return date.weekday() != Weekday::Sunday && is_japan_national_holiday(date - 1) &&
           is_japan_national_holiday(date + 1);
}

} // namespace

int japan_vernal_equinox(int year) {
    const int n = year - 1980;
    return static_cast<int>(std::floor(20.8431 + 0.242194 * n - std::floor(n / 4.0)));
}

int japan_autumnal_equinox(int year) {
    const int n = year - 1980;
    return static_cast<int>(std::floor(23.2488 + 0.242194 * n - std::floor(n / 4.0)));
}

BusinessDayConvention parse_business_day_convention(std::string_view text) {
    const std::string t = lower(text);
    if (t == "unadjusted" || t == "none") {
        return BusinessDayConvention::Unadjusted;
    }
    if (t == "following" || t == "f") {
        return BusinessDayConvention::Following;
    }
    if (t == "modified-following" || t == "modifiedfollowing" || t == "mf") {
        return BusinessDayConvention::ModifiedFollowing;
    }
    if (t == "preceding" || t == "p") {
        return BusinessDayConvention::Preceding;
    }
    throw Error("unknown business-day convention '" + std::string(text) +
                "' (expected unadjusted, following, modified-following or preceding)");
}

std::string to_string(BusinessDayConvention convention) {
    switch (convention) {
    case BusinessDayConvention::Unadjusted:
        return "unadjusted";
    case BusinessDayConvention::Following:
        return "following";
    case BusinessDayConvention::ModifiedFollowing:
        return "modified-following";
    case BusinessDayConvention::Preceding:
        return "preceding";
    }
    return "";
}

Date easter_sunday(int year) {
    // Anonymous Gregorian algorithm (Meeus/Jones/Butcher).
    const int a = year % 19;
    const int b = year / 100;
    const int c = year % 100;
    const int d = b / 4;
    const int e = b % 4;
    const int f = (b + 8) / 25;
    const int g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4;
    const int k = c % 4;
    const int l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31;
    const int day = (h + l - 7 * m + 114) % 31 + 1;
    return Date(year, month, day);
}

Calendar Calendar::from_name(std::string_view name) {
    const auto plus = name.find('+');
    if (plus != std::string_view::npos) {
        require(plus > 0 && plus + 1 < name.size(), "calendar '" + std::string(name) +
                                                        "': expected names joined by '+', such as "
                                                        "us+target");
        return from_name(name.substr(0, plus)).joined(from_name(name.substr(plus + 1)));
    }
    const std::string n = lower(name);
    if (n == "none") {
        return Calendar(Rules::None);
    }
    if (n == "weekends" || n == "weekends-only") {
        return Calendar(Rules::WeekendsOnly);
    }
    if (n == "us" || n == "us-govt" || n == "usgovt") {
        return Calendar(Rules::UsGovernmentBond);
    }
    if (n == "target" || n == "eur") {
        return Calendar(Rules::Target);
    }
    if (n == "uk" || n == "gb" || n == "london") {
        return Calendar(Rules::UnitedKingdom);
    }
    if (n == "japan" || n == "jp" || n == "tokyo") {
        return Calendar(Rules::Japan);
    }
    throw Error("unknown calendar '" + std::string(name) +
                "' (expected none, weekends, us, target, uk or japan, or several joined by '+')");
}

std::string Calendar::name() const {
    std::string out;
    for (const Rules rules : rules_) {
        out += out.empty() ? "" : "+";
        switch (rules) {
        case Rules::None:
            out += "none";
            break;
        case Rules::WeekendsOnly:
            out += "weekends";
            break;
        case Rules::UsGovernmentBond:
            out += "us";
            break;
        case Rules::Target:
            out += "target";
            break;
        case Rules::UnitedKingdom:
            out += "uk";
            break;
        case Rules::Japan:
            out += "japan";
            break;
        }
    }
    return out;
}

Calendar Calendar::joined(const Calendar& other) const {
    Calendar out = *this;
    out.rules_.insert(out.rules_.end(), other.rules_.begin(), other.rules_.end());
    out.extra_holidays_.insert(other.extra_holidays_.begin(), other.extra_holidays_.end());
    return out;
}

void Calendar::load_holidays(const std::string& path) {
    std::ifstream in(path);
    require(in.good(), "cannot open holiday file '" + path + "'");
    std::string line;
    int line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        const auto hash = line.find('#');
        if (hash != std::string::npos) {
            line.erase(hash);
        }
        line.erase(std::remove_if(line.begin(), line.end(),
                                  [](unsigned char c) { return std::isspace(c) != 0; }),
                   line.end());
        if (line.empty()) {
            continue;
        }
        try {
            add_holiday(Date::parse(line));
        } catch (const Error& e) {
            throw Error(path + ":" + std::to_string(line_no) + ": " + e.what());
        }
    }
}

bool Calendar::is_business_day(Date date) const {
    if (extra_holidays_.contains(date)) {
        return false;
    }
    for (const Rules rules : rules_) {
        if (rules != Rules::None && is_weekend(date)) {
            return false;
        }
        switch (rules) {
        case Rules::None:
        case Rules::WeekendsOnly:
            break;
        case Rules::UsGovernmentBond:
            if (is_us_government_bond_holiday(date)) {
                return false;
            }
            break;
        case Rules::Target:
            if (is_target_holiday(date)) {
                return false;
            }
            break;
        case Rules::UnitedKingdom:
            if (is_uk_holiday(date)) {
                return false;
            }
            break;
        case Rules::Japan:
            if (is_japan_holiday(date)) {
                return false;
            }
            break;
        }
    }
    return true;
}

Date Calendar::adjust(Date date, BusinessDayConvention convention) const {
    if (convention == BusinessDayConvention::Unadjusted) {
        return date;
    }
    Date d = date;
    if (convention == BusinessDayConvention::Preceding) {
        while (!is_business_day(d)) {
            d = d - 1;
        }
        return d;
    }
    while (!is_business_day(d)) {
        d = d + 1;
    }
    if (convention == BusinessDayConvention::ModifiedFollowing && d.month() != date.month()) {
        d = date;
        while (!is_business_day(d)) {
            d = d - 1;
        }
    }
    return d;
}

Date Calendar::advance(Date date, int business_days) const {
    Date d = date;
    const int step = business_days >= 0 ? 1 : -1;
    for (int remaining = business_days >= 0 ? business_days : -business_days; remaining > 0;) {
        d = d + step;
        if (is_business_day(d)) {
            --remaining;
        }
    }
    return d;
}

} // namespace fit
