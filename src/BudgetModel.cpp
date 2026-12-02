#include "BudgetModel.h"
#include "ExpenseTagRules.h"

#include <QRegularExpression>

#include <limits>

namespace {
// Plain decimal dollars only: no currency sign, grouping, exponent or leading '+'.
bool isDecimalDollars(const QString &text) {
    static const QRegularExpression decimalDollars(QStringLiteral("^-?[0-9]+(?:[.][0-9]+)?$"));
    return decimalDollars.match(text).hasMatch();
}

// Same category (trimmed, any case) on at least one shared day; both end dates count.
bool overlaps(const Budget &a, const Budget &b) {
    return a.category.trimmed().compare(b.category.trimmed(), Qt::CaseInsensitive) == 0 &&
           a.startDate <= b.endDate && b.startDate <= a.endDate;
}

QString overlapMessage() {
    return QStringLiteral("A budget for this category already covers some of those dates.");
}

Budget withTrimmedCategory(Budget budget) {
    budget.category = budget.category.trimmed();
    return budget;
}
}

double Budget::amountPerDay() const {
    const qint64 days = startDate.daysTo(endDate) + 1;
    return days > 0 ? static_cast<double>(amountCents) / 100.0 / days : 0.0;
}

bool BudgetModel::checkBudget(const Budget &budget, qint64 otherBudgetsCents, QString *error) {
    auto reject = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (budget.amountCents < 0)
        return reject(QStringLiteral("Budget amount cannot be negative."));
    if (!budget.startDate.isValid() || !budget.endDate.isValid())
        return reject(QStringLiteral("Choose valid start and end dates."));
    if (budget.endDate < budget.startDate)
        return reject(QStringLiteral("End date cannot be before start date."));
    if (budget.category.trimmed().isEmpty())
        return reject(QStringLiteral("Choose a category."));
    if (budget.amountCents > std::numeric_limits<qint64>::max() - otherBudgetsCents)
        return reject(QStringLiteral("Total budget is too large."));
    return true;
}

bool BudgetModel::addBudget(const Budget &budget, QString *error, qsizetype *conflictIndex) {
    if (conflictIndex) *conflictIndex = -1;
    if (!checkBudget(budget, totalCents(), error)) return false;
    // Checked last, so a budget that breaks an earlier rule keeps that rule's message.
    for (qsizetype i = 0; i < budgets_.size(); ++i) {
        if (!overlaps(budget, budgets_.at(i))) continue;
        if (error) *error = overlapMessage();
        if (conflictIndex) *conflictIndex = i;
        return false;
    }

    budgets_.append(withTrimmedCategory(budget));
    if (error) error->clear();
    return true;
}

bool BudgetModel::replaceBudget(qsizetype index, const Budget &budget, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to update.");
        return false;
    }
    const Budget &old = budgets_.at(index);
    if (!checkBudget(budget, totalCents() - old.amountCents, error)) return false;
    // Only a new conflict counts, so a file saved with duplicates can still be updated.
    for (qsizetype j = 0; j < budgets_.size(); ++j) {
        if (j == index) continue;
        if (overlaps(budget, budgets_.at(j)) && !overlaps(old, budgets_.at(j))) {
            if (error) *error = overlapMessage();
            return false;
        }
    }

    budgets_[index] = withTrimmedCategory(budget);
    if (error) error->clear();
    return true;
}

bool BudgetModel::restoreBudget(const Budget &budget, QString *error) {
    if (!checkBudget(budget, totalCents(), error)) return false;
    budgets_.append(withTrimmedCategory(budget));
    if (error) error->clear();
    return true;
}

qint64 BudgetModel::totalCents() const {
    qint64 sum = 0;
    for (const Budget &budget : budgets_) sum += budget.amountCents;
    return sum;
}

bool BudgetModel::updateBudgetAmount(qsizetype index, qint64 amountCents, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to update.");
        return false;
    }
    Budget updated = budgets_.at(index);
    updated.amountCents = amountCents;
    if (!checkBudget(updated, totalCents() - budgets_.at(index).amountCents, error)) return false;

    budgets_[index].amountCents = amountCents;
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeBudget(qsizetype index, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to delete.");
        return false;
    }
    budgets_.remove(index);
    if (error) error->clear();
    return true;
}

std::optional<qint64> BudgetModel::parseBudgetAmount(const QString &amountDollars, QString *error) {
    auto reject = [error](const QString &message) -> std::optional<qint64> {
        if (error) *error = message;
        return std::nullopt;
    };
    const QString text = amountDollars.trimmed();
    if (text.isEmpty()) return reject(QStringLiteral("Budget amount is required."));
    if (!isDecimalDollars(text))
        return reject(QStringLiteral("Enter a decimal dollar amount such as 12.99."));

    // Validated decimal text always parses; value() only guards that invariant.
    const QString cents = DecimalCents::fromDollars(text).value().toString();
    // Judged on the normalized value, so "12.340" is whole cents and "12.345" is not.
    if (cents.contains(QLatin1Char('.')))
        return reject(QStringLiteral("Budget amount must be in whole cents."));
    bool ok = false;
    const qint64 parsed = cents.toLongLong(&ok);
    if (!ok) {
        return reject(cents.startsWith(QLatin1Char('-'))
                          ? QStringLiteral("Budget amount cannot be negative.")
                          : QStringLiteral("Budget amount is too large."));
    }
    if (error) error->clear();
    return parsed;
}

