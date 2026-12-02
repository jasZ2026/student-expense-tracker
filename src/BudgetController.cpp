#include "BudgetController.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DecimalCents.h"
#include "SpendingAnalytics.h"

#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>

namespace {
// Exact dollars from exact cents: "$1,234.50", "$12.345", "-$0.005". Shifting the
// decimal point in digits keeps fractions of a cent that a double would round.
QString formatMoney(const DecimalCents &cents) {
    QString dollars = cents.toDollarsString();
    const bool negative = dollars.startsWith(QLatin1Char('-'));
    if (negative) dollars.remove(0, 1);

    const qsizetype point = dollars.indexOf(QLatin1Char('.'));
    QString whole = point < 0 ? dollars : dollars.left(point);
    const QString fraction = point < 0 ? QString() : dollars.mid(point + 1);
    for (qsizetype i = whole.size() - 3; i > 0; i -= 3) whole.insert(i, QLatin1Char(','));

    return (negative ? QStringLiteral("-$") : QStringLiteral("$")) + whole + QLatin1Char('.') +
           fraction.leftJustified(2, QLatin1Char('0'));
}

QString formatDate(const QDate &date) {
    return date.toString(QStringLiteral("MMM d, yyyy"));
}

QString shortPeriod(const QDate &start, const QDate &end) {
    if (start.year() != end.year())
        return QStringLiteral("%1 to %2").arg(formatDate(start), formatDate(end));

    const QString startLabel = start.toString(QStringLiteral("MMM d"));
    const QString endLabel = end.toString(start.month() == end.month()
                                             ? QStringLiteral("d") : QStringLiteral("MMM d"));
    return QStringLiteral("%1–%2").arg(startLabel, endLabel);
}

WeeklySpending summarizeWeeklySpending(const QVector<Expense> &expenses, const QDate &today,
                                       const QLocale &currency) {
    constexpr int daysInWeek = 7;
    constexpr int dayCount = WeeklySpending::weekCount * daysInWeek;
    const QDate firstDay = today.addDays(1 - dayCount);
    std::array<DecimalCents, WeeklySpending::weekCount> totals;
    DecimalCents total;
    for (const Expense &expense : expenses) {
        const qint64 day = firstDay.daysTo(expense.date);
        if (day < 0 || day >= dayCount) continue;
        auto &week = totals.at(day / daysInWeek);
        week = week + expense.amountCents;
        total = total + expense.amountCents;
    }

    WeeklySpending chart;
    chart.period = shortPeriod(firstDay, today);
    chart.total = formatMoney(total);
    chart.hasSpending = total != 0;

    // Only the grid and bar heights use approximate values. Currency labels stay exact.
    const auto peak = std::max_element(totals.cbegin(), totals.cend());
    const double half = qMax(0.01, peak->toDollarsString().toDouble() / 2.0);
    const double unit = std::pow(10.0, std::floor(std::log10(half)));
    const std::array<double, 5> steps{unit, 2 * unit, 2.5 * unit, 5 * unit, 10 * unit};
    const auto step = std::lower_bound(steps.begin(), steps.end(), half);
    const double midpoint = step == steps.end() ? steps.back() : *step;
    const double ceiling = 2 * midpoint;
    const auto tick = [&currency](double dollars) {
        // A 2.5-cent tick needs three decimal places. Trim zeros for larger ticks.
        QString label = currency.toCurrencyString(dollars, QStringLiteral("$"), 3);
        while (label.endsWith(QLatin1Char('0'))) label.chop(1);
        if (label.endsWith(QLatin1Char('.'))) label.chop(1);
        return label;
    };
    chart.middleTick = tick(midpoint);
    chart.topTick = tick(ceiling);

    for (int index = 0; index < WeeklySpending::weekCount; ++index) {
        const QDate start = firstDay.addDays(index * daysInWeek);
        const auto &amount = totals.at(index);
        chart.weeks.at(index) = {
            start.toString(QStringLiteral("MMM d")),
            QStringLiteral("%1 to %2").arg(formatDate(start), formatDate(start.addDays(daysInWeek - 1))),
            formatMoney(amount),
            qMin(1.0, amount.toDollarsString().toDouble() / ceiling),
        };
    }
    return chart;
}

QString monthPeriod(const QDate &start, const QDate &end) {
    if (start == end) return formatDate(start);
    return start.toString(QStringLiteral("MMM d")) + QStringLiteral("–") +
           end.toString(QStringLiteral("d, yyyy"));
}

// Three decimal division digits are enough for a 1000-step bar. Even two amounts
// smaller than a double can represent keep their relative sizes on the chart.
int barValue(const DecimalCents &amount, const DecimalCents &maximum) {
    if (amount == 0) return 0;
    if (amount >= maximum) return 1000;  // includes spending against a zero budget
    DecimalCents remainder = amount;
    int value = 0;
    for (int place = 0; place < 3; ++place) {
        remainder = DecimalCents::fromDecimal(remainder.toString() + QStringLiteral("e1")).value();
        value *= 10;
        while (remainder >= maximum) {
            remainder = remainder - maximum;
            ++value;
        }
    }
    return std::max(1, value);  // a positive amount still gets a visible mark
}

QString monthComparison(const SpendingMonth &month) {
    const QString prior = monthPeriod(month.comparisonStart, month.comparisonEnd);
    if (month.comparisonCount == 0)
        return QStringLiteral("No expenses recorded for %1 to compare.").arg(prior);
    const DecimalCents difference = month.total - month.comparisonTotal;
    const QString baseline = QStringLiteral("%1 (%2)").arg(prior, formatMoney(month.comparisonTotal));
    if (difference == 0)
        return QStringLiteral("Same spending as %1.").arg(baseline);
    return difference.isNegative()
        ? QStringLiteral("%1 less than %2.").arg(formatMoney(DecimalCents() - difference), baseline)
        : QStringLiteral("%1 more than %2.").arg(formatMoney(difference), baseline);
}

QVector<AnalyticsMonthRow> monthlyRows(const QVector<SpendingMonth> &months) {
    DecimalCents peak;
    for (const SpendingMonth &month : months) peak = std::max(peak, month.total);
    QVector<AnalyticsMonthRow> rows;
    for (const SpendingMonth &month : months) {
        AnalyticsMonthRow row;
        row.key = month.start.toString(QStringLiteral("yyyy-MM"));
        row.label = month.start.toString(QStringLiteral("MMM yyyy"));
        row.period = monthPeriod(month.start, month.end);
        row.total = formatMoney(month.total);
        row.comparison = monthComparison(month);
        row.expenseCount = month.expenseCount;
        row.barValue = barValue(month.total, peak);
        for (const CategorySpending &category : month.categories) {
            const bool unassigned = category.category.isEmpty();
            const QString name = unassigned ? QStringLiteral("Uncategorized") : category.category;
            row.categories.append({name, formatMoney(category.total),
                                   barValue(category.total, month.total), unassigned});
        }
        rows.append(std::move(row));
    }
    return rows;
}

// Long division using bounded additions, so even a large day count cannot overflow.
int divideDigit(quint64 &remainder, int digit, quint64 divisor) {
    const quint64 previous = remainder;
    remainder = 0;
    int quotient = 0;
    for (int i = 0; i < 10; ++i) {
        if (remainder >= divisor - previous) {
            remainder -= divisor - previous;
            ++quotient;
        } else {
            remainder += previous;
        }
    }
    for (int i = 0; i < digit; ++i) {
        if (remainder == divisor - 1) {
            remainder = 0;
            ++quotient;
        } else {
            ++remainder;
        }
    }
    return quotient;
}

QString formatDailyAverage(const DecimalCents &remaining, qint64 days) {
    const QString dollars = remaining.toDollarsString();
    const qsizetype point = dollars.indexOf(QLatin1Char('.'));
    const QString whole = point < 0 ? dollars : dollars.left(point);
    const QString fraction = point < 0 ? QString() : dollars.mid(point + 1);
    const quint64 divisor = static_cast<quint64>(days);
    quint64 remainder = 0;
    QString quotient;
    QString decimal;
    for (QChar digit : whole)
        quotient += QChar('0' + divideDigit(remainder, digit.digitValue(), divisor));
    for (QChar digit : fraction)
        decimal += QChar('0' + divideDigit(remainder, digit.digitValue(), divisor));
    while (quotient.size() > 1 && quotient.startsWith(QLatin1Char('0'))) quotient.remove(0, 1);

    // A reduced denominator with only factors 2 and 5 has a terminating decimal.
    quint64 reduced = divisor / std::gcd(divisor, remainder);
    while (reduced % 2 == 0) reduced /= 2;
    while (reduced % 5 == 0) reduced /= 5;
    const bool approximate = reduced != 1;
    if (approximate) {
        while (decimal.size() < 2)
            decimal += QChar('0' + divideDigit(remainder, 0, divisor));
        // Only the guidance display is shortened; its exact ratio is in the tooltip.
        decimal = decimal.left(2);
        if (quotient == QStringLiteral("0") && decimal == QStringLiteral("00"))
            return QStringLiteral("< $0.01/day");
    } else {
        while (remainder != 0)
            decimal += QChar('0' + divideDigit(remainder, 0, divisor));
        while (decimal.size() > 2 && decimal.endsWith(QLatin1Char('0'))) decimal.chop(1);
        decimal = decimal.leftJustified(2, QLatin1Char('0'));
    }
    for (qsizetype i = quotient.size() - 3; i > 0; i -= 3)
        quotient.insert(i, QLatin1Char(','));
    return (approximate ? QStringLiteral("\u2248 $") : QStringLiteral("$")) + quotient +
           QLatin1Char('.') + decimal + QStringLiteral("/day");
}

QString formatPeriod(const Budget &budget) {
    return formatDate(budget.startDate) + QStringLiteral(" to ") + formatDate(budget.endDate);
}

ExpenseRow formatExpense(const Expense &expense) {
    return {formatDate(expense.date), formatMoney(expense.amountCents),
            expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category,
            expense.tags};
}

AnalyticsBudgetRow analyticsBudgetRow(const Budget &budget, const DailySpendingAllowance &allowance,
                                      const DecimalCents &spentToday) {
    const DecimalCents allocation(budget.amountCents);
    AnalyticsBudgetRow row;
    row.category = budget.category;
    row.period = formatPeriod(budget);
    row.budget = formatMoney(allocation);
    if (allowance.status == DailySpendingAllowance::Status::Ambiguous) {
        row.spent = row.remaining = row.spentToday = QStringLiteral("—");
        row.barValue = -1;
        row.dailyAllowance = QStringLiteral("Overlapping budgets");
        row.detail = QStringLiteral("Another budget for this category overlaps this period. "
                                    "An expense cannot be assigned to a single budget.");
        return row;
    }
    const DecimalCents spent = allocation - allowance.remainingCents;
    row.spent = formatMoney(spent);
    row.remaining = formatMoney(allowance.remainingCents);
    row.spentToday = formatMoney(spentToday);
    row.barValue = barValue(spent, allocation);
    if (allowance.remainingCents.isNegative()) {
        row.dailyAllowance = QStringLiteral("Over budget");
        row.detail = QStringLiteral("Over budget by %1.")
                         .arg(formatMoney(DecimalCents() - allowance.remainingCents));
    } else {
        row.dailyAllowance = formatDailyAverage(allowance.remainingCents, allowance.daysLeft);
        row.detail = QStringLiteral("Exact daily average: %1 ÷ %2 %3, including today and the end date.")
                         .arg(row.remaining).arg(allowance.daysLeft)
                         .arg(allowance.daysLeft == 1 ? QStringLiteral("day") : QStringLiteral("days"));
    }
    return row;
}

bool matchesBudget(const Expense &expense, const Budget &budget) {
    return expense.date >= budget.startDate && expense.date <= budget.endDate &&
           expense.category.compare(budget.category, Qt::CaseInsensitive) == 0;
}

DecimalCents spentOn(const Budget &budget, const QVector<Expense> &expenses) {
    DecimalCents spent;
    for (const Expense &expense : expenses) {
        if (matchesBudget(expense, budget)) spent = spent + expense.amountCents;
    }
    return spent;
}

int spendingPercent(const DecimalCents &spent, qint64 limit) {
    if (spent == 0) return 0;
    if (spent >= DecimalCents(limit)) return 100;
    // Only the progress bar uses an approximation. Amounts and overspending stay exact.
    return qMin(99, static_cast<int>(100.0 * spent.toString().toDouble() / limit));
}

QString csvCategory(QString category) {
    const QString value = category.trimmed();
    // Keep spreadsheet apps from interpreting a category as a formula.
    if (!value.isEmpty() && QStringLiteral("=+-@").contains(value.front()))
        category.prepend(QLatin1Char('\''));
    category.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QLatin1Char('"') + category + QLatin1Char('"');
}

QString csvTags(const QStringList &tags) {
    return tags.isEmpty() ? QString() : csvCategory(tags.join(QStringLiteral("; ")));
}

// A budget at or past this share of its amount is near its limit.
constexpr int kNearLimitPercent = 80;

QString perDay(qint64 cents) {
    return QStringLiteral("%1/day").arg(formatMoney(DecimalCents(cents)));
}

// How a budget stands against its matching spending, as view-ready text.
struct BudgetStanding {
    DecimalCents spent;
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget;
    int percent;       // of the amount spent, capped at 100
    bool nearLimit;    // at least kNearLimitPercent spent but not over
};

BudgetStanding standingOf(const Budget &budget, const QVector<Expense> &expenses) {
    const DecimalCents spent = spentOn(budget, expenses);
    const DecimalCents limit(budget.amountCents);
    const bool overBudget = spent > limit;
    const DecimalCents balance = overBudget ? spent - limit : limit - spent;
    const int percent = spendingPercent(spent, budget.amountCents);
    return {spent,
            QStringLiteral("%1 of %2 spent").arg(formatMoney(spent), formatMoney(limit)),
            (overBudget ? QStringLiteral("%1 over") : QStringLiteral("%1 left"))
                .arg(formatMoney(balance)),
            overBudget, percent, !overBudget && percent >= kNearLimitPercent};
}

// What can be spent each day from today through the budget's last day, both included,
// without going over. Rounded down to whole cents so following it never overspends.
qint64 dailyAllowanceCents(const BudgetStanding &standing, const Budget &budget,
                           const QDate &today) {
    const DecimalCents left = DecimalCents(budget.amountCents) - standing.spent;
    const qint64 daysLeft = today.daysTo(budget.endDate) + 1;
    if (standing.overBudget || daysLeft <= 0) return 0;
    // The whole cents of a non-negative value; floor(floor(x) / n) equals floor(x / n).
    QString cents = left.toString();
    const qsizetype point = cents.indexOf(QLatin1Char('.'));
    if (point >= 0) cents.truncate(point);
    return cents.toLongLong() / daysLeft;
}
}

