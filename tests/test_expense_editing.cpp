#include "BudgetController.h"
#include "persistence_test_support.h"

namespace {
const QDate jan1(2026, 1, 1);
const QDate feb1(2026, 2, 1);
}

TEST_CASE("editing a history row moves exact spending between periods and categories") {
    BudgetModel model;
    BudgetController controller(model);
    persistence_test::FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.createBudget("Groceries", "40", jan1, jan1.addDays(30)));
    REQUIRE(controller.createBudget("Transport", "10", feb1, feb1.addDays(27)));
    const QStringList tags{"Lunch", "On campus"};
    REQUIRE(controller.addExpense("2.345", jan1, "Groceries", tags));
    REQUIRE(controller.addExpense("3", jan1, "Groceries"));
    REQUIRE(controller.addExpense("1", feb1, "Transport"));

    // Same-date rows are newest entry first. The last history row is model index zero.
    const auto form = controller.expenseForm(2);
    REQUIRE(form.has_value());
    CHECK(form->amount == "2.345");
    CHECK(form->date == jan1);
    CHECK(form->category == "Groceries");
    REQUIRE(controller.updateExpense(2, "9.005", feb1.addDays(1), " Transport "));

    REQUIRE(model.expenses().size() == 3);
    CHECK(model.expenses()[0].amountCents.toDollarsString() == "9.005");
    CHECK(model.expenses()[0].category == "Transport");
    CHECK(model.expenses()[1].amountCents == 300);
    const auto &screen = display.screens.back();
    CHECK(screen.totalSpending == "$13.005");
    CHECK(screen.remaining == "$36.995");
    CHECK(screen.expenses.first().amount == "$9.005");
    CHECK(screen.expenses.first().tags == tags);
    CHECK(screen.budgets[0].spent == "$3.00");
    CHECK(screen.budgets[1].balance == "$0.005 over");
    CHECK(controller.budgetDetails(0)->expenses.size() == 1);
    CHECK(controller.budgetDetails(1)->expenses.size() == 2);
    CHECK(display.messages.back().first == "Expense updated. Transport is $0.005 over budget.");
}

TEST_CASE("invalid expense edits leave the original record and exact total intact") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(controller.addExpense("7.00001", jan1, "Other"));
    CHECK_FALSE(controller.expenseForm(-1));
    CHECK_FALSE(controller.expenseForm(1));
    CHECK_FALSE(controller.updateExpense(-1, "6", feb1, "Transport"));
    CHECK_FALSE(controller.updateExpense(1, "6", feb1, "Transport"));
    CHECK_FALSE(controller.updateExpense(0, "", feb1, "Transport"));
    CHECK_FALSE(controller.updateExpense(0, "oops", feb1, "Transport"));
    CHECK_FALSE(controller.updateExpense(0, "-1", feb1, "Transport"));
    CHECK_FALSE(controller.updateExpense(0, "0", QDate(), "Transport"));
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.totalSpendingCents().toDollarsString() == "7.00001");
    const auto expense = controller.expenseForm(0);
    REQUIRE(expense);
    CHECK(expense->amount == "7.00001");
    CHECK(expense->date == jan1);
    CHECK(expense->category == "Other");
}

TEST_CASE("the expense being edited is excluded when checking the spending limit") {
    BudgetModel model;
    REQUIRE(model.addExpense("92233720368547758.06", jan1, "Food"));
    REQUIRE(model.addExpense("0.01", jan1, "Other"));
    REQUIRE(model.replaceExpense(0, "92233720368547758.06", feb1, "Rent"));
    QString error;
    CHECK_FALSE(model.replaceExpense(0, "92233720368547758.061", feb1, "Rent", &error));
    CHECK(error == "Total spending is too large.");
    CHECK(model.totalSpendingCents().toDollarsString() == "92233720368547758.07");
    REQUIRE(model.replaceExpense(0, "0", feb1, "Rent"));
    CHECK(model.totalSpendingCents() == 1);
}

TEST_CASE("an edited legacy expense stays uncategorized and reloads exactly once") {
    persistence_test::TempDir dir;
    REQUIRE(persistence_test::writeRawDatabase(dir.path(), 1, {}));
    {
        BudgetStore store(dir.path());
        BudgetModel model;
        BudgetController controller(model);
        controller.setStore(&store);
        REQUIRE(controller.loadSaved());
        const auto form = controller.expenseForm(0);
        REQUIRE(form);
        CHECK(form->category.isEmpty());
        REQUIRE(controller.updateExpense(0, "12.34500001", feb1, form->category));
    }
    const auto reopened = persistence_test::reopen(dir.path());
    REQUIRE(reopened.expenses().size() == 1);
    CHECK(reopened.expenses()[0].date == feb1);
    CHECK(reopened.expenses()[0].category.isEmpty());
    CHECK(reopened.totalSpendingCents().toDollarsString() == "12.34500001");
}
