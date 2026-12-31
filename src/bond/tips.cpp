#include "fit/bond/tips.hpp"

#include "fit/core/error.hpp"
#include "fit/io/csv.hpp"
#include "fit/math/solver.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace fit {

namespace {

constexpr int kFrequency = 2;
constexpr double kPar = 100.0;

// Real yields are searched over the same range as nominal ones.
constexpr double kMinRealYield = -0.5;
constexpr double kMaxRealYield = 10.0;
constexpr double kYieldStep = 0.05;

Bond real_bond(const TipsSpec& spec) {
    BondSpec bond;
    bond.id = spec.id;
    bond.issue = spec.dated;
    bond.maturity = spec.maturity;
    bond.coupon = spec.coupon;
    bond.frequency = kFrequency;
    bond.day_count = DayCount::ActActICMA;
    bond.calendar = spec.calendar;
    bond.settle_days = spec.settle_days;
    return Bond(std::move(bond));
}

std::string name_of(const Tips& tips) {
    return tips.spec().id.empty() ? "TIPS" : "TIPS '" + tips.spec().id + "'";
}

/// The regulation's price, accrued included, at real yield `y`: with r of the s days of the
/// current coupon period remaining,
///   P + A = (C/2 + (C/2) a_n + 100 v^n) / (1 + (r/s)(y/2)),  v = 1 / (1 + y/2).
double treasury_dirty_price(const Bond& bond, Date settle, double y) {
    const std::size_t first = bond.first_cashflow_after(settle);
    const SchedulePeriod& p = bond.periods()[first];
    const double remaining = static_cast<double>(p.ref_end - settle) / (p.ref_end - p.ref_start);
    const double v = 1.0 / (1.0 + y / kFrequency);
    double discount = 1.0;
    double pv = 0.0;
    for (std::size_t i = first; i < bond.cashflows().size(); ++i) {
        pv += bond.cashflows()[i].amount() * discount;
        discount *= v;
    }
    return pv / (1.0 + remaining * y / kFrequency);
}

void require_settle(const Tips& tips, Date settle) {
    require(settle >= tips.spec().dated, name_of(tips) + ": settlement " + settle.to_string() +
                                             " is before the dated date " +
                                             tips.spec().dated.to_string());
}

} // namespace

Tips::Tips(TipsSpec spec) : spec_(std::move(spec)), real_(real_bond(spec_)) {
    static_cast<void>(index_ratio(spec_.base_reference_cpi)); // checks the base
}

double Tips::index_ratio(double reference_cpi) const {
    try {
        return fit::index_ratio(reference_cpi, spec_.base_reference_cpi);
    } catch (const Error& e) {
        throw Error(name_of(*this) + ": " + e.what());
    }
}

RealYieldConvention parse_real_yield_convention(std::string_view text) {
    const std::string t = to_lower(text);
    if (t == "street") {
        return RealYieldConvention::Street;
    }
    if (t == "treasury") {
        return RealYieldConvention::Treasury;
    }
    throw Error("unknown real-yield convention '" + std::string(text) +
                "' (expected street or treasury)");
}

std::string to_string(RealYieldConvention convention) {
    return convention == RealYieldConvention::Street ? "street" : "treasury";
}

double real_price_from_yield(const Tips& tips, Date settle, double real_yield,
                             RealYieldConvention convention) {
    require_settle(tips, settle);
    if (convention == RealYieldConvention::Street) {
        return clean_price_from_yield(tips.real(), settle, real_yield);
    }
    require(real_yield > -kFrequency, "real yield is below -100% per period");
    return treasury_dirty_price(tips.real(), settle, real_yield) - tips.real().accrued(settle);
}

