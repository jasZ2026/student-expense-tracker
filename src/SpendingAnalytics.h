#pragma once

#include "BudgetModel.h"

#include <QHash>

struct CategorySpending {
    QString category;  // Empty means the expense has no recorded category.
    DecimalCents total;
};

struct SpendingMonth {
    QDate start, end;
    QDate comparisonStart, comparisonEnd;
    DecimalCents total, comparisonTotal;
    qsizetype expenseCount = 0, comparisonCount = 0;
    QVector<CategorySpending> categories;  // Largest amount first.
};

struct SpendingAnalytics {
    QVector<SpendingMonth> months;  // Oldest first; the current month ends today.
    QHash<QString, DecimalCents> spentTodayByCategory;  // Trimmed, case-folded keys.
};

// Builds a read-only six-month report from the recorded expenses.
SpendingAnalytics spendingAnalytics(const QVector<Expense> &expenses, const QDate &today);
