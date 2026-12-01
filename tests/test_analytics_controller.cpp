#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "persistence_test_support.h"

namespace {
const QDate today(2026, 11, 15);
}

TEST_CASE("the monthly trend displays the exact dollar change and comparable dates") {
    BudgetModel model;
    REQUIRE(model.addExpense("105", QDate(2026, 10, 15)));
    REQUIRE(model.addExpense("10", QDate(2026, 10, 31)));
    REQUIRE(model.addExpense("84", today));
    BudgetController controller(model, [] { return today; });

    const auto month = controller.screen().analytics.months.back();
    CHECK(month.period == "Nov 1–15, 2026");
    CHECK(month.total == "$84.00");
    CHECK(month.comparison == "$21.00 less than Oct 1–15, 2026 ($105.00).");
}

TEST_CASE("a recorded zero provides a dollar baseline while missing data is identified") {
    BudgetModel model;
    BudgetController controller(model, [] { return today; });
    CHECK(controller.screen().analytics.months.back().comparison.contains("No expenses recorded"));
    REQUIRE(model.addExpense("0", today.addMonths(-1)));
    CHECK(controller.screen().analytics.months.back().comparison.contains("Same spending"));
    REQUIRE(model.addExpense("0.003", today));
    CHECK(controller.screen().analytics.months.back().comparison.startsWith("$0.003 more"));
}

TEST_CASE("monthly bars retain their relative sizes below floating point range") {
    BudgetModel model;
    const QString leadingZeros = QStringLiteral("0.") + QString(400, QLatin1Char('0'));
    REQUIRE(model.addExpense(leadingZeros + "2", today.addMonths(-1)));
    REQUIRE(model.addExpense(leadingZeros + "1", today));
    BudgetController controller(model, [] { return today; });
    const auto months = controller.screen().analytics.months;
    CHECK(months.at(4).barValue == 1000);
    CHECK(months.at(5).barValue == 500);
    CHECK(months.at(5).total == QStringLiteral("$") + leadingZeros + "1");
}

TEST_CASE("monthly breakdown keeps missing categories distinct from a category named Uncategorized") {
    BudgetModel model;
    REQUIRE(model.addExpense("3", today, "Uncategorized"));
    REQUIRE(model.addExpense("1", today));
    REQUIRE(model.addExpense("4", today, "Uncategorized (named category)"));
    BudgetController controller(model, [] { return today; });
    const auto categories = controller.screen().analytics.months.back().categories;
    REQUIRE(categories.size() == 3);
    CHECK(categories.at(0).category == "Uncategorized (named category)");
    CHECK_FALSE(categories.at(0).unassigned);
    CHECK(categories.at(1).category == "Uncategorized");
    CHECK_FALSE(categories.at(1).unassigned);
    CHECK(categories.at(1).barValue == 375);
    CHECK(categories.at(2).category == "Uncategorized");
    CHECK(categories.at(2).unassigned);
    CHECK(categories.at(2).barValue == 125);
}

TEST_CASE("active budget progress spans months and separates today's spending from the allowance") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 12000, QDate(2026, 10, 20), QDate(2026, 11, 19)}));
    REQUIRE(model.addBudget({"Books", 500, today.addDays(1), today.addDays(8)}));
    REQUIRE(model.addBudget({"Rent", 700, today.addDays(-8), today.addDays(-1)}));
    REQUIRE(model.addExpense("5", QDate(2026, 10, 19), "Food"));
    REQUIRE(model.addExpense("82.995", QDate(2026, 10, 31), "Food"));
    REQUIRE(model.addExpense("7.005", today, " food "));
    REQUIRE(model.addExpense("15", today.addDays(1), "Food"));
    BudgetController controller(model, [] { return today; });
    const auto screen = controller.screen();
    REQUIRE(screen.analytics.budgets.size() == 1);
    const auto budget = screen.analytics.budgets.front();
    CHECK(budget.spent == "$90.00");
    CHECK(budget.spentToday == "$7.005");
    CHECK(budget.remaining == "$30.00");
    CHECK(budget.dailyAllowance == "$6.00/day");
    CHECK(budget.barValue == 750);
    CHECK(screen.analytics.months.back().total == "$7.005");
    // Home already reports every saved expense in the period, including tomorrow's.
    REQUIRE(screen.activeBudgets.size() == 1);
    CHECK(screen.activeBudgets.front().spending == "$105.00 of $120.00 spent");
    CHECK(screen.dailyAllowance == "$3.00/day");
    CHECK(screen.weeklySpending.total == "$95.00");
}