BudgetController::BudgetController(BudgetModel &model, std::function<QDate()> dateProvider)
    : model_(model), dateProvider_(std::move(dateProvider)) {
    if (!dateProvider_) dateProvider_ = QDate::currentDate;
}

void BudgetController::setDisplay(BudgetDisplay *display) {
    display_ = display;
    if (display_) showCurrentScreen();
}

void BudgetController::setStore(BudgetStore *store) { store_ = store; }

bool BudgetController::loadSaved() {
    // The pending indices point into the model this load replaces.
    pending_.reset();
    pendingDelete_.reset();
    if (!store_) return true;
    QString error;
    if (!store_->load(model_, &error)) {
        if (display_)
            display_->showMessage(QStringLiteral("Saved data could not be loaded: ") + error, true);
        return false;
    }
    if (display_) showCurrentScreen();
    return true;
}

bool BudgetController::exportCsv(const QString &path, QString *error) const {
    if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive) || QFileInfo(path).isSymLink()) {
        if (error) *error = QStringLiteral("Choose a CSV file that is not a link.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }

    QTextStream csv(&file);
    csv << "Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\r\n";
    for (const Budget &budget : model_.budgets()) {
        csv << "Budget," << csvCategory(budget.category) << ','
            << DecimalCents(budget.amountCents).toDollarsString() << ",,"
            << budget.startDate.toString(Qt::ISODate) << ','
            << budget.endDate.toString(Qt::ISODate) << ",\r\n";
    }
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        const QString category = expense.category.isEmpty() ? QStringLiteral("Uncategorized")
                                                           : expense.category;
        csv << "Expense," << csvCategory(category) << ',' << expense.amountCents.toDollarsString()
            << ',' << expense.date.toString(Qt::ISODate) << ",,,"
            << csvTags(expense.tags) << "\r\n";
    }
    csv.flush();
    if (csv.status() != QTextStream::Ok || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool BudgetController::deleteAllData(QString *error) {
    BudgetModel empty;
    if (store_ && !store_->save(empty, error)) return false;

    model_ = std::move(empty);
    pending_.reset();
    pendingDelete_.reset();
    if (display_) {
        showCurrentScreen();
        display_->showMessage(QString(), false);
    }
    if (error) error->clear();
    return true;
}

BudgetScreen BudgetController::screen() const {
    return screenForDate(dateProvider_());
}

void BudgetController::showCurrentScreen() {
    const QDate today = dateProvider_();
    lastScreenDate_ = today;
    display_->showScreen(screenForDate(today));
}

void BudgetController::refreshDailyAllowances() {
    const QDate today = dateProvider_();
    if (!display_ || (lastScreenDate_ && *lastScreenDate_ == today)) return;
    lastScreenDate_ = today;
    display_->showDateChange(screenForDate(today));
}

BudgetScreen BudgetController::screenForDate(const QDate &today) const {
    BudgetScreen result;
    const qint64 totalBudget = model_.totalCents();
    const auto &totalSpent = model_.totalSpendingCents();
    result.totalBudget = formatMoney(DecimalCents(totalBudget));
    result.totalSpending = formatMoney(totalSpent);
    result.remaining = formatMoney(model_.remainingBudgetCents());
    result.spendingPercent = spendingPercent(totalSpent, totalBudget);

    // Per day is display-only and keeps the existing rounded-currency behaviour.
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    const SpendingAnalytics analytics = spendingAnalytics(model_.expenses(), today);
    result.analytics.months = monthlyRows(analytics.months);
    result.analytics.asOf = formatDate(today);
    result.weeklySpending = summarizeWeeklySpending(model_.expenses(), today, usEnglish);
    const auto budgetOrder = shownBudgetOrder();
    const auto &budgets = model_.budgets();
    QVector<int> activeRows;
    for (int row = 0; row < budgetOrder.size(); ++row) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        result.budgets.append({budget.category, formatMoney(DecimalCents(budget.amountCents)),
                               formatPeriod(budget),
                               usEnglish.toCurrencyString(budget.amountPerDay()),
                               formatMoney(standing.spent), standing.balance,
                               standing.overBudget, standing.nearLimit, standing.percent});
        if (budget.startDate <= today && today <= budget.endDate) activeRows.append(row);
    }
    std::stable_sort(activeRows.begin(), activeRows.end(), [&](int left, int right) {
        return budgets.at(budgetOrder.at(left)).endDate < budgets.at(budgetOrder.at(right)).endDate;
    });
    qint64 totalAllowance = 0;
    for (int row : activeRows) {
        const auto index = budgetOrder.at(row);
        const Budget &budget = budgets.at(index);
        const auto analyticsAllowance = model_.dailySpendingAllowance(index, today);
        if (analyticsAllowance) {
            result.analytics.budgets.append(analyticsBudgetRow(
                budget, *analyticsAllowance,
                analytics.spentTodayByCategory.value(budget.category.toCaseFolded())));
        }
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        const qint64 allowance = dailyAllowanceCents(standing, budget, today);
        totalAllowance += allowance;
        const QString endDate = budget.endDate.year() == today.year()
            ? budget.endDate.toString(QStringLiteral("MMM d")) : formatDate(budget.endDate);
        result.activeBudgets.append({
            row, budget.category, QStringLiteral("Ends %1").arg(endDate), standing.spending,
            standing.balance, standing.percent, standing.overBudget, perDay(allowance),
            standing.nearLimit,
        });
    }
    if (!activeRows.isEmpty()) result.dailyAllowance = perDay(totalAllowance);

    for (qsizetype index : shownExpenseOrder())
        result.expenses.append(formatExpense(model_.expenses().at(index)));
    return result;
}

std::optional<BudgetDetails> BudgetController::budgetDetails(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    const BudgetStanding standing = standingOf(budget, model_.expenses());
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    BudgetDetails details{budget.category, formatPeriod(budget),
                          formatMoney(DecimalCents(budget.amountCents)), formatMoney(standing.spent),
                          usEnglish.toCurrencyString(budget.amountPerDay()), standing.spending,
                          standing.balance, standing.overBudget, {}};
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        if (matchesBudget(expense, budget)) details.expenses.append(formatExpense(expense));
    }
    return details;
}

