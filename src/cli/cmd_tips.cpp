#include "commands.hpp"
#include "fit/bond/cpi.hpp"
#include "fit/bond/real_curve.hpp"
#include "fit/bond/tips.hpp"
#include "fit/core/error.hpp"
#include "fit/io/csv.hpp"
#include "fit/portfolio/ladder.hpp"

#include <fstream>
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

const std::vector<OptionSpec> kSettlement = {
    {"asof", "DATE", "trade date, to derive the settlement date", "", false},
    {"settle", "DATE", "settlement date (default: as-of plus --settle-days)", "", false},
    {"settle-days", "N", "settlement lag in business days", "1", false}};

const std::vector<OptionSpec> kTerms =
    std::vector<OptionSpec>{{"maturity", "DATE", "maturity date", "", true},
                            {"coupon", "PCT", "annual real coupon rate in percent", "", true}} +
    base_options(true) + kCpi + kSettlement + kCalendar;

// The issues on offer and when they settle, for the commands that take many.
const std::vector<OptionSpec> kIssues =
    std::vector<OptionSpec>{
        {"issues", "FILE",
         "TIPS and their real clean prices CSV (columns: id,maturity,coupon,dated,price and "
         "optionally ref_cpi)",
         "", true}} +
    kCpi + kSettlement + kCalendar;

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

/// `--settle` when given, otherwise `--asof` advanced by `--settle-days` business days.
Date issues_settlement(const Args& args, const Calendar& calendar) {
    if (const auto settle = args.get("settle")) {
        return Date::parse(*settle);
    }
    if (const auto as_of = args.get("asof")) {
        const int days = parse_int(args.require("settle-days"), "--settle-days");
        require(days >= 0, "--settle-days must be non-negative");
        return calendar.advance(Date::parse(*as_of), days);
    }
    throw UsageError("give --settle, or --asof to derive the settlement date");
}

void tips_curve(const Args& args, Report& report) {
    const Calendar calendar = load_calendar(args);
    const Date settle = issues_settlement(args, calendar);
    const ParametricModel model = parse_parametric_model(args.require("fit"));
    const RealCurveFit fit = fit_real_curve(
        settle, load_tips_quotes(args.require("issues"), load_cpi(args.require("cpi")), calendar),
        model, parse_date_or_tenor(args.require("min-maturity"), settle));

    double fitted = 0.0;
    for (const RealCurveIssue& issue : fit.issues) {
        fitted += issue.fitted ? 1.0 : 0.0;
    }
    Table& summary = report.add(Table::key_value("real_curve"));
    summary.add("settle", settle.to_string());
    summary.add("fit", to_string(model));
    summary.add("issues", static_cast<double>(fit.issues.size()), 0);
    summary.add("issues_fitted", fitted, 0);
    add_curve_parameters(summary, *fit.curve);
    summary.add("rmse_bp", fit.rmse * 1e4, 4);
    summary.add("max_abs_error_bp", fit.max_error * 1e4, 4);
    summary.add("fit_iterations", fit.iterations, 0);

    Table& rates = report.add(Table("real_rates"));
    rates.column("tenor").column("date").column("zero_cc_pct", 4).column("zero_sa_pct", 4);
    rates.column("par_sa_pct", 4).column("discount", 6);
    for (const std::string& tenor : split_list(args.require("tenors"))) {
        const Date date = parse_date_or_tenor(tenor, settle);
        require(date > settle, "'" + tenor + "' is not after " + settle.to_string());
        rates.row({tenor, date.to_string(), fit.curve->zero_rate(date) * 100.0,
                   fit.curve->zero_rate_compounded(date, 2) * 100.0,
                   par_rate(*fit.curve, settle, date, 2, DayCount::ActActICMA, calendar) * 100.0,
                   fit.curve->discount(date)});
    }

    Table& issues = report.add(Table("issues"));
    issues.column("id").column("maturity").column("coupon_pct", 3).column("real_price", 5);
    issues.column("real_yield_pct", 4).column("curve_yield_pct", 4).column("error_bp", 2);
    issues.column("fitted");
    for (const RealCurveIssue& i : fit.issues) {
        const TipsSpec& spec = i.quote.tips.spec();
        issues.row({spec.id, spec.maturity.to_string(), spec.coupon * 100.0, i.quote.real_clean,
                    i.market_yield * 100.0, i.curve_yield * 100.0, i.error() * 1e4,
                    std::string(i.fitted ? "yes" : "no")});
    }
}

// Cents as dollars, for the report; the file carries exact text.
double dollars(Cents amount) {
    return static_cast<double>(amount) / 100.0;
}

void write_file(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    out << content;
    out.close();
    require(!out.fail(), "cannot write '" + path + "'");
}

