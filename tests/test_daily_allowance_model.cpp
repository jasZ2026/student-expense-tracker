// Author: Xiaochao Zhou (with AI assistance)
#include "doctest.h"

#include "BudgetModel.h"

namespace {
BudgetModel novemberFoodBudget(qint64 cents = 30000) {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", cents, QDate(2026, 11, 1), QDate(2026, 11, 30)}));
    return model;
}
}

TEST_CASE("daily allowance uses remaining spending and includes today and the end date") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("100.00", QDate(2026, 11, 20), "Food"));

    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents == 20000);
    CHECK(allowance->daysLeft == 10);
}

TEST_CASE("the first day of a budget includes its complete date range") {
    BudgetModel model = novemberFoodBudget();
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 1));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents == 30000);
    CHECK(allowance->daysLeft == 30);
}

TEST_CASE("the final budget day has one day left rather than zero") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("125", QDate(2026, 11, 30), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 30));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents == 17500);
    CHECK(allowance->daysLeft == 1);
}

TEST_CASE("a one-day budget has an active daily allowance on its only day") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 2500, QDate(2026, 11, 21), QDate(2026, 11, 21)}));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents == 2500);
    CHECK(allowance->daysLeft == 1);
}

TEST_CASE("a future budget has no active daily allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("10", QDate(2026, 11, 1), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 10, 31));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::NotStarted);
    CHECK(allowance->remainingCents == 30000);
    CHECK(allowance->daysLeft == 0);
}

TEST_CASE("an expired budget has no active daily allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("10", QDate(2026, 11, 30), "Food"));
    REQUIRE(model.addExpense("20", QDate(2026, 12, 1), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 12, 1));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Ended);
    CHECK(allowance->remainingCents == 29000);
    CHECK(allowance->daysLeft == 0);
}

TEST_CASE("an empty model has no daily allowance") {
    BudgetModel model;
    CHECK_FALSE(model.dailySpendingAllowance(0, QDate(2026, 11, 21)).has_value());
}

TEST_CASE("a negative budget index has no daily allowance") {
    BudgetModel model = novemberFoodBudget();
    CHECK_FALSE(model.dailySpendingAllowance(-1, QDate(2026, 11, 21)).has_value());
}

TEST_CASE("an out-of-range budget index has no daily allowance") {
    BudgetModel model = novemberFoodBudget();
    CHECK_FALSE(model.dailySpendingAllowance(1, QDate(2026, 11, 21)).has_value());
}

TEST_CASE("an invalid as-of date has no daily allowance") {
    BudgetModel model = novemberFoodBudget();
    CHECK_FALSE(model.dailySpendingAllowance(0, QDate()).has_value());
}

TEST_CASE("a zero remaining balance retains an active zero allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("300", QDate(2026, 11, 21), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents == 0);
    CHECK(allowance->daysLeft == 10);
}

TEST_CASE("an overspent budget retains its exact negative remaining balance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("300.001", QDate(2026, 11, 21), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->remainingCents.toString() == QStringLiteral("-0.1"));
    CHECK(allowance->daysLeft == 10);
    CHECK(model.remainingBudgetCents().toString() == QStringLiteral("-0.1"));
}

TEST_CASE("daily allowance preserves fractional cents without changing the model") {
    BudgetModel model = novemberFoodBudget(10000);
    REQUIRE(model.addExpense("12.5025", QDate(2026, 11, 21), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents.toString() == QStringLiteral("8749.75"));
    CHECK(allowance->daysLeft == 10);
    CHECK(model.totalSpendingCents().toString() == QStringLiteral("1250.25"));
    CHECK(model.remainingBudgetCents().toString() == QStringLiteral("8749.75"));
    CHECK(model.totalCents() == 10000);
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().first().amountCents.toString() == QStringLiteral("1250.25"));
}

TEST_CASE("a repeating daily division keeps its exact numerator and denominator") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 1000, QDate(2026, 11, 21), QDate(2026, 11, 23)}));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 1000);
    CHECK(allowance->daysLeft == 3);
    CHECK(model.totalSpendingCents() == 0);
    CHECK(model.remainingBudgetCents() == 1000);
}

