#include "fit/core/error.hpp"
#include "fit/portfolio/ladder.hpp"

#include <doctest/doctest.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace fit;

namespace {

// The hand-worked ladder. Settlement is on a coupon date, so no interest has accrued, and the
// reference CPI is 1.25 times every issue's base: 1,000 of face repays 1,250 real dollars.
const Date kSettle(2027, 1, 15);
constexpr double kBaseCpi = 200.0;
constexpr double kSettleCpi = 250.0;

TipsQuote quote(const std::string& id, Date maturity, double coupon_pct, double price) {
    TipsSpec spec;
    spec.id = id;
    spec.maturity = maturity;
    spec.coupon = coupon_pct / 100.0;
    spec.dated = maturity.add_months(-120);
    spec.base_reference_cpi = kBaseCpi;
    return {Tips(spec), price};
}

const std::vector<TipsQuote>& offers() {
    static const std::vector<TipsQuote> quotes{
        quote("A", Date(2028, 1, 15), 1.0, 98.0), quote("B", Date(2029, 1, 15), 2.0, 96.0),
        quote("C", Date(2031, 1, 15), 4.0, 90.0), quote("A-JULY", Date(2027, 7, 15), 1.0, 99.9)};
    return quotes;
}

// Years from 1 February 2027. Nothing on offer is repaid in the third.
std::vector<LadderNeed> needs() {
    return {{1, Date(2027, 2, 1), 1'000'000},
            {2, Date(2028, 2, 1), 1'000'000},
            {3, Date(2029, 2, 1), 500'000},
            {4, Date(2030, 2, 1), 1'000'000}};
}

std::vector<LadderNeed> load_text(const std::string& text, std::optional<Date> start) {
    const std::string path = "test_ladder_needs.csv";
    std::ofstream(path) << text;
    try {
        std::vector<LadderNeed> loaded = load_ladder_needs(path, start);
        std::remove(path.c_str());
        return loaded;
    } catch (...) {
        std::remove(path.c_str());
        throw;
    }
}

} // namespace

TEST_CASE("ladder: a ladder worked by hand") {
    const Ladder ladder = build_ladder(offers(), kSettle, kSettleCpi, needs(), {});
    // Year 4: 1,000 of C pays 1,250 + 50 of coupons, and 10,000 / 1,300 = 7.7, so 8 lots.
    // Year 3: only C's coupons, 8 x 50 = 400.
    // Year 2: 9,600 left; 1,000 of B pays 1,250 + 25, and 9,600 / 1,275 = 7.5, so 8 lots.
    // Year 1: 10,000 - 400 - 200 = 9,400 left; 1,000 of A pays 1,250 + 12.50, so 8 lots. A
    // yields more than A-JULY.
    const struct {
        Cents coupons, principal, uncovered;
    } expected[] = {{70'000, 1'000'000, 0},
                    {60'000, 1'000'000, 0},
                    {40'000, 0, 460'000},
                    {40'000, 1'000'000, 0}};
    REQUIRE(ladder.years.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(ladder.years[i].coupons == expected[i].coupons);
        CHECK(ladder.years[i].principal == expected[i].principal);
        CHECK(ladder.years[i].uncovered() == expected[i].uncovered);
        CHECK(ladder.years[i].gap == (i == 2));
        CHECK(ladder.years[i].holding.has_value() == (i != 2));
    }
    REQUIRE(ladder.holdings.size() == 3);
    const char* ids[] = {"A", "B", "C"};
    const int years[] = {1, 2, 4};
    // 8,000 of face x 1.25 x the price.
    const Cents costs[] = {980'000, 960'000, 900'000};
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(ladder.holdings[i].quote.tips.spec().id == ids[i]);
        CHECK(ladder.holdings[i].year == years[i]);
        CHECK(ladder.holdings[i].face == 8000);
        CHECK(ladder.holdings[i].cost == costs[i]);
    }
    CHECK(ladder.cost == 2'840'000);
    CHECK(ladder.before_start == 0);
}

TEST_CASE("ladder: lots, selection and the start date") {
    // In lots of 100, 1,000 / 130 = 76.9 lots of C: 7,700 of face, one lot fewer is short.
    LadderOptions options;
    options.lot = 100;
    const Ladder fine = build_ladder(offers(), kSettle, kSettleCpi, needs(), options);
    CHECK(fine.holdings.back().face == 7700);
    CHECK(fine.years[3].pays() == 1'001'000);

    options = {};
    options.selection = LadderSelection::Earliest;
    const Ladder early = build_ladder(offers(), kSettle, kSettleCpi, needs(), options);
    CHECK(early.holdings.front().quote.tips.spec().id == "A-JULY");

    // Years from 1 August: the July 2027 coupons, 200 + 100 + 50, come before the first.
    std::vector<LadderNeed> later = needs();
    for (LadderNeed& need : later) {
        need.begins = need.begins.add_months(6);
    }
    const Ladder august = build_ladder(offers(), kSettle, kSettleCpi, later, {});
    REQUIRE(august.holdings.size() == 3);
    CHECK(august.before_start == 35'000);

    // A year whose need the later coupons already meet buys nothing and is no gap.
    std::vector<LadderNeed> light = needs();
    light[2].amount = 40'000;
    const LadderRung met = build_ladder(offers(), kSettle, kSettleCpi, light, {}).years[2];
    CHECK_FALSE(met.gap);
    CHECK(met.uncovered() == 0);
    CHECK_FALSE(met.holding.has_value());

    options.lot = 150;
    CHECK_THROWS_AS(build_ladder(offers(), kSettle, kSettleCpi, needs(), options), Error);
    options.lot = 0;
    CHECK_THROWS_AS(build_ladder(offers(), kSettle, kSettleCpi, needs(), options), Error);
    // The year is over by settlement; an issue on offer has matured.
    const std::vector<LadderNeed> past{{1, Date(2026, 1, 15), 1}};
    CHECK_THROWS_AS(build_ladder(offers(), kSettle, kSettleCpi, past, {}), Error);
    CHECK_THROWS_AS(build_ladder(offers(), Date(2027, 7, 15), kSettleCpi, needs(), {}), Error);
}

TEST_CASE("ladder: a payment belongs to the year in which it is made") {
    // C is due on 15 January 2031 and paid that day. A year that begins on the day has it; one
    // that ends the day before does not.
    const std::vector<LadderNeed> from{{1, Date(2031, 1, 15), 100'000}};
    CHECK(build_ladder(offers(), kSettle, kSettleCpi, from, {}).years[0].principal == 125'000);
    const std::vector<LadderNeed> until{{1, Date(2030, 1, 15), 100'000}};
    CHECK(build_ladder(offers(), kSettle, kSettleCpi, until, {}).years[0].gap);
    // A is due on Saturday 15 January 2028, before a holiday Monday, and paid on Tuesday.
    const std::vector<LadderNeed> tuesday{{1, Date(2028, 1, 18), 100'000}};
    CHECK(build_ladder(offers(), kSettle, kSettleCpi, tuesday, {}).years[0].principal == 125'000);
}

TEST_CASE("ladder: schedules of needs") {
    const std::vector<LadderNeed> plain =
        load_text("year,amount\n1,1000\n2,0\n3,12.34\n", Date(2028, 2, 29));
    REQUIRE(plain.size() == 3);
    CHECK(plain[1].begins == Date(2029, 2, 28));
    CHECK(plain[1].amount == 0);
    CHECK(plain[2].amount == 1234);

    // As portable's `spend floor --format csv` writes it, from the plan year under way.
    const std::vector<LadderNeed> floor =
        load_text("Year,Begins,Need,Income,Gap,Ladder target,Ladder pays,Uncovered\n"
                  "3,2027-12-31,48000.00,18000.00,30000.00,30000.00,24000,6000.00\n"
                  "4,2028-12-31,36000.00,18000.00,18000.00,18000.00,18000,0.00\n",
                  std::nullopt);
    REQUIRE(floor.size() == 2);
    CHECK(floor[0].year == 3);
    CHECK(floor[0].begins == Date(2027, 12, 31));
    CHECK(floor[0].amount == 3'000'000);

    // A plan that starts on 29 February: its years begin on the 28th, then on the 29th again.
    CHECK(load_text("year,begins,amount\n4,2031-02-28,1\n5,2032-02-29,1\n", std::nullopt).size() ==
          2);

    const Date start(2027, 1, 1);
    CHECK_THROWS_AS(load_text("year,amount\n1,1000\n", std::nullopt), Error);
    CHECK_THROWS_AS(load_text("year,begins,amount\n1,2027-01-01,1\n", start), Error);
    CHECK_THROWS_AS(load_text("year,begins,amount\n1,2027-01-01,1\n2,2028-02-01,1\n", std::nullopt),
                    Error);
    for (const char* bad :
         {"year,amount\n", "year\n1\n", "year,amount,ladder target\n1,1,1\n",
          "year,amount\n1,1\n3,1\n", "year,amount\n2,1\n1,1\n", "year,amount\n0,1\n",
          "year,amount\n1,-1\n", "year,amount\n1,0.005\n", "year,amount\n1,\n"}) {
        CAPTURE(bad);
        CHECK_THROWS_AS(load_text(bad, start), Error);
    }
}

TEST_CASE("ladder: the file holds decimal text") {
    const Ladder ladder = build_ladder(offers(), kSettle, kSettleCpi, needs(), {});
    const std::string json =
        ladder_json(ladder, {Date(2027, 1, 14), "issues \"x\".csv", "cpi.csv", "needs.csv"});
    for (const char* part :
         {"\"report\": \"tips_ladder\"", "\"format\": 1,", "\"as_of\": \"2027-01-14\"",
          "\"settle\": \"2027-01-15\"", "\"basis\": \"real\"", "\"ref_cpi\": \"250.00000\"",
          "\"issues\": \"issues \\\"x\\\".csv\"", "\"cost\": \"28400.00\"", "\"coupon_pct\": \"4\"",
          "\"real_price\": \"90\"", "\"index_ratio\": \"1.25000\"", "\"face\": \"8000\"",
          "\"pays\": \"400.00\"", "\"uncovered\": \"4600.00\""}) {
        CAPTURE(part);
        CHECK(json.find(part) != std::string::npos);
    }
}

TEST_CASE("ladder: cents as text") {
    CHECK(cents_text(0) == "0.00");
    CHECK(cents_text(5) == "0.05");
    CHECK(cents_text(123'456'789) == "1234567.89");
    CHECK(cents_text(-105) == "-1.05");
}
