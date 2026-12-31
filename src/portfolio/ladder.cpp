#include "fit/portfolio/ladder.hpp"

#include "fit/core/error.hpp"
#include "fit/io/csv.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fit {

namespace {

constexpr double kPar = 100.0;
constexpr double kCentsPerDollar = 100.0;
constexpr std::int64_t kMinLot = 100; ///< Treasury sells in multiples of $100
constexpr int kMonthsPerYear = 12;
/// Far above the rounding error of a product of a face amount, rate and index ratio in doubles,
/// far below a cent: an amount of exactly half a cent then rounds up, as decimal arithmetic does.
constexpr double kCentNoise = 1e-6;

/// Dollars to cents, half a cent up.
Cents to_cents(double dollars) {
    return static_cast<Cents>(std::floor(dollars * kCentsPerDollar + 0.5 + kCentNoise));
}

Cents parse_cents(const std::string& text, const std::string& what) {
    const double dollars = parse_double(text, what);
    require(dollars >= 0.0, what + " must not be negative");
    const Cents cents = to_cents(dollars);
    require(std::fabs(dollars * kCentsPerDollar - static_cast<double>(cents)) < kCentNoise,
            what + " has more than two decimals: " + text);
    return cents;
}

/// What a holding pays on one date, in real dollars.
struct Payment {
    Date date;
    Cents coupon = 0;
    Cents principal = 0;
};

/// The remaining payments of `face` dollars of an issue, each rounded to the cent.
std::vector<Payment> payments(const Tips& tips, Date settle, double index_ratio,
                              std::int64_t face) {
    const double units = static_cast<double>(face) / kPar * index_ratio;
    const std::vector<Cashflow>& flows = tips.real().cashflows();
    std::vector<Payment> out;
    for (std::size_t i = tips.real().first_cashflow_after(settle); i < flows.size(); ++i) {
        out.push_back({flows[i].payment, to_cents(flows[i].coupon * units),
                       to_cents(flows[i].principal * units)});
    }
    return out;
}

Date year_end(const std::vector<LadderNeed>& needs, std::size_t i) {
    return i + 1 < needs.size() ? needs[i + 1].begins : needs[i].begins.add_months(kMonthsPerYear);
}

/// What `face` dollars of an issue pay from `begins` to before `ends`.
Cents paid_between(const Tips& tips, Date settle, double index_ratio, std::int64_t face,
                   Date begins, Date ends) {
    Cents total = 0;
    for (const Payment& p : payments(tips, settle, index_ratio, face)) {
        if (p.date >= begins && p.date < ends) {
            total += p.coupon + p.principal;
        }
    }
    return total;
}

struct Candidate {
    const TipsQuote* quote;
    TipsValuation value;
    Date repaid;
};

/// Whether `a` is bought before `b` under `selection`.
bool preferred(const Candidate& a, const Candidate& b, LadderSelection selection) {
    if (selection == LadderSelection::Earliest && a.repaid != b.repaid) {
        return a.repaid < b.repaid;
    }
    if (a.value.real_yield != b.value.real_yield) {
        return a.value.real_yield > b.value.real_yield;
    }
    if (a.repaid != b.repaid) {
        return a.repaid < b.repaid;
    }
    return a.quote->tips.spec().id < b.quote->tips.spec().id;
}

} // namespace

std::string cents_text(Cents amount) {
    const Cents size = amount < 0 ? -amount : amount;
    const std::string cents = std::to_string(size % 100);
    return (amount < 0 ? "-" : "") + std::to_string(size / 100) + "." +
           (cents.size() < 2 ? "0" : "") + cents;
}

LadderSelection parse_ladder_selection(std::string_view text) {
    const std::string name = to_lower(text);
    if (name == "highest-yield") {
        return LadderSelection::HighestYield;
    }
    if (name == "earliest") {
        return LadderSelection::Earliest;
    }
    throw Error("unknown selection '" + std::string(text) + "' (highest-yield | earliest)");
}

std::string to_string(LadderSelection selection) {
    return selection == LadderSelection::HighestYield ? "highest-yield" : "earliest";
}