TEST_CASE("daily allowance matches trimmed categories without case sensitivity") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 21), "  fOoD  "));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 27500);
}

TEST_CASE("another category does not reduce a budget's daily allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addBudget({"Transport", 5000, QDate(2026, 11, 1), QDate(2026, 11, 30)}));
    REQUIRE(model.addExpense("25", QDate(2026, 11, 21), "Transport"));
    const auto food = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    const auto transport = model.dailySpendingAllowance(1, QDate(2026, 11, 21));
    REQUIRE(food.has_value());
    REQUIRE(transport.has_value());
    CHECK(food->remainingCents == 30000);
    CHECK(transport->remainingCents == 2500);
}

TEST_CASE("uncategorized expenses do not reduce an individual category allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 21)));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 30000);
    CHECK(model.remainingBudgetCents() == 27500);
}

TEST_CASE("expenses before a budget's start do not reduce its allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 10, 31), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 30000);
}

TEST_CASE("future-dated expenses do not reduce today's allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 22), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 30000);
}

TEST_CASE("expenses on the start date and today both reduce the allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 1), "Food"));
    REQUIRE(model.addExpense("10", QDate(2026, 11, 21), "Food"));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 26500);
}

TEST_CASE("nonoverlapping budgets in one category keep separate period balances") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addBudget({"Food", 20000, QDate(2026, 12, 1), QDate(2026, 12, 31)}));
    REQUIRE(model.addExpense("50", QDate(2026, 11, 20), "Food"));
    REQUIRE(model.addExpense("75", QDate(2026, 12, 1), "Food"));
    const auto november = model.dailySpendingAllowance(0, QDate(2026, 12, 1));
    const auto december = model.dailySpendingAllowance(1, QDate(2026, 12, 1));
    REQUIRE(november.has_value());
    REQUIRE(december.has_value());
    CHECK(november->remainingCents == 25000);
    CHECK(december->remainingCents == 12500);
    CHECK(december->daysLeft == 31);
}

TEST_CASE("editing a budget recalculates its allowance from the new amount") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 21), "Food"));
    REQUIRE(model.updateBudgetAmount(0, 40000));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 37500);
}

TEST_CASE("deleting an expense restores its exact amount to the daily allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25.001", QDate(2026, 11, 21), "Food"));
    REQUIRE(model.removeExpense(0));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->remainingCents == 30000);
    CHECK(model.totalSpendingCents() == 0);
}

TEST_CASE("advancing today's date reduces remaining days and includes newly due expenses") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addExpense("25", QDate(2026, 11, 22), "Food"));
    const auto before = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    const auto after = model.dailySpendingAllowance(0, QDate(2026, 11, 22));
    REQUIRE(before.has_value());
    REQUIRE(after.has_value());
    CHECK(before->daysLeft == 10);
    CHECK(before->remainingCents == 30000);
    CHECK(after->daysLeft == 9);
    CHECK(after->remainingCents == 27500);
}

TEST_CASE("daily allowance counts February 29 in a leap year") {
    BudgetModel model;
    REQUIRE(model.addBudget({"Food", 3000, QDate(2028, 2, 28), QDate(2028, 3, 1)}));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2028, 2, 28));
    REQUIRE(allowance.has_value());
    CHECK(allowance->daysLeft == 3);
}

TEST_CASE("legacy overlapping budgets report an ambiguous active allowance") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.restoreBudget({" food ", 5000, QDate(2026, 11, 15), QDate(2026, 12, 15)}));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Ambiguous);
    CHECK(allowance->daysLeft == 0);
}

TEST_CASE("different categories sharing dates do not make allowances ambiguous") {
    BudgetModel model = novemberFoodBudget();
    REQUIRE(model.addBudget({"Transport", 5000, QDate(2026, 11, 1), QDate(2026, 11, 30)}));
    const auto allowance = model.dailySpendingAllowance(0, QDate(2026, 11, 21));
    REQUIRE(allowance.has_value());
    CHECK(allowance->status == DailySpendingAllowance::Status::Active);
    CHECK(allowance->daysLeft == 10);
}