TEST_CASE("editing the budget category updates its analytics while keeping historical expenses") {
    BudgetModel model;
    BudgetController controller(model, [] { return today; });
    persistence_test::FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.createBudget("Food", "20", today, today));
    REQUIRE(controller.addExpense("3.005", today, "Food"));
    REQUIRE(controller.updateBudget(0, "Books", "30", today, today.addDays(1)));

    const auto &analytics = display.screens.back().analytics;
    REQUIRE(analytics.budgets.size() == 1);
    const auto &row = analytics.budgets.front();
    CHECK(row.category == "Books");
    CHECK(row.spentToday == "$0.00");
    CHECK(row.remaining == "$30.00");
    CHECK(row.dailyAllowance == "$15.00/day");
    CHECK(analytics.months.back().total == "$3.005");
}

TEST_CASE("a terminating fractional-cent daily allowance is displayed in full") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 1, today, today.addDays(1)}));
    REQUIRE(model.addExpense("0.009", today, "Food"));
    BudgetController controller(model, [] { return today; });
    const auto row = controller.screen().analytics.budgets.front();
    CHECK(row.remaining == "$0.001");
    CHECK(row.dailyAllowance == "$0.0005/day");
}

TEST_CASE("a repeating daily allowance shows a conservative estimate and its exact ratio") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 2000, today, today.addDays(2)}));
    BudgetController controller(model, [] { return today; });
    const auto row = controller.screen().analytics.budgets.front();
    CHECK(row.dailyAllowance == "≈ $6.66/day");
    CHECK(row.detail.contains("$20.00 ÷ 3 days"));
    CHECK(model.remainingBudgetCents() == 2000);
}

TEST_CASE("a date change refreshes analytics and preserves a pending expense deletion") {
    BudgetModel model;
    QDate date = today;
    BudgetController controller(model, [&date] { return date; });
    persistence_test::FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.addExpense("3.45", today.addDays(1)));
    REQUIRE(controller.requestDeleteExpense(0));
    const auto screenCount = display.screens.size();
    controller.refreshDailyAllowances();
    CHECK(display.screens.size() == screenCount);
    date = date.addDays(1);
    controller.refreshDailyAllowances();
    CHECK(display.screens.size() == screenCount + 1);
    CHECK(display.screens.back().analytics.months.back().total == "$3.45");
    CHECK(display.screens.back().weeklySpending.total == "$3.45");
    REQUIRE(controller.resolveDelete(DeleteChoice::Delete));
    CHECK(display.screens.back().analytics.months.back().total == "$0.00");
}

TEST_CASE("spending above a zero allocation fills the budget bar and retains the exact deficit") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 0, today, today}));
    BudgetController controller(model, [] { return today; });
    CHECK(controller.screen().analytics.budgets.front().barValue == 0);
    REQUIRE(model.addExpense("0.004", today, "Food"));
    const auto row = controller.screen().analytics.budgets.front();
    CHECK(row.remaining == "-$0.004");
    CHECK(row.dailyAllowance == "Over budget");
    CHECK(row.barValue == 1000);
}

TEST_CASE("legacy budget overlaps leave progress unavailable and count each expense once in analytics") {
    BudgetModel model;
    REQUIRE(model.restoreBudget({"Food", 1000, today.addDays(-1), today.addDays(1)}));
    REQUIRE(model.restoreBudget({"Food", 2000, today, today.addDays(2)}));
    REQUIRE(model.addExpense("5", today, "Food"));
    BudgetController controller(model, [] { return today; });
    const auto screen = controller.screen().analytics;
    REQUIRE(screen.budgets.size() == 2);
    for (const auto &row : screen.budgets) {
        CHECK(row.dailyAllowance == "Overlapping budgets");
        CHECK(row.barValue == -1);
        CHECK(row.spent == "—");
    }
    CHECK(screen.months.back().total == "$5.00");
}

TEST_CASE("loading an older database shows its expenses and confirmed deletion updates the report") {
    persistence_test::TempDir files;
    REQUIRE(persistence_test::writeRawDatabase(files.path(), 1, {}));
    BudgetStore store(files.path());
    BudgetModel model;
    BudgetController controller(model, [] { return QDate(2026, 1, 10); });
    persistence_test::FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());
    const auto loaded = display.screens.back().analytics.months.back();
    CHECK(loaded.total == "$12.50");
    REQUIRE(loaded.categories.size() == 1);
    CHECK(loaded.categories.front().category == "Uncategorized");
    REQUIRE(controller.requestDeleteExpense(0));
    REQUIRE(controller.resolveDelete(DeleteChoice::Delete));
    CHECK(display.screens.back().analytics.months.back().expenseCount == 0);
    CHECK(display.screens.back().analytics.months.back().total == "$0.00");
}