std::optional<BudgetForm> BudgetController::budgetForm(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    // Budgets are whole, non-negative cents, so this is exact.
    const QString amount = QStringLiteral("%1.%2")
                               .arg(budget.amountCents / 100)
                               .arg(budget.amountCents % 100, 2, 10, QLatin1Char('0'));
    return BudgetForm{budget.category, amount, budget.startDate, budget.endDate};
}

QVector<qsizetype> BudgetController::shownBudgetOrder() const {
    QVector<qsizetype> order(model_.budgets().size());
    std::iota(order.begin(), order.end(), 0);
    return order;
}

QVector<qsizetype> BudgetController::shownExpenseOrder() const {
    // Newest date first; on the same date the later entry (higher index) comes first.
    const QVector<Expense> &expenses = model_.expenses();
    QVector<qsizetype> order(expenses.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&expenses](qsizetype a, qsizetype b) {
        const QDate &dateA = expenses.at(a).date;
        const QDate &dateB = expenses.at(b).date;
        return dateA != dateB ? dateA > dateB : a > b;
    });
    return order;
}

bool BudgetController::createBudget(const QString &category, const QString &amountText,
                                    const QDate &startDate, const QDate &endDate) {
    QString error;
    qsizetype conflictIndex = -1;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    const bool added =
        cents && model_.addBudget({category, *cents, startDate, endDate}, &error, &conflictIndex);
    if (conflictIndex < 0) return commitAndShow(added, error, QStringLiteral("Budget added."));

    // Nothing changed, so nothing is saved; the display's answer decides what happens next.
    // Only one question is open at a time, so this one replaces a pending delete.
    pendingDelete_.reset();
    pending_ = PendingBudget{conflictIndex, category, *cents, startDate, endDate};
    const Budget &existing = model_.budgets().at(conflictIndex);
    if (display_) {
        display_->askBudgetConflict(QStringLiteral("You already have a %1 budget of %2 for %3 to %4.")
                                        .arg(existing.category,
                                             formatMoney(DecimalCents(existing.amountCents)),
                                             formatDate(existing.startDate),
                                             formatDate(existing.endDate)));
    }
    return false;
}

