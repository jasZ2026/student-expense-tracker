#define DOCTEST_CONFIG_IMPLEMENT
#include "../doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetView.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>

namespace {
template<class T>
T *named(QWidget &parent, const QString &name) {
    CAPTURE(name.toStdString());
    auto *widget = parent.findChild<T *>(name);
    REQUIRE(widget != nullptr);
    return widget;
}

QString visibleLabels(QWidget &parent) {
    // Let Qt show new rows after a tab switch or a controller refresh.
    QApplication::processEvents();
    QStringList labels;
    for (auto *label : parent.findChildren<QLabel *>())
        if (label->isVisible()) labels.append(label->text());
    return labels.join('\n');
}

struct Tracker {
    QDate today{2026, 11, 15};
    BudgetModel model;
    BudgetController controller{model, [this] { return today; }};
    BudgetView view{controller};
    QTabWidget *tabs = named<QTabWidget>(view, "navigationTabs");
    QWidget *analytics = named<QWidget>(view, "analyticsPage");

    Tracker() {
        controller.setDisplay(&view);
        view.show();
        REQUIRE(tabs->currentIndex() == 0);
        REQUIRE(tabs->tabText(0) == "Home");
        const int index = tabs->indexOf(analytics);
        REQUIRE(tabs->tabText(index) == "Analytics");
        auto *bar = tabs->tabBar();
        const QPoint position = bar->tabRect(index).center();
        const QPoint global = bar->mapToGlobal(position);
        QMouseEvent press(QEvent::MouseButtonPress, position, global, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, position, global, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &press);
        QApplication::sendEvent(bar, &release);
        QApplication::processEvents();
        REQUIRE(tabs->currentWidget() == analytics);
    }

    QPushButton *month(const QString &key) { return named<QPushButton>(view, "month-" + key); }
    QString total() { return named<QLabel>(view, "selectedTotal")->text(); }
    QString categories() { return visibleLabels(*named<QWidget>(view, "categoryBreakdown")); }
    QString budgets() { return visibleLabels(*named<QWidget>(view, "activeBudgets")); }
};
}

TEST_CASE_FIXTURE(Tracker, "The analytics tab opens on the current month even when empty") {
    CHECK(month("2026-11")->isChecked());
    CHECK(total().contains("$0.00"));
    CHECK(categories().contains("no", Qt::CaseInsensitive));
    CHECK(budgets().contains("no", Qt::CaseInsensitive));
}

TEST_CASE_FIXTURE(Tracker, "Selecting a monthly bar by keyboard shows its exact spending and categories") {
    REQUIRE(controller.addExpense("12.505", {2026, 10, 31}, "Groceries"));
    REQUIRE(controller.addExpense("1.50", {2026, 11, 1}));
    CHECK(total().contains("$1.50"));
    CHECK(categories().contains("Uncategorized"));
    CHECK(categories().contains("No category recorded"));

    auto *october = month("2026-10");
    REQUIRE(october->focusPolicy() != Qt::NoFocus);
    october->setFocus();
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    QApplication::sendEvent(october, &press);
    QApplication::sendEvent(october, &release);

    CHECK(october->isChecked());
    CHECK(total().contains("$12.505"));
    CHECK(categories().contains("Groceries"));
    CHECK_FALSE(categories().contains("Uncategorized"));
}

TEST_CASE_FIXTURE(Tracker, "Saving an expense refreshes active budgets and preserves a selected historical month") {
    REQUIRE(controller.createBudget("Groceries", "100", today, today));
    month("2026-10")->click();
    auto *bar = tabs->tabBar();
    auto *quickExpense = named<QToolButton>(view, "quickExpenseButton");
    REQUIRE(bar->childAt(bar->tabRect(1).center()) == quickExpense);
    quickExpense->click();
    auto *form = named<QWidget>(view, "expenseSheetForm");
    REQUIRE(form->isVisible());
    auto *amount = named<QLineEdit>(*form, "quickExpenseAmount");
    auto *category = form->findChild<QComboBox *>();
    auto *date = form->findChild<QDateEdit *>();
    REQUIRE(category != nullptr);
    REQUIRE(date != nullptr);
    amount->setText("12.505");
    category->setCurrentText("Groceries");
    date->setDate(today);
    named<QPushButton>(*form, "saveExpense")->click();
    REQUIRE(amount->text().isEmpty());
    REQUIRE(tabs->currentWidget() == analytics);
    CHECK(month("2026-10")->isChecked());
    CHECK(total().contains("$0.00"));
    CHECK(budgets().contains("$12.505"));
    CHECK(budgets().contains("$87.495/day"));
    month("2026-11")->click();
    CHECK(total().contains("$12.505"));
}

TEST_CASE_FIXTURE(Tracker, "Date rollover preserves the open budget overview and updates Home and Analytics") {
    REQUIRE(controller.createBudget("Groceries", "100", today, today));
    REQUIRE(controller.addExpense("12.505", today, "Groceries"));
    tabs->setCurrentIndex(0);
    named<QPushButton>(view, "homeBudgetLink")->click();
    auto *overview = named<QWidget>(view, "budgetOverviewPage");
    REQUIRE(overview->isVisible());
    REQUIRE(named<QLabel>(*overview, "budgetOverviewSpent")->text() == "$12.505 spent");

    today = today.addDays(1);
    controller.refreshDailyAllowances();
    CHECK(overview->isVisible());
    named<QPushButton>(*overview, "budgetOverviewBack")->click();
    CHECK(visibleLabels(*tabs->currentWidget()).contains("No active budgets."));
    tabs->setCurrentWidget(analytics);
    CHECK(budgets().contains("No budgets are active today."));
}

TEST_CASE_FIXTURE(Tracker, "The current-month selection follows the clock across a year boundary") {
    today = {2027, 1, 1};
    controller.refreshDailyAllowances();
    CHECK(month("2027-01")->isChecked());
    CHECK_FALSE(month("2026-11")->isChecked());
}

TEST_CASE_FIXTURE(Tracker, "A selected historical month stays selected until it leaves the chart") {
    month("2026-10")->click();
    today = {2026, 12, 1};
    controller.refreshDailyAllowances();
    CHECK(month("2026-10")->isChecked());
    today = {2027, 6, 1};
    controller.refreshDailyAllowances();
    CHECK(month("2027-06")->isChecked());
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    // The real view reads navigation settings. Keep test preferences local to this run.
    QTemporaryDir preferences;
    if (!preferences.isValid()) return 1;
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, preferences.path());
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "SCU", "Student Budget");
    settings.setValue("navigation/animateTabChanges", false);
    settings.sync();
    return doctest::Context(argc, argv).run();
}
