#include "SpendingAnalytics.h"

#include <algorithm>

SpendingAnalytics spendingAnalytics(const QVector<Expense> &expenses, const QDate &today) {
    SpendingAnalytics report;
    if (!today.isValid()) return report;

    const QDate currentStart(today.year(), today.month(), 1);
    QHash<QDate, qsizetype> monthIndex;
    for (int offset = -5; offset <= 0; ++offset) {
        SpendingMonth month;
        month.start = currentStart.addMonths(offset);
        if (!month.start.isValid()) continue;
        month.comparisonStart = month.start.addMonths(-1);
        month.end = offset == 0 ? today : month.start.addMonths(1).addDays(-1);
        month.comparisonEnd = offset == 0 ? today.addMonths(-1) : month.start.addDays(-1);
        monthIndex.insert(month.start, report.months.size());
        report.months.append(month);
    }

    // The month before the first bar supplies its comparison, even though it has no bar.
    const QDate baselineStart = report.months.front().comparisonStart;
    monthIndex.insert(baselineStart, -1);
    QVector<QHash<QString, CategorySpending>> groups(report.months.size());
    for (const Expense &expense : expenses) {
        if (!expense.date.isValid() || expense.date < baselineStart || expense.date > today)
            continue;
        const QDate start(expense.date.year(), expense.date.month(), 1);
        const qsizetype index = monthIndex.value(start);
        if (index >= 0) {
            SpendingMonth &month = report.months[index];
            month.total = month.total + expense.amountCents;
            ++month.expenseCount;

            const QString name = expense.category.trimmed();
            const QString key = name.toCaseFolded();
            CategorySpending &group = groups[index][key];
            // Retain one recorded spelling regardless of transaction order.
            if (group.category.isEmpty() || name < group.category) group.category = name;
            group.total = group.total + expense.amountCents;

            if (expense.date == today) {
                DecimalCents &daily = report.spentTodayByCategory[key];
                daily = daily + expense.amountCents;
            }
        }
        if (index + 1 < report.months.size()) {
            SpendingMonth &next = report.months[index + 1];
            if (expense.date <= next.comparisonEnd) {
                next.comparisonTotal = next.comparisonTotal + expense.amountCents;
                ++next.comparisonCount;
            }
        }
    }

    for (qsizetype i = 0; i < groups.size(); ++i) {
        auto &categories = report.months[i].categories;
        categories = groups.at(i).values();
        std::sort(categories.begin(), categories.end(),
                  [](const CategorySpending &a, const CategorySpending &b) {
                      if (a.total != b.total) return a.total > b.total;
                      return a.category.compare(b.category, Qt::CaseInsensitive) < 0;
                  });
    }
    return report;
}