bool BudgetModel::addExpense(const QString &amountDollars, QString *error) {
    return addExpense(amountDollars, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(const char *amountDollars, QString *error) {
    return addExpense(amountDollars, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(std::nullptr_t, QString *error) {
    return addExpense(nullptr, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date, QString *error) {
    return addExpense(amountDollars, date, QString(), error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date,
                             const QString &category, QString *error) {
    return addExpense(amountDollars, date, category, {}, error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date,
                             const QString &category, const QStringList &tags, QString *error) {
    return writeExpense(expenses_.size(), amountDollars, date, category, tags, error);
}

bool BudgetModel::replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                                 const QString &category, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to edit.");
        return false;
    }
    return writeExpense(index, amountDollars, date, category, expenses_.at(index).tags, error);
}

bool BudgetModel::addExpense(const char *amountDollars, const QDate &date, QString *error) {
    if (!amountDollars) return addExpense(nullptr, date, error);
    return addExpense(QString::fromUtf8(amountDollars), date, error);
}

bool BudgetModel::addExpense(std::nullptr_t, const QDate &, QString *error) {
    if (error) *error = QStringLiteral("Expense amount is required.");
    return false;
}

bool BudgetModel::writeExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                               const QString &category, const QStringList &tags, QString *error) {
    const QString text = amountDollars.trimmed();
    if (text.isEmpty()) {
        if (error) *error = QStringLiteral("Expense amount is required.");
        return false;
    }
    if (!isDecimalDollars(text)) {
        if (error) *error = QStringLiteral("Enter a decimal dollar amount such as 12.99.");
        return false;
    }
    const auto cents = DecimalCents::fromDollars(text);
    if (!cents) {
        if (error) *error = QStringLiteral("Expense amount cannot be represented.");
        return false;
    }
    if (cents->isNegative()) {
        if (error) *error = QStringLiteral("Expense amount cannot be negative.");
        return false;
    }
    const bool append = index == expenses_.size();
    const DecimalCents otherSpending = append ? spendingCents_
                                              : spendingCents_ - expenses_.at(index).amountCents;
    const DecimalCents updatedSpending = otherSpending + *cents;
    if (DecimalCents(std::numeric_limits<qint64>::max()) < updatedSpending) {
        if (error) *error = QStringLiteral("Total spending is too large.");
        return false;
    }
    // Checked after the amount rules, so a bad amount is always reported first.
    if (!date.isValid()) {
        if (error) *error = QStringLiteral("Choose a valid expense date.");
        return false;
    }

    QStringList normalizedTags;
    for (const QString &tag : tags) {
        const QString normalized = tag.trimmed();
        if (normalized.isEmpty()) continue;
        if (normalized.size() > ExpenseTagRules::maxLength) {
            if (error) *error = QStringLiteral("A tag cannot be longer than 32 characters.");
            return false;
        }
        if (!normalizedTags.contains(normalized, Qt::CaseInsensitive))
            normalizedTags.append(normalized);
    }
    Expense expense{*cents, date, category.trimmed(), normalizedTags};
    if (append) expenses_.append(expense);
    else expenses_[index] = expense;
    spendingCents_ = updatedSpending;
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeExpense(qsizetype index, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to delete.");
        return false;
    }
    spendingCents_ = spendingCents_ - expenses_.at(index).amountCents;
    expenses_.remove(index);
    if (error) error->clear();
    return true;
}

DecimalCents BudgetModel::remainingBudgetCents() const {
    return DecimalCents(totalCents()) - spendingCents_;
}

std::optional<DailySpendingAllowance> BudgetModel::dailySpendingAllowance(
    qsizetype budgetIndex, const QDate &today) const {
    if (budgetIndex < 0 || budgetIndex >= budgets_.size() || !today.isValid())
        return std::nullopt;

    const Budget &budget = budgets_.at(budgetIndex);
    DailySpendingAllowance allowance;
    allowance.remainingCents = DecimalCents(budget.amountCents);
    const QDate through = today < budget.endDate ? today : budget.endDate;
    for (const Expense &expense : expenses_) {
        if (expense.date < budget.startDate || expense.date > through ||
            expense.category.compare(budget.category, Qt::CaseInsensitive) != 0)
            continue;
        allowance.remainingCents = allowance.remainingCents - expense.amountCents;
    }

    if (today < budget.startDate) {
        allowance.status = DailySpendingAllowance::Status::NotStarted;
    } else if (today > budget.endDate) {
        allowance.status = DailySpendingAllowance::Status::Ended;
    } else {
        // Old saved files may contain overlaps. An expense has no budget ID to resolve them.
        for (qsizetype other = 0; other < budgets_.size(); ++other) {
            if (other != budgetIndex && overlaps(budget, budgets_.at(other))) {
                allowance.status = DailySpendingAllowance::Status::Ambiguous;
                return allowance;
            }
        }
        // Today and the final date both count, even for a one-day budget.
        allowance.daysLeft = today.daysTo(budget.endDate) + 1;
    }
    return allowance;
}