double real_yield_from_price(const Tips& tips, Date settle, double real_clean,
                             RealYieldConvention convention) {
    require_settle(tips, settle);
    require(real_clean > 0.0, "real price must be positive");
    if (convention == RealYieldConvention::Street) {
        return yield_from_clean_price(tips.real(), settle, real_clean);
    }
    const double dirty = real_clean + tips.real().accrued(settle);
    return solve_near(
        [&](double y) { return treasury_dirty_price(tips.real(), settle, y) - dirty; },
        tips.spec().coupon, kYieldStep, kMinRealYield, kMaxRealYield, "real yield");
}

TipsValuation value_tips(const Tips& tips, Date settle, const Mark& mark, double reference_cpi,
                         RealYieldConvention convention) {
    require(mark.kind != Mark::Kind::Curve, "a TIPS is valued from a real price or a real yield");
    TipsValuation v;
    v.settle = settle;
    v.reference_cpi = reference_cpi;
    v.index_ratio = tips.index_ratio(reference_cpi);
    if (mark.kind == Mark::Kind::CleanPrice) {
        v.real_clean = mark.value;
        v.real_yield = real_yield_from_price(tips, settle, mark.value, convention);
    } else {
        v.real_yield = mark.value;
        v.real_clean = real_price_from_yield(tips, settle, mark.value, convention);
    }
    v.real_accrued = tips.real().accrued(settle);
    const double street = convention == RealYieldConvention::Street
                              ? v.real_yield
                              : yield_from_clean_price(tips.real(), settle, v.real_clean);
    v.real_risk = yield_risk(tips.real(), settle, street);
    return v;
}

std::vector<TipsCashflow> tips_cashflows(const Tips& tips, Date settle, const CpiHistory& cpi) {
    require_settle(tips, settle);
    std::vector<TipsCashflow> out;
    const std::vector<Cashflow>& flows = tips.real().cashflows();
    for (std::size_t i = tips.real().first_cashflow_after(settle); i < flows.size(); ++i) {
        TipsCashflow f;
        f.payment = flows[i].payment;
        f.coupon_date = flows[i].accrual_end;
        f.real_coupon = flows[i].coupon;
        f.real_principal = flows[i].principal;
        if (cpi.covers(f.coupon_date)) {
            const double ratio = tips.index_ratio(cpi.reference_cpi(f.coupon_date));
            f.index_ratio = ratio;
            f.coupon = f.real_coupon * ratio;
            // The larger of the adjusted principal and par is paid (31 CFR 356.30(b)).
            f.principal = f.real_principal > 0.0 ? kPar * std::max(ratio, 1.0) : 0.0;
        }
        out.push_back(f);
    }
    return out;
}

std::vector<TipsQuote> load_tips_quotes(const std::string& path, const CpiHistory& cpi,
                                        const Calendar& calendar) {
    const CsvTable csv = CsvTable::read(path);
    csv.require_columns_in({"id", "maturity", "coupon", "dated", "ref_cpi", "price"});
    std::vector<TipsQuote> quotes;
    std::set<std::string> ids;
    for (std::size_t i = 0; i < csv.size(); ++i) {
        try {
            TipsSpec spec;
            spec.id = csv.at(i, "id");
            require(ids.insert(spec.id).second, "issue '" + spec.id + "' is listed twice");
            spec.maturity = Date::parse(csv.at(i, "maturity"));
            spec.coupon = parse_double(csv.at(i, "coupon"), "coupon") / 100.0;
            spec.dated = Date::parse(csv.at(i, "dated"));
            const auto base = csv.get(i, "ref_cpi");
            spec.base_reference_cpi =
                base ? parse_double(*base, "ref_cpi") : cpi.reference_cpi(spec.dated);
            spec.calendar = calendar;
            const double price = parse_double(csv.at(i, "price"), "price");
            require(price > 0.0, "price must be positive");
            quotes.push_back({Tips(std::move(spec)), price});
        } catch (const Error& e) {
            throw Error(csv.where(i) + ": " + e.what());
        }
    }
    require(!quotes.empty(), path + ": no issues");
    return quotes;
}

} // namespace fit
