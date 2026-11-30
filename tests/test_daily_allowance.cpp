// Author: Huy Tran
// The daily allowance spreads what is left of an active budget over the days left,
// today and the last day included, rounded down so following it never overspends.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"

namespace {
const QDate kToday = QDate::currentDate();

const ActiveBudgetRow &activeRow(const BudgetScreen &screen, const QString &category) {
    for (const ActiveBudgetRow &row : screen.activeBudgets) {
        if (row.category == category) return row;
    }
    FAIL("no active budget for " << category.toStdString());
    return screen.activeBudgets.front();
}
}  // namespace

TEST_CASE("the allowance spreads what is left over the days left, today included") {
    BudgetModel model;
    BudgetController controller(model);
    // Started a week ago, so the days already gone do not count; 5 days are left.
    REQUIRE(controller.createBudget("Groceries", "100", kToday.addDays(-7), kToday.addDays(4)));
    REQUIRE(controller.addExpense("18.125", kToday.addDays(-2), "Groceries"));

    // $81.875 over 5 days is $16.375; rounded down to $16.37.
    CHECK(activeRow(controller.screen(), "Groceries").dailyAllowance == "$16.37/day");
}

TEST_CASE("on a budget's last day the whole balance is the allowance") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Transport", "50", kToday.addDays(-3), kToday));
    REQUIRE(controller.addExpense("41.15", kToday, "Transport"));

    CHECK(activeRow(controller.screen(), "Transport").dailyAllowance == "$8.85/day");
}

TEST_CASE("fractions of a cent are rounded down, never up") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Other", "1", kToday, kToday.addDays(2)));

    // 100 cents over 3 days is 33.33... cents.
    CHECK(activeRow(controller.screen(), "Other").dailyAllowance == "$0.33/day");
}

TEST_CASE("a budget that is used up or over allows nothing more per day") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Dining out", "20", kToday, kToday.addDays(9)));
    REQUIRE(controller.createBudget("Groceries", "20", kToday, kToday.addDays(9)));
    REQUIRE(controller.addExpense("20", kToday, "Dining out"));
    REQUIRE(controller.addExpense("25.50", kToday, "Groceries"));

    const BudgetScreen screen = controller.screen();
    CHECK(activeRow(screen, "Dining out").dailyAllowance == "$0.00/day");
    CHECK(activeRow(screen, "Groceries").dailyAllowance == "$0.00/day");
    CHECK(screen.dailyAllowance == "$0.00/day");
}

TEST_CASE("Home adds up the active budgets' allowances and leaves out the rest") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Groceries", "50", kToday, kToday.addDays(4)));   // $10.00
    REQUIRE(controller.createBudget("Transport", "9", kToday, kToday.addDays(2)));    // $3.00
    REQUIRE(controller.createBudget("Dining out", "5", kToday, kToday.addDays(9)));   // over
    REQUIRE(controller.createBudget("Meal plan", "900", kToday.addDays(1), kToday.addDays(30)));
    REQUIRE(controller.createBudget("Other", "70", kToday.addDays(-30), kToday.addDays(-1)));
    REQUIRE(controller.addExpense("6", kToday, "Dining out"));

    const BudgetScreen screen = controller.screen();
    CHECK(screen.activeBudgets.size() == 3);
    CHECK(screen.dailyAllowance == "$13.00/day");
}

TEST_CASE("with no active budget there is no overall allowance") {
    BudgetModel model;
    BudgetController controller(model);
    CHECK(controller.screen().dailyAllowance.isEmpty());

    REQUIRE(controller.createBudget("Meal plan", "900", kToday.addDays(1), kToday.addDays(30)));
    CHECK(controller.screen().dailyAllowance.isEmpty());
}