bool BudgetController::resolveBudgetConflict(ConflictChoice choice) {
    const std::optional<PendingBudget> pending = std::exchange(pending_, std::nullopt);
    if (!pending) return false;
    switch (choice) {
    case ConflictChoice::UpdateExisting: {
        QString error;
        const bool replaced = model_.replaceBudget(
            pending->conflictIndex,
            {pending->category, pending->amountCents, pending->startDate, pending->endDate},
            &error);
        return commitAndShow(replaced, error, QStringLiteral("Budget updated."));
    }
    case ConflictChoice::ChooseAnotherCategory:
        if (display_)
            display_->showMessage(QStringLiteral("Choose another category for this budget."), false);
        return true;
    case ConflictChoice::Cancel:
        if (display_) display_->showMessage(QStringLiteral("Budget not added."), false);
        return true;
    }
    return false;
}

bool BudgetController::updateBudgetAmount(int row, const QString &amountText) {
    QString error;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    const bool updated = cents && model_.updateBudgetAmount(row, *cents, &error);
    return commitAndShow(updated, error, QStringLiteral("Budget amount updated."));
}

bool BudgetController::updateBudget(int shownRow, const QString &category,
                                    const QString &amountText, const QDate &startDate,
                                    const QDate &endDate) {
    QString error;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    const auto order = shownBudgetOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    const bool updated =
        cents && model_.replaceBudget(index, {category, *cents, startDate, endDate}, &error);
    return commitAndShow(updated, error, QStringLiteral("Budget updated."));
}