std::vector<LadderNeed> load_ladder_needs(const std::string& path, std::optional<Date> start) {
    const CsvTable csv = CsvTable::read(path);
    csv.require_columns_in({"year", "begins", "amount", "need", "income", "gap", "ladder target",
                            "ladder pays", "uncovered"});
    const bool dated = csv.has_column("begins");
    require(dated || start, path + ": no 'begins' column, so --start must give the first day of "
                                   "year 1");
    require(!dated || !start, path + ": has a 'begins' column, so --start must not be given");
    require(csv.has_column("amount") != csv.has_column("ladder target"),
            path + ": needs one column of amounts, 'amount' or 'ladder target'");
    const std::string column = csv.has_column("amount") ? "amount" : "ladder target";

    std::vector<LadderNeed> needs;
    for (std::size_t i = 0; i < csv.size(); ++i) {
        try {
            LadderNeed need;
            need.year = parse_int(csv.at(i, "year"), "year");
            require(need.year >= 1, "year must be at least 1");
            need.begins = dated ? Date::parse(csv.at(i, "begins"))
                                : start->add_months(kMonthsPerYear * (need.year - 1));
            need.amount = parse_cents(csv.at(i, column), column);
            if (!needs.empty()) {
                const LadderNeed& last = needs.back();
                require(need.year == last.year + 1, "year " + std::to_string(need.year) +
                                                        " does not follow year " +
                                                        std::to_string(last.year));
                // A plan that starts on 29 February has years that begin on the 28th, so the
                // next may begin a day after the anniversary of this one.
                const Date anniversary = last.begins.add_months(kMonthsPerYear);
                require(need.begins >= anniversary && need.begins - anniversary <= 1,
                        "year " + std::to_string(need.year) + " begins on " +
                            need.begins.to_string() + ", not a year after " +
                            last.begins.to_string());
            }
            needs.push_back(need);
        } catch (const Error& e) {
            throw Error(csv.where(i) + ": " + e.what());
        }
    }
    require(!needs.empty(), path + ": no years");
    return needs;
}

Ladder build_ladder(const std::vector<TipsQuote>& quotes, Date settle, double reference_cpi,
                    const std::vector<LadderNeed>& needs, const LadderOptions& options) {
    require(!needs.empty(), "ladder: no years to build for");
    require(options.lot >= kMinLot && options.lot % kMinLot == 0,
            "ladder: the lot must be a positive multiple of " + std::to_string(kMinLot));
    require(year_end(needs, 0) > settle, "ladder: year " + std::to_string(needs.front().year) +
                                             " ends on or before settlement on " +
                                             settle.to_string());
    std::vector<Candidate> offers;
    for (const TipsQuote& q : quotes) {
        offers.push_back(
            {&q, value_tips(q.tips, settle, Mark::clean_price(q.real_clean), reference_cpi),
             q.tips.real().cashflows().back().payment});
    }

    Ladder ladder;
    ladder.settle = settle;
    ladder.reference_cpi = reference_cpi;
    ladder.options = options;
    ladder.years.resize(needs.size());
    for (std::size_t i = 0; i < needs.size(); ++i) {
        ladder.years[i].need = needs[i];
    }

    for (std::size_t i = needs.size(); i-- > 0;) {
        LadderRung& rung = ladder.years[i];
        const Date begins = needs[i].begins;
        const Date ends = year_end(needs, i);
        const Cents shortfall = rung.uncovered(); // after the coupons of later years' issues
        if (shortfall == 0) {
            continue;
        }
        const Candidate* best = nullptr;
        for (const Candidate& c : offers) {
            if (c.repaid >= begins && c.repaid < ends &&
                (best == nullptr || preferred(c, *best, options.selection))) {
                best = &c;
            }
        }
        if (best == nullptr) {
            rung.gap = true;
            continue;
        }

        // The fewest lots whose payments in the year, each rounded, reach the shortfall. One
        // lot's payments give an estimate that rounding can leave a lot out either way.
        const Tips& tips = best->quote->tips;
        const double ratio = best->value.index_ratio;
        const auto pays = [&](std::int64_t lots) {
            return paid_between(tips, settle, ratio, lots * options.lot, begins, ends);
        };
        std::int64_t lots = std::max<std::int64_t>(shortfall / pays(1), 1);
        while (lots > 1 && pays(lots - 1) >= shortfall) {
            --lots;
        }
        while (pays(lots) < shortfall) {
            ++lots;
        }

        LadderHolding holding{*best->quote, best->value, needs[i].year, lots * options.lot, 0};
        holding.cost =
            to_cents(holding.value.settlement() * static_cast<double>(holding.face) / kPar);
        ladder.cost += holding.cost;
        for (const Payment& p : payments(tips, settle, ratio, holding.face)) {
            if (p.date < needs.front().begins) {
                ladder.before_start += p.coupon;
                continue;
            }
            std::size_t year = 0;
            while (p.date >= year_end(needs, year)) {
                ++year;
            }
            ladder.years[year].coupons += p.coupon;
            ladder.years[year].principal += p.principal;
        }
        ladder.holdings.push_back(std::move(holding));
    }
    std::reverse(ladder.holdings.begin(), ladder.holdings.end());
    for (std::size_t h = 0; h < ladder.holdings.size(); ++h) {
        const int year = ladder.holdings[h].year;
        ladder.years[static_cast<std::size_t>(year - needs.front().year)].holding = h;
    }
    return ladder;
}

} // namespace fit
