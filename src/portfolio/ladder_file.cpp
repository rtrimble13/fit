#include "fit/io/table.hpp"
#include "fit/portfolio/ladder.hpp"
#include "fit/version.hpp"

#include <cstdio>

namespace fit {

namespace {

// Decimal text. Ratios and reference CPIs are five-decimal numbers, and prices and coupons are
// read from decimal text, so these give back the exact values. Accrued interest and yields are
// computed; accrued carries enough places to recompute a cost to the cent.
constexpr int kIndexDecimals = 5;
constexpr int kAccruedDecimals = 10;
constexpr int kYieldDecimals = 6;

std::string shortest(double value) {
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.12g", value);
    return buffer;
}

/// One JSON object, its members one per line.
class Object {
public:
    explicit Object(int indent) : pad_(static_cast<std::size_t>(indent), ' ') {}
    Object& text(const std::string& key, const std::string& value) {
        return raw(key, json_string(value));
    }
    Object& raw(const std::string& key, const std::string& json) {
        body_ += (body_.empty() ? "\n" : ",\n") + pad_ + "  " + json_string(key) + ": " + json;
        return *this;
    }
    std::string close() const { return "{" + body_ + "\n" + pad_ + "}"; }

private:
    std::string pad_;
    std::string body_;
};

std::string array_of(const std::vector<std::string>& items) {
    std::string out = "[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        out += (i == 0 ? "\n    " : ",\n    ") + items[i];
    }
    return out + (items.empty() ? "]" : "\n  ]");
}

} // namespace

std::string ladder_json(const Ladder& ladder, const LadderSource& source) {
    std::vector<std::string> issues;
    for (const LadderHolding& h : ladder.holdings) {
        const TipsSpec& spec = h.quote.tips.spec();
        issues.push_back(
            Object(4)
                .text("id", spec.id)
                .raw("year", std::to_string(h.year))
                .text("maturity", spec.maturity.to_string())
                .text("coupon_pct", shortest(spec.coupon * 100.0))
                .text("dated", spec.dated.to_string())
                .text("base_ref_cpi", format_number(spec.base_reference_cpi, kIndexDecimals))
                .text("index_ratio", format_number(h.value.index_ratio, kIndexDecimals))
                .text("real_price", shortest(h.quote.real_clean))
                .text("real_accrued", format_number(h.value.real_accrued, kAccruedDecimals))
                .text("real_yield_pct", format_number(h.value.real_yield * 100.0, kYieldDecimals))
                .text("face", std::to_string(h.face))
                .text("cost", cents_text(h.cost))
                .close());
    }
    std::vector<std::string> years;
    for (const LadderRung& y : ladder.years) {
        years.push_back(Object(4)
                            .raw("year", std::to_string(y.need.year))
                            .text("begins", y.need.begins.to_string())
                            .text("need", cents_text(y.need.amount))
                            .text("coupons", cents_text(y.coupons))
                            .text("principal", cents_text(y.principal))
                            .text("pays", cents_text(y.pays()))
                            .text("uncovered", cents_text(y.uncovered()))
                            .close());
    }
    return Object(0)
               .text("report", "tips_ladder")
               .raw("format", std::to_string(kLadderFormat))
               .text("fit_version", kVersion)
               .text("as_of", source.as_of.to_string())
               .text("settle", ladder.settle.to_string())
               .text("basis", "real")
               .text("dollars_of", ladder.settle.to_string())
               .text("ref_cpi", format_number(ladder.reference_cpi, kIndexDecimals))
               .text("lot", std::to_string(ladder.options.lot))
               .text("selection", to_string(ladder.options.selection))
               .raw("inputs", Object(2)
                                  .text("issues", source.issues)
                                  .text("cpi", source.cpi)
                                  .text("needs", source.needs)
                                  .close())
               .text("cost", cents_text(ladder.cost))
               .text("paid_before_start", cents_text(ladder.before_start))
               .raw("issues", array_of(issues))
               .raw("cash_flows", array_of(years))
               .close() +
           "\n";
}

} // namespace fit