bool BudgetController::addExpense(const QString &amountText, const QDate &date,
                                  const QString &category, const QStringList &tags) {
    QString error;
    if (!model_.addExpense(amountText, date, category, tags, &error))
        return commitAndShow(false, error, {});
    return showSavedExpense(model_.expenses().size() - 1, QStringLiteral("Expense saved."));
}

std::optional<ExpenseForm> BudgetController::expenseForm(int shownRow) const {
    const auto order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(order.at(shownRow));
    return ExpenseForm{expense.amountCents.toDollarsString(), expense.date, expense.category};
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category) {
    const auto order = shownExpenseOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    QString error;
    if (!model_.replaceExpense(index, amountText, date, category, &error))
        return commitAndShow(false, error, {});
    return showSavedExpense(index, QStringLiteral("Expense updated."));
}

bool BudgetController::showSavedExpense(qsizetype index, QString message) {
    const Expense &expense = model_.expenses().at(index);
    bool overBudget = false;
    for (const Budget &budget : model_.budgets()) {
        if (!matchesBudget(expense, budget)) continue;
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        overBudget = standing.overBudget;
        if (overBudget)
            message += QStringLiteral(" %1 is %2 budget.").arg(budget.category, standing.balance);
        else if (standing.nearLimit)
            message += QStringLiteral(" %1 has used %2% of its budget: %3.")
                           .arg(budget.category).arg(standing.percent).arg(standing.balance);
        break;
    }
    return commitAndShow(true, {}, message, overBudget);
}

