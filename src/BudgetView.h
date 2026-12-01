#pragma once

#include "BudgetController.h"

#include <QPalette>
#include <QPointer>
#include <QWidget>

#include <array>

class BudgetPageStack;
class CategoryGlyph;
class ExpenseSheet;
class QComboBox;
class QDateEdit;
class QGroupBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QTabWidget;
class QTableWidget;
class QVBoxLayout;
class WeeklySpendingPlot;

// Draws the screens the controller pushes and forwards raw input to it. It holds no
// business rules and sees no Model types.
class BudgetView : public QWidget, public BudgetDisplay {
public:
    explicit BudgetView(BudgetController &controller, QWidget *parent = nullptr);

    void showScreen(const BudgetScreen &screen) override;
    void showMessage(const QString &text, bool isError) override;
    // Opens the question after the controller call that raised it has returned.
    void askBudgetConflict(const QString &message) override;
    void askDeleteConfirmation(const QString &message) override;

protected:
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct RecentExpenseRow {
        QWidget *container;
        CategoryGlyph *glyph;
        QLabel *category;
        QLabel *date;
        QLabel *amount;
    };

    QWidget *makeHomePage();
    QWidget *makeActiveBudgetRow(const ActiveBudgetRow &budget);
    QWidget *makeBudgetOverviewPage();
    void openBudgetOverview(int row, QPushButton *source);
    void closeBudgetOverview();
    QWidget *makeBudgetsPage();
    QWidget *makeExpenseForm();
    QWidget *makeExpenseHistoryPage();
    void closeExpenseHistory();
    void openExpenseSheet(QWidget *source);
    QWidget *makeBudgetDetailsPanel();
    void toggleBudgetDetails(int row);
    void hideBudgetDetails();
    void fitBudgetColumns();
    void showHome(const BudgetScreen &screen);
    void applyAppearance();
    void updateResponsiveLayout(int width);
    void saveBudget();
    void updateSelectedBudget();
    void saveExpense();
    void showBudgetConflict(const QString &message);
    void showDeleteConfirmation(const QString &message);

    BudgetController &controller_;
    BudgetPageStack *pages_;
    QWidget *mainPage_;
    QWidget *budgetOverviewPage_;
    QWidget *expenseHistoryPage_;
    ExpenseSheet *expenseSheet_ = nullptr;
    QPushButton *budgetOverviewBack_;
    QPointer<QPushButton> budgetOverviewSource_;
    QLabel *budgetOverviewTitle_;
    QLabel *budgetOverviewPeriod_;
    QLabel *budgetOverviewAmount_;
    QLabel *budgetOverviewSpent_;
    QLabel *budgetOverviewBalance_;
    QTableWidget *budgetOverviewTransactions_;
    QWidget *budgetOverviewEmpty_;
    QTabWidget *tabs_;
    QComboBox *category_;
    QLineEdit *budgetAmount_;
    QDateEdit *startDate_;
    QDateEdit *endDate_;
    QComboBox *expenseCategory_;
    QLineEdit *expenseAmount_;
    QDateEdit *expenseDate_;
    QLabel *totalBudget_;
    QLabel *totalSpending_;
    QLabel *remaining_;
    QLabel *dailyAllowance_;
    QProgressBar *spendingProgress_;
    QHBoxLayout *homeSummary_ = nullptr;
    QHBoxLayout *homeColumns_ = nullptr;
    QVBoxLayout *activeBudgetRows_;
    QWidget *activeBudgetsEmpty_;
    QLabel *activeBudgetsEmptyTitle_;
    QLabel *homeMascot_;
    QPushButton *addBudgetAction_;
    QLabel *weeklySpendingPeriod_;
    QLabel *weeklySpendingTotal_;
    QLabel *weeklySpendingEmpty_;
    WeeklySpendingPlot *weeklySpendingPlot_;
    std::array<RecentExpenseRow, 5> recentExpenses_;
    QLabel *recentExpensesEmpty_;
    QPushButton *recentExpensesAction_;
    QLabel *feedback_;
    QLabel *expenseFeedback_;
    QLabel *historyFeedback_;
    QTableWidget *budgetsTable_;
    QTableWidget *expensesTable_;
    QWidget *budgetsEmpty_;
    QWidget *expensesEmpty_;
    QGroupBox *budgetDetailsPanel_;
    QLabel *budgetDetailsPeriod_;
    QLabel *budgetDetailsTotal_;
    QTableWidget *budgetDetailsTable_;
    QWidget *budgetDetailsEmpty_;
    int expandedBudgetRow_ = -1;
    std::array<int, 6> budgetHeaderHints_{};  // per budgets-table column, from fitBudgetColumns
    QPalette appearancePalette_;
};
