#pragma once

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>

// View-ready values, so a display never needs a Model type to draw the screen.
struct BudgetRow {
    QString category;
    QString total;
    QString period;
    QString perDay;
    QString spent;    // matching expenses: this category, inside the period
    QString balance;  // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
    bool nearLimit = false;  // at least 80% spent but not over
    int spendingPercent = 0;
};

// A budget's current values, ready to fill the editing form.
struct BudgetForm {
    QString category;
    QString amount;  // plain dollars such as "80.00", so it can be typed back unchanged
    QDate startDate;
    QDate endDate;
};

struct ExpenseForm {
    QString amount;  // plain dollar text, including any fractional cents
    QDate date;
    QString category;  // empty for an uncategorized expense
};

struct ExpenseRow {
    QString date;
    QString amount;
    QString category;  // "Uncategorized" when none was recorded
    QStringList tags;
};

struct BudgetDetails {
    QString category;
    QString period;
    QString totalBudget;
    QString totalSpent;
    QString plannedPerDay;  // the amount spread over every day of the period
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
    QVector<ExpenseRow> expenses;  // newest first
};

struct ActiveBudgetRow {
    int shownRow;
    QString category;
    QString endDate;
    QString spending;
    QString balance;
    int spendingPercent;
    bool overBudget;
    QString dailyAllowance;  // "$0.80/day": what is left spread over the days left
    bool nearLimit = false;  // at least 80% spent but not over
};

struct WeeklySpendingBar {
    QString startLabel;
    QString period;
    QString amount;
    double fraction = 0;
};

struct WeeklySpending {
    static constexpr int weekCount = 4;

    QString period;
    QString total;
    QString middleTick;
    QString topTick;
    std::array<WeeklySpendingBar, weekCount> weeks;
    bool hasSpending = false;
};

struct AnalyticsCategoryRow {
    QString category;
    QString total;
    int barValue = 0;  // share of the month's spending, on a 0–1000 scale
    bool unassigned = false;
};

struct AnalyticsMonthRow {
    QString key;  // stable across refreshes, e.g. "2026-11"
    QString label;
    QString period;
    QString total;
    QString comparison;
    qsizetype expenseCount = 0;
    int barValue = 0;  // relative to the largest of the six months
    QVector<AnalyticsCategoryRow> categories;
};

struct AnalyticsBudgetRow {
    QString category, period, spent, budget, remaining, spentToday, dailyAllowance, detail;
    int barValue = 0;  // -1 when legacy overlapping budgets make attribution ambiguous
};

struct AnalyticsScreen {
    QVector<AnalyticsMonthRow> months;  // oldest first
    QVector<AnalyticsBudgetRow> budgets;  // budget periods that include today
    QString asOf;
};

struct BudgetScreen {
    QString totalBudget;
    QString totalSpending;
    QString remaining;
    QVector<BudgetRow> budgets;
    QVector<ExpenseRow> expenses;  // newest first
    int spendingPercent = 0;
    QVector<ActiveBudgetRow> activeBudgets;  // soonest end date first
    QString dailyAllowance;  // the active budgets' allowances added up; empty when none
    WeeklySpending weeklySpending;
    AnalyticsScreen analytics;
};

// The user's answer to a duplicate-budget question.
enum class ConflictChoice { UpdateExisting, ChooseAnotherCategory, Cancel };

// The user's answer to a delete confirmation.
enum class DeleteChoice { Delete, Cancel };

// The controller pushes updates through this interface; the Model never sees it.
class BudgetDisplay {
public:
    virtual ~BudgetDisplay() = default;
    virtual void showScreen(const BudgetScreen &screen) = 0;
    // A new date changes analytics and active budgets while the saved rows stay in place.
    virtual void showDateChange(const BudgetScreen &screen) { showScreen(screen); }
    virtual void showMessage(const QString &text, bool isError) = 0;
    // Asks how to handle a budget that clashes with an existing one. The answer comes back
    // later through BudgetController::resolveBudgetConflict.
    virtual void askBudgetConflict(const QString &message) = 0;
    // Asks the user to confirm deleting the item the message names. The answer comes back
    // later through BudgetController::resolveDelete.
    virtual void askDeleteConfirmation(const QString &message) = 0;
};
