#include "doctest.h"

#include "SpendingAnalytics.h"

namespace {
const QDate november15(2026, 11, 15);
}

TEST_CASE("analytics groups exact expense amounts across a month boundary") {
    BudgetModel model;
    REQUIRE(model.addExpense("12.505", QDate(2026, 10, 31), "Food"));
    REQUIRE(model.addExpense("4.25", QDate(2026, 11, 1), "Food"));
    REQUIRE(model.addExpense("1.50", QDate(2026, 11, 1), "Transit"));

    const auto report = spendingAnalytics(model.expenses(), november15);
    REQUIRE(report.months.size() == 6);
    CHECK(report.months.at(4).total.toDollarsString() == "12.505");
    CHECK(report.months.at(5).total == 575);
    CHECK(report.months.at(5).expenseCount == 2);
}

TEST_CASE("empty analytics includes six consecutive calendar months across a new year") {
    const QDate today(2026, 2, 1);
    const auto report = spendingAnalytics({}, today);
    REQUIRE(report.months.size() == 6);
    for (int i = 0; i < 6; ++i) {
        const auto &month = report.months.at(i);
        CHECK(month.start == QDate(2025, 9, 1).addMonths(i));
        CHECK(month.total == 0);
        CHECK(month.expenseCount == 0);
        CHECK(month.categories.isEmpty());
    }
    CHECK(report.months.back().end == today);
    CHECK(report.months.back().comparisonEnd == QDate(2026, 1, 1));
    CHECK(report.spentTodayByCategory.isEmpty());
}

TEST_CASE("a month-to-date comparison stops at the same day in the prior month") {
    BudgetModel model;
    REQUIRE(model.addExpense("1.001", QDate(2026, 10, 15)));
    REQUIRE(model.addExpense("25", QDate(2026, 10, 16)));
    REQUIRE(model.addExpense("7", november15));
    const auto report = spendingAnalytics(model.expenses(), november15);
    const auto &current = report.months.back();
    CHECK(current.comparisonStart == QDate(2026, 10, 1));
    CHECK(current.comparisonEnd == QDate(2026, 10, 15));
    CHECK(current.comparisonTotal.toDollarsString() == "1.001");
    CHECK(current.comparisonCount == 1);
    CHECK(report.months.at(4).total.toDollarsString() == "26.001");
}

TEST_CASE("a short prior month clips the comparison at its last day even in leap years") {
    BudgetModel model;
    REQUIRE(model.addExpense("3", QDate(2024, 2, 29)));

    const auto report = spendingAnalytics(model.expenses(), QDate(2024, 3, 30));
    const auto &current = report.months.back();
    CHECK(current.comparisonEnd == QDate(2024, 2, 29));
    CHECK(current.comparisonTotal == 300);
}

TEST_CASE("a completed month compares with the entire prior month even when longer") {
    BudgetModel model;
    REQUIRE(model.addExpense("5", QDate(2026, 3, 31)));
    const auto report = spendingAnalytics(model.expenses(), QDate(2026, 5, 3));
    const auto &april = report.months.at(4);
    CHECK(april.start == QDate(2026, 4, 1));
    CHECK(april.end == QDate(2026, 4, 30));
    CHECK(april.comparisonEnd == QDate(2026, 3, 31));
    CHECK(april.comparisonTotal == 500);
}

TEST_CASE("the oldest visible month uses one extra month of history for its trend") {
    BudgetModel model;
    REQUIRE(model.addExpense("50", QDate(2026, 4, 30)));
    REQUIRE(model.addExpense("2", QDate(2026, 5, 1)));
    REQUIRE(model.addExpense("3", QDate(2026, 5, 31)));
    REQUIRE(model.addExpense("9", QDate(2026, 6, 1)));
    const auto report = spendingAnalytics(model.expenses(), november15);
    const auto &june = report.months.front();
    CHECK(june.start == QDate(2026, 6, 1));
    CHECK(june.total == 900);
    CHECK(june.comparisonTotal == 500);
    CHECK(june.comparisonCount == 2);
}

TEST_CASE("future expenses stay out of analytics until their recorded date") {
    BudgetModel model;
    REQUIRE(model.addExpense("6", november15.addDays(1), "Food"));
    const auto before = spendingAnalytics(model.expenses(), november15);
    CHECK(before.months.back().expenseCount == 0);
    CHECK(before.months.back().categories.isEmpty());
    CHECK(before.spentTodayByCategory.isEmpty());
    const auto after = spendingAnalytics(model.expenses(), november15.addDays(1));
    CHECK(after.months.back().total == 600);
    CHECK(after.spentTodayByCategory.value("food") == 600);
}

TEST_CASE("monthly category totals merge spelling variants and sort ties by name") {
    BudgetModel model;
    REQUIRE(model.addExpense("4.002", november15, " food "));
    REQUIRE(model.addExpense("1.002", november15, "Food"));
    REQUIRE(model.addExpense("2", november15, "Transit"));
    REQUIRE(model.addExpense("2", november15, "books"));
    REQUIRE(model.addExpense("1", november15));
    const auto report = spendingAnalytics(model.expenses(), november15);
    const auto &month = report.months.back();
    REQUIRE(month.categories.size() == 4);
    CHECK(month.categories.at(0).category == "Food");
    CHECK(month.categories.at(0).total.toDollarsString() == "5.004");
    CHECK(month.categories.at(1).category == "books");
    CHECK(month.categories.at(2).category == "Transit");
    CHECK(month.categories.at(3).category.isEmpty());
    DecimalCents sum;
    for (const auto &category : month.categories) sum = sum + category.total;
    CHECK(sum == month.total);
}

TEST_CASE("today's category spending includes only transactions recorded on that date") {
    BudgetModel model;
    REQUIRE(model.addExpense("3", november15.addDays(-1), "Food"));
    REQUIRE(model.addExpense("0.004", november15, "food"));
    REQUIRE(model.addExpense("0.005", november15, "Food"));
    REQUIRE(model.addExpense("7", november15));
    const auto report = spendingAnalytics(model.expenses(), november15);
    REQUIRE(report.spentTodayByCategory.size() == 2);
    CHECK(report.spentTodayByCategory.value("food").toDollarsString() == "0.009");
    CHECK(report.spentTodayByCategory.value(QString()) == 700);
}

TEST_CASE("analytics distinguishes a recorded zero from an empty month") {
    BudgetModel model;
    REQUIRE(model.addExpense("0", QDate(2026, 10, 1), "Supplies"));
    const auto report = spendingAnalytics(model.expenses(), november15);
    CHECK(report.months.at(3).expenseCount == 0);
    CHECK(report.months.at(4).total == 0);
    CHECK(report.months.at(4).expenseCount == 1);
    CHECK(report.months.back().comparisonCount == 1);
    CHECK(report.months.back().comparisonTotal == 0);
}

TEST_CASE("a missing report date yields no analytics periods") {
    CHECK(spendingAnalytics({}, QDate()).months.isEmpty());
}
