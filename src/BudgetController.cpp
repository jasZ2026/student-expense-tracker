#include "BudgetController.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DecimalCents.h"

#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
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

QString formatPeriod(const Budget &budget) {
    return formatDate(budget.startDate) + QStringLiteral(" to ") + formatDate(budget.endDate);
}

ExpenseRow formatExpense(const Expense &expense) {
    return {formatDate(expense.date), formatMoney(expense.amountCents),
            expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category};
}

bool matchesBudget(const Expense &expense, const Budget &budget) {
    return expense.date >= budget.startDate && expense.date <= budget.endDate &&
           expense.category.compare(budget.category, Qt::CaseInsensitive) == 0;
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
}

BudgetController::BudgetController(BudgetModel &model) : model_(model) {}

void BudgetController::setDisplay(BudgetDisplay *display) {
    display_ = display;
    if (display_) display_->showScreen(screen());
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
    if (display_) display_->showScreen(screen());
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
    csv << "Type,Category,Amount (USD),Expense date,Budget start,Budget end\r\n";
    for (const Budget &budget : model_.budgets()) {
        csv << "Budget," << csvCategory(budget.category) << ','
            << DecimalCents(budget.amountCents).toDollarsString() << ",,"
            << budget.startDate.toString(Qt::ISODate) << ','
            << budget.endDate.toString(Qt::ISODate) << "\r\n";
    }
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        const QString category = expense.category.isEmpty() ? QStringLiteral("Uncategorized")
                                                           : expense.category;
        csv << "Expense," << csvCategory(category) << ',' << expense.amountCents.toDollarsString()
            << ',' << expense.date.toString(Qt::ISODate) << ",,\r\n";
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
        display_->showScreen(screen());
        display_->showMessage(QString(), false);
    }
    if (error) error->clear();
    return true;
}

BudgetScreen BudgetController::screen() const {
    BudgetScreen result;
    const qint64 totalBudget = model_.totalCents();
    const auto &totalSpent = model_.totalSpendingCents();
    result.totalBudget = formatMoney(DecimalCents(totalBudget));
    result.totalSpending = formatMoney(totalSpent);
    result.remaining = formatMoney(model_.remainingBudgetCents());
    result.spendingPercent = spendingPercent(totalSpent, totalBudget);

    // Per day is display-only and keeps the existing rounded-currency behaviour.
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    const QDate today = QDate::currentDate();
    const auto budgetOrder = shownBudgetOrder();
    const auto &budgets = model_.budgets();
    QVector<int> activeRows;
    for (int row = 0; row < budgetOrder.size(); ++row) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        result.budgets.append({budget.category, formatMoney(DecimalCents(budget.amountCents)),
                               formatPeriod(budget),
                               usEnglish.toCurrencyString(budget.amountPerDay())});
        if (budget.startDate <= today && today <= budget.endDate) activeRows.append(row);
    }
    std::stable_sort(activeRows.begin(), activeRows.end(), [&](int left, int right) {
        return budgets.at(budgetOrder.at(left)).endDate < budgets.at(budgetOrder.at(right)).endDate;
    });
    for (int row : activeRows) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        DecimalCents spent;
        for (const Expense &expense : model_.expenses()) {
            if (matchesBudget(expense, budget)) spent = spent + expense.amountCents;
        }
        const DecimalCents limit(budget.amountCents);
        const bool overBudget = spent > limit;
        const auto balance = overBudget ? spent - limit : limit - spent;
        const QString endDate = budget.endDate.year() == today.year()
            ? budget.endDate.toString(QStringLiteral("MMM d")) : formatDate(budget.endDate);
        result.activeBudgets.append({
            row, budget.category, QStringLiteral("Ends %1").arg(endDate),
            QStringLiteral("%1 of %2 spent").arg(formatMoney(spent), formatMoney(limit)),
            (overBudget ? QStringLiteral("%1 over") : QStringLiteral("%1 left")).arg(formatMoney(balance)),
            spendingPercent(spent, budget.amountCents), overBudget,
        });
    }

    for (qsizetype index : shownExpenseOrder())
        result.expenses.append(formatExpense(model_.expenses().at(index)));
    return result;
}

std::optional<BudgetDetails> BudgetController::budgetDetails(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    BudgetDetails details{budget.category, formatPeriod(budget), QString(), {}};
    DecimalCents totalSpent;
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        if (!matchesBudget(expense, budget)) continue;
        details.expenses.append(formatExpense(expense));
        totalSpent = totalSpent + expense.amountCents;
    }
    details.totalSpent = formatMoney(totalSpent);
    return details;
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

bool BudgetController::addExpense(const QString &amountText, const QDate &date,
                                  const QString &category) {
    QString error;
    const bool saved = model_.addExpense(amountText, date, category, &error);
    return commitAndShow(saved, error, QStringLiteral("Expense saved."));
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
            return std::tie(item.category, item.amountCents, item.startDate, item.endDate);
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
                             DecimalCents(budget.amountCents).toString(), budget.startDate,
                             budget.endDate};
    }
    if (index < 0 || index >= model_.expenses().size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(index);
    return PendingDelete{kind, index, expense.category, expense.amountCents.toString(),
                         expense.date, QDate()};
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
                              const QString &successMessage) {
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
        display_->showScreen(screen());
        if (saved)
            display_->showMessage(successMessage, false);
        else
            display_->showMessage(QStringLiteral("Your change was not saved: ") + saveError, true);
    }
    return true;
}
