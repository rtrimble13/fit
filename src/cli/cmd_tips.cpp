#include "commands.hpp"
#include "fit/bond/cpi.hpp"
#include "fit/bond/tips.hpp"
#include "fit/core/error.hpp"
#include "fit/io/csv.hpp"

#include <limits>

namespace fit::cli {

namespace {

const std::vector<OptionSpec> kCpi = {
    {"cpi", "FILE",
     "CPI-U, not seasonally adjusted, by month (columns: date,CPIAUCNS), as written by "
     "'duk macro obs CPIAUCNS --wide --csv'",
     "", true}};

const std::vector<OptionSpec> kRefCpi = {
    {"ref-cpi", "CPI", "reference CPI on the dated date (default: computed from --cpi)", "",
     false}};

// The dated date is needed to build the bond; an index ratio alone can do with its reference CPI.
std::vector<OptionSpec> base_options(bool required) {
    return std::vector<OptionSpec>{{"dated", "DATE",
                                    "original dated date, from which inflation accrues", "",
                                    required}} +
           kRefCpi;
}

const std::vector<OptionSpec> kCalendar = {
    {"calendar", "NAME", "business-day calendar, as for 'fit bond price'", "us", false},
    {"holidays", "FILE", "extra holidays, one ISO date per line", "", false}};

const std::vector<OptionSpec> kTerms =
    std::vector<OptionSpec>{{"maturity", "DATE", "maturity date", "", true},
                            {"coupon", "PCT", "annual real coupon rate in percent", "", true}} +
    base_options(true) + kCpi +
    std::vector<OptionSpec>{
        {"asof", "DATE", "trade date, to derive the settlement date", "", false},
        {"settle", "DATE", "settlement date (default: as-of plus --settle-days)", "", false},
        {"settle-days", "N", "settlement lag in business days", "1", false}} +
    kCalendar;

double base_reference_cpi(const Args& args, const CpiHistory& cpi) {
    if (const auto given = args.get("ref-cpi")) {
        return parse_double(*given, "--ref-cpi");
    }
    return cpi.reference_cpi(Date::parse(args.require("dated")));
}

Tips make_tips(const Args& args, const CpiHistory& cpi) {
    TipsSpec spec;
    spec.maturity = Date::parse(args.require("maturity"));
    spec.coupon = percent_option(args, "coupon");
    spec.dated = Date::parse(args.require("dated"));
    spec.base_reference_cpi = base_reference_cpi(args, cpi);
    spec.calendar = load_calendar(args);
    spec.settle_days = parse_int(args.require("settle-days"), "--settle-days");
    return Tips(spec);
}

void tips_index(const Args& args, Report& report) {
    const CpiHistory cpi = load_cpi(args.require("cpi"));
    const Date start = Date::parse(args.require("start"));
    const Date end = args.has("end") ? Date::parse(args.require("end")) : start;
    require(start <= end, "--end must not be before --start");
    const bool ratios = args.has("dated") || args.has("ref-cpi");
    const double base = ratios ? base_reference_cpi(args, cpi) : 0.0;

    Table& t = report.add(Table("index"));
    t.column("date").column("ref_cpi", 5);
    if (ratios) {
        t.column("index_ratio", 5);
    }
    for (Date date = start; date <= end; date = date + 1) {
        const double reference = cpi.reference_cpi(date);
        std::vector<Cell> row{date.to_string(), reference};
        if (ratios) {
            row.emplace_back(index_ratio(reference, base));
        }
        t.row(std::move(row));
    }
}

void tips_price(const Args& args, Report& report) {
    if (args.has("price") == args.has("yield")) {
        throw UsageError("give one of --price and --yield");
    }
    const CpiHistory cpi = load_cpi(args.require("cpi"));
    const Tips tips = make_tips(args, cpi);
    const Date settle = settlement_date(args, tips.real());
    const RealYieldConvention convention =
        parse_real_yield_convention(args.require("yield-convention"));
    const TipsValuation v =
        value_tips(tips, settle, make_mark(args, false), cpi.reference_cpi(settle), convention);

    Table& t = report.add(Table::key_value("tips"));
    t.add("settle", v.settle.to_string());
    t.add("ref_cpi", v.reference_cpi, 5);
    t.add("base_ref_cpi", tips.spec().base_reference_cpi, 5);
    t.add("index_ratio", v.index_ratio, 5);
    t.add("real_clean_price", v.real_clean, 6);
    t.add("real_accrued", v.real_accrued, 6);
    t.add("real_yield_pct", v.real_yield * 100.0, 5);
    t.add("yield_convention", to_string(convention));
    t.add("real_modified_duration", v.real_risk.modified_duration, 4);
    t.add("real_convexity", v.real_risk.convexity, 4);
    t.add("adjusted_clean_price", v.adjusted_clean(), 6);
    t.add("adjusted_accrued", v.adjusted_accrued(), 6);
    t.add("settlement_price", v.settlement(), 6);
    t.add("adjusted_dv01", v.real_risk.dv01 * v.index_ratio, 6);
    if (args.has("face")) {
        const double face = parse_double(args.require("face"), "--face");
        t.add("face", face, 2, true);
        t.add("adjusted_principal", face * v.index_ratio, 2, true);
        t.add("settlement_amount", face * v.settlement() / 100.0, 2, true);
    }
}

void tips_cashflow_list(const Args& args, Report& report) {
    const CpiHistory cpi = load_cpi(args.require("cpi"));
    const Tips tips = make_tips(args, cpi);
    const Date settle = settlement_date(args, tips.real());
    const double scale =
        args.has("face") ? parse_double(args.require("face"), "--face") / 100.0 : 1.0;
    const int decimals = args.has("face") ? 2 : 6;
    constexpr double kUnknown = std::numeric_limits<double>::quiet_NaN();

    Table& t = report.add(Table("cashflows"));
    t.column("payment").column("coupon_date");
    t.column("real_coupon", decimals, true).column("real_principal", decimals, true);
    t.column("index_ratio", 5);
    t.column("coupon", decimals, true).column("principal", decimals, true);
    t.column("amount", decimals, true);
    for (const TipsCashflow& f : tips_cashflows(tips, settle, cpi)) {
        const bool known = f.index_ratio.has_value();
        const double coupon = known ? scale * *f.coupon : kUnknown;
        const double principal = known ? scale * *f.principal : kUnknown;
        t.row({f.payment.to_string(), f.coupon_date.to_string(), scale * f.real_coupon,
               scale * f.real_principal, f.index_ratio.value_or(kUnknown), coupon, principal,
               coupon + principal});
    }
}

} // namespace

std::vector<Command> tips_commands() {
    const std::string terms = "--maturity 2036-01-15 --coupon 1.875 --dated 2026-01-15 "
                              "--cpi examples/data/cpi_u.csv";
    const std::vector<OptionSpec> face = {
        {"face", "AMOUNT", "original principal, to report amounts in dollars", "", false}};
    return {
        {"tips", "index",
         "Treasury's daily reference CPI, and a TIPS's index ratio, over a range of dates",
         kCpi +
             std::vector<OptionSpec>{{"start", "DATE", "first date", "", true},
                                     {"end", "DATE", "last date (default: --start)", "", false}} +
             base_options(false),
         "fit tips index --cpi examples/data/cpi_u.csv --dated 2026-01-15 --start 2026-12-01 "
         "--end 2026-12-31",
         tips_index},
        {"tips", "price",
         "Price a TIPS from its real price or real yield; report the settlement amount",
         kTerms +
             std::vector<OptionSpec>{
                 {"price", "PX", "real clean price per 100, before the index ratio", "", false},
                 {"yield", "PCT", "real yield to maturity in percent", "", false},
                 {"yield-convention", "NAME",
                  "part-period discounting: street (compounded) | treasury (simple, as in "
                  "auction results)",
                  "street", false}} +
             face,
         "fit tips price " + terms +
             " --settle 2026-01-30 --yield 1.940 "
             "--yield-convention treasury --face 100000",
         tips_price},
        {"tips", "cashflows",
         "List a TIPS's remaining payments: real, and in dollars once the CPI is known",
         kTerms + face, "fit tips cashflows " + terms + " --settle 2026-01-30", tips_cashflow_list},
    };
}

} // namespace fit::cli
