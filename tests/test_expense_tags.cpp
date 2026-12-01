#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "persistence_test_support.h"

using persistence_test::FakeDisplay;
using persistence_test::TempDir;
using persistence_test::reopen;

namespace {
const QDate kDate(2026, 3, 2);
}

TEST_CASE("expense tags are trimmed, non-empty, case-insensitively unique, and per expense") {
    BudgetModel model;
    const QStringList tags{QStringLiteral("  Books "), QStringLiteral("Trip"),
                           QStringLiteral("books"), QStringLiteral("  ")};

    REQUIRE(model.addExpense("12.50", kDate, QStringLiteral("Food"), tags));
    REQUIRE(model.addExpense("2", kDate, QString(), {QStringLiteral("Gift")}));

    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).category == QStringLiteral("Food"));
    CHECK(model.expenses().at(0).tags == QStringList{QStringLiteral("Books"), QStringLiteral("Trip")});
    CHECK(model.expenses().at(1).category.isEmpty());
    CHECK(model.expenses().at(1).tags == QStringList{QStringLiteral("Gift")});
    CHECK(model.totalSpendingCents().toString() == QStringLiteral("1450"));
}

TEST_CASE("expense tags allow 32 characters and reject longer tags without changing the model") {
    BudgetModel model;
    const QString maxLengthTag(32, QLatin1Char('a'));
    const QString overlongTag(33, QLatin1Char('b'));
    QString error;

    REQUIRE(model.addExpense("5", kDate, QString(), {maxLengthTag}, &error));
    CHECK(error.isEmpty());
    CHECK(model.expenses().at(0).tags == QStringList{maxLengthTag});

    CHECK_FALSE(model.addExpense("10", kDate, QString(), {overlongTag}, &error));
    CHECK(error == QStringLiteral("A tag cannot be longer than 32 characters."));
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().at(0).tags == QStringList{maxLengthTag});
    CHECK(model.totalSpendingCents().toString() == QStringLiteral("500"));
}

TEST_CASE("expense tags are passed through to the displayed expense and budget detail rows") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    REQUIRE(controller.createBudget("Groceries", "20", kDate, kDate));
    REQUIRE(controller.addExpense("5", kDate, "Groceries",
                                  {QStringLiteral("Market"), QStringLiteral("Weekly")}));

    REQUIRE(display.screens.back().expenses.size() == 1);
    CHECK(display.screens.back().expenses.at(0).category == QStringLiteral("Groceries"));
    CHECK(display.screens.back().expenses.at(0).tags ==
          QStringList{QStringLiteral("Market"), QStringLiteral("Weekly")});

    const auto budget = controller.budgetDetails(0);
    REQUIRE(budget.has_value());
    REQUIRE(budget->expenses.size() == 1);
    CHECK(budget->expenses.at(0).tags ==
          QStringList{QStringLiteral("Market"), QStringLiteral("Weekly")});
}

TEST_CASE("expense tags including commas, quotes, and Unicode survive a database round trip") {
    TempDir dir;
    const QStringList tags{QStringLiteral("Books, supplies"), QStringLiteral("She said \"yes\""),
                           QString::fromUtf8("café")};
    {
        BudgetStore store(dir.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addExpense("12.345", kDate, "Food", tags));
        REQUIRE(store.save(model));
    }

    const BudgetModel loaded = reopen(dir.path());
    REQUIRE(loaded.expenses().size() == 1);
    CHECK(loaded.expenses().at(0).category == QStringLiteral("Food"));
    CHECK(loaded.expenses().at(0).tags == tags);
    CHECK(loaded.expenses().at(0).amountCents.toString() == QStringLiteral("1234.5"));
}

TEST_CASE("invalid saved tag data prevents loading and protects the file from saves") {
    TempDir dir;
    {
        BudgetStore store(dir.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addExpense("5", kDate, QString(), {QStringLiteral("Books")}));
        REQUIRE(store.save(model));
    }
    REQUIRE(persistence_test::rawExec(dir.path(), {
        QStringLiteral("UPDATE expenses SET tags = '{invalid json'"),
    }));

    BudgetStore store(dir.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK(error.contains(QStringLiteral("tags are not a valid list")));
    CHECK(model.expenses().isEmpty());

    QString saveError;
    CHECK_FALSE(store.save(model, &saveError));
    CHECK(saveError == QStringLiteral(
        "Saved data could not be loaded, so changes are not being saved."));
    CHECK(persistence_test::rawRows(dir.path(), "SELECT tags FROM expenses").at(0).at(0).toString()
          == QStringLiteral("{invalid json"));
}
