// Author: Huy Tran
// Each budget row and its details show what that category has spent and what is left,
// counting only expenses in the budget's category and inside its dates.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"

namespace {
const QDate kJan1(2026, 1, 1);
const QDate kJan31(2026, 1, 31);
}  // namespace

TEST_CASE("each budget row shows its category's spending and what is left") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Groceries", "100", kJan1, kJan31));
    REQUIRE(controller.createBudget("Transport", "20", kJan1, kJan31));
    REQUIRE(controller.createBudget("Other", "10", kJan1, kJan31));
    REQUIRE(controller.addExpense("30.255", kJan1, " groceries "));
    REQUIRE(controller.addExpense("5", kJan31, "Groceries"));
    REQUIRE(controller.addExpense("99", kJan31.addDays(1), "Groceries"));  // after the period
    REQUIRE(controller.addExpense("24.50", kJan1, "Transport"));
    REQUIRE(controller.addExpense("7", kJan1));  // uncategorized

    const BudgetScreen screen = controller.screen();
    REQUIRE(screen.budgets.size() == 3);

    const BudgetRow &groceries = screen.budgets.at(0);
    CHECK(groceries.spent == "$35.255");
    CHECK(groceries.balance == "$64.745 left");
    CHECK_FALSE(groceries.overBudget);

    const BudgetRow &transport = screen.budgets.at(1);
    CHECK(transport.spent == "$24.50");
    CHECK(transport.balance == "$4.50 over");
    CHECK(transport.overBudget);

    const BudgetRow &other = screen.budgets.at(2);
    CHECK(other.spent == "$0.00");
    CHECK(other.balance == "$10.00 left");
    CHECK_FALSE(other.overBudget);
}

TEST_CASE("spending exactly the budget leaves nothing and is not over") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Groceries", "40", kJan1, kJan31));
    REQUIRE(controller.addExpense("40.00", kJan1, "Groceries"));

    const BudgetRow row = controller.screen().budgets.at(0);
    CHECK(row.balance == "$0.00 left");
    CHECK_FALSE(row.overBudget);
}

TEST_CASE("a budget's details show spending against the total and the balance") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Dining out", "80", kJan1, kJan31));
    REQUIRE(controller.addExpense("71.15", kJan1, "Dining out"));

    auto details = controller.budgetDetails(0);
    REQUIRE(details.has_value());
    CHECK(details->totalSpent == "$71.15");
    CHECK(details->spending == "$71.15 of $80.00 spent");
    CHECK(details->balance == "$8.85 left");
    CHECK_FALSE(details->overBudget);

    REQUIRE(controller.addExpense("12", kJan31, "Dining out"));
    details = controller.budgetDetails(0);
    REQUIRE(details.has_value());
    CHECK(details->balance == "$3.15 over");
    CHECK(details->overBudget);
}

TEST_CASE("a budget's details show its planned amount per day, like the table") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.createBudget("Groceries", "250", kJan1, kJan31));

    const auto details = controller.budgetDetails(0);
    REQUIRE(details.has_value());
    CHECK(details->plannedPerDay == "$8.06");
    CHECK(details->plannedPerDay == controller.screen().budgets.at(0).perDay);
}
