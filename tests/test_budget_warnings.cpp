// Author: Huy Tran
// Budget warnings: a budget at 80% or more is near its limit, and saving an expense says
// when the budget it counts toward is near its limit or over.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "persistence_test_support.h"

#include <utility>

using persistence_test::FakeDisplay;

namespace {
const QDate kToday = QDate::currentDate();

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Wired() {
        REQUIRE(controller.createBudget("Dining out", "80", kToday.addDays(-10), kToday.addDays(10)));
        controller.setDisplay(&display);
    }

    std::pair<QString, bool> lastMessage() const {
        REQUIRE_FALSE(display.messages.empty());
        return display.messages.back();
    }
};
}  // namespace

TEST_CASE("a budget becomes near its limit at 80% spent") {
    Wired w;
    REQUIRE(w.controller.addExpense("63.99", kToday, "Dining out"));
    BudgetScreen screen = w.controller.screen();
    CHECK_FALSE(screen.activeBudgets.at(0).nearLimit);
    CHECK_FALSE(screen.budgets.at(0).nearLimit);

    REQUIRE(w.controller.addExpense("0.01", kToday, "Dining out"));  // exactly $64.00, 80%
    screen = w.controller.screen();
    CHECK(screen.activeBudgets.at(0).nearLimit);
    CHECK_FALSE(screen.activeBudgets.at(0).overBudget);
    CHECK(screen.budgets.at(0).nearLimit);
}

TEST_CASE("an over-budget budget is over, not near its limit") {
    Wired w;
    REQUIRE(w.controller.addExpense("80.01", kToday, "Dining out"));
    const BudgetScreen screen = w.controller.screen();
    CHECK(screen.activeBudgets.at(0).overBudget);
    CHECK_FALSE(screen.activeBudgets.at(0).nearLimit);
    CHECK(screen.budgets.at(0).overBudget);
    CHECK_FALSE(screen.budgets.at(0).nearLimit);
}

TEST_CASE("an expense well inside its budget is saved without a warning") {
    Wired w;
    REQUIRE(w.controller.addExpense("10", kToday, "Dining out"));
    CHECK(w.lastMessage() == std::make_pair(QStringLiteral("Expense saved."), false));
}

TEST_CASE("an expense that brings its budget near the limit says how much is left") {
    Wired w;
    REQUIRE(w.controller.addExpense("71.15", kToday, "dining out"));
    CHECK(w.lastMessage() ==
          std::make_pair(QStringLiteral("Expense saved. Dining out has used 88% of its budget: "
                                        "$8.85 left."),
                         false));
}

TEST_CASE("an expense that uses up the whole budget is near the limit, not over") {
    Wired w;
    REQUIRE(w.controller.addExpense("80", kToday, "Dining out"));
    CHECK(w.lastMessage() ==
          std::make_pair(QStringLiteral("Expense saved. Dining out has used 100% of its budget: "
                                        "$0.00 left."),
                         false));
}

TEST_CASE("an expense that puts its budget over is saved with an error-style warning") {
    Wired w;
    REQUIRE(w.controller.addExpense("83.15", kToday, "Dining out"));
    CHECK(w.lastMessage() ==
          std::make_pair(QStringLiteral("Expense saved. Dining out is $3.15 over budget."), true));
    CHECK(w.model.expenses().size() == 1);
}

TEST_CASE("an expense outside every budget is saved without a warning") {
    Wired w;
    REQUIRE(w.controller.addExpense("500", kToday, "Groceries"));       // no Groceries budget
    CHECK(w.lastMessage().first == "Expense saved.");
    REQUIRE(w.controller.addExpense("500", kToday.addDays(11), "Dining out"));  // after the end
    CHECK(w.lastMessage().first == "Expense saved.");
    REQUIRE(w.controller.addExpense("500", kToday));                    // uncategorized
    CHECK(w.lastMessage().first == "Expense saved.");
}

TEST_CASE("an expense for a past budget warns about that budget") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.createBudget("Transport", "20", QDate(2026, 1, 1), QDate(2026, 1, 31)));
    REQUIRE(controller.addExpense("25", QDate(2026, 1, 15), "Transport"));
    CHECK(display.messages.back() ==
          std::make_pair(QStringLiteral("Expense saved. Transport is $5.00 over budget."), true));
}