void tips_ladder(const Args& args, Report& report) {
    const auto as_of = args.get("asof");
    const auto file = args.get("write");
    if (file && !as_of) {
        throw UsageError("--write needs --asof, the date the prices are of");
    }
    const Calendar calendar = load_calendar(args);
    const Date settle = issues_settlement(args, calendar);
    const CpiHistory cpi = load_cpi(args.require("cpi"));
    const auto start = args.get("start");
    LadderOptions options;
    options.lot = parse_int(args.require("lot"), "--lot");
    options.selection = parse_ladder_selection(args.require("select"));
    const Ladder ladder = build_ladder(
        load_tips_quotes(args.require("issues"), cpi, calendar), settle, cpi.reference_cpi(settle),
        load_ladder_needs(args.require("needs"),
                          start ? std::optional<Date>(Date::parse(*start)) : std::nullopt),
        options);

    Cents need = 0;
    Cents pays = 0;
    Cents uncovered = 0;
    for (const LadderRung& y : ladder.years) {
        need += y.need.amount;
        pays += y.pays();
        uncovered += y.uncovered();
    }
    Table& summary = report.add(Table::key_value("ladder"));
    summary.add("settle", settle.to_string());
    summary.add("ref_cpi", ladder.reference_cpi, 5);
    summary.add("selection", to_string(options.selection));
    summary.add("issues", static_cast<double>(ladder.holdings.size()), 0);
    summary.add("cost", dollars(ladder.cost), 2, true);
    summary.add("need", dollars(need), 2, true);
    summary.add("pays", dollars(pays), 2, true);
    summary.add("uncovered", dollars(uncovered), 2, true);
    summary.add("paid_before_start", dollars(ladder.before_start), 2, true);

    Table& years = report.add(Table("cash_flows"));
    years.column("year").column("begins").column("need", 2, true).column("coupons", 2, true);
    years.column("principal", 2, true).column("pays", 2, true).column("uncovered", 2, true);
    years.column("issue");
    for (const LadderRung& y : ladder.years) {
        const std::string year = std::to_string(y.need.year);
        years.row({year, y.need.begins.to_string(), dollars(y.need.amount), dollars(y.coupons),
                   dollars(y.principal), dollars(y.pays()), dollars(y.uncovered()),
                   y.holding ? ladder.holdings[*y.holding].quote.tips.spec().id : std::string()});
        if (y.gap) {
            report.warn("no TIPS on offer is repaid in year " + year + ", which begins " +
                        y.need.begins.to_string() + ": " + cents_text(y.uncovered()) + " of " +
                        cents_text(y.need.amount) + " is uncovered");
        }
    }

    Table& issues = report.add(Table("issues"));
    issues.column("id").column("maturity").column("coupon_pct", 3).column("real_price", 5);
    issues.column("real_yield_pct", 4).column("index_ratio", 5).column("face", 0, true);
    issues.column("cost", 2, true).column("year");
    for (const LadderHolding& h : ladder.holdings) {
        const TipsSpec& spec = h.quote.tips.spec();
        issues.row({spec.id, spec.maturity.to_string(), spec.coupon * 100.0, h.quote.real_clean,
                    h.value.real_yield * 100.0, h.value.index_ratio, static_cast<double>(h.face),
                    dollars(h.cost), std::to_string(h.year)});
    }
    if (file) {
        write_file(*file, ladder_json(ladder, {Date::parse(*as_of), args.require("issues"),
                                               args.require("cpi"), args.require("needs")}));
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
        {"tips", "curve", "Fit a real yield curve to TIPS prices; show each issue against it",
         kIssues +
             std::vector<OptionSpec>{
                 {"fit", "MODEL", "nelson-siegel | svensson", "svensson", false},
                 {"min-maturity", "TENOR|DATE",
                  "leave out of the fit issues maturing sooner than this after settlement", "18M",
                  false},
                 {"tenors", "LIST", "tenors at which to report real rates",
                  "2Y,3Y,5Y,7Y,10Y,20Y,30Y", false}},
         "fit tips curve --issues examples/data/tips.csv --cpi examples/data/cpi_u.csv "
         "--asof 2026-12-30",
         tips_curve},
        {"tips", "ladder", "Build a ladder of TIPS to a schedule of real cash flows by year",
         kIssues +
             std::vector<OptionSpec>{
                 {"needs", "FILE",
                  "real cash flow wanted by year CSV (columns: year, amount and optionally "
                  "begins), "
                  "or the output of portable's 'spend floor --format csv'",
                  "", true},
                 {"start", "DATE", "first day of year 1, when the needs file has no begins column",
                  "", false},
                 {"lot", "FACE", "face amounts are multiples of this, itself a multiple of 100",
                  "1000", false},
                 {"select", "RULE",
                  "which issue to buy when several mature in a year: highest-yield | earliest",
                  "highest-yield", false},
                 {"write", "FILE", "also write the ladder as JSON, replacing FILE", "", false}},
         "fit tips ladder --issues examples/data/tips.csv --cpi examples/data/cpi_u.csv "
         "--needs examples/data/ladder_needs.csv --start 2026-12-31 --asof 2026-12-30",
         tips_ladder},
    };
}

} // namespace fit::cli
