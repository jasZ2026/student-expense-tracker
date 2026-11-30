// Author: Huy Tran
// Editing a whole budget: the form starts from the budget's saved values, and an update
// can change its category, amount, and dates under the same rules as adding one.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "persistence_test_support.h"

#include <vector>

using persistence_test::FakeDisplay;

namespace {
const QDate kJan1(2026, 1, 1);
const QDate kJan31(2026, 1, 31);
const QDate kFeb1(2026, 2, 1);
const QDate kFeb28(2026, 2, 28);

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Wired() {
        REQUIRE(controller.createBudget("Groceries", "120.5", kJan1, kJan31));
        REQUIRE(controller.createBudget("Transport", "40", kJan1, kJan31));
        controller.setDisplay(&display);
        display.events.clear();
        display.messages.clear();
    }

    void checkUnchanged() {
        REQUIRE(model.budgets().size() == 2);
        CHECK(model.budgets().at(0).category == "Groceries");
        CHECK(model.budgets().at(0).amountCents == 12050);
        CHECK(model.budgets().at(0).startDate == kJan1);
        CHECK(model.budgets().at(0).endDate == kJan31);
        CHECK(model.budgets().at(1).category == "Transport");
    }

    void checkRejected(bool returned, const QString &message) {
        CHECK_FALSE(returned);
        CHECK(display.events == std::vector<char>{'M'});
        REQUIRE(display.messages.size() == 1);
        CHECK(display.messages.at(0).first == message);
        CHECK(display.messages.at(0).second == true);
        checkUnchanged();
    }
};
}  // namespace

TEST_CASE("the editing form starts from the budget's saved values") {
    Wired w;
    const auto form = w.controller.budgetForm(0);
    REQUIRE(form.has_value());
    CHECK(form->category == "Groceries");
    CHECK(form->amount == "120.50");
    CHECK(form->startDate == kJan1);
    CHECK(form->endDate == kJan31);

    REQUIRE(w.controller.budgetForm(1).has_value());
    CHECK(w.controller.budgetForm(1)->amount == "40.00");
}

TEST_CASE("the form amount can be typed back unchanged") {
    Wired w;
    REQUIRE(w.controller.createBudget("Other", "0.07", kJan1, kJan31));
    const auto form = w.controller.budgetForm(2);
    REQUIRE(form.has_value());
    CHECK(form->amount == "0.07");
    CHECK(BudgetModel::parseBudgetAmount(form->amount) == 7);
}

TEST_CASE("there is no editing form for a row that is not shown") {
    Wired w;
    CHECK_FALSE(w.controller.budgetForm(-1).has_value());
    CHECK_FALSE(w.controller.budgetForm(2).has_value());
}

TEST_CASE("an update changes the category, amount, and dates together") {
    Wired w;
    CHECK(w.controller.updateBudget(0, "Dining out", "75", kFeb1, kFeb28));

    const Budget &budget = w.model.budgets().at(0);
    CHECK(budget.category == "Dining out");
    CHECK(budget.amountCents == 7500);
    CHECK(budget.startDate == kFeb1);
    CHECK(budget.endDate == kFeb28);
    CHECK(w.model.budgets().at(1).category == "Transport");

    CHECK(w.display.events == std::vector<char>{'S', 'M'});
    CHECK(w.display.messages.at(0).first == "Budget updated.");
    CHECK(w.display.messages.at(0).second == false);
    const BudgetScreen &screen = w.display.screens.back();
    CHECK(screen.budgets.at(0).category == "Dining out");
    CHECK(screen.budgets.at(0).total == "$75.00");
    CHECK(screen.totalBudget == "$115.00");
}

TEST_CASE("an update can keep the same category and only move the end date") {
    Wired w;
    CHECK(w.controller.updateBudget(0, "Groceries", "120.50", kJan1, kFeb28));
    CHECK(w.model.budgets().at(0).endDate == kFeb28);
    CHECK(w.model.budgets().at(0).amountCents == 12050);
}

TEST_CASE("an update into another budget's category and dates is rejected") {
    Wired w;
    w.checkRejected(w.controller.updateBudget(0, " transport ", "50", kJan1, kJan31),
                    "A budget for this category already covers some of those dates.");
}

TEST_CASE("an update with an end date before the start date is rejected") {
    Wired w;
    w.checkRejected(w.controller.updateBudget(0, "Groceries", "50", kJan31, kJan1),
                    "End date cannot be before start date.");
}

TEST_CASE("an update with a bad amount is rejected before anything else") {
    Wired w;
    w.checkRejected(w.controller.updateBudget(0, "", "abc", QDate(), QDate()),
                    "Enter a decimal dollar amount such as 12.99.");
}

TEST_CASE("an update with no budget selected is rejected") {
    Wired w;
    w.checkRejected(w.controller.updateBudget(-1, "Groceries", "50", kJan1, kJan31),
                    "Choose a budget to update.");
    w.display.events.clear();
    w.display.messages.clear();
    w.checkRejected(w.controller.updateBudget(2, "Groceries", "50", kJan1, kJan31),
                    "Choose a budget to update.");
}

TEST_CASE("an updated budget is saved and loads back") {
    persistence_test::TempDir dir;
    {
        BudgetStore store(dir.path());
        BudgetModel model;
        BudgetController controller(model);
        controller.setStore(&store);
        REQUIRE(controller.loadSaved());
        REQUIRE(controller.createBudget("Groceries", "100", kJan1, kJan31));
        REQUIRE(controller.updateBudget(0, "Dining out", "60", kFeb1, kFeb28));
    }
    const BudgetModel reopened = persistence_test::reopen(dir.path());
    REQUIRE(reopened.budgets().size() == 1);
    CHECK(reopened.budgets().at(0).category == "Dining out");
    CHECK(reopened.budgets().at(0).amountCents == 6000);
    CHECK(reopened.budgets().at(0).startDate == kFeb1);
    CHECK(reopened.budgets().at(0).endDate == kFeb28);
}