bool BudgetController::requestDeleteBudget(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose a budget to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const Budget &budget = model_.budgets().at(index);
    return askDelete(*deleteCandidate(PendingDelete::Kind::Budget, index),
                     QStringLiteral("Delete the %1 budget of %2 for %3 to %4?")
                         .arg(budget.category, formatMoney(DecimalCents(budget.amountCents)),
                              formatDate(budget.startDate), formatDate(budget.endDate)));
}

bool BudgetController::requestDeleteExpense(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose an expense to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const Expense &expense = model_.expenses().at(index);
    return askDelete(*deleteCandidate(PendingDelete::Kind::Expense, index),
                     QStringLiteral("Delete the %1 expense of %2 on %3?")
                         .arg(expense.category.isEmpty() ? QStringLiteral("uncategorized")
                                                         : expense.category,
                              formatMoney(expense.amountCents), formatDate(expense.date)));
}

bool BudgetController::resolveDelete(DeleteChoice choice) {
    const std::optional<PendingDelete> pending = std::exchange(pendingDelete_, std::nullopt);
    // A copy that no longer matches means the item moved, so deleting by index could
    // remove something the user never confirmed.
    const auto stillAtIndex = [this](const PendingDelete &named) {
        const auto fields = [](const PendingDelete &item) {
            return std::tie(item.category, item.amountCents, item.tags, item.startDate, item.endDate);
        };
        const std::optional<PendingDelete> current = deleteCandidate(named.kind, named.index);
        return current && fields(*current) == fields(named);
    };
    const bool cancelled = pending && choice == DeleteChoice::Cancel;
    if (!pending || cancelled || !stillAtIndex(*pending)) {
        if (display_) display_->showMessage(QStringLiteral("Nothing was deleted."), false);
        return cancelled;
    }

    QString error;
    if (pending->kind == PendingDelete::Kind::Budget) {
        const bool removed = model_.removeBudget(pending->index, &error);
        return commitAndShow(removed, error, QStringLiteral("Budget deleted."));
    }
    const bool removed = model_.removeExpense(pending->index, &error);
    return commitAndShow(removed, error, QStringLiteral("Expense deleted."));
}

std::optional<BudgetController::PendingDelete>
BudgetController::deleteCandidate(PendingDelete::Kind kind, qsizetype index) const {
    if (kind == PendingDelete::Kind::Budget) {
        if (index < 0 || index >= model_.budgets().size()) return std::nullopt;
        const Budget &budget = model_.budgets().at(index);
        return PendingDelete{kind, index, budget.category,
                             DecimalCents(budget.amountCents).toString(), {}, budget.startDate,
                             budget.endDate};
    }
    if (index < 0 || index >= model_.expenses().size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(index);
    return PendingDelete{kind, index, expense.category, expense.amountCents.toString(),
                         expense.tags, expense.date, QDate()};
}

// Nothing changes until the display's answer comes back through resolveDelete.
bool BudgetController::askDelete(const PendingDelete &candidate, const QString &question) {
    // Only one question is open at a time, so this one replaces a pending duplicate question.
    pending_.reset();
    pendingDelete_ = candidate;
    if (display_) display_->askDeleteConfirmation(question);
    return true;
}

// On success, saves the change, then shows the new screen and a confirmation, or the save
// error. A failed save does not undo the change, so the action still succeeds. On failure,
// nothing is saved and only the error is shown.
bool BudgetController::commitAndShow(bool succeeded, const QString &error,
                                     const QString &successMessage, bool successIsWarning) {
    // Every action ends here, and any action ends a pending question.
    pending_.reset();
    pendingDelete_.reset();
    if (!succeeded) {
        if (display_) display_->showMessage(error, true);
        return false;
    }
    QString saveError;
    const bool saved = !store_ || store_->save(model_, &saveError);
    if (display_) {
        showCurrentScreen();
        if (saved)
            display_->showMessage(successMessage, successIsWarning);
        else
            display_->showMessage(QStringLiteral("Your change was not saved: ") + saveError, true);
    }
    return true;
}
